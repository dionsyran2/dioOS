#include <interfaces/pipe.h>
#include <memory/heap.h>
#include <task_scheduler/task_scheduler.h>
#include <kerrno.h>
#include <vfs/vfs.h>

PipeStream::PipeStream(size_t size) : capacity(size) {
    this->buffer = new uint8_t[capacity];
}

PipeStream::~PipeStream() {
    delete[] this->buffer;
}

void PipeStream::_wake_readers(){
    while (this->reader_wait_queue.size()){
        task_t *task = this->reader_wait_queue.get(0);
        this->reader_wait_queue.remove_at(0);
        task->unblock();
    }
}

void PipeStream::_wake_writers(){
    while (this->writer_wait_queue.size()){
        task_t *task = this->writer_wait_queue.get(0);
        this->writer_wait_queue.remove_at(0);
        task->unblock();
    }
}

void PipeStream::wake_poll_list(int event) {
    this->polling_list.lock();

    for (int i = 0; i < this->polling_list.size();) {
        poll_table_t *pt = this->polling_list.get(i);

        if (pt->events & event) {
            pt->callback(pt);
            this->polling_list.remove_at(i);
            continue;
        }

        i++;
    }

    this->polling_list.unlock();
}

int PipeStream::poll(int events, poll_table_t *pt, bool is_writer) {
    if (pt != nullptr) {
        pt->poll_list.lock();
        this->polling_list.lock();

        bool found = false;
        for (int i = 0; i < this->polling_list.size(); i++) {
            if (this->polling_list.get(i) == pt) {
                found = true;
                break;
            }
        }

        if (!found) {
            this->polling_list.add(pt);
            pt->poll_list.add(&this->polling_list);
        }

        this->polling_list.unlock();
        pt->poll_list.unlock();
    }

    this->lock.lock();
    int ret = 0;

    if (!is_writer) {
        if (this->current_size > 0 && (events & POLLIN)) {
            ret |= POLLIN;
        }
        if (this->writer_closed) {
            ret |= POLLHUP;
            if (events & POLLIN) ret |= POLLIN;
        }
    } else {
        if (this->reader_closed) {
            ret |= (POLLERR | POLLHUP);
        } else if (this->current_size < this->capacity && (events & POLLOUT)) {
            ret |= POLLOUT;
        }
    }

    this->lock.unlock();
    return ret;
}

int PipeStream::read(void *dest, size_t count) {
    if (count == 0) return 0;

    task_t *self = task_scheduler::get_current_task();
    this->lock.lock();

    while (this->current_size == 0) {
        if (this->writer_closed) {
            this->lock.unlock();
            return 0;
        }

        // Release pipe lock before prepare_sleep() to keep lock ordering strict
        this->lock.unlock();

        self->prepare_sleep();

        this->lock.lock();

        // Re-check state in case a writer pushed data or closed the pipe
        // while this->lock was dropped for prepare_sleep()
        if (this->current_size > 0 || this->writer_closed) {
            self->cancel_sleep();
            continue;
        }

        this->reader_wait_queue.add(self);
        this->lock.unlock();

        int status = self->commit_sleep(IO);

        this->lock.lock();
        this->reader_wait_queue.remove(self);

        if (status < 0) {
            this->lock.unlock();
            return status; // -EINTR
        }
    }

    size_t bytes_read = min(count, this->current_size);
    size_t first_chunk = min(bytes_read, this->capacity - this->read_pos);
    memcpy(dest, &this->buffer[this->read_pos], first_chunk);

    if (bytes_read > first_chunk) {
        memcpy((uint8_t *)dest + first_chunk, this->buffer, bytes_read - first_chunk);
    }

    this->read_pos = (this->read_pos + bytes_read) % this->capacity;
    this->current_size -= bytes_read;

    this->_wake_writers();
    this->lock.unlock();

    this->_wake_writers();
    this->lock.unlock();
    this->wake_poll_list(POLLOUT);
    return bytes_read;
}

