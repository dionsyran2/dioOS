// vfs.h
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <vfs/vnode.h>
#include <vfs/dentry.h>

#define MAX_SYMLINK_DEPTH 32

#define MAY_EXEC  1
#define MAY_WRITE 2
#define MAY_READ  4
#define MAY_RW    (MAY_READ | MAY_WRITE)

#define AT_FDCWD -100

class mount_t {
    public:
    int fs_id;
    dentry_t *mountpoint;
    dentry_t *root;
    vnode_t *backing_dev;
};

namespace vfs {
    void initialize();
    int allocate_filesystem_id();

    vnode_t *resolve_path(const char *path, int intent, int &err, bool follow_symlinks = true, bool follow_trailing = true);
    dentry_t *resolve_path_dentry(const char *path, int intent, int &err, bool follow_symlinks = true, bool follow_trailing = true);
    dentry_t *resolve_path_dentry_at(dentry_t *base_dir, const char *path, int intent, int &err, bool follow_symlinks = true, bool follow_trailing = true);
    
    vnode_t *resolve_path(const char *path);
    dentry_t *resolve_path_dentry(const char *path);
    dentry_t *resolve_path_dentry(const char *path, int &err);

    vnode_t *resolve_socket(vnode_t *node);

    int rmdir(const char *path);
    int unlink(const char *path);
    int link(const char *oldpath, const char *newpath);
    int bind_socket(const char *path, uint16_t mode, vnode_t *socket);
    
    void __release_vnode(vnode_t *node);
    void __invalidate_dentry_cache(dentry_t *target);
    void __invalidate_dentry_cache(const char *path);
    void __invalidate_vnode_cache(vnode_t *node);
    vnode_t *_get_vnode(dentry_t *dentry);
    dentry_t *_get_dentry(dentry_t *parent, const char *name);

    int mount(dentry_t *mountpoint, dentry_t *target, vnode_t *backing_device);
    int unmount(dentry_t *mountpoint);
    int disconnect(vnode_t *backing_device);
    dentry_t *get_root();
    
    int mkdir(const char *path, uint16_t mode);
    int mkfile(const char *path, uint16_t mode);
    int mknode(const char *path, uint16_t mode);
    int mklink(const char *path, const char *target);
}