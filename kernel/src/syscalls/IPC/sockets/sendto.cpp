#include <syscalls/syscalls.h>
#include <syscalls/sockets.h>
#include <sys/sockets.h>
#include <dbits/fcntl.h>
#include <kerrno.h>

long sendto(int sockfd, const void *ubuf, size_t len, int flags, const sockaddr *uaddr, size_t addrlen) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EINVAL;

    file_t *file = self->fd_table->get_file(sockfd);
    if (!file || !file->node) return -EBADF;
    if (!S_ISSOCK(file->node->attributes.mode) || !file->node->fs_data) return -ENOTSOCK;

    int acc = file->flags & O_ACCMODE;
    if (acc != O_WRONLY && acc != O_RDWR) return -EBADF;

    uint8_t kaddr[128];
    if (uaddr) {
        if (addrlen > sizeof(kaddr)) return -EINVAL;
        if (self->read_from_userspace(kaddr, uaddr, addrlen) < 0) return -EFAULT;
    }

    if (len == 0) {
        socket_t *sock = (socket_t *)file->node->fs_data;
        int sock_flags = (file->flags & O_NONBLOCK) | ((flags & MSG_DONTWAIT) ? O_NONBLOCK : 0);
        return sock->sendto(nullptr, 0, sock_flags, uaddr ? (sockaddr *)kaddr : nullptr, addrlen);
    }

    if (!ubuf) return -EFAULT;

    size_t chunk_size = (len > MAX_SOCK_CHUNK) ? MAX_SOCK_CHUNK : len;
    void *kbuf = malloc(chunk_size);
    if (!kbuf) return -ENOMEM;

    socket_t *sock = (socket_t *)file->node->fs_data;
    int sock_flags = (file->flags & O_NONBLOCK) | ((flags & MSG_DONTWAIT) ? O_NONBLOCK : 0);

    size_t total_sent = 0;
    int err = 0;
    const char *user_ptr = (const char *)ubuf;

    while (total_sent < len) {
        size_t to_send = len - total_sent;
        if (to_send > chunk_size) to_send = chunk_size;

        if (self->read_from_userspace(kbuf, user_ptr, to_send) < 0) {
            if (total_sent == 0) err = -EFAULT;
            break;
        }

        long r = sock->sendto(kbuf, to_send, sock_flags, uaddr ? (sockaddr *)kaddr : nullptr, addrlen);
        if (r < 0) {
            if (total_sent == 0) err = (int)r;
            break;
        }

        total_sent += (size_t)r;
        user_ptr += r;

        if ((size_t)r < to_send) break;
    }

    free(kbuf);
    return (total_sent > 0) ? (long)total_sent : err;
}

REGISTER_SYSCALL(SYS_sendto, sendto);