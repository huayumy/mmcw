#ifndef MMCW_UTIL_H
#define MMCW_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdarg.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} Buffer;

typedef struct {
    char **items;
    size_t len;
    size_t cap;
} StrList;

void *xmalloc(size_t size);
void *xcalloc(size_t count, size_t size);
void *xrealloc(void *ptr, size_t size);
char *xstrdup(const char *text);
char *xstrndup(const char *text, size_t len);

char *current_directory(void);
char *path_join(const char *left, const char *right);
char *path_dirname(const char *path);
const char *path_basename(const char *path);
bool path_exists(const char *path);
bool is_dir(const char *path);
bool is_file(const char *path);
int mkdir_p(const char *path);
char *read_file(const char *path, size_t *length, int *saved_errno);
int write_file(const char *path, const char *data, size_t length);
int remove_tree(const char *path);

void buf_init(Buffer *buf);
void buf_free(Buffer *buf);
void buf_clear(Buffer *buf);
void buf_append(Buffer *buf, const char *text);
void buf_append_n(Buffer *buf, const char *text, size_t len);
void buf_append_char(Buffer *buf, char ch);
void buf_appendf(Buffer *buf, const char *format, ...);
char *buf_take(Buffer *buf);
const char *buf_data(const Buffer *buf);

void strlist_init(StrList *list);
void strlist_free(StrList *list);
void strlist_push(StrList *list, const char *text);
void strlist_push_owned(StrList *list, char *text);
void strlist_sort(StrList *list);
void split_words(const char *text, StrList *out);

char *trim(char *text);
bool has_suffix(const char *text, const char *suffix);
bool is_valid_standard(const char *standard);

#endif
