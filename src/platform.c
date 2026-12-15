#if !defined(_WIN32) && !defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "platform.h"

#include "util.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <direct.h>
#include <io.h>
#include <wchar.h>

struct PlatformDir {
    HANDLE handle;
    WIN32_FIND_DATAW data;
    char *path;
    bool first;
    bool finished;
};

static wchar_t *to_wide(const char *text)
{
    if (text == NULL) {
        return NULL;
    }

    UINT code_page = CP_UTF8;
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                     text, -1, NULL, 0);
    if (length == 0) {
        code_page = CP_ACP;
        length = MultiByteToWideChar(CP_ACP, 0, text, -1, NULL, 0);
        if (length == 0) {
            return NULL;
        }
    }

    wchar_t *wide = xmalloc((size_t)length * sizeof(*wide));
    if (MultiByteToWideChar(code_page, 0, text, -1, wide, length) == 0) {
        free(wide);
        return NULL;
    }
    return wide;
}

static char *from_wide(const wchar_t *text)
{
    if (text == NULL) {
        return NULL;
    }

    int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0,
                                     NULL, NULL);
    if (length == 0) {
        return NULL;
    }

    char *utf8 = xmalloc((size_t)length);
    if (WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, length,
                            NULL, NULL) == 0) {
        free(utf8);
        return NULL;
    }
    return utf8;
}

wchar_t *platform_utf8_to_wide(const char *text)
{
    return to_wide(text);
}

void platform_free_wide(wchar_t *text)
{
    free(text);
}

static void win32_set_errno_code(DWORD error)
{
    switch (error) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            errno = ENOENT;
            break;
        case ERROR_ACCESS_DENIED:
            errno = EACCES;
            break;
        case ERROR_ALREADY_EXISTS:
        case ERROR_FILE_EXISTS:
            errno = EEXIST;
            break;
        case ERROR_DIR_NOT_EMPTY:
            errno = ENOTEMPTY;
            break;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL:
            errno = ENOSPC;
            break;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
            errno = ENOMEM;
            break;
        case ERROR_DIRECTORY:
            errno = ENOTDIR;
            break;
        default:
            errno = EIO;
            break;
    }
}

static void win32_set_errno(void)
{
    win32_set_errno_code(GetLastError());
}

void platform_init(void)
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}

char *platform_getcwd(void)
{
    wchar_t *wide = _wgetcwd(NULL, 0);
    if (wide == NULL) {
        return NULL;
    }

    char *utf8 = from_wide(wide);
    free(wide);
    if (utf8 == NULL) {
        errno = ENOMEM;
        return NULL;
    }

    for (char *cursor = utf8; *cursor != '\0'; cursor++) {
        if (*cursor == '\\') {
            *cursor = '/';
        }
    }
    return utf8;
}

bool platform_path_exists(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide == NULL) {
        return false;
    }
    DWORD attributes = GetFileAttributesW(wide);
    free(wide);
    return attributes != INVALID_FILE_ATTRIBUTES;
}

bool platform_is_dir(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide == NULL) {
        return false;
    }
    DWORD attributes = GetFileAttributesW(wide);
    free(wide);
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool platform_is_file(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide == NULL) {
        return false;
    }
    DWORD attributes = GetFileAttributesW(wide);
    free(wide);
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

int platform_mkdir(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide == NULL) {
        errno = EINVAL;
        return -1;
    }
    int result = _wmkdir(wide);
    free(wide);
    return result;
}

int platform_rmdir(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide == NULL) {
        errno = EINVAL;
        return -1;
    }
    int result = _wrmdir(wide);
    free(wide);
    return result;
}

int platform_unlink(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide == NULL) {
        errno = EINVAL;
        return -1;
    }
    int result = _wunlink(wide);
    free(wide);
    return result;
}

FILE *platform_fopen(const char *path, const char *mode)
{
    wchar_t *wide_path = to_wide(path);
    wchar_t *wide_mode = to_wide(mode);
    if (wide_path == NULL || wide_mode == NULL) {
        free(wide_path);
        free(wide_mode);
        errno = EINVAL;
        return NULL;
    }

    FILE *file = _wfopen(wide_path, wide_mode);
    free(wide_path);
    free(wide_mode);
    return file;
}

