#pragma once
#include <stdint.h>
#include <stddef.h>
#include <structures/lists/linked_list.h>
#include <scheduling/spinlock/spinlock.h>
#include <poll.h>

struct task_t;
struct vnode_t;
struct poll_table_t;

class PipeStream {
    private:
    uint8_t *buffer;
    size_t capacity;
    size_t read_pos = 0;
    size_t write_pos = 0;
    size_t current_size = 0;

    kstd::linked_list_t<task_t *> reader_wait_queue;
    kstd::linked_list_t<task_t *> writer_wait_queue;

    bool reader_closed = false;
    bool writer_closed = false;

    spinlock2_t lock;

    void _wake_readers();
    void _wake_writers();

    kstd::linked_list_t<poll_table_t *> polling_list;
    
    public:
    PipeStream(size_t size = 4096);
    ~PipeStream();

    int read(void *dest, size_t count);
    int write(const void *src, size_t count);

    bool close_read();
    bool close_write();

    int poll(int events, poll_table_t *pt, bool is_writer);
    void wake_poll_list(int event);
};

void create_pipe(vnode_t **out);