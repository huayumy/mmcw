#ifndef MMCW_PROC_H
#define MMCW_PROC_H

#include <stddef.h>

/*
 * Run a command, wait for it to finish, and return its exit status.
 * A process killed by signal N is reported as 128 + N.
 * Returns -1 when the child process could not be created.
 */
int proc_run(char *const argv[], const char *cwd);
int proc_run_quiet(char *const argv[], const char *cwd);

#endif
