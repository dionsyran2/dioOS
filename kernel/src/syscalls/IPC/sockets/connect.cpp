#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <sys/sockets.h>

long connect(int sockfd, const sockaddr* uaddr, size_t addrlen) {
    task_t *self = task_scheduler::get_current_task();
    file_t *file = self->fd_table->get_file(sockfd);

    if (!file) return -EBADFD;
    if (!S_ISSOCK(file->node->attributes.mode)) return -ENOTSOCK;

    socket_t *socket = (socket_t*)file->node->fs_data;

    uint8_t buffer[addrlen];
    self->read_from_userspace(&buffer, uaddr, addrlen);

    return socket->connect((sockaddr*)&buffer, addrlen);
}

REGISTER_SYSCALL(SYS_connect, connect);