// vnode.h
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <structures/lists/linked_list.h>
#include <scheduling/mutex/mutex.h>
#include <vfs/vnode_attributes.h>
#include <vfs/vnode_operations.h>
#include <vfs/vnode_locks.h>
#include <vfs/vnode_flags.h>

struct dentry_t;

struct vnode_t {
    vnode_file_operations_t *operations = nullptr;

    int nlink = 1;

    vnode_attributes_t attributes;
    uint64_t size = 0;

    uint32_t ref_count = 0;

    // Filesystem Specific
    void *fs_data = nullptr;
    
    uint32_t inode = 0;
    uint32_t fs_id = 0;

    // Synchronisation
    // Userspace (Read/Write locks via fcntl and flock)
    // fcntl can lock specific regions while flock locks the entire file (0 -> UINT64_MAX)
    kstd::linked_list_t<file_lock_t *> lock_list;
    
    // Kernel Locking
    mutex_t klock; // Acquire before read-write operations
    spinlock_t metadata_lock = 0;

    // Kernel Flags
    uint32_t kflag_bitfield = 0;

    // Operation Wrappers
    int read(void *buffer, size_t size, size_t offset);
    int write(const void *buffer, size_t size, size_t offset);
    int truncate(uint64_t length);

    int set_attributes(vnode_attributes_t *attrs);
    dentry_t *lookup(const char *name);
    int get_listing(dentry_t *&out, size_t offset, size_t limit);

    int creat(const char *name, uint16_t mode);
    int mkdir(const char *name, uint16_t mode);
    int mklink(const char *target, const char *linkpath);
    int mknode(const char *name, uint16_t mode);
    
    int poll(int events, poll_table_t *pt);

    int ioctl(uint64_t op, char* argp);
    
    int unlink(const char *child);
    int link(const char *newpath, vnode_t *target);
    
    int rmdir(const char *child);

    long mmap(uint64_t vaddr, size_t size, size_t offset, uint64_t vm_flags);

    statfs_t statfs();
    
    // Reference counting
    void open();
    void close();

    vnode_t();
    ~vnode_t();
};