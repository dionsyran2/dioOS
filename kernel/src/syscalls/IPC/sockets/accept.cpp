#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <sys/sockets.h>


long accept(int sockfd, sockaddr* uaddr, int *addrlen) {
    task_t *self = task_scheduler::get_current_task();
    file_t *file = self->fd_table->get_file(sockfd);

    if (!file) return -EBADFD;
    if (S_ISSOCK(file->node->attributes.mode) == 0) return -ENOTSOCK;
    socket_t *socket = (socket_t*)file->node->fs_data;
    
    size_t len = 0;
    self->read_from_userspace(&len, addrlen, sizeof(int));

    uint8_t buffer[len];

    int r = socket->accept((sockaddr*)&buffer, &len);

    self->write_to_userspace(uaddr, &buffer, len);
    self->write_to_userspace(addrlen, &len, sizeof(int));

    return r;
}

REGISTER_SYSCALL(SYS_accept, accept);