#include <syscalls/syscalls.h>
#include <interfaces/pipe.h>

int sys_pipe2(int pipefd[2], int flags) {
    task_t *self = task_scheduler::get_current_task();
    vnode_t *pipes[2];

    create_pipe(pipes);

    int read_end = self->fd_table->open_file(nullptr, pipes[0], O_RDONLY | flags);
    int write_end = self->fd_table->open_file(nullptr, pipes[1], O_WRONLY | flags);

    int fds[2] = {read_end, write_end};
    self->write_to_userspace(pipefd, fds, sizeof(fds));

    return 0;
}

REGISTER_SYSCALL(SYS_pipe2, sys_pipe2);

int sys_pipe(int pipefd[2]) {
    return sys_pipe2(pipefd, 0);
}

REGISTER_SYSCALL(SYS_pipe, sys_pipe);