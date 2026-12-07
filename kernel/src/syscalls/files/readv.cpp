#include <syscalls/syscalls.h>
#include <dbits/fcntl.h>
#include <dbits/poll.h>
#include <kerrno.h>
#include <sys/uio.h>

#define MAX_READ_CHUNK 4096

int64_t sys_readv(unsigned int fd, const struct iovec *iov, int iovcnt) {
    if (iovcnt < 0) return -EINVAL;
    if (iovcnt == 0) return 0;
    if (!iov) return -EFAULT;

    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EFAULT;

    file_t *file = self->fd_table->get_file(fd);
    if (!file || !file->node) return -EBADF;

    int acc = file->flags & O_ACCMODE;
    if (acc != O_RDONLY && acc != O_RDWR) return -EBADF;

    if ((file->flags & O_NONBLOCK) && file->node->poll(POLLIN, nullptr) == 0) {
        return -EWOULDBLOCK;
    }

    size_t iov_array_size = sizeof(struct iovec) * (size_t)iovcnt;
    struct iovec *kiov = (struct iovec *)malloc(iov_array_size);
    if (!kiov) return -ENOMEM;

    if (self->read_from_userspace(kiov, (void *)iov, iov_array_size) < 0) {
        free(kiov);
        return -EFAULT;
    }

    void *kbuf = malloc(MAX_READ_CHUNK);
    if (!kbuf) {
        free(kiov);
        return -ENOMEM;
    }

    int err = 0;
    size_t total_bytes_read = 0;

    file->lock.lock();

    for (int i = 0; i < iovcnt; i++) {
        size_t count = kiov[i].iov_len;
        char *buf = (char *)kiov[i].iov_base;
        size_t vec_bytes_read = 0;

        if (count == 0) continue;
        if (!buf) {
            err = -EFAULT;
            break;
        }

        while (vec_bytes_read < count) {
            size_t to_read = min(count - vec_bytes_read, (size_t)MAX_READ_CHUNK);
            int r = file->node->read(kbuf, to_read, file->offset);

            if (r < 0) {
                err = r;
                break;
            }

            if (r == 0) break;

            if (self->write_to_userspace(buf + vec_bytes_read, kbuf, r) < 0) {
                err = -EFAULT;
                break;
            }

            file->offset += r;
            vec_bytes_read += r;
            total_bytes_read += r;

            if (r < (int)to_read) break;
        }

        if (err < 0 || vec_bytes_read < count) {
            break;
        }
    }

    file->lock.unlock();

    free(kbuf);
    free(kiov);

    return total_bytes_read ? (int64_t)total_bytes_read : err;
}

REGISTER_SYSCALL(SYS_readv, sys_readv);