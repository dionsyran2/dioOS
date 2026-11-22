// vnode_cache.h
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <structures/hashmap/hashmap.h>
#include <structures/lists/linked_list.h>
#include <scheduling/mutex/mutex.h>
#include <vfs/vnode.h>

struct vnode_cache_t {
    kstd::hashmap<uint64_t, vnode_t *> *hashmap;
    kstd::linked_list_t<vnode_t *> *lru_list;
    mutex_t cache_lock;

    vnode_cache_t();
    ~vnode_cache_t();

    void add(vnode_t *vnode);
    vnode_t *fetch(uint32_t fs_id, uint32_t inode);
    void release(vnode_t *vnode);
    void invalidate(vnode_t *node);
    void pnp_disconnect(int fs_id);
};