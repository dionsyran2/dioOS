// vfs.cpp
#include <vfs/vfs.h>
#include <vfs/vnode.h>
#include <vfs/dentry.h>
#include <structures/hashmap/hashmap.h>
#include <vfs/vnode_cache.h>
#include <kerrno.h>
#include <filepath.h>
#include <scheduling/task_scheduler/task_scheduler.h>
#include <kstdio.h>

namespace vfs {
    dentry_t *root_entry;
    vnode_cache_t *vnode_cache;
    kstd::linked_list_t<mount_t*> mount_list;
    kstd::avl_tree_t<vnode_t *> bound_sockets;

    int current_filesystem_id = 0;

    void initialize() {
        // The root is purely a virtual structure... its only purpose is to serve as a point to mount a filesystem.
        root_entry = new dentry_t("/", 0 /* No inode */, 0 /* Not a part of a filesystem */);
        root_entry->ref();

        vnode_cache = new vnode_cache_t();
    }
    
    void __release_vnode(vnode_t *node) {
        vnode_cache->release(node);
    }

    void __invalidate_vnode_cache(vnode_t *node) {
        if (!node || !vnode_cache) return;
        vnode_cache->invalidate(node);
    }

    void __invalidate_dentry_cache(dentry_t *target) {
        if (!target) return;

        // Immediately mark unlinked so concurrent lookups skip it
        target->kflags |= VNODE_KFLAG_UNLINKED;

        target->children.lock();
        while (target->children.size()) {
            dentry_t *child = target->children.get(0);
            target->children.unlock();
            __invalidate_dentry_cache(child);
            target->children.lock();
        }
        target->children.unlock();

        dentry_t *parent = target->parent;
        if (parent) {
            parent->children.lock();
            for (int i = 0; i < parent->children.size(); i++) {
                if (parent->children.get(i) == target) {
                    parent->children.remove(i);
                    parent->children.unlock();
                    // Drop the cache reference taken in add_child()/insert_child().
                    // Note: target->parent remains set so ~dentry_t() drops the parent ref when target is destroyed.
                    target->unref();
                    return;
                }
            }
            parent->children.unlock();
        }
    }

    void __invalidate_dentry_cache(const char *path) {
        int err = 0;
        // Resolve with intent=0 and without following trailing symlinks so non-executable files and symlinks still resolve
        dentry_t *target = resolve_path_dentry(path, 0, err, true, false);
        if (!target) return;

        __invalidate_dentry_cache(target);
        target->unref();
    }

    int allocate_filesystem_id() {
        return __atomic_fetch_add(&current_filesystem_id, 1, __ATOMIC_SEQ_CST);
    }

    int mount(dentry_t *mountpoint, dentry_t *target, vnode_t *backing_device) {
        if (!mountpoint || !target) return -EINVAL;
        if (mountpoint->mounted_root) return -EALREADY;

        mount_t *mount = new mount_t;
        mount->fs_id = target->fs_id;
        mount->mountpoint = mountpoint;
        mount->root = target;
        mount->backing_dev = backing_device;

        mount_list.lock();
        mount_list.add(mount);

        mountpoint->mounted_root = target;
        target->parent = mountpoint;

        mount_list.unlock();

        mountpoint->ref();
        target->ref();
        return 0;
    }

    int unmount(dentry_t *mountpoint) {
        if (!mountpoint || !mountpoint->mounted_root) return -ENOENT;
        if (mountpoint->mounted_root->ref_count > 1) return -EBUSY;
        
        mount_list.lock();
        for (int i = 0; i < mount_list.size(); i++) {
            mount_t *mount = mount_list.get(i);

            if (mount->mountpoint != mountpoint) continue;

            mount_list.remove(i);
            delete mount;
            break;
        }
        mount_list.unlock();
        
        dentry_t *mounted = mountpoint->mounted_root;
        mountpoint->mounted_root = nullptr;
        // ~dentry_t() will unref mountpoint if mounted is destroyed
        mounted->unref();

        return 0;
    }

    int disconnect(vnode_t *backing_device) {
        mount_t *pnp = nullptr;

        mount_list.lock();
        for (int i = 0; i < mount_list.size(); i++) {
            mount_t *mount = mount_list.get(i);

            if (mount->backing_dev != backing_device) continue;

            mount_list.remove(i);
            pnp = mount;
            break;
        }
        mount_list.unlock();

        if (!pnp) return 0;

        if (vnode_cache) {
            vnode_cache->pnp_disconnect(pnp->fs_id);
        }

        dentry_t *mounted = pnp->mountpoint->mounted_root;
        pnp->mountpoint->mounted_root = nullptr;
        if (mounted) {
            __invalidate_dentry_cache(mounted);
            mounted->unref();
        }
        delete pnp;

        return 0;
    }