static int remove_tree_wide(const wchar_t *path)
{
    DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
            return 0;
        }
        win32_set_errno_code(error);
        return -1;
    }

    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        BOOL ok = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0
                      ? RemoveDirectoryW(path)
                      : DeleteFileW(path);
        if (!ok) {
            win32_set_errno();
            return -1;
        }
        return 0;
    }

    size_t length = wcslen(path);
    wchar_t *pattern = xmalloc((length + 3) * sizeof(*pattern));
    memcpy(pattern, path, length * sizeof(*pattern));
    pattern[length] = L'\\';
    pattern[length + 1] = L'*';
    pattern[length + 2] = L'\0';

    WIN32_FIND_DATAW data;
    HANDLE handle = FindFirstFileW(pattern, &data);
    free(pattern);

    int result = 0;
    if (handle == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND) {
            win32_set_errno_code(error);
            return -1;
        }
    } else {
        do {
            if (wcscmp(data.cFileName, L".") == 0 ||
                wcscmp(data.cFileName, L"..") == 0) {
                continue;
            }

            size_t name_length = wcslen(data.cFileName);
            wchar_t *child = xmalloc((length + 1 + name_length + 1) *
                                     sizeof(*child));
            memcpy(child, path, length * sizeof(*child));
            child[length] = L'\\';
            memcpy(child + length + 1, data.cFileName,
                   (name_length + 1) * sizeof(*child));

            if (remove_tree_wide(child) != 0) {
                result = -1;
            }
            free(child);
        } while (FindNextFileW(handle, &data) != 0);

        if (GetLastError() != ERROR_NO_MORE_FILES) {
            result = -1;
        }
        FindClose(handle);
    }

    if (!RemoveDirectoryW(path)) {
        win32_set_errno();
        result = -1;
    }
    return result;
}

int platform_remove_tree(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide == NULL) {
        errno = EINVAL;
        return -1;
    }
    int result = remove_tree_wide(wide);
    free(wide);
    return result;
}

PlatformDir *platform_dir_open(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide == NULL) {
        return NULL;
    }
    size_t length = wcslen(wide);

    wchar_t *pattern = xmalloc((length + 3) * sizeof(*pattern));
    memcpy(pattern, wide, length * sizeof(*pattern));
    pattern[length] = L'\\';
    pattern[length + 1] = L'*';
    pattern[length + 2] = L'\0';
    free(wide);

    PlatformDir *dir = xcalloc(1, sizeof(*dir));
    dir->handle = FindFirstFileW(pattern, &dir->data);
    free(pattern);

    if (dir->handle == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND) {
            win32_set_errno_code(error);
            free(dir);
            return NULL;
        }
        dir->finished = true;
    }

    dir->path = xstrdup(path);
    dir->first = true;
    return dir;
}

bool platform_dir_next(PlatformDir *dir, PlatformDirEntry *entry)
{
    if (dir->finished) {
        return false;
    }

    for (;;) {
        if (dir->first) {
            dir->first = false;
        } else if (!FindNextFileW(dir->handle, &dir->data)) {
            if (GetLastError() != ERROR_NO_MORE_FILES) {
                win32_set_errno();
            }
            return false;
        }

        if (wcscmp(dir->data.cFileName, L".") == 0 ||
            wcscmp(dir->data.cFileName, L"..") == 0) {
            continue;
        }

        char *name = from_wide(dir->data.cFileName);
        if (name == NULL) {
            errno = ENOMEM;
            return false;
        }

        DWORD attributes = dir->data.dwFileAttributes;
        bool reparse = (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        entry->name = name;
        entry->is_dir = !reparse &&
                        (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        entry->is_file = !reparse &&
                         (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
        return true;
    }
}

void platform_dir_entry_free(PlatformDirEntry *entry)
{
    free(entry->name);
    entry->name = NULL;
}

void platform_dir_close(PlatformDir *dir)
{
    if (dir == NULL) {
        return;
    }
    if (dir->handle != INVALID_HANDLE_VALUE) {
        FindClose(dir->handle);
    }
    free(dir->path);
    free(dir);
}

static bool file_time(const wchar_t *path, ULONGLONG *value)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) {
        return false;
    }
    *value = ((ULONGLONG)data.ftLastWriteTime.dwHighDateTime << 32) |
             data.ftLastWriteTime.dwLowDateTime;
    return true;
}

bool platform_mtime_after(const char *path, const char *reference)
{
    wchar_t *wide_path = to_wide(path);
    wchar_t *wide_reference = to_wide(reference);
    if (wide_path == NULL || wide_reference == NULL) {
        free(wide_path);
        free(wide_reference);
        return false;
    }

    ULONGLONG path_time = 0;
    ULONGLONG reference_time = 0;
    bool path_ok = file_time(wide_path, &path_time);
    bool reference_ok = file_time(wide_reference, &reference_time);

    free(wide_path);
    free(wide_reference);

    if (!path_ok) {
        return false;
    }
    if (!reference_ok) {
        return true;
    }
    return path_time > reference_time;
}

double platform_now_seconds(void)
{
    return (double)GetTickCount64() / 1000.0;
}

const char *platform_exe_suffix(void)
{
    return ".exe";
}

char **platform_utf8_argv(int *argc)
{
    int wide_count = 0;
    LPWSTR *wide = CommandLineToArgvW(GetCommandLineW(), &wide_count);
    if (wide == NULL) {
        return NULL;
    }

    char **argv = xcalloc((size_t)wide_count + 1, sizeof(*argv));
    for (int i = 0; i < wide_count; i++) {
        argv[i] = from_wide(wide[i]);
        if (argv[i] == NULL) {
            platform_free_utf8_argv(argv);
            LocalFree(wide);
            return NULL;
        }
    }
    argv[wide_count] = NULL;
    LocalFree(wide);

    *argc = wide_count;
    return argv;
}

void platform_free_utf8_argv(char **argv)
{
    if (argv == NULL) {
        return;
    }
    for (size_t i = 0; argv[i] != NULL; i++) {
        free(argv[i]);
    }
    free(argv);
}

char *platform_error_message(unsigned long code)
{
    wchar_t *message = NULL;
    DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, (DWORD)code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPWSTR)&message, 0, NULL);

    if (length == 0 || message == NULL) {
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "Windows error %lu", code);
        return xstrdup(buffer);
    }

    while (length > 0 &&
           (message[length - 1] == L'\r' || message[length - 1] == L'\n' ||
            message[length - 1] == L' ')) {
        message[--length] = L'\0';
    }

    char *utf8 = from_wide(message);
    LocalFree(message);
    if (utf8 == NULL) {
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "Windows error %lu", code);
        return xstrdup(buffer);
    }
    return utf8;
}

