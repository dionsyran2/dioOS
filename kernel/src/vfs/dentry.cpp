// dentry.cpp
#include <vfs/dentry.h>
#include <string.h>
#include <vfs/vnode_flags.h>

dentry_t::dentry_t() {
    this->name[0] = '\0';
    this->parent = nullptr;
    this->mounted_root = nullptr;
    this->ref_count = 0;
    this->kflags = 0;
    this->fs_data = nullptr;
    this->inode = 0;
    this->fs_id = 0;
}

dentry_t::dentry_t(const char* name, uint32_t inode, uint32_t fs_id) {
    if (name) {
        strncpy(this->name, name, sizeof(this->name) - 1);
        this->name[sizeof(this->name) - 1] = '\0';
    } else {
        this->name[0] = '\0';
    }

    this->inode = inode;
    this->fs_id = fs_id;

    this->ref_count = 0;
    this->kflags = 0;
    this->fs_data = nullptr;
    this->mounted_root = nullptr;
    this->parent = nullptr;
}

dentry_t::~dentry_t() {
    if (this->parent) {
        dentry_t *p = this->parent;
        this->parent = nullptr;
        p->unref();
    }
}

void dentry_t::ref() {
    __atomic_fetch_add(&this->ref_count, 1, __ATOMIC_SEQ_CST);
}

void dentry_t::unref() {
    uint32_t prev = __atomic_load_n(&this->ref_count, __ATOMIC_SEQ_CST);
    if (prev == 0) {
        delete this;
        return;
    }

    if (__atomic_fetch_sub(&this->ref_count, 1, __ATOMIC_SEQ_CST) == 1) {
        delete this;
    }
}

// Traversal & Cache Utilities
dentry_t* dentry_t::lookup_child(const char* name) {
    if (!name) return nullptr;

    this->children.lock();

    for (int i = 0; i < this->children.size(); i++) {
        dentry_t *child = this->children.get(i);

        if (child->kflags & (VNODE_KFLAG_DEAD | VNODE_KFLAG_UNLINKED)) continue;
        if (strcmp(name, child->name) != 0) continue;

        child->ref();
        this->children.unlock();
        return child;
    }

    this->children.unlock();
    return nullptr;
}

void dentry_t::add_child(dentry_t* child) {
    if (!child) return;

    this->children.lock();

    // Child owns 1 ref on parent for its lifetime; cache owns 1 ref on child
    this->ref();
    child->ref();
    child->parent = this;
    this->children.add(child);

    this->children.unlock();
}

dentry_t* dentry_t::insert_child(dentry_t* child) {
    if (!child) return nullptr;

    this->children.lock();

    for (int i = 0; i < this->children.size(); i++) {
        dentry_t *existing = this->children.get(i);
        if (existing->kflags & (VNODE_KFLAG_DEAD | VNODE_KFLAG_UNLINKED)) continue;
        if (strcmp(child->name, existing->name) != 0) continue;

        existing->ref();
        this->children.unlock();
        return existing;
    }

    this->ref();
    child->ref(); // Cache's reference
    child->ref(); // Caller's reference
    child->parent = this;
    this->children.add(child);

    this->children.unlock();
    return child;
}

vnode_t *dentry_t::fetch_vnode() {
    if (this->kflags & (VNODE_KFLAG_DEAD | VNODE_KFLAG_UNLINKED)) return nullptr;
    if (this->__fs_fetch_vnode == nullptr) return nullptr;

    return this->__fs_fetch_vnode(this);
}