#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <sys/sockets.h>

long bind(int sockfd, const sockaddr* uaddr, size_t addrlen) {
    task_t *self = task_scheduler::get_current_task();
    file_t *file = self->fd_table->get_file(sockfd);

    if (!file) return -EBADF;

    if (S_ISSOCK(file->node->attributes.mode) == 0) return -ENOTSOCK;

    if (addrlen > 128 || addrlen <= sizeof(uint16_t)) return -EINVAL;

    uint8_t buffer[128]; 
    self->read_from_userspace(buffer, uaddr, addrlen);

    sockaddr_un *un = (sockaddr_un*)buffer;
    
    if (un->sun_family != AF_UNIX) return -EINVAL;

    char path[109] = { 0 };
    size_t path_len = addrlen - sizeof(uint16_t);
    if (path_len > 108) path_len = 108;
    
    memcpy(path, un->sun_path, path_len);

    if (path[0] == '\0') return -EINVAL;

    return vfs::bind_socket(path, 0755, file->node);
}
REGISTER_SYSCALL(SYS_bind, bind);