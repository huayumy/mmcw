#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "proc.h"

#include "platform.h"
#include "util.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static void append_quoted_argument(Buffer *command, const char *argument)
{
    bool needs_quotes = argument[0] == '\0' ||
                        strpbrk(argument, " \t\"") != NULL;
    if (!needs_quotes) {
        buf_append(command, argument);
        return;
    }

    buf_append_char(command, '"');
    size_t backslashes = 0;
    for (const char *cursor = argument; *cursor != '\0'; cursor++) {
        if (*cursor == '\\') {
            backslashes++;
            continue;
        }

        if (*cursor == '"') {
            for (size_t i = 0; i < backslashes * 2 + 1; i++) {
                buf_append_char(command, '\\');
            }
            buf_append_char(command, '"');
            backslashes = 0;
            continue;
        }

        for (size_t i = 0; i < backslashes; i++) {
            buf_append_char(command, '\\');
        }
        buf_append_char(command, *cursor);
        backslashes = 0;
    }
    for (size_t i = 0; i < backslashes * 2; i++) {
        buf_append_char(command, '\\');
    }
    buf_append_char(command, '"');
}

static int proc_run_internal(char *const argv[], const char *cwd,
                              bool report_errors)
{
    if (argv == NULL || argv[0] == NULL) {
        errno = EINVAL;
        return -1;
    }

    fflush(NULL);

    Buffer command;
    buf_init(&command);
    for (size_t i = 0; argv[i] != NULL; i++) {
        if (i > 0) {
            buf_append_char(&command, ' ');
        }
        append_quoted_argument(&command, argv[i]);
    }

    wchar_t *wide_command = platform_utf8_to_wide(buf_data(&command));
    wchar_t *wide_cwd = cwd == NULL ? NULL : platform_utf8_to_wide(cwd);
    buf_free(&command);

    if (wide_command == NULL || (cwd != NULL && wide_cwd == NULL)) {
        platform_free_wide(wide_command);
        platform_free_wide(wide_cwd);
        fprintf(stderr, "mmcw: error: could not encode the command line\n");
        return -1;
    }

    STARTUPINFOW startup;
    PROCESS_INFORMATION process;
    memset(&startup, 0, sizeof(startup));
    memset(&process, 0, sizeof(process));
    startup.cb = sizeof(startup);

    if (!CreateProcessW(NULL, wide_command, NULL, NULL, TRUE, 0, NULL,
                        wide_cwd, &startup, &process)) {
        DWORD error = GetLastError();
        if (report_errors) {
            char *message = platform_error_message(error);
            fprintf(stderr, "mmcw: error: could not execute `%s`: %s\n",
                    argv[0], message);
            free(message);
        }
        platform_free_wide(wide_command);
        platform_free_wide(wide_cwd);
        return -1;
    }

    platform_free_wide(wide_command);
    platform_free_wide(wide_cwd);

    DWORD wait_result = WaitForSingleObject(process.hProcess, INFINITE);
    if (wait_result == WAIT_FAILED) {
        DWORD error = GetLastError();
        if (report_errors) {
            char *message = platform_error_message(error);
            fprintf(stderr, "mmcw: error: could not wait for `%s`: %s\n",
                    argv[0], message);
            free(message);
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return -1;
    }

    DWORD exit_code = 1;
    bool got_code = GetExitCodeProcess(process.hProcess, &exit_code) != 0;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    if (!got_code) {
        if (report_errors) {
            char *message = platform_error_message(GetLastError());
            fprintf(stderr,
                    "mmcw: error: could not read the exit status: %s\n",
                    message);
            free(message);
        }
        return -1;
    }

    return (int)exit_code;
}

#else

#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int proc_run_internal(char *const argv[], const char *cwd,
                              bool report_errors)
{
    if (argv == NULL || argv[0] == NULL) {
        errno = EINVAL;
        return -1;
    }

    fflush(NULL);

    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }

    if (pid == 0) {
        if (cwd != NULL && chdir(cwd) != 0) {
            if (report_errors) {
                fprintf(stderr, "mmcw: error: could not enter `%s`: %s\n",
                        cwd, strerror(errno));
            }
            _exit(127);
        }

        execvp(argv[0], argv);
        if (report_errors) {
            fprintf(stderr, "mmcw: error: could not execute `%s`: %s\n",
                    argv[0], strerror(errno));
        }
        _exit(127);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR) {
            continue;
        }
        return -1;
    }

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }
    if (WIFSIGNALED(status)) {
        return 128 + WTERMSIG(status);
    }
    return 1;
}

#endif

int proc_run(char *const argv[], const char *cwd)
{
    return proc_run_internal(argv, cwd, true);
}

int proc_run_quiet(char *const argv[], const char *cwd)
{
    return proc_run_internal(argv, cwd, false);
}