    dentry_t *get_root() {
        root_entry->ref();
        return root_entry;
    }

    vnode_t *_get_vnode(dentry_t *dentry) {
        if (!dentry) return nullptr;
        if (dentry->kflags & (VNODE_KFLAG_DEAD | VNODE_KFLAG_UNLINKED)) return nullptr;

        vnode_t *ret = vnode_cache->fetch(dentry->fs_id, dentry->inode);

        if (!ret) {
            ret = dentry->fetch_vnode();
            if (!ret) return nullptr;

            ret->open();
            if ((ret->kflag_bitfield & VNODE_KFLAG_NO_CACHE) == 0) {
                vnode_cache->add(ret);
            }
        }

        return ret;
    }

    dentry_t *_get_dentry(dentry_t *parent, const char *name) {
        if (!parent || !name) return nullptr;

        // lookup_child() atomically returns a referenced dentry if present
        dentry_t *ret = parent->lookup_child(name);

        if (!ret) {
            vnode_t *vnode = _get_vnode(parent);
            if (!vnode) return nullptr;

            dentry_t *fresh = vnode->lookup(name);
            vnode->close();

            if (!fresh) return nullptr;

            if ((fresh->kflags & VNODE_KFLAG_NO_CACHE) == 0) {
                ret = parent->insert_child(fresh);
                if (ret != fresh) {
                    // Another thread inserted it concurrently; discard duplicate
                    fresh->unref();
                }
            } else {
                fresh->ref();
                ret = fresh;
            }
        }

        return ret;
    }

    int vfs_check_permission(vnode_t *node, task_t *task, int want_mask) {
        if (!node || !task) return -EACCES;

        uint16_t mode = node->attributes.mode;
        uint32_t file_uid = node->attributes.uid;
        uint32_t file_gid = node->attributes.gid;

        uint32_t task_uid = task->euid; 
        uint32_t task_gid = task->egid;

        if (want_mask & (1ULL << 31)) {
            want_mask &= ~(1ULL << 31);
            task_uid = task->ruid;
            task_gid = task->rgid;
        }

        if (task_uid == 0) {
            if (want_mask & MAY_EXEC) {
                bool is_dir = ((mode & S_IFMT) == S_IFDIR);
                bool any_exec_bit = (mode & (S_IXUSR | S_IXGRP | S_IXOTH)) != 0;
                
                if (!is_dir && !any_exec_bit) {
                    return -EACCES;
                }
            }
            return 0;
        }

        int granted_perms = 0;

        if (task_uid == file_uid) {
            granted_perms = (mode >> 6) & 7; 
        } else if (task_gid == file_gid) {
            granted_perms = (mode >> 3) & 7;
        } else {
            granted_perms = mode & 7;
        }

        if ((granted_perms & want_mask) == want_mask) {
            return 0;
        }

        return -EACCES;
    }

