#include <syscalls/syscalls.h>
#include <syscalls/epoll.h>

void epoll_delete(vnode_t *node) {
    epoll_data_t *data = (epoll_data_t*)node->fs_data;

    if (data) {
        // Close all watched files to prevent reference leaks
        for (int i = 0; i < data->items.size(); i++) {
            epoll_item_t *item = data->items.get(i);
            item->file->close();
            delete item;
        }
        delete data;
    }
}


vnode_file_operations_t epoll_file_operations = {
    .on_delete = epoll_delete
};

long epoll_create1(int flags) {
    task_t *self = task_scheduler::get_current_task();

    vnode_t *epoll_node = new vnode_t();
    
    epoll_node->operations = &epoll_file_operations;

    epoll_data_t *data = new epoll_data_t();
    epoll_node->fs_data = data;
    epoll_node->kflag_bitfield = VNODE_KFLAG_NO_CACHE;

    int fd = self->fd_table->open_file(nullptr, epoll_node, flags);

    return fd;
}

REGISTER_SYSCALL(SYS_epoll_create1, epoll_create1);