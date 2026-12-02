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
                    target->unref(); // Drops the cache reference
                    return;
                }
            }
            parent->children.unlock();
        }
    }

    void __invalidate_dentry_cache(const char *path) {
        dentry_t *target = resolve_path_dentry(path);
        if (!target) return;

        __invalidate_dentry_cache(target);
        target->unref();
    }

    int allocate_filesystem_id() {
        return __atomic_fetch_add(&current_filesystem_id, 1, __ATOMIC_SEQ_CST);
    }

    int mount(dentry_t *mountpoint, dentry_t *target, vnode_t *backing_device) {
        if (mountpoint->parent && mountpoint->parent->mounted_root == mountpoint) return -EALREADY;

        mount_t *mount = new mount_t;
        mount->fs_id = mountpoint->fs_id;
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
        if (mountpoint->mounted_root->ref_count > 2) return -EBUSY;
        
        mount_list.lock();
        for (int i = 0; i < mount_list.size(); i++) {
            mount_t *mount = mount_list.get(i);
            if (mount->mountpoint != mountpoint) continue;
            mount_list.remove(i);
            delete mount;
            break;
        }
        mount_list.unlock();
        
        mountpoint->mounted_root->unref();
        mountpoint->mounted_root = nullptr;
        mountpoint->unref();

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
        
        if (vnode_cache) vnode_cache->pnp_disconnect(pnp->fs_id);

        pnp->mountpoint->mounted_root->unref();
        pnp->mountpoint->mounted_root = nullptr;
        __invalidate_dentry_cache(pnp->root);
        delete pnp;

        return 0;
    }

    dentry_t *get_root() {
        root_entry->ref();
        return root_entry;
    }

    vnode_t *_get_vnode(dentry_t *dentry) {
        if (!dentry) return nullptr;

        vnode_t *ret = vnode_cache->fetch(dentry->fs_id, dentry->inode);
        if (!ret) {
            ret = dentry->fetch_vnode();
            if (!ret) return nullptr;
            if ((ret->kflag_bitfield & VNODE_KFLAG_NO_CACHE) == 0) vnode_cache->add(ret);
        }

        ret->open();
        return ret;
    }

    dentry_t *_get_dentry(dentry_t *parent, const char *name) {
        if (!parent || !name) return nullptr;

        dentry_t *ret = parent->lookup_child(name);
        if (!ret) {
            vnode_t *vnode = _get_vnode(parent);
            if (!vnode) return nullptr;

            dentry_t *fresh = vnode->lookup(name);
            vnode->close();

            if (!fresh) return nullptr;

            if ((fresh->kflags & VNODE_KFLAG_NO_CACHE) == 0) {
                ret = parent->insert_child(fresh);
                if (ret != fresh) delete fresh; // Safely delete out-of-cache duplicate 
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
                if (!is_dir && !any_exec_bit) return -EACCES;
            }
            return 0;
        }

        int granted_perms = 0;
        if (task_uid == file_uid) granted_perms = (mode >> 6) & 7; 
        else if (task_gid == file_gid) granted_perms = (mode >> 3) & 7;
        else granted_perms = mode & 7;

        if ((granted_perms & want_mask) == want_mask) return 0;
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

        dentry_t *current = base_dir;
        if (path[0] == '/') current = proc_root;
        if (!current) {
            err = -ENOENT;
            return nullptr;
        }
        
        current->ref();

        mount_list.lock();
        while (current && current->mounted_root) {
            dentry_t *mount = current->mounted_root;
            mount->ref();
            current->unref();
            current = mount;
        }
        mount_list.unlock();

        size_t len = strlen(path);
        char *path_clone = new char[len + 1];
        strcpy(path_clone, path);

        char *rest = path_clone;
        char *token = strtok_r(path_clone, "/", &rest);

        while (token != nullptr) {
            char *next_token = strtok_r(nullptr, "/", &rest);
            bool is_last = (next_token == nullptr);

            if (strcmp(token, ".") == 0) {
                token = next_token;
                continue;
            }

            if (strcmp(token, "..") == 0) {
                if (current != proc_root && current->parent != nullptr) {
                    dentry_t *parent = current->parent;
                    while (parent && parent->mounted_root && parent->parent != nullptr) {
                        parent = parent->parent;
                    }
                    parent->ref();
                    current->unref();
                    current = parent;
                }
                token = next_token;
                continue;
            }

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

            mount_list.lock();
            while (next && next->mounted_root) {
                dentry_t *mount = next->mounted_root;
                mount->ref();
                next->unref();
                next = mount;
            }
            mount_list.unlock();

            vnode_t *vnode = _get_vnode(next);

            if (vnode) {
                bool is_symlink = ((vnode->attributes.mode & S_IFMT) == S_IFLNK);
                bool should_follow = is_symlink && (is_last ? follow_trailing : follow_symlinks);

                if (should_follow) {
                    char link_target[4096] = {0}; 
                    int read_bytes = vnode->read(link_target, sizeof(link_target) - 1, 0);
                    vnode->close();

                    if (read_bytes < 0) {
                        err = read_bytes; 
                        next->unref();
                        parent_dir->unref();
                        delete[] path_clone;
                        return nullptr;
                    }

                    if (read_bytes == sizeof(link_target) - 1) {
                        err = -ENAMETOOLONG;
                        next->unref();
                        parent_dir->unref();
                        delete[] path_clone;
                        return nullptr;
                    }
                    
                    dentry_t *link_base = (link_target[0] == '/') ? proc_root : parent_dir;
                    bool follow_link_trailing = is_last ? follow_trailing : true;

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
        err = 0; 
        return current;
    }

    vnode_t *resolve_path(const char *path, int intent, int &err, bool follow_symlinks, bool follow_trailing) {
        task_t *self = task_scheduler::get_current_task();
        dentry_t *base = root_entry;

        if (self && self->fd_table && self->fd_table->cwd) base = self->fd_table->cwd;
        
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

        if (self && self->fd_table && self->fd_table->cwd) base = self->fd_table->cwd;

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
        if (!base_dir) base_dir = get_root();
        
        dentry_t *dentry = _resolve_path_internal(base_dir, path, follow_symlinks, follow_trailing, 0, err);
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

    vnode_t *resolve_path(const char *path) { int err; return resolve_path(path, MAY_READ | MAY_WRITE | MAY_EXEC, err); }
    dentry_t *resolve_path_dentry(const char *path) { int err; return resolve_path_dentry(path, MAY_READ | MAY_WRITE | MAY_EXEC, err); }
    dentry_t *resolve_path_dentry(const char *path, int &err) { return resolve_path_dentry(path, MAY_READ | MAY_WRITE | MAY_EXEC, err); }

    int mkdir(const char *path, uint16_t mode) {
        int err = 0;
        dentry_t *existing = resolve_path_dentry(path, 0, err, false, false);
        if (existing) { existing->unref(); return -EEXIST; }

        char parent_path[512], name[128];
        if (!split_path(path, parent_path, name)) return -EINVAL; 

        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) return err ? err : -ENOENT;

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = -EOPNOTSUPP; 
        if (parent_vnode->operations && parent_vnode->operations->mkdir) {
            status = parent_vnode->mkdir(name, mode);
        }

        parent_vnode->close();
        parent_dentry->unref();
        return status;
    }

    int unlink(const char *path) {
        int err = 0;
        dentry_t *existing_fast = resolve_path_dentry(path, 0, err, false, false);
        if (!existing_fast) return err ? err : -ENOENT;

        char parent_path[512], name[128];
        if (!split_path(path, parent_path, name)) { existing_fast->unref(); return -EINVAL; }

        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) { existing_fast->unref(); return err ? err : -ENOENT; }

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) { existing_fast->unref(); parent_dentry->unref(); return -ENOENT; }

        int status = -EOPNOTSUPP; 
        if (parent_vnode->operations && parent_vnode->operations->unlink) {
            status = parent_vnode->unlink(name);
        }

        if (status == 0) {
            __invalidate_dentry_cache(existing_fast);
        }

        existing_fast->unref();
        parent_vnode->close();
        parent_dentry->unref();
        return status;
    }

    int rmdir(const char *path) {
        int err = 0;
        dentry_t *existing_fast = resolve_path_dentry(path, 0, err, false, false);
        if (!existing_fast) return err ? err : -ENOENT;

        char parent_path[512], name[128];
        if (!split_path(path, parent_path, name)) { existing_fast->unref(); return -EINVAL; }

        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) { existing_fast->unref(); return err ? err : -ENOENT; }

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) { existing_fast->unref(); parent_dentry->unref(); return -ENOENT; }

        int status = -EOPNOTSUPP; 
        if (parent_vnode->operations && parent_vnode->operations->rmdir) {
            status = parent_vnode->rmdir(name);
        }

        if (status == 0) {
            __invalidate_dentry_cache(existing_fast);
        }

        existing_fast->unref();
        parent_vnode->close();
        parent_dentry->unref();
        return status;
    }

    int mkfile(const char *path, uint16_t mode) {
        int err = 0;
        dentry_t *existing = resolve_path_dentry(path, 0, err, false, false);
        if (existing) { existing->unref(); return -EEXIST; }

        char parent_path[512], name[128];
        if (!split_path(path, parent_path, name)) return -EINVAL; 

        dentry_t *parent_dentry = resolve_path_dentry(parent_path, MAY_WRITE, err, true, false);
        if (!parent_dentry) return err ? err : -ENOENT;

        vnode_t *parent_vnode = _get_vnode(parent_dentry);
        if (!parent_vnode) {
            parent_dentry->unref();
            return -ENOENT;
        }

        int status = -EOPNOTSUPP;
        if (parent_vnode->operations && parent_vnode->operations->creat) {
            status = parent_vnode->creat(name, mode);
        }

        parent_vnode->close();
        parent_dentry->unref();
        return status;
    }

    int mknode(const char *path, uint16_t mode) {
        int err = 0;
        dentry_t *existing = resolve_path_dentry(path, 0, err, false, false);
        if (existing) { existing->unref(); return -EEXIST; }

        char parent_path[512], name[128];
        if (!split_path(path, parent_path, name)) return -EINVAL; 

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
        if (res == -EEXIST) res = -EADDRINUSE;
        if (res < 0) return res;

        int err = 0;
        dentry_t *bind = resolve_path_dentry(path, 0, err, false, false);
        if (!bind) return -ENOENT;

        uint64_t key = (uint64_t)bind->fs_id;
        key <<= 32;
        key |= bind->inode;

        socket->open();        
        bound_sockets.insert(key, socket);
        bind->unref();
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
        dentry_t *existing_new = resolve_path_dentry(newpath, 0, err, false, false);
        if (existing_new) { existing_new->unref(); return -EEXIST; }

        dentry_t *old_dentry = resolve_path_dentry_at(base, oldpath, MAY_READ, err, true, true);
        if (!old_dentry) return err;

        vnode_t *old = _get_vnode(old_dentry);
        old_dentry->unref();
        if (!old) return -ENOENT;

        char parent_path[512], name[128];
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
            status = parent_vnode->creat(name, old->attributes.mode);
            vnode_t *newfile = resolve_path(newpath);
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
            newfile->close();
            free(buffer);
        }

        parent_vnode->close();
        parent_dentry->unref();
        old->close();
        return status;
    }

    int mklink(const char *path, const char *target) {
        int err = 0;
        dentry_t *existing = resolve_path_dentry(path, 0, err, false, false);
        if (existing) { existing->unref(); return -EEXIST; }

        char parent_path[512], name[128];
        if (!split_path(path, parent_path, name)) return -EINVAL;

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