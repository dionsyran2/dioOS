#include <vfs/vnode.h>
#include <vfs/vfs.h>
#include <kerrno.h>
#include <string.h>
#include <vfs/vnode_flags.h>
#include <structures/trees/avl_tree.h>

namespace vfs {
    extern kstd::avl_tree_t<vnode_t *> bound_sockets;
}

vnode_t::vnode_t() {
    this->operations = nullptr;
    this->nlink = 1;
    this->size = 0;
    this->ref_count = 0;
    this->fs_data = nullptr;
    this->inode = 0;
    this->fs_id = 0;
    this->kflag_bitfield = 0;

    memset(&this->attributes, 0, sizeof(vnode_attributes_t));
}

vnode_t::~vnode_t() {
    if (this->operations && this->operations->on_delete) {
        this->operations->on_delete(this);
    }
}

void vnode_t::open() {
    __atomic_fetch_add(&this->ref_count, 1, __ATOMIC_SEQ_CST);
}

void vnode_t::close() {
    if (__atomic_fetch_sub(&this->ref_count, 1, __ATOMIC_SEQ_CST) == 1) {
        if (this->operations && this->operations->on_close) this->operations->on_close(this);
        
        if (this->nlink == 0) {
            if (this->operations && this->operations->evict_inode) this->operations->evict_inode(this);
            vfs::__invalidate_vnode_cache(this);
        }

        if (this->kflag_bitfield & (VNODE_KFLAG_NO_CACHE | VNODE_KFLAG_UNLINKED | VNODE_KFLAG_DEAD)) {
            delete this;
        } else {
            vfs::__release_vnode(this);
        }
    }
}

int vnode_t::read(void *buffer, size_t size, size_t offset) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (S_ISDIR(this->attributes.mode)) return -EISDIR;
    if (!this->operations || !this->operations->read) return -ENOSYS;

    this->klock.lock();
    int ret = this->operations->read(this, buffer, size, offset);
    this->klock.unlock();
    return ret;
}

int vnode_t::write(const void *buffer, size_t size, size_t offset) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (S_ISDIR(this->attributes.mode)) return -EISDIR;
    if (!this->operations || !this->operations->write) return -ENOSYS;

    this->klock.lock();
    int ret = this->operations->write(this, buffer, size, offset);
    this->klock.unlock();
    return ret;
}

int vnode_t::truncate(uint64_t length) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (S_ISDIR(this->attributes.mode)) return -EISDIR;
    if (!this->operations || !this->operations->truncate) return -ENOSYS;

    this->klock.lock();
    int ret = this->operations->truncate(this, length);
    this->klock.unlock();
    return ret;
}

int vnode_t::set_attributes(vnode_attributes_t *attrs) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!this->operations || !this->operations->set_attributes) return -ENOSYS;

    this->klock.lock();
    int ret = this->operations->set_attributes(this, attrs);

    if (ret == 0) {
        if (attrs->valid & VNODE_ATTR_MODE) {
            this->attributes.mode = (this->attributes.mode & S_IFMT) | (attrs->mode & (~S_IFMT));
        }

        if (attrs->valid & VNODE_ATTR_UID) {
            this->attributes.uid = attrs->uid;
        }

        if (attrs->valid & VNODE_ATTR_GID) {
            this->attributes.gid = attrs->gid;
        }

        if (attrs->valid & VNODE_ATTR_ATIME) {
            this->attributes.atime = attrs->atime;
        }
        if (attrs->valid & VNODE_ATTR_MTIME) {
            this->attributes.mtime = attrs->mtime;
        }
        if (attrs->valid & VNODE_ATTR_CTIME) {
            this->attributes.ctime = attrs->ctime;
        }
    }
    this->klock.unlock();
    return ret;
}

dentry_t *vnode_t::lookup(const char *name) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return nullptr;
    if (!this->operations || !this->operations->lookup) return nullptr;

    this->klock.lock();
    dentry_t *r = this->operations->lookup(this, name);
    this->klock.unlock();
    return r;
}

int vnode_t::get_listing(dentry_t *&out, size_t offset, size_t limit) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!this->operations || !this->operations->get_listing) return 0;

    this->klock.lock();
    int r = this->operations->get_listing(this, out, offset, limit);
    this->klock.unlock();
    return r;
}

int vnode_t::creat(const char *name, uint16_t mode) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!S_ISDIR(this->attributes.mode)) return -ENOTDIR;
    if (!this->operations || !this->operations->creat) return -EROFS;

    this->klock.lock();
    dentry_t *lookup = nullptr;
    if (this->operations->lookup) lookup = this->operations->lookup(this, name);
    
    if (lookup) {
        delete lookup; // Out-of-cache duplicate, strictly delete
        this->klock.unlock();
        return -EEXIST;
    }

    int r = this->operations->creat(this, name, mode);
    this->klock.unlock();
    return r;
}

int vnode_t::mknode(const char *name, uint16_t mode) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!S_ISDIR(this->attributes.mode)) return -ENOTDIR;
    if (!this->operations || !this->operations->mknode) return -EROFS;

    this->klock.lock();
    dentry_t *lookup = nullptr;
    if (this->operations->lookup) lookup = this->operations->lookup(this, name);
    
    if (lookup) {
        delete lookup; 
        this->klock.unlock();
        return -EEXIST;
    }

    int r = this->operations->mknode(this, name, mode);
    this->klock.unlock();
    return r;
}

