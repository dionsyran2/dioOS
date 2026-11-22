#pragma once
#include <stdint.h>
#include <stddef.h>

#include <sys/epoll.h>
#include <sys/poll.h>
#include <scheduling/task_scheduler/task_scheduler.h>

#include <structures/lists/linked_list.h>
#include <scheduling/mutex/mutex.h>

#include <scheduling/task_scheduler/file_descriptors.h>

struct epoll_data_t {
    uint32_t events;
    uint64_t data;
};

#define EPOLL_CTL_ADD 1
#define EPOLL_CTL_DEL 2
#define EPOLL_CTL_MOD 3