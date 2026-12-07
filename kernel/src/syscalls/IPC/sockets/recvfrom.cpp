#include <syscalls/syscalls.h>
#include <syscalls/sockets.h>
#include <sys/sockets.h>
#include <dbits/fcntl.h>
#include <kerrno.h>

long recvfrom(int sockfd, void *ubuf, size_t len, int flags, sockaddr *uaddr, int *uaddrlen) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EINVAL;

    file_t *file = self->fd_table->get_file(sockfd);
    if (!file || !file->node) return -EBADF;
    if (!S_ISSOCK(file->node->attributes.mode) || !file->node->fs_data) return -ENOTSOCK;

    int acc = file->flags & O_ACCMODE;
    if (acc != O_RDONLY && acc != O_RDWR) return -EBADF;

    int k_addrlen = 0;
    if (uaddrlen) {
        if (self->read_from_userspace(&k_addrlen, uaddrlen, sizeof(int)) < 0) return -EFAULT;
        if (k_addrlen < 0) return -EINVAL;
        if (k_addrlen > 128) k_addrlen = 128;
    }

    if (len == 0) return 0;
    if (!ubuf) return -EFAULT;

    size_t chunk_size = (len > MAX_SOCK_CHUNK) ? MAX_SOCK_CHUNK : len;
    void *kbuf = malloc(chunk_size);
    if (!kbuf) return -ENOMEM;

    socket_t *sock = (socket_t *)file->node->fs_data;
    int sock_flags = (file->flags & O_NONBLOCK) | ((flags & MSG_DONTWAIT) ? O_NONBLOCK : 0);

    uint8_t kaddr[128] = {0};
    size_t out_addrlen = (size_t)k_addrlen;

    size_t total_read = 0;
    int err = 0;
    char *user_ptr = (char *)ubuf;

    while (total_read < len) {
        size_t to_read = len - total_read;
        if (to_read > chunk_size) to_read = chunk_size;

        // Only block on the first chunk; drain any remaining bytes non-blockingly
        int call_flags = (total_read > 0) ? (sock_flags | O_NONBLOCK) : sock_flags;
        long r = sock->recvfrom(
            kbuf,
            to_read,
            call_flags,
            (uaddr && uaddrlen) ? (sockaddr *)kaddr : nullptr,
            (uaddr && uaddrlen) ? &out_addrlen : nullptr
        );

        if (r < 0) {
            if (total_read == 0) err = (int)r;
            break;
        }

        if (r == 0) break;

        if (self->write_to_userspace(user_ptr, kbuf, (size_t)r) < 0) {
            if (total_read == 0) err = -EFAULT;
            break;
        }

        total_read += (size_t)r;
        user_ptr += r;

        if ((size_t)r < to_read) break;
    }

    free(kbuf);

    if (total_read == 0 && err < 0) {
        return err;
    }

    if (uaddr && uaddrlen) {
        if (out_addrlen > (size_t)k_addrlen) out_addrlen = (size_t)k_addrlen;
        if (out_addrlen > 0 && self->write_to_userspace(uaddr, kaddr, out_addrlen) < 0) {
            return -EFAULT;
        }
        int final_len = (int)out_addrlen;
        if (self->write_to_userspace(uaddrlen, &final_len, sizeof(int)) < 0) {
            return -EFAULT;
        }
    }

    return (long)total_read;
}

REGISTER_SYSCALL(SYS_recvfrom, recvfrom);