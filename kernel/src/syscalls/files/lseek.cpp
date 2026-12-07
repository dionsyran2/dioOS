#include <syscalls/syscalls.h>

#define SEEK_SET            0
#define SEEK_CUR            1
#define SEEK_END            2

long lseek(int fd, uint64_t offset, int whence){
    task_t *self = task_scheduler::get_current_task();
    file_t* file = self->fd_table->get_file(fd);

    if (!file) return -EBADFD;
    

    switch (whence){
        case SEEK_SET:
            file->offset = offset;
            break;
        case SEEK_CUR:
            file->offset += offset;
            break;
        case SEEK_END:{
            if (S_ISCHR(file->node->attributes.mode) || S_ISFIFO(file->node->attributes.mode)) return -EPIPE;
            file->offset = file->node->size + offset;
            break;
        }
    }

    return file->offset;
}

REGISTER_SYSCALL(SYS_lseek, lseek);