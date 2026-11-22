#include <drivers/filesystems/devfs/devfs_entry.h>
#include <kerrno.h>
#include <cstr.h>

namespace devfs{
    devfs_entry_t::devfs_entry_t(char *name, uint16_t mode, void *context, devfs_ops_t *operations){
        strncpy(this->name, name, sizeof(this->name) / sizeof(char));

        this->operation_context = context;
        this->operations = operations;

        // Zero out attributes and store the mode directly!
        memset(&this->attributes, 0, sizeof(vnode_attributes_t));
        this->attributes.mode = mode;

        this->children = nullptr;
        // Use the POSIX macro to check if we need a children list
        if (S_ISDIR(mode)){
            this->children = new kstd::linked_list_t<devfs_entry_t *>();
        }
    }

    devfs_entry_t::~devfs_entry_t(){
        if (S_ISDIR(this->attributes.mode)){
            delete this->children;
        }
    }

    int devfs_entry_t::read(void *buffer, size_t size, size_t offset){
        if (!this->operations || !this->operations->read) return -EOPNOTSUPP;

        return this->operations->read(this->operation_context, buffer, size, offset);
    }

    int devfs_entry_t::write(const void *buffer, size_t size, size_t offset){
        if (!this->operations || !this->operations->write) return -EOPNOTSUPP;

        return this->operations->write(this->operation_context, buffer, size, offset);
    }

    int devfs_entry_t::ioctl(uint64_t op, char* argp){
        if (!this->operations || !this->operations->ioctl) return -EOPNOTSUPP;

        return this->operations->ioctl(this->operation_context, op, argp);
    }

    int devfs_entry_t::poll(int events, poll_table_t *pt){
        if (!this->operations || !this->operations->poll) return -EOPNOTSUPP;

        return this->operations->poll(this->operation_context, events, pt);
    }

    uint64_t devfs_entry_t::mmap(uint64_t vaddr, size_t size, size_t offset, uint64_t vm_flags) {
        if (!this->operations || !this->operations->mmap) return -EOPNOTSUPP;

        return this->operations->mmap(this->operation_context, vaddr, size, offset, vm_flags);
    }
}