#else

#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

struct PlatformDir {
    DIR *handle;
    char *path;
};

void platform_init(void)
{
}

char *platform_getcwd(void)
{
    size_t size = 256;
    char *cwd = xmalloc(size);

    for (;;) {
        if (getcwd(cwd, size) != NULL) {
            return cwd;
        }
        if (errno != ERANGE) {
            free(cwd);
            return NULL;
        }

        size *= 2;
        cwd = xrealloc(cwd, size);
    }
}

bool platform_path_exists(const char *path)
{
    struct stat info;
    return lstat(path, &info) == 0;
}

bool platform_is_dir(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

bool platform_is_file(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 && S_ISREG(info.st_mode);
}

int platform_mkdir(const char *path)
{
    return mkdir(path, 0777);
}

int platform_rmdir(const char *path)
{
    return rmdir(path);
}

int platform_unlink(const char *path)
{
    return unlink(path);
}

FILE *platform_fopen(const char *path, const char *mode)
{
    return fopen(path, mode);
}

int platform_remove_tree(const char *path)
{
    struct stat info;
    if (lstat(path, &info) != 0) {
        return errno == ENOENT ? 0 : -1;
    }

    if (!S_ISDIR(info.st_mode) || S_ISLNK(info.st_mode)) {
        return unlink(path);
    }

    DIR *dir = opendir(path);
    if (dir == NULL) {
        return -1;
    }

    int result = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        char *child = path_join(path, entry->d_name);
        if (platform_remove_tree(child) != 0) {
            result = -1;
        }
        free(child);
    }

    if (closedir(dir) != 0) {
        result = -1;
    }
    if (rmdir(path) != 0) {
        result = -1;
    }
    return result;
}

PlatformDir *platform_dir_open(const char *path)
{
    DIR *handle = opendir(path);
    if (handle == NULL) {
        return NULL;
    }

    PlatformDir *dir = xcalloc(1, sizeof(*dir));
    dir->handle = handle;
    dir->path = xstrdup(path);
    return dir;
}

bool platform_dir_next(PlatformDir *dir, PlatformDirEntry *entry)
{
    for (;;) {
        struct dirent *item = readdir(dir->handle);
        if (item == NULL) {
            return false;
        }
        if (strcmp(item->d_name, ".") == 0 ||
            strcmp(item->d_name, "..") == 0) {
            continue;
        }

        char *child = path_join(dir->path, item->d_name);
        struct stat info;
        if (lstat(child, &info) != 0) {
            free(child);
            continue;
        }
        free(child);

        entry->name = xstrdup(item->d_name);
        entry->is_dir = S_ISDIR(info.st_mode) && !S_ISLNK(info.st_mode);
        entry->is_file = S_ISREG(info.st_mode) && !S_ISLNK(info.st_mode);
        return true;
    }
}

void platform_dir_entry_free(PlatformDirEntry *entry)
{
    free(entry->name);
    entry->name = NULL;
}

void platform_dir_close(PlatformDir *dir)
{
    if (dir == NULL) {
        return;
    }
    if (dir->handle != NULL) {
        closedir(dir->handle);
    }
    free(dir->path);
    free(dir);
}

bool platform_mtime_after(const char *path, const char *reference)
{
    struct stat left;
    struct stat right;
    if (stat(path, &left) != 0) {
        return false;
    }
    if (stat(reference, &right) != 0) {
        return true;
    }

#ifdef __APPLE__
    struct timespec left_time = left.st_mtimespec;
    struct timespec right_time = right.st_mtimespec;
#else
    struct timespec left_time = left.st_mtim;
    struct timespec right_time = right.st_mtim;
#endif

    if (left_time.tv_sec != right_time.tv_sec) {
        return left_time.tv_sec > right_time.tv_sec;
    }
    return left_time.tv_nsec > right_time.tv_nsec;
}

double platform_now_seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return (double)clock() / (double)CLOCKS_PER_SEC;
    }
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

const char *platform_exe_suffix(void)
{
    return "";
}

#endif
