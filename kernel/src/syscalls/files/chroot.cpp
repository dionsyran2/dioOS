#include <syscalls/syscalls.h>

int sys_chroot(const char *upath) {
    task_t *self = task_scheduler::get_current_task();
    if (self->euid != 0) return -EPERM; // Only root can chroot

    char *path = self->read_string(upath);

    int err;
    dentry_t *new_root = vfs::resolve_path_dentry(path, MAY_EXEC, err, true, true);
    free(path);
    
    if (!new_root) return err;

    vnode_t *node = vfs::_get_vnode(new_root);
    if (node) {
        if (!S_ISDIR(node->attributes.mode)) {
            node->close();
            new_root->unref();
            return -ENOTDIR;
        }
        node->close();
    }

    if (self->fd_table->root) self->fd_table->root->unref();
    self->fd_table->root = new_root; 

    return 0;
}

REGISTER_SYSCALL(SYS_chroot, sys_chroot);