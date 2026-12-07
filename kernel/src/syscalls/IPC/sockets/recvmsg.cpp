#include <syscalls/syscalls.h>
#include <syscalls/sockets.h>
#include <sys/uio.h>
#include <dbits/fcntl.h>
#include <dbits/poll.h>
#include <kerrno.h>

long recvmsg(int fd, struct msghdr *umsg, int flags) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EINVAL;
    if (!umsg) return -EFAULT;

    file_t *file = self->fd_table->get_file(fd);
    if (!file || !file->node) return -EBADF;
    if (!S_ISSOCK(file->node->attributes.mode) || !file->node->fs_data) return -ENOTSOCK;

    int acc = file->flags & O_ACCMODE;
    if (acc != O_RDONLY && acc != O_RDWR) return -EBADF;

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

    size_t total_read = 0;
    int err = 0;

    for (size_t i = 0; i < kmsg.msg_iovlen; i++) {
        char *user_ptr = (char *)kiov[i].iov_base;
        size_t remaining = kiov[i].iov_len;

        while (remaining > 0) {
            size_t chunk = (remaining > MAX_MSG_CHUNK) ? MAX_MSG_CHUNK : remaining;

            // Only block on the very first read; once >= 1 byte is read, drain non-blockingly
            int call_flags = (total_read > 0) ? (sock_flags | O_NONBLOCK) : sock_flags;
            long r = sock->recv(kbuf, chunk, call_flags);

            if (r < 0) {
                if (total_read == 0) err = (int)r;
                goto done;
            }

            if (r == 0) {
                goto done; // EOF
            }

            if (self->write_to_userspace(user_ptr, kbuf, (size_t)r) < 0) {
                if (total_read == 0) err = -EFAULT;
                goto done;
            }

            total_read += (size_t)r;
            user_ptr += r;
            remaining -= (size_t)r;

            if ((size_t)r < chunk) {
                goto done; // Socket buffer drained
            }
        }
    }

done:
    free(kbuf);
    if (kiov) free(kiov);

    if (total_read == 0 && err < 0) {
        return err;
    }

    if (kmsg.msg_name) kmsg.msg_namelen = 0;
    kmsg.msg_controllen = 0;
    kmsg.msg_flags = 0;
    self->write_to_userspace(umsg, &kmsg, sizeof(struct msghdr));

    return (long)total_read;
}

REGISTER_SYSCALL(SYS_recvmsg, recvmsg);