    dentry_t *_resolve_path_internal(dentry_t *base_dir, const char *path, bool follow_symlinks, bool follow_trailing, int depth, int &err) {
        if (!path || path[0] == '\0') {
            err = -ENOENT;
            return nullptr;
        }
        if (depth > MAX_SYMLINK_DEPTH) {
            err = -ELOOP;
            return nullptr; 
        }

        task_t *task = task_scheduler::get_current_task();
        dentry_t *proc_root = root_entry; 
        if (task && task->fd_table && task->fd_table->root) {
            proc_root = task->fd_table->root;
        }

        dentry_t *effective_root = proc_root;
        while (effective_root && effective_root->mounted_root) {
            effective_root = effective_root->mounted_root;
        }

        dentry_t *current = base_dir;
        if (path[0] == '/') current = proc_root;
        
        if (!current) {
            err = -ENOENT;
            return nullptr;
        }
        
        current->ref();

        while (current && current->mounted_root) {
            dentry_t *mount = current->mounted_root;
            mount->ref();
            current->unref();
            current = mount;
        }

        size_t len = strlen(path);
        bool trailing_slash = (len > 1 && path[len - 1] == '/');

        char *path_clone = new char[len + 1];
        strcpy(path_clone, path);

        char *rest = path_clone;
        char *token = strtok_r(path_clone, "/", &rest);

        while (token != nullptr) {
            char *next_token = strtok_r(nullptr, "/", &rest);
            bool is_last = (next_token == nullptr);

            // Handle .
            if (strcmp(token, ".") == 0) {
                token = next_token;
                continue;
            }

            // Handle ..
            if (strcmp(token, "..") == 0) {
                if (current != proc_root && current != effective_root && current->parent != nullptr) {
                    dentry_t *parent = current->parent;

                    // If 'parent' is a covered mountpoint, bypass it and keep stepping up
                    while (parent && parent->mounted_root && parent != proc_root && parent != effective_root && parent->parent != nullptr) {
                        parent = parent->parent;
                    }

                    if (parent == proc_root && effective_root != proc_root) {
                        parent = effective_root;
                    }

                    parent->ref();
                    current->unref();
                    current = parent;
                }
                token = next_token;
                continue;
            }

            // To traverse a directory, the user MUST have MAY_EXEC on it.
            if (task != nullptr && task->is_userspace) {
                vnode_t *dir_vnode = _get_vnode(current);
                if (dir_vnode) {
                    int perm = vfs_check_permission(dir_vnode, task, MAY_EXEC);
                    dir_vnode->close();
                    
                    if (perm < 0) {
                        err = -EACCES;
                        current->unref();
                        delete[] path_clone;
                        return nullptr;
                    }
                }
            }

            dentry_t *next = _get_dentry(current, token);
            dentry_t *parent_dir = current; 
            
            if (!next) {
                err = -ENOENT;
                parent_dir->unref();
                delete[] path_clone;
                return nullptr;
            }

            while (next && next->mounted_root) {
                dentry_t *mount = next->mounted_root;
                mount->ref();
                next->unref();
                next = mount;
            }

            vnode_t *vnode = _get_vnode(next);

            if (vnode) {
                bool is_symlink = ((vnode->attributes.mode & S_IFMT) == S_IFLNK);
                bool should_follow = is_symlink && (is_last ? (follow_trailing || trailing_slash) : follow_symlinks);

                if (should_follow) {
                    char link_target[1024] = {0}; 
                    int read_bytes = vnode->read(link_target, sizeof(link_target) - 1, 0);

                    vnode->close();

                    if (read_bytes < 0) {
                        err = read_bytes;
                        next->unref();
                        parent_dir->unref();
                        delete[] path_clone;
                        return nullptr;
                    }
                    
                    dentry_t *link_base = (link_target[0] == '/') ? proc_root : parent_dir;
                    bool follow_link_trailing = is_last ? (follow_trailing || trailing_slash) : true;

                    dentry_t *resolved_link = _resolve_path_internal(link_base, link_target, follow_symlinks, follow_link_trailing, depth + 1, err);
                    
                    next->unref(); 
                    next = resolved_link; 
                    
                    if (!next) {
                        parent_dir->unref();
                        delete[] path_clone;
                        return nullptr;
                    }
                } else {
                    vnode->close();
                }
            }

            parent_dir->unref(); 
            current = next;
            token = next_token;
        }

        delete[] path_clone;

        if (trailing_slash && current) {
            vnode_t *final_vnode = _get_vnode(current);
            if (final_vnode) {
                bool is_dir = S_ISDIR(final_vnode->attributes.mode);
                final_vnode->close();
                if (!is_dir) {
                    current->unref();
                    err = -ENOTDIR;
                    return nullptr;
                }
            }
        }

        err = 0;
        return current;
    }

    vnode_t *resolve_path(const char *path, int intent, int &err, bool follow_symlinks, bool follow_trailing) {
        task_t *self = task_scheduler::get_current_task();
        dentry_t *base = root_entry;

        if (self && self->fd_table && self->fd_table->cwd) {
            base = self->fd_table->cwd;
        }

        dentry_t *dentry = _resolve_path_internal(base, path, follow_symlinks, follow_trailing, 0, err);
        if (!dentry) return nullptr;

        vnode_t *vnode = _get_vnode(dentry);
        
        task_t *task = task_scheduler::get_current_task();
        if (task != nullptr && intent != 0 && vnode != nullptr) {
            if (vfs_check_permission(vnode, task, intent) < 0) {
                err = -EACCES;
                dentry->unref();
                vnode->close();
                return nullptr;
            }
        }

        dentry->unref(); 
        return vnode;
    }

