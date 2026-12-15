#ifndef MMCW_PLATFORM_H
#define MMCW_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct PlatformDir PlatformDir;

typedef struct {
    char *name;
    bool is_dir;
    bool is_file;
} PlatformDirEntry;

void platform_init(void);

char *platform_getcwd(void);
bool platform_path_exists(const char *path);
bool platform_is_dir(const char *path);
bool platform_is_file(const char *path);
int platform_mkdir(const char *path);
int platform_rmdir(const char *path);
int platform_unlink(const char *path);
int platform_remove_tree(const char *path);
FILE *platform_fopen(const char *path, const char *mode);

PlatformDir *platform_dir_open(const char *path);
bool platform_dir_next(PlatformDir *dir, PlatformDirEntry *entry);
void platform_dir_entry_free(PlatformDirEntry *entry);
void platform_dir_close(PlatformDir *dir);

bool platform_mtime_after(const char *path, const char *reference);
double platform_now_seconds(void);
const char *platform_exe_suffix(void);

#ifdef _WIN32
char **platform_utf8_argv(int *argc);
void platform_free_utf8_argv(char **argv);
char *platform_error_message(unsigned long code);
wchar_t *platform_utf8_to_wide(const char *text);
void platform_free_wide(wchar_t *text);
#endif

#endif