int vnode_t::mkdir(const char *name, uint16_t mode) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!S_ISDIR(this->attributes.mode)) return -ENOTDIR;
    if (!this->operations || !this->operations->mkdir) return -EROFS;

    this->klock.lock();
    dentry_t *lookup = nullptr;
    if (this->operations->lookup) lookup = this->operations->lookup(this, name);
    
    if (lookup) {
        delete lookup; 
        this->klock.unlock();
        return -EEXIST;
    }
    
    int r = this->operations->mkdir(this, name, mode);
    this->klock.unlock();
    return r;
}

int vnode_t::mklink(const char *name, const char *linkpath) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!S_ISDIR(this->attributes.mode)) return -ENOTDIR;
    if (!this->operations || !this->operations->mklink) return -EROFS;

    this->klock.lock();
    dentry_t *lookup = nullptr;
    if (this->operations->lookup) lookup = this->operations->lookup(this, name);
    
    if (lookup) {
        delete lookup; 
        this->klock.unlock();
        return -EEXIST;
    }
    
    int r = this->operations->mklink(this, name, linkpath);
    this->klock.unlock();
    return r;
}

int vnode_t::poll(int events, poll_table_t *pt) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!this->operations || !this->operations->poll) return -EOPNOTSUPP;
    return this->operations->poll(this, events, pt);
}

int vnode_t::unlink(const char *child) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!S_ISDIR(this->attributes.mode)) return -ENOTDIR;
    if (!this->operations || !this->operations->unlink) return -EROFS;

    this->klock.lock();
    dentry_t *child_dentry = nullptr;
    if (this->operations->lookup) child_dentry = this->operations->lookup(this, child);
    
    if (!child_dentry) {
        this->klock.unlock();
        return -ENOENT;
    }
    
    vnode_t *child_vnode = vfs::_get_vnode(child_dentry);
    int ret = this->operations->unlink(this, child);
    this->klock.unlock();

    if (ret == 0 && child_vnode) {
        if (S_ISSOCK(child_vnode->attributes.mode)) {
            uint64_t key = (uint64_t)child_vnode->fs_id;
            key <<= 32;
            key |= child_vnode->inode;

            vnode_t *socket = vfs::bound_sockets.search(key);
            if (socket) {
                vfs::bound_sockets.remove(key);
                socket->close();
            }
        }

        if (child_vnode->nlink > 0) child_vnode->nlink--;
        if (child_vnode->nlink == 0) vfs::__invalidate_vnode_cache(child_vnode);
    }

    if (child_vnode) child_vnode->close();
    delete child_dentry; // Safely scrub out-of-cache dentry

    return ret;
}

int vnode_t::link(const char *newpath, vnode_t *target) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!S_ISDIR(this->attributes.mode)) return -ENOTDIR;
    if (!this->operations || !this->operations->link) return -EROFS;

    this->klock.lock();
    dentry_t *lookup = nullptr;
    if (this->operations->lookup) lookup = this->operations->lookup(this, newpath);
    
    if (lookup) {
        delete lookup;
        this->klock.unlock();
        return -EEXIST;
    }

    int ret = this->operations->link(this, newpath, target);
    this->klock.unlock();

    if (ret == 0 && target) {
        if (target->nlink > 0) target->nlink++;
    }

    return ret;
}

int vnode_t::rmdir(const char *child) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!S_ISDIR(this->attributes.mode)) return -ENOTDIR;
    if (!this->operations || !this->operations->rmdir) return -EROFS;

    this->klock.lock();
    dentry_t *child_dentry = nullptr;
    if (this->operations->lookup) child_dentry = this->operations->lookup(this, child);
    
    if (!child_dentry) {
        this->klock.unlock();
        return -ENOENT;
    }
    
    vnode_t *child_vnode = vfs::_get_vnode(child_dentry);
    int ret = this->operations->rmdir(this, child);
    this->klock.unlock();

    if (ret == 0 && child_vnode) {
        if (child_vnode->nlink > 0) child_vnode->nlink--;
        if (child_vnode->nlink == 0) vfs::__invalidate_vnode_cache(child_vnode);
    }

    if (child_vnode) child_vnode->close();
    delete child_dentry; 

    return ret;
}

long vnode_t::mmap(uint64_t vaddr, size_t size, size_t offset, uint64_t vm_flags) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!this->operations || !this->operations->mmap) return -EOPNOTSUPP;
    return this->operations->mmap(this, vaddr, size, offset, vm_flags);
}

int vnode_t::ioctl(uint64_t op, char* argp) {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return -EIO;
    if (!this->operations || !this->operations->ioctl) return -EOPNOTSUPP;
    return this->operations->ioctl(this, op, argp);
}

statfs_t vnode_t::statfs() {
    if (this->kflag_bitfield & VNODE_KFLAG_DEAD) return statfs_t();
    if (!this->operations || !this->operations->statfs) return statfs_t();
    return this->operations->statfs(this);
}