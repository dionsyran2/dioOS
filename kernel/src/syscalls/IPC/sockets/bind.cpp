#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <sys/sockets.h>

kstd::avl_tree_t<vnode_t *> abstract_sockets;

uint64_t hash_abstract_name(const char* name, size_t len) {
    uint64_t hash = 5381;
    for (size_t i = 0; i < len; i++) {
        hash = ((hash << 5) + hash) + name[i]; 
    }
    return hash;
}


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

    // Detect Abstract Sockets (First byte is \0)
    if (un->sun_path[0] == '\0') {
        size_t name_len = addrlen - offsetof(struct sockaddr_un, sun_path) - 1;
        uint64_t hash = hash_abstract_name(un->sun_path + 1, name_len);
        
        if (::abstract_sockets.search(hash)) return -EADDRINUSE;
        
        file->node->open();
        ::abstract_sockets.insert(hash, file->node);
        return 0;
    }

    // Standard filesystem socket
    char path[109] = { 0 };
    size_t path_len = addrlen - offsetof(struct sockaddr_un, sun_path);
    if (path_len > 108) path_len = 108;
    
    memcpy(path, un->sun_path, path_len);

    return vfs::bind_socket(path, 0755, file->node);
}
REGISTER_SYSCALL(SYS_bind, bind);