    dentry_t *resolve_path_dentry(const char *path, int intent, int &err, bool follow_symlinks, bool follow_trailing) {
        task_t *self = task_scheduler::get_current_task();
        dentry_t *base = root_entry;

        if (self && self->fd_table && self->fd_table->cwd) {
            base = self->fd_table->cwd;
        }

        dentry_t *dentry = _resolve_path_internal(base, path, follow_symlinks, follow_trailing, 0, err);
        if (!dentry) return nullptr;

        task_t *task = task_scheduler::get_current_task();
        if (task != nullptr && intent != 0) {
            vnode_t *vnode = _get_vnode(dentry);
            if (vnode) {
                int perm = vfs_check_permission(vnode, task, intent);
                vnode->close();
                
                if (perm < 0) {
                    err = -EACCES;
                    dentry->unref();
                    return nullptr;
                }
            }
        }

        return dentry;
    }

    dentry_t *resolve_path_dentry_at(dentry_t *base_dir, const char *path, int intent, int &err, bool follow_symlinks, bool follow_trailing) {
        bool allocated_base = false;
        if (!base_dir) {
            base_dir = get_root();
            allocated_base = true;
        }
        
        dentry_t *dentry = _resolve_path_internal(base_dir, path, follow_symlinks, follow_trailing, 0, err);
        if (allocated_base && base_dir) {
            base_dir->unref();
        }
        if (!dentry) return nullptr;

        task_t *task = task_scheduler::get_current_task();
        if (task != nullptr && intent != 0) {
            vnode_t *vnode = _get_vnode(dentry);
            if (vnode) {
                int perm = vfs_check_permission(vnode, task, intent);
                vnode->close();
                
                if (perm < 0) {
                    err = -EACCES;
                    dentry->unref();
                    return nullptr;
                }
            }
        }

        return dentry;
    }

    vnode_t *resolve_path(const char *path) {
        int err;
        return resolve_path(path, MAY_READ | MAY_WRITE | MAY_EXEC, err);
    }

    dentry_t *resolve_path_dentry(const char *path) {
        int err;
        return resolve_path_dentry(path, MAY_READ | MAY_WRITE | MAY_EXEC, err);
    }

    dentry_t *resolve_path_dentry(const char *path, int &err) {
        return resolve_path_dentry(path, MAY_READ | MAY_WRITE | MAY_EXEC, err);
    }

    int mkdir(const char *path, uint16_t mode) {
        int err = 0;
        dentry_t *existing = resolve_path_dentry(path, 0, err, false, false);
        if (existing) {
            existing->unref();
            return -EEXIST; 
        }

        char parent_path[4096];
        char name[256];

        if (!split_path(path, parent_path, name)) {
            return -EINVAL; 
        }

        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) return err;

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = -EOPNOTSUPP; 
        
        if (parent_vnode->operations && parent_vnode->operations->mkdir) {
            status = parent_vnode->mkdir(name, mode & 07777);
        }

        parent_vnode->close();
        parent_dentry->unref();

