#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "util.h"

#include "platform.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void out_of_memory(void)
{
    fputs("mmcw: error: out of memory\n", stderr);
    exit(1);
}

void *xmalloc(size_t size)
{
    if (size == 0) {
        size = 1;
    }

    void *ptr = malloc(size);
    if (ptr == NULL) {
        out_of_memory();
    }
    return ptr;
}

void *xcalloc(size_t count, size_t size)
{
    if (count == 0 || size == 0) {
        count = 1;
        size = 1;
    }

    void *ptr = calloc(count, size);
    if (ptr == NULL) {
        out_of_memory();
    }
    return ptr;
}

void *xrealloc(void *ptr, size_t size)
{
    if (size == 0) {
        size = 1;
    }

    void *next = realloc(ptr, size);
    if (next == NULL) {
        out_of_memory();
    }
    return next;
}

char *xstrdup(const char *text)
{
    if (text == NULL) {
        return NULL;
    }

    size_t len = strlen(text);
    char *copy = xmalloc(len + 1);
    memcpy(copy, text, len + 1);
    return copy;
}

char *xstrndup(const char *text, size_t len)
{
    char *copy = xmalloc(len + 1);
    memcpy(copy, text, len);
    copy[len] = '\0';
    return copy;
}

char *current_directory(void)
{
    return platform_getcwd();
}

char *path_join(const char *left, const char *right)
{
    if (left == NULL || left[0] == '\0') {
        return xstrdup(right == NULL ? "" : right);
    }
    if (right == NULL || right[0] == '\0') {
        return xstrdup(left);
    }
    if (right[0] == '/') {
        return xstrdup(right);
    }
#ifdef _WIN32
    if ((isalpha((unsigned char)right[0]) && right[1] == ':') ||
        (right[0] == '\\' && right[1] == '\\')) {
        return xstrdup(right);
    }
#endif

    size_t left_len = strlen(left);
    bool needs_slash = left[left_len - 1] != '/' &&
                       left[left_len - 1] != '\\';
    size_t len = left_len + (needs_slash ? 1 : 0) + strlen(right);
    char *joined = xmalloc(len + 1);

    memcpy(joined, left, left_len);
    size_t offset = left_len;
    if (needs_slash) {
        joined[offset++] = '/';
    }
    strcpy(joined + offset, right);
    return joined;
}

static bool is_path_separator(char ch)
{
    return ch == '/' || ch == '\\';
}

char *path_dirname(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return xstrdup(".");
    }

    char *copy = xstrdup(path);
    size_t len = strlen(copy);
    while (len > 1 && is_path_separator(copy[len - 1])) {
        copy[--len] = '\0';
    }

    char *slash = strrchr(copy, '/');
    char *backslash = strrchr(copy, '\\');
    if (backslash != NULL && (slash == NULL || backslash > slash)) {
        slash = backslash;
    }
    if (slash == NULL) {
        free(copy);
        return xstrdup(".");
    }
    if (slash == copy) {
        copy[1] = '\0';
        return copy;
    }

    *slash = '\0';
    return copy;
}

const char *path_basename(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return path;
    }

    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    if (backslash != NULL && (slash == NULL || backslash > slash)) {
        slash = backslash;
    }
    return slash == NULL ? path : slash + 1;
}

bool path_exists(const char *path)
{
    return platform_path_exists(path);
}

bool is_dir(const char *path)
{
    return platform_is_dir(path);
}

bool is_file(const char *path)
{
    return platform_is_file(path);
}

int mkdir_p(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }

    char *copy = xstrdup(path);
    size_t len = strlen(copy);
    while (len > 1 && is_path_separator(copy[len - 1])) {
        copy[--len] = '\0';
    }

    char *cursor = copy + 1;
#ifdef _WIN32
    if (isalpha((unsigned char)copy[0]) && copy[1] == ':') {
        cursor = copy + 2;
        if (is_path_separator(*cursor)) {
            cursor++;
        }
    }
#endif
    for (; *cursor != '\0'; cursor++) {
        if (!is_path_separator(*cursor)) {
            continue;
        }

        *cursor = '\0';
        if (platform_mkdir(copy) != 0 && errno != EEXIST) {
            int saved = errno;
            free(copy);
            errno = saved;
            return -1;
        }
        if (!is_dir(copy)) {
            free(copy);
            errno = ENOTDIR;
            return -1;
        }
        *cursor = '/';
    }

    if (platform_mkdir(copy) != 0 && errno != EEXIST) {
        int saved = errno;
        free(copy);
        errno = saved;
        return -1;
    }
    if (!is_dir(copy)) {
        free(copy);
        errno = ENOTDIR;
        return -1;
    }

    free(copy);
    return 0;
}

char *read_file(const char *path, size_t *length, int *saved_errno)
{
    if (length != NULL) {
        *length = 0;
    }
    if (saved_errno != NULL) {
        *saved_errno = 0;
    }

    FILE *file = platform_fopen(path, "rb");
    if (file == NULL) {
        if (saved_errno != NULL) {
            *saved_errno = errno;
        }
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        int saved = errno;
        fclose(file);
        if (saved_errno != NULL) {
            *saved_errno = saved;
        }
        return NULL;
    }

    long size = ftell(file);
    if (size < 0) {
        int saved = errno;
        fclose(file);
        if (saved_errno != NULL) {
            *saved_errno = saved;
        }
        return NULL;
    }
    rewind(file);

    char *data = xmalloc((size_t)size + 1);
    size_t got = fread(data, 1, (size_t)size, file);
    if (got != (size_t)size && ferror(file)) {
        int saved = errno;
        free(data);
        fclose(file);
        if (saved_errno != NULL) {
            *saved_errno = saved;
        }
        return NULL;
    }

    data[got] = '\0';
    if (length != NULL) {
        *length = got;
    }
    fclose(file);
    return data;
}

