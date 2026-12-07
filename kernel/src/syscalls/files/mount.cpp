#include <syscalls/syscalls.h>
#include <vfs/vfs.h>
#include <drivers/filesystems/common.h>

#define MS_MOVE 8192

int sys_mount(const char *usource, const char *utarget, const char *fstype, unsigned long flags, const void *data) {
    task_t *self = task_scheduler::get_current_task();

    if (self->euid != 0) return -EPERM;

    int err;

    char *source = self->read_string(usource);
    char *target = self->read_string(utarget);


    if (flags & MS_MOVE) {
        dentry_t *old_mountpoint = vfs::resolve_path_dentry(source, MAY_WRITE, err, false, false);
        dentry_t *new_mountpoint = vfs::resolve_path_dentry(target, MAY_WRITE, err, false, false);
        
        free(source);
        free(target);

        if (old_mountpoint) old_mountpoint = old_mountpoint->parent;

        if (!old_mountpoint || !new_mountpoint) {
            if (old_mountpoint) old_mountpoint->unref();
            if (new_mountpoint) new_mountpoint->unref();
            return err < 0 ? err : -ENOENT;
        }



        if (!old_mountpoint->mounted_root) {
            old_mountpoint->unref();
            new_mountpoint->unref();
            return -EINVAL; 
        }


        new_mountpoint->mounted_root = old_mountpoint->mounted_root;
        old_mountpoint->mounted_root->parent = new_mountpoint;
        old_mountpoint->mounted_root = nullptr;

        old_mountpoint->unref();
        new_mountpoint->unref();
        
        return 0;
    }


    dentry_t *mountpoint = vfs::resolve_path_dentry(target, MAY_WRITE, err, true, false);
    if (!mountpoint) {
        free(source);
        free(target);
        return err;
    }

    char *type = fstype ? self->read_string(fstype) : nullptr;
    vnode_t *backing_dev = nullptr;

    // Bypass the block device check for virtual filesystems
    if (!type || (strcmp(type, "devtmpfs") != 0 && strcmp(type, "proc") != 0 && strcmp(type, "sysfs") != 0)) {
        backing_dev = vfs::resolve_path(source, MAY_READ | MAY_WRITE, err, true, false);
        if (!backing_dev || !S_ISBLK(backing_dev->attributes.mode)) {
            mountpoint->unref();
            if (backing_dev) backing_dev->close();
            free(source); free(target); if (type) free(type);
            return -ENOTBLK;
        }
    }

    free(source);
    free(target);

    filesystem_t *fs = find_filesystem(backing_dev);

    if (!fs) {
        mountpoint->unref();
        if (backing_dev) backing_dev->close();
        
        return -EINVAL;
    }

    dentry_t *dentry = fs->mount();

    err = vfs::mount(mountpoint, dentry, backing_dev);
    
    mountpoint->unref();
    dentry->unref();

    if (err < 0) {
        fs->umount();
        delete fs;
    }
    
    return err;
}

REGISTER_SYSCALL(SYS_mount, sys_mount);