        return status;
    }

    int unlink(const char *path) {
        int err = 0;
        dentry_t *existing = resolve_path_dentry(path, 0, err, false, false);
        if (!existing) {
            return -ENOENT; 
        }

        char parent_path[4096];
        char name[256];

        if (!split_path(path, parent_path, name)) {
            existing->unref();
            return -EINVAL; 
        }

        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) {
            existing->unref();
            return -ENOENT;
        }

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            existing->unref();
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = -EOPNOTSUPP; 
        
        if (parent_vnode->operations && parent_vnode->operations->unlink) {
            status = parent_vnode->unlink(name);
        }

        if (status == 0) {
            // Invalidate the resolved dentry directly so it is immediately unhashed from parent->children
            __invalidate_dentry_cache(existing);
        }

        existing->unref();
        parent_vnode->close();
        parent_dentry->unref();

        return status;
    }

    int rmdir(const char *path) {
        int err = 0;
        dentry_t *existing = resolve_path_dentry(path, 0, err, false, false);
        if (!existing) {
            return -ENOENT; 
        }

        char parent_path[4096];
        char name[256];

        if (!split_path(path, parent_path, name)) {
            existing->unref();
            return -EINVAL; 
        }

        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) {
            existing->unref();
            return -ENOENT;
        }

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            existing->unref();
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = -EOPNOTSUPP; 
        
        if (parent_vnode->operations && parent_vnode->operations->rmdir) {
            status = parent_vnode->rmdir(name);
        }

        if (status == 0) {
            __invalidate_dentry_cache(existing);
        }

        existing->unref();
        parent_vnode->close();
        parent_dentry->unref();

        return status;
    }

    int mkfile(const char *path, uint16_t mode) {
        char parent_path[4096];
        char name[256];

        if (!split_path(path, parent_path, name)) {
            return -EINVAL;
        }

        int err = 0;
        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) return err ? err : -ENOENT;

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = -EOPNOTSUPP;
        if (parent_vnode->operations && parent_vnode->operations->creat) {
            status = parent_vnode->creat(name, mode & 07777);
        }

        parent_vnode->close();
        parent_dentry->unref();

        return status;
    }

    int mknode(const char *path, uint16_t mode) {
        char parent_path[4096];
        char name[256];

        if (!split_path(path, parent_path, name)) {
            return -EINVAL;
        }

        int err = 0;
        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) return err ? err : -ENOENT;

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = parent_vnode->mknode(name, mode);

        parent_vnode->close();
        parent_dentry->unref();

        return status;
    }

    int bind_socket(const char *path, uint16_t mode, vnode_t *socket) {
        int res = mknode(path, mode | S_IFSOCK);
        if (res < 0) return res;

        int err = 0;
        dentry_t *bind = resolve_path_dentry(path, 0, err, false, false);
        if (!bind) return -ENOENT;

        uint64_t key = (uint64_t)bind->fs_id;
        key <<= 32;
        key |= bind->inode;

        bind->unref();

        socket->open();        
        bound_sockets.insert(key, socket);
        return 0;
    }

    vnode_t *resolve_socket(vnode_t *node) {
        uint64_t key = (uint64_t)node->fs_id;
        key <<= 32;
        key |= node->inode;

        return bound_sockets.search(key);
    }

    int link(const char *oldpath, const char *newpath) {
        task_t *self = task_scheduler::get_current_task();
        dentry_t *base = (self && self->fd_table && self->fd_table->cwd) ? self->fd_table->cwd : root_entry;

        int err = 0;
        dentry_t *old_dentry = resolve_path_dentry_at(base, oldpath, 0, err, true, false);
        if (!old_dentry) {
            return err;
        }

        vnode_t *old = _get_vnode(old_dentry);
        old_dentry->unref();
        if (!old) return -ENOENT;

        char parent_path[4096];
        char name[256];

        if (!split_path(newpath, parent_path, name)) {
            old->close();
            return -EINVAL;
        }

        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) {
            old->close();
            return err ? err : -ENOENT;
        }

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            old->close();
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = 0;

        if (parent_dentry->fs_id == old->fs_id) {
            status = parent_vnode->link(name, old);
        } else {
            status = parent_vnode->creat(name, old->attributes.mode & 07777);
            if (status < 0) {
                parent_vnode->close();
                parent_dentry->unref();
                old->close();
                return status;
            }

            vnode_t *newfile = resolve_path(newpath, MAY_WRITE, err);
            if (!newfile) {
                parent_vnode->close();
                parent_dentry->unref();
                old->close();
                return -EFAULT;
            }

            newfile->set_attributes(&old->attributes);

            size_t buffer_size = 1 * 1024 * 1024;
            void *buffer = malloc(buffer_size);

            if (!buffer) {
                buffer = malloc(0x1000);
                buffer_size = 0x1000;
            }

            if (!buffer) {
                parent_vnode->close();
                parent_dentry->unref();
                old->close();
                newfile->close();
                return -ENOMEM;
            }

            size_t remaining = old->size;
            size_t offset = 0;
            while (remaining > 0) {
                size_t window_size = min(remaining, buffer_size);

                int r = old->read(buffer, window_size, offset);
                int w = newfile->write(buffer, window_size, offset);

                if (r < 0 || w < 0) {
                    int err_code = r < w ? r : w;

                    parent_vnode->close();
                    parent_dentry->unref();
                    old->close();
                    newfile->close();
                    free(buffer);
                    return err_code;
                }

                remaining -= window_size;
                offset += window_size;
            }

            free(buffer);
            newfile->close();
        }

        parent_vnode->close();
        parent_dentry->unref();
        old->close();

        return status;
    }

    int mklink(const char *path, const char *target) {
        char parent_path[4096];
        char name[256];

        if (!split_path(path, parent_path, name)) {
            return -EINVAL;
        }

        int err = 0;
        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) return err ? err : -ENOENT;

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = -EOPNOTSUPP;
        if (parent_vnode->operations && parent_vnode->operations->mklink) {
            status = parent_vnode->mklink(name, target);
        }

        parent_vnode->close();
        parent_dentry->unref();

        return status;
    }
}