#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <vfs/vfs.h>
#include <sys/sockets.h>


long shutdown(int fd, int how) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EINVAL;

    file_t *file = self->fd_table->get_file(fd);
    if (!file || !file->node) return -EBADF;
    if (!S_ISSOCK(file->node->attributes.mode) || !file->node->fs_data) return -ENOTSOCK;

    if (how < 0 || how > 2) return -EINVAL;

    socket_t *generic = (socket_t *)file->node->fs_data;
    if (generic->family != AF_UNIX) return 0;

    unix_socket_t *sock = (unix_socket_t *)generic;
    if (sock->state != S_STATE_CONNECTED && sock->state != S_STATE_DISCONNECTED) {
        return -ENOTCONN;
    }

    if (how == 1 /* SHUT_WR */ || how == 2 /* SHUT_RDWR */) {
        sock->state = S_STATE_DISCONNECTED;
        if (sock->peer) {
            sock->peer->state = S_STATE_DISCONNECTED;
            sock->peer->_wake_poll_list(POLLIN | POLLHUP);
        }
    }

    return 0;
}

REGISTER_SYSCALL(SYS_shutdown, shutdown);