int write_file(const char *path, const char *data, size_t length)
{
    FILE *file = platform_fopen(path, "wb");
    if (file == NULL) {
        return -1;
    }

    bool ok = fwrite(data, 1, length, file) == length;
    if (fclose(file) != 0) {
        ok = false;
    }
    return ok ? 0 : -1;
}

int remove_tree(const char *path)
{
    return platform_remove_tree(path);
}

void buf_init(Buffer *buf)
{
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

void buf_free(Buffer *buf)
{
    free(buf->data);
    buf_init(buf);
}

void buf_clear(Buffer *buf)
{
    buf->len = 0;
    if (buf->data != NULL) {
        buf->data[0] = '\0';
    }
}

static void buf_reserve(Buffer *buf, size_t extra)
{
    if (buf->len + extra + 1 <= buf->cap) {
        return;
    }

    size_t cap = buf->cap == 0 ? 64 : buf->cap;
    while (cap < buf->len + extra + 1) {
        cap *= 2;
    }

    buf->data = xrealloc(buf->data, cap);
    buf->cap = cap;
}

void buf_append_n(Buffer *buf, const char *text, size_t len)
{
    buf_reserve(buf, len);
    memcpy(buf->data + buf->len, text, len);
    buf->len += len;
    buf->data[buf->len] = '\0';
}

void buf_append(Buffer *buf, const char *text)
{
    if (text != NULL) {
        buf_append_n(buf, text, strlen(text));
    }
}

void buf_append_char(Buffer *buf, char ch)
{
    buf_reserve(buf, 1);
    buf->data[buf->len++] = ch;
    buf->data[buf->len] = '\0';
}

void buf_appendf(Buffer *buf, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    int needed = vsnprintf(NULL, 0, format, copy);
    va_end(copy);

    if (needed < 0) {
        va_end(args);
        return;
    }

    buf_reserve(buf, (size_t)needed);
    vsnprintf(buf->data + buf->len, (size_t)needed + 1, format, args);
    buf->len += (size_t)needed;
    va_end(args);
}

char *buf_take(Buffer *buf)
{
    if (buf->data == NULL) {
        return xstrdup("");
    }

    char *data = buf->data;
    buf_init(buf);
    return data;
}

const char *buf_data(const Buffer *buf)
{
    return buf->data == NULL ? "" : buf->data;
}

void strlist_init(StrList *list)
{
    list->items = NULL;
    list->len = 0;
    list->cap = 0;
}

void strlist_free(StrList *list)
{
    for (size_t i = 0; i < list->len; i++) {
        free(list->items[i]);
    }
    free(list->items);
    strlist_init(list);
}

void strlist_push_owned(StrList *list, char *text)
{
    if (list->len == list->cap) {
        size_t cap = list->cap == 0 ? 8 : list->cap * 2;
        list->items = xrealloc(list->items, cap * sizeof(*list->items));
        list->cap = cap;
    }
    list->items[list->len++] = text;
}

void strlist_push(StrList *list, const char *text)
{
    strlist_push_owned(list, xstrdup(text));
}

static int compare_strings(const void *left, const void *right)
{
    const char *const *a = left;
    const char *const *b = right;
    return strcmp(*a, *b);
}

void strlist_sort(StrList *list)
{
    if (list->len > 1) {
        qsort(list->items, list->len, sizeof(*list->items), compare_strings);
    }
}

void split_words(const char *text, StrList *out)
{
    if (text == NULL) {
        return;
    }

    Buffer token;
    buf_init(&token);
    bool token_started = false;
    bool single_quote = false;
    bool double_quote = false;
    bool escaped = false;

    for (const char *cursor = text; *cursor != '\0'; cursor++) {
        char ch = *cursor;

        if (escaped) {
            buf_append_char(&token, ch);
            escaped = false;
            token_started = true;
            continue;
        }

        if (ch == '\\' && !single_quote) {
            escaped = true;
            token_started = true;
            continue;
        }

        if (ch == '\'' && !double_quote) {
            single_quote = !single_quote;
            token_started = true;
            continue;
        }

        if (ch == '"' && !single_quote) {
            double_quote = !double_quote;
            token_started = true;
            continue;
        }

        if (isspace((unsigned char)ch) && !single_quote && !double_quote) {
            if (token_started) {
                char *word = buf_take(&token);
                strlist_push_owned(out, word);
                token_started = false;
            }
            continue;
        }

        buf_append_char(&token, ch);
        token_started = true;
    }

    if (escaped) {
        buf_append_char(&token, '\\');
    }
    if (token_started) {
        strlist_push_owned(out, buf_take(&token));
    } else {
        buf_free(&token);
    }
}

char *trim(char *text)
{
    if (text == NULL) {
        return NULL;
    }

    while (isspace((unsigned char)*text)) {
        text++;
    }

    size_t len = strlen(text);
    while (len > 0 && isspace((unsigned char)text[len - 1])) {
        text[--len] = '\0';
    }
    return text;
}

bool has_suffix(const char *text, const char *suffix)
{
    if (text == NULL || suffix == NULL) {
        return false;
    }

    size_t text_len = strlen(text);
    size_t suffix_len = strlen(suffix);
    return text_len >= suffix_len &&
           strcmp(text + text_len - suffix_len, suffix) == 0;
}

bool is_valid_standard(const char *standard)
{
    if (standard == NULL || standard[0] == '\0') {
        return false;
    }

    for (const char *cursor = standard; *cursor != '\0'; cursor++) {
        unsigned char ch = (unsigned char)*cursor;
        if (!isalnum(ch) && ch != '+' && ch != '.' && ch != '-') {
            return false;
        }
    }
    return true;
}
