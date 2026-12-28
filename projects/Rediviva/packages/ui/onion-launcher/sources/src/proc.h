/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ONION_PROC_H
#define ONION_PROC_H

#include <stddef.h>
#include <sys/types.h>

/* One child process with a non-blocking stdout/stderr pipe.
   The UI starts a scan, keeps drawing, and polls this job. */
typedef struct ProcJob {
    pid_t pid;
    int fd;
    char *buf;
    size_t cap;
    size_t used;
    int running;
    int status;
} ProcJob;

void proc_job_init(ProcJob *job);

/* Start argv with stdout and stderr captured into buf. Returns 0 on start. */
int proc_start(ProcJob *job, char *const argv[], char *buf, size_t cap);

/* Read any ready output and reap the child if it has exited.
   Returns 1 while the child is still running, 0 when it has finished. */
int proc_poll(ProcJob *job);

/* SIGTERM, then SIGKILL if needed, and reap. Safe when the job is idle. */
void proc_cancel(ProcJob *job);

#endif
