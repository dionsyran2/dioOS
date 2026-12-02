#pragma once
#include <stdint.h>
#include <stddef.h>

#include <sys/epoll.h>
#include <sys/poll.h>
#include <scheduling/task_scheduler/task_scheduler.h>

#include <structures/lists/linked_list.h>
#include <scheduling/mutex/mutex.h>

#include <scheduling/task_scheduler/file_descriptors.h>

struct epoll_item_t {
    int fd;
    struct epoll_event event; // Contains the requested events and userspace data pointer
    file_t *file;             // The open file description we are watching
};

struct epoll_data_t {
    kstd::linked_list_t<epoll_item_t*> items;
    spinlock_t lock;
    
    // Wait queue for threads sleeping in epoll_wait
    kstd::linked_list_t<task_t*> wait_queue;
};

#define EPOLL_CTL_ADD 1
#define EPOLL_CTL_DEL 2
#define EPOLL_CTL_MOD 3

extern vnode_file_operations_t epoll_file_operations;
