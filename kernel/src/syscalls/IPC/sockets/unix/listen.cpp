#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>

long unix_socket_t::listen(int backlog) {
    this->state = S_STATE_LISTENING;
    this->backlog = backlog;
    this->listener = task_scheduler::get_current_task();

    return 0;
}