int PipeStream::write(const void *src, size_t count) {
    task_t *self = task_scheduler::get_current_task();
    this->lock.lock();

    if (this->reader_closed) {
        this->lock.unlock();
        self->signal(SIGPIPE);
        return -EPIPE;
    }

    if (count == 0) {
        this->lock.unlock();
        return 0;
    }

    while (this->current_size == this->capacity) {
        if (this->reader_closed) {
            this->lock.unlock();
            self->signal(SIGPIPE);
            return -EPIPE;
        }

        this->lock.unlock();

        self->prepare_sleep();

        this->lock.lock();

        // Re-check state in case a reader drained space or closed the pipe
        // while this->lock was dropped for prepare_sleep()
        if (this->current_size < this->capacity || this->reader_closed) {
            self->cancel_sleep();
            continue;
        }

        this->writer_wait_queue.add(self);
        this->lock.unlock();

        int status = self->commit_sleep(IO);

        this->lock.lock();
        this->writer_wait_queue.remove(self);

        if (status < 0) {
            this->lock.unlock();
            return status;
        }
    }

    size_t bytes_written = min(count, this->capacity - this->current_size);
    size_t first_chunk = min(bytes_written, this->capacity - this->write_pos);
    memcpy(&this->buffer[this->write_pos], src, first_chunk);

    if (bytes_written > first_chunk) {
        memcpy(this->buffer, (const uint8_t *)src + first_chunk, bytes_written - first_chunk);
    }

    this->write_pos = (this->write_pos + bytes_written) % this->capacity;
    this->current_size += bytes_written;

    this->_wake_readers();
    this->lock.unlock();

    this->_wake_readers();
    this->lock.unlock();
    this->wake_poll_list(POLLIN);
    return bytes_written;
}

bool PipeStream::close_read() {
    this->lock.lock();
    this->reader_closed = true;
    this->_wake_writers();
    bool should_delete = this->writer_closed;
    this->lock.unlock();
    this->wake_poll_list(POLLERR | POLLHUP);
    return should_delete;
}

bool PipeStream::close_write() {
    this->lock.lock();
    this->writer_closed = true;
    this->_wake_readers();
    bool should_delete = this->reader_closed;
    this->lock.unlock();
    this->wake_poll_list(POLLIN | POLLHUP);
    return should_delete;
}

vnode_t *create_anonymous_vnode(void *stream_obj, vnode_file_operations_t *operations){
    vnode_t *node = new vnode_t();
    node->fs_data = stream_obj;
    node->operations = operations;
    node->kflag_bitfield |= VNODE_KFLAG_NO_CACHE;

    return node;
}

extern vnode_file_operations_t pipe_operations;
void create_pipe(vnode_t **out){
    PipeStream *pipe = new PipeStream();
    vnode_t *reader = create_anonymous_vnode(pipe, &pipe_operations);
    vnode_t *writer = create_anonymous_vnode(pipe, &pipe_operations);

    // Since its not interfacing with the vfs we will repurpose the fs_id field to denote if its the read or write side
    reader->fs_id = 0;
    writer->fs_id = 1;

    out[0] = reader;
    out[1] = writer;
}

void pipe_on_close(vnode_t *node){
    PipeStream *pipe = (PipeStream*)node->fs_data;
    bool should_destroy = false;

    if (node->fs_id == 0) {
        should_destroy = pipe->close_read();
    } else {
        should_destroy = pipe->close_write();
    }

    if (should_destroy) {
        delete pipe;
    }
}
int pipe_read(vnode_t *node, void *buffer, size_t size, size_t offset){
    PipeStream *pipe = (PipeStream*)node->fs_data;
    return pipe->read(buffer, size);
}

int pipe_write(vnode_t *node, const void *buffer, size_t size, size_t offset){
    PipeStream *pipe = (PipeStream*)node->fs_data;
    return pipe->write(buffer, size);
}

int pipe_poll(vnode_t *node, int events, poll_table_t *pt) {
    PipeStream *pipe = (PipeStream *)node->fs_data;
    return pipe->poll(events, pt, node->fs_id == 1);
}

vnode_file_operations_t pipe_operations = {
    .read = pipe_read,
    .write = pipe_write,
    .poll = pipe_poll,
    .on_close = pipe_on_close
};