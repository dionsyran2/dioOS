#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <vfs/vfs.h>
#include <sys/sockets.h>

long setsockopt(int sockfd, int level, int optname, const void *uoptval, size_t optlen) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EINVAL;

    file_t *file = self->fd_table->get_file(sockfd);
    if (!file || !file->node) return -EBADF;
    if (!S_ISSOCK(file->node->attributes.mode) || !file->node->fs_data) return -ENOTSOCK;

    if (optlen > 256) return -EINVAL;

    uint8_t koptval[256] = {0};
    if (uoptval && optlen > 0) {
        if (self->read_from_userspace(koptval, uoptval, optlen) < 0) return -EFAULT;
    }

    socket_t *sock = (socket_t *)file->node->fs_data;
    size_t koptlen = optlen;
    return sock->setsockopt(level, optname, (uoptval && optlen > 0) ? koptval : nullptr, &koptlen);
}

long getsockopt(int sockfd, int level, int optname, void *uoptval, int *uoptlen) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EINVAL;

    file_t *file = self->fd_table->get_file(sockfd);
    if (!file || !file->node) return -EBADF;
    if (!S_ISSOCK(file->node->attributes.mode) || !file->node->fs_data) return -ENOTSOCK;

    if (!uoptlen) return -EFAULT;

    int klen = 0;
    if (self->read_from_userspace(&klen, uoptlen, sizeof(int)) < 0) return -EFAULT;
    if (klen < 0 || klen > 256) return -EINVAL;

    uint8_t koptval[256] = {0};
    size_t optlen = (size_t)klen;

    socket_t *sock = (socket_t *)file->node->fs_data;
    long r = sock->getsockopt(level, optname, (uoptval && optlen > 0) ? koptval : nullptr, &optlen);
    if (r < 0) return r;

    if (uoptval && optlen > 0) {
        if (self->write_to_userspace(uoptval, koptval, optlen) < 0) return -EFAULT;
    }

    int final_len = (int)optlen;
    if (self->write_to_userspace(uoptlen, &final_len, sizeof(int)) < 0) return -EFAULT;

    return r;
}

REGISTER_SYSCALL(SYS_setsockopt, setsockopt);
REGISTER_SYSCALL(SYS_getsockopt, getsockopt);