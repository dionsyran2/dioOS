#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <sys/sockets.h>

long listen(int sockfd, int backlog) {
    task_t *self = task_scheduler::get_current_task();
    file_t *file = self->fd_table->get_file(sockfd);

    if (!file) return -EBADFD;
    if (S_ISSOCK(file->node->attributes.mode) == 0) return -ENOTSOCK;
    
    socket_t *socket = (socket_t*)file->node->fs_data;

    return socket->listen(backlog);
}

REGISTER_SYSCALL(SYS_listen, listen);