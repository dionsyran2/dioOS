// vnode_cache.cpp
#include <vfs/vnode_cache.h>

void vnode_cache_t::add(vnode_t *vnode) {
    if (!vnode) return;
    if (vnode->kflag_bitfield & (VNODE_KFLAG_UNLINKED | VNODE_KFLAG_DEAD | VNODE_KFLAG_NO_CACHE)) return;

    uint64_t key = (uint64_t)vnode->fs_id;
    key <<= 32;
    key |= vnode->inode;

    this->cache_lock.lock();
    vnode_t *existing = nullptr;
    if (!this->hashmap->search(key, existing) || !existing) {
        this->hashmap->insert(key, vnode);
    }
    this->cache_lock.unlock();
}

vnode_t *vnode_cache_t::fetch(uint32_t fs_id, uint32_t inode) {
    uint64_t key = (uint64_t)fs_id;
    key <<= 32;
    key |= inode;

    this->cache_lock.lock();

    vnode_t *out = nullptr;
    bool res = this->hashmap->search(key, out);

    if (!res || !out) {
        this->cache_lock.unlock();
        return nullptr;
    }

    if (out->kflag_bitfield & (VNODE_KFLAG_UNLINKED | VNODE_KFLAG_DEAD)) {
        this->cache_lock.unlock();
        return nullptr;
    }

    if (out->kflag_bitfield & VNODE_KFLAG_CACHE_RELEASED) {
        for (int i = 0; i < this->lru_list->size(); i++) {
            if (this->lru_list->get(i) != out) continue;

            this->lru_list->remove(i);
            break;
        }

        out->kflag_bitfield &= ~(uint32_t)VNODE_KFLAG_CACHE_RELEASED;
    }

    // Increment ref_count atomically while holding cache_lock so release() cannot evict it
    out->open();

    this->cache_lock.unlock();
    return out;
}

void vnode_cache_t::release(vnode_t *vnode) {
    if (!vnode) return;

    this->cache_lock.lock();

    // If unlinked or dead while closing, destroy instead of re-caching
    if (vnode->kflag_bitfield & (VNODE_KFLAG_UNLINKED | VNODE_KFLAG_DEAD)) {
        bool do_delete = (__atomic_load_n(&vnode->ref_count, __ATOMIC_SEQ_CST) == 0);
        this->cache_lock.unlock();
        if (do_delete) delete vnode;
        return;
    }

    // Another thread fetched and opened this vnode before we acquired the lock
    if (__atomic_load_n(&vnode->ref_count, __ATOMIC_SEQ_CST) > 0) {
        this->cache_lock.unlock();
        return;
    }

    if (vnode->kflag_bitfield & VNODE_KFLAG_CACHE_RELEASED) {
        this->cache_lock.unlock();
        return;
    }

    vnode->kflag_bitfield |= VNODE_KFLAG_CACHE_RELEASED;
    this->lru_list->add(vnode);

    vnode_t *victim = nullptr;

    /* LRU Eviction */
    if (this->lru_list->size() > 256) {
        victim = this->lru_list->get(0);
        this->lru_list->remove(0);

        uint64_t victim_key = (uint64_t)victim->fs_id;
        victim_key <<= 32;
        victim_key |= victim->inode;

        this->hashmap->remove(victim_key);
    }

    this->cache_lock.unlock();

    if (victim) {
        delete victim;
    }
}

void vnode_cache_t::invalidate(vnode_t *node) {
    if (!node) return;

    uint64_t key = (uint64_t)node->fs_id;
    key <<= 32;
    key |= node->inode;

    this->cache_lock.lock();

    this->hashmap->remove(key);

    bool was_released = (node->kflag_bitfield & VNODE_KFLAG_CACHE_RELEASED) != 0;
    if (was_released) {
        for (int i = 0; i < this->lru_list->size(); i++) {
            if (this->lru_list->get(i) == node) {
                this->lru_list->remove(i);
                break;
            }
        }
        node->kflag_bitfield &= ~(uint32_t)VNODE_KFLAG_CACHE_RELEASED;
    }

    node->kflag_bitfield |= VNODE_KFLAG_UNLINKED;
    bool should_delete = was_released && (__atomic_load_n(&node->ref_count, __ATOMIC_SEQ_CST) == 0);

    this->cache_lock.unlock();

    if (should_delete) {
        delete node;
    }
}

void vnode_cache_t::pnp_disconnect(int fs_id) {
    kstd::linked_list_t<vnode_t*> dead_nodes;

    this->cache_lock.lock();
    this->hashmap->for_each([&](uint64_t key, vnode_t* vnode) {
        if ((key >> 32) == (uint32_t)fs_id) {
            dead_nodes.add(vnode);
        }
    });
    this->cache_lock.unlock();

    for (int i = 0; i < dead_nodes.size(); i++) {
        vnode_t* node = dead_nodes.get(i);
        node->kflag_bitfield |= VNODE_KFLAG_DEAD;
        this->invalidate(node);
    }
}

vnode_cache_t::vnode_cache_t() {
    this->lru_list = new kstd::linked_list_t<vnode_t *>();
    this->hashmap = new kstd::hashmap<uint64_t, vnode_t *>(128);
}

vnode_cache_t::~vnode_cache_t() {
    delete this->lru_list;
    delete this->hashmap;
}