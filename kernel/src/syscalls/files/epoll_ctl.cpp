#include <syscalls/syscalls.h>
#include <syscalls/epoll.h>

long epoll_ctl(int epfd, int op, int fd, struct epoll_event *event) {
    task_t *self = task_scheduler::get_current_task();
    
    file_t *epoll_file = self->fd_table->get_file(epfd);
    if (!epoll_file || !epoll_file->node->fs_data) return -EBADF;
    
    // Ensure the epfd is actually an epoll instance
    if (epoll_file->node->operations != &epoll_file_operations) return -EINVAL;

    file_t *target_file = self->fd_table->get_file(fd);
    if (!target_file) return -EBADF;

    // Epoll cannot watch itself (prevents infinite loops)
    if (epoll_file == target_file) return -EINVAL;
    
    // Target file must support polling
    if (!target_file->node->operations || !target_file->node->operations->poll) return -EPERM;

    epoll_data_t *data = (epoll_data_t*)epoll_file->node->fs_data;
    
    struct epoll_event kev;
    if (op != EPOLL_CTL_DEL) {
        if (!event) return -EFAULT;
        self->read_from_userspace(&kev, event, sizeof(struct epoll_event));
    }

    uint64_t rflags = spin_lock(&data->lock);

    int existing_idx = -1;
    for (int i = 0; i < data->items.size(); i++) {
        if (data->items.get(i)->fd == fd && data->items.get(i)->file == target_file) {
            existing_idx = i;
            break;
        }
    }

    switch (op) {
        case EPOLL_CTL_ADD:
            if (existing_idx != -1) {
                spin_unlock(&data->lock, rflags);
                return -EEXIST;
            }
            {
                epoll_item_t *item = new epoll_item_t();
                item->fd = fd;
                item->event = kev;
                item->file = target_file;
                
                target_file->open(); // Hold a reference to the watched file
                data->items.add(item);
            }
            break;

        case EPOLL_CTL_MOD:
            if (existing_idx == -1) {
                spin_unlock(&data->lock, rflags);
                return -ENOENT;
            }
            data->items.get(existing_idx)->event = kev;
            break;

        case EPOLL_CTL_DEL:
            if (existing_idx == -1) {
                spin_unlock(&data->lock, rflags);
                return -ENOENT;
            }
            {
                epoll_item_t *item = data->items.get(existing_idx);
                data->items.remove_at(existing_idx);
                spin_unlock(&data->lock, rflags);
                item->file->close();
                delete item;
                return 0;
            }

        default:
            spin_unlock(&data->lock, rflags);
            return -EINVAL;
    }

    spin_unlock(&data->lock, rflags);
    return 0;
}

REGISTER_SYSCALL(SYS_epoll_ctl, epoll_ctl);