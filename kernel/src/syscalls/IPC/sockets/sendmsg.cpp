#include <syscalls/syscalls.h>
#include <syscalls/sockets.h>
#include <sys/uio.h>
#include <dbits/fcntl.h>
#include <kerrno.h>

long sendmsg(int fd, const struct msghdr *umsg, int flags) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EINVAL;
    if (!umsg) return -EFAULT;

    file_t *file = self->fd_table->get_file(fd);
    if (!file || !file->node) return -EBADF;
    if (!S_ISSOCK(file->node->attributes.mode) || !file->node->fs_data) return -ENOTSOCK;

    int acc = file->flags & O_ACCMODE;
    if (acc != O_WRONLY && acc != O_RDWR) return -EBADF;

    struct msghdr kmsg;
    if (self->read_from_userspace(&kmsg, umsg, sizeof(struct msghdr)) < 0) {
        return -EFAULT;
    }

    if (kmsg.msg_iovlen > UIO_MAXIOV) return -EMSGSIZE;

    struct iovec *kiov = nullptr;
    if (kmsg.msg_iovlen > 0) {
        if (!kmsg.msg_iov) return -EFAULT;
        size_t iov_bytes = kmsg.msg_iovlen * sizeof(struct iovec);
        kiov = (struct iovec *)malloc(iov_bytes);
        if (!kiov) return -ENOMEM;

        if (self->read_from_userspace(kiov, kmsg.msg_iov, iov_bytes) < 0) {
            free(kiov);
            return -EFAULT;
        }
    }

    void *kbuf = malloc(MAX_MSG_CHUNK);
    if (!kbuf) {
        if (kiov) free(kiov);
        return -ENOMEM;
    }

    socket_t *sock = (socket_t *)file->node->fs_data;
    int sock_flags = (file->flags & O_NONBLOCK) | ((flags & MSG_DONTWAIT) ? O_NONBLOCK : 0);

    size_t total_sent = 0;
    int err = 0;

    for (size_t i = 0; i < kmsg.msg_iovlen; i++) {
        const char *user_ptr = (const char *)kiov[i].iov_base;
        size_t remaining = kiov[i].iov_len;

        while (remaining > 0) {
            size_t chunk = (remaining > MAX_MSG_CHUNK) ? MAX_MSG_CHUNK : remaining;

            if (self->read_from_userspace(kbuf, user_ptr, chunk) < 0) {
                if (total_sent == 0) err = -EFAULT;
                goto done;
            }

            long r = sock->send(kbuf, chunk, sock_flags);
            if (r < 0) {
                if (total_sent == 0) err = (int)r;
                goto done;
            }

            total_sent += (size_t)r;
            user_ptr += r;
            remaining -= (size_t)r;

            if ((size_t)r < chunk) {
                goto done;
            }
        }
    }

done:
    free(kbuf);
    if (kiov) free(kiov);

    return (total_sent > 0 || err == 0) ? (long)total_sent : err;
}

REGISTER_SYSCALL(SYS_sendmsg, sendmsg);