#pragma once

#ifdef __x86_64__
#define EPOLL_PACKED __attribute__((packed))
#else
#define EPOLL_PACKED
#endif

struct epoll_event {
	unsigned int events;
	unsigned long data;
} EPOLL_PACKED;