#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <vfs/vfs.h>
#include <sys/sockets.h>

int sock_read(vnode_t *node, void *buffer, size_t size, size_t offset) {
    unix_socket_t *socket = (unix_socket_t*)node->fs_data;

    return socket->recv(buffer, size, 0); 
}

int sock_write(vnode_t *node, const void *buffer, size_t size, size_t offset) {
    unix_socket_t *socket = (unix_socket_t*)node->fs_data;

    return socket->send(buffer, size, 0); 
}

void sock_on_delete(vnode_t *node) {
    unix_socket_t *socket = (unix_socket_t*)node->fs_data;

    delete socket;
}

int sock_poll(vnode_t *node, int events, poll_table_t *pt) {
    unix_socket_t *socket = (unix_socket_t*)node->fs_data;

    return socket->poll(events, pt); 
}

vnode_file_operations_t socket_operations = {
    .read = sock_read,
    .write = sock_write,
    .poll = sock_poll,
    .on_delete = sock_on_delete
};

vnode_t *create_socket(int family, int type, int protocol) {
    socket_t *socket = nullptr;
    if (family == AF_UNIX) {
        socket = new unix_socket_t();
    }

    if (!socket) return nullptr;

    socket->family = family;

    if (!socket) return nullptr;

    vnode_t *vnode = new vnode_t();
    vnode->fs_id = -1;
    vnode->kflag_bitfield = VNODE_KFLAG_NO_CACHE;
    vnode->fs_data = socket;
    vnode->operations = &socket_operations;
    vnode->attributes.mode = S_IFSOCK | 0777;
    
    socket->socket_vnode = vnode;
    return vnode;
}

int socket(int domain, int type, int protocol) {
    task_t *self = task_scheduler::get_current_task();

    vnode_t *socket = create_socket(domain, type, protocol);

    if (!socket) return -EINVAL;
    
    int fd = self->fd_table->open_file(nullptr, socket, O_RDWR);
    
    if (fd < 0) delete socket;

    return fd;
}

REGISTER_SYSCALL(SYS_socket, socket);
