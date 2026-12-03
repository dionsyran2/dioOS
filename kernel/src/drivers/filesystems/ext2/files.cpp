#include <drivers/filesystems/ext2/ext2.h>
#include <drivers/filesystems/common.h>
#include <vfs/vfs.h>
#include <drivers/drivers.h>
#include <kstdio.h>
#include <drivers/timers/common.h>
#include <memory.h>
#include <memory/heap.h>
#include <kerrno.h>

#include <task_scheduler/task_scheduler.h>

namespace filesystems {
    int ext2_t::create_file(uint32_t parent_inode_num, const char* name, uint16_t mode) {
        // Allocate a new Inode
        uint32_t parent_group = (parent_inode_num - 1) / this->superblock.inodes_per_block_group;
        int64_t new_inode_num = _allocate_inode(parent_group);
        if (new_inode_num < 0) return -ENOSPC;

        // Initialize the Inode Structure
        ext2_inode_t* new_inode = new ext2_inode_t;
        memset(new_inode, 0, sizeof(ext2_inode_t));
        
        new_inode->mode = S_IFREG | (mode & (~S_IFMT));
        new_inode->hard_link_count = 1;
        new_inode->change_time = get_current_time();
        new_inode->last_access_time = get_current_time();
        new_inode->last_modification_time = get_current_time();
        new_inode->sectors_used = 0;
        new_inode->size_low = 0;

        // Set uid/gid
        task_t *self = task_scheduler::get_current_task();
        if (self) {
            new_inode->owner_gid = self->egid;
            new_inode->owner_uid = self->euid;
        }

        // Save the inode so it "exists" before we write data to it
        update_inode(new_inode_num, new_inode);

        
        // Preallocate the mandated amount
        if (this->extended_superblock.file_block_preallocation_count){
            truncate_inode(new_inode_num, this->extended_superblock.file_block_preallocation_count * this->block_size);
        }

        delete new_inode;

        // Link into Parent
        directory_add_entry(parent_inode_num, new_inode_num, name, S_IFREG);

        return 0;
    }

    int ext2_t::create_node(uint32_t parent_inode_num, const char* name, uint16_t mode) {
        // Allocate a new Inode
        uint32_t parent_group = (parent_inode_num - 1) / this->superblock.inodes_per_block_group;
        int64_t new_inode_num = _allocate_inode(parent_group);
        if (new_inode_num < 0) return -ENOSPC;

        // Initialize the Inode Structure
        ext2_inode_t* new_inode = new ext2_inode_t;
        memset(new_inode, 0, sizeof(ext2_inode_t));
        
        new_inode->mode = mode;
        new_inode->hard_link_count = 1;
        new_inode->change_time = get_current_time();
        new_inode->last_access_time = get_current_time();
        new_inode->last_modification_time = get_current_time();
        new_inode->sectors_used = 0;
        new_inode->size_low = 0;

        // Set uid/gid
        task_t *self = task_scheduler::get_current_task();
        if (self) {
            new_inode->owner_gid = self->egid;
            new_inode->owner_uid = self->euid;
        }

        // Save the inode so it "exists" before we write data to it
        update_inode(new_inode_num, new_inode);

        delete new_inode;

        // Link into Parent
        directory_add_entry(parent_inode_num, new_inode_num, name, S_IFREG);

        return 0;
    }

    int ext2_t::create_link(uint32_t parent_inode_num, const char* name, uint32_t target_inode) {
        ext2_inode_t *lnk = this->fetch_inode(target_inode);
        lnk->hard_link_count++;
        this->update_inode(target_inode, lnk);
        delete lnk;
        
        // Link into Parent
        directory_add_entry(parent_inode_num, target_inode, name, S_IFREG);

        return 0;
    }
}