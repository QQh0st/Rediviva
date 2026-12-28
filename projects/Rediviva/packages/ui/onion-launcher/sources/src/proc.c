/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "proc.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

void proc_job_init(ProcJob *job)
{
    if (!job)
        return;
    memset(job, 0, sizeof(*job));
    job->fd = -1;
    job->pid = -1;
    job->status = -1;
}

static void proc_close_fd(ProcJob *job)
{
    if (job->fd >= 0) {
        close(job->fd);
        job->fd = -1;
    }
}

static void proc_read_ready(ProcJob *job)
{
    if (!job || job->fd < 0 || !job->buf || job->cap == 0)
        return;
    for (;;) {
        ssize_t n;
        size_t room;
        if (job->used + 1 >= job->cap) {
            char discard[256];
            n = read(job->fd, discard, sizeof(discard));
            if (n <= 0)
                break;
            continue;
        }
        room = job->cap - 1 - job->used;
        n = read(job->fd, job->buf + job->used, room);
        if (n > 0) {
            job->used += (size_t)n;
            job->buf[job->used] = '\0';
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        break;
    }
}

int proc_start(ProcJob *job, char *const argv[], char *buf, size_t cap)
{
    int fds[2];
    pid_t pid;
    if (!job || !argv || !argv[0] || !buf || cap == 0)
        return -1;
    proc_cancel(job);
    buf[0] = '\0';
    if (pipe(fds) != 0)
        return -1;
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(fds[1]);
    fcntl(fds[0], F_SETFL, O_NONBLOCK);
    job->pid = pid;
    job->fd = fds[0];
    job->buf = buf;
    job->cap = cap;
    job->used = 0;
    job->running = 1;
    job->status = -1;
    return 0;
}

int proc_poll(ProcJob *job)
{
    int status = 0;
    pid_t done;
    if (!job || !job->running)
        return 0;
    proc_read_ready(job);
    done = waitpid(job->pid, &status, WNOHANG);
    if (done == 0)
        return 1;
    if (done < 0 && errno == EINTR)
        return 1;
    proc_read_ready(job);
    proc_close_fd(job);
    job->running = 0;
    job->pid = -1;
    if (done < 0)
        job->status = -1;
    else if (WIFEXITED(status))
        job->status = WEXITSTATUS(status);
    else
        job->status = -1;
    return 0;
}

void proc_cancel(ProcJob *job)
{
    int status = 0;
    int i;
    if (!job)
        return;
    if (job->running && job->pid > 0) {
        kill(job->pid, SIGTERM);
        for (i = 0; i < 20; i++) {
            pid_t got = waitpid(job->pid, &status, WNOHANG);
            if (got == job->pid || (got < 0 && errno != EINTR))
                break;
            usleep(10000);
        }
        if (job->pid > 0 && waitpid(job->pid, &status, WNOHANG) == 0) {
            kill(job->pid, SIGKILL);
            while (waitpid(job->pid, &status, 0) < 0 && errno == EINTR)
                ;
        }
    }
    proc_close_fd(job);
    job->running = 0;
    job->pid = -1;
}
