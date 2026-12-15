#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "manifest.h"

#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_error(char *error, size_t size, const char *format, ...)
{
    if (error == NULL || size == 0) {
        return;
    }

    va_list args;
    va_start(args, format);
    vsnprintf(error, size, format, args);
    va_end(args);
}

static void strip_inline_comment(char *value)
{
    bool single_quote = false;
    bool double_quote = false;
    bool escaped = false;

    for (char *cursor = value; *cursor != '\0'; cursor++) {
        char ch = *cursor;

        if (escaped) {
            escaped = false;
            continue;
        }
        if (ch == '\\' && !single_quote) {
            escaped = true;
            continue;
        }
        if (ch == '\'' && !double_quote) {
            single_quote = !single_quote;
            continue;
        }
        if (ch == '"' && !single_quote) {
            double_quote = !double_quote;
            continue;
        }
        if (ch == '#' && !single_quote && !double_quote) {
            *cursor = '\0';
            return;
        }
    }
}

static char *parse_value(const char *raw, char *error, size_t error_size,
                         int line_number)
{
    if (raw[0] != '"' && raw[0] != '\'') {
        return xstrdup(raw);
    }

    char quote = raw[0];
    size_t len = strlen(raw);
    if (len < 2 || raw[len - 1] != quote) {
        set_error(error, error_size,
                  "mmcw.toml:%d: unterminated string value", line_number);
        return NULL;
    }

    Buffer value;
    buf_init(&value);
    for (size_t i = 1; i + 1 < len; i++) {
        char ch = raw[i];
        if (quote == '"' && ch == '\\' && i + 2 < len) {
            i++;
            char escaped = raw[i];
            switch (escaped) {
                case 'n': buf_append_char(&value, '\n'); break;
                case 'r': buf_append_char(&value, '\r'); break;
                case 't': buf_append_char(&value, '\t'); break;
                case '\\': buf_append_char(&value, '\\'); break;
                case '"': buf_append_char(&value, '"'); break;
                default:
                    buf_append_char(&value, escaped);
                    break;
            }
        } else {
            buf_append_char(&value, ch);
        }
    }

    return buf_take(&value);
}

static bool parse_language(const char *value, Language *language)
{
    if (strcmp(value, "c") == 0) {
        *language = LANGUAGE_C;
        return true;
    }
    if (strcmp(value, "cpp") == 0 || strcmp(value, "c++") == 0 ||
        strcmp(value, "cxx") == 0) {
        *language = LANGUAGE_CPP;
        return true;
    }
    return false;
}

bool is_valid_package_name(const char *name)
{
    if (name == NULL) {
        return false;
    }

    size_t len = strlen(name);
    if (len == 0 || len > 64) {
        return false;
    }

    unsigned char first = (unsigned char)name[0];
    if (!isalnum(first) && first != '_') {
        return false;
    }

    for (size_t i = 1; i < len; i++) {
        unsigned char ch = (unsigned char)name[i];
        if (!isalnum(ch) && ch != '_' && ch != '-') {
            return false;
        }
    }
    return true;
}

const char *language_name(Language language)
{
    return language == LANGUAGE_CPP ? "cpp" : "c";
}

const char *default_standard(Language language)
{
    return language == LANGUAGE_CPP ? "c++17" : "c17";
}

bool standard_matches_language(const char *standard, Language language)
{
    if (!is_valid_standard(standard)) {
        return false;
    }

    if (language == LANGUAGE_CPP) {
        return strncmp(standard, "c++", 3) == 0 ||
               strncmp(standard, "gnu++", 5) == 0;
    }

    return strncmp(standard, "c++", 3) != 0 &&
           strncmp(standard, "gnu++", 5) != 0;
}

char *identifier_from_name(const char *name)
{
    size_t len = strlen(name);
    bool prefix = len > 0 && isdigit((unsigned char)name[0]);
    char *identifier = xmalloc(len + (prefix ? 2 : 1));
    size_t offset = 0;

    if (prefix) {
        identifier[offset++] = '_';
    }

    for (size_t i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)name[i];
        identifier[offset++] = (char)(isalnum(ch) ? ch : '_');
    }
    identifier[offset] = '\0';
    return identifier;
}

static bool load_project(const char *root, const char *manifest_path,
                         Project *project, char *error, size_t error_size)
{
    size_t length = 0;
    int read_error = 0;
    char *content = read_file(manifest_path, &length, &read_error);
    (void)length;
    if (content == NULL) {
        set_error(error, error_size, "could not read `%s`: %s",
                  manifest_path, strerror(read_error));
        return false;
    }

    char *name = NULL;
    char *version = xstrdup("0.1.0");
    char *standard = NULL;
    Language language = LANGUAGE_C;
    bool section_package = false;
    int line_number = 1;
    char *line = content;

    while (line != NULL) {
        char *next = strchr(line, '\n');
        if (next != NULL) {
            *next = '\0';
            next++;
        }

        size_t line_len = strlen(line);
        if (line_len > 0 && line[line_len - 1] == '\r') {
            line[line_len - 1] = '\0';
        }

        char *text = trim(line);
        if (text[0] == '\0' || text[0] == '#') {
            line = next;
            line_number++;
            continue;
        }

        if (text[0] == '[') {
            char *close = strchr(text, ']');
            if (close == NULL) {
                set_error(error, error_size,
                          "mmcw.toml:%d: expected `]` after section name",
                          line_number);
                goto fail;
            }
            *close = '\0';
            char *section = trim(text + 1);
            section_package = strcmp(section, "package") == 0;
            line = next;
            line_number++;
            continue;
        }

        char *equals = strchr(text, '=');
        if (equals == NULL) {
            set_error(error, error_size,
                      "mmcw.toml:%d: expected `key = value`", line_number);
            goto fail;
        }

        *equals = '\0';
        char *key = trim(text);
        char *raw_value = trim(equals + 1);
        strip_inline_comment(raw_value);
        raw_value = trim(raw_value);

        if (section_package) {
            char *value = parse_value(raw_value, error, error_size, line_number);
            if (value == NULL) {
                goto fail;
            }

            if (strcmp(key, "name") == 0) {
                free(name);
                name = value;
            } else if (strcmp(key, "version") == 0) {
                free(version);
                version = value;
            } else if (strcmp(key, "standard") == 0) {
                free(standard);
                standard = value;
            } else if (strcmp(key, "language") == 0) {
                if (!parse_language(value, &language)) {
                    set_error(error, error_size,
                              "mmcw.toml:%d: unsupported language `%s` "
                              "(expected `c` or `cpp`)",
                              line_number, value);
                    free(value);
                    goto fail;
                }
                free(value);
            } else {
                free(value);
            }
        }

        line = next;
        line_number++;
    }

    if (name == NULL || name[0] == '\0') {
        set_error(error, error_size,
                  "mmcw.toml: missing `name` in the [package] section");
        goto fail;
    }
    if (!is_valid_package_name(name)) {
        set_error(error, error_size,
                  "mmcw.toml: invalid package name `%s` "
                  "(use letters, digits, `_`, `-`; max 64 characters)",
                  name);
        goto fail;
    }
    if (version == NULL || version[0] == '\0') {
        set_error(error, error_size,
                  "mmcw.toml: `version` must not be empty");
        goto fail;
    }

    if (standard == NULL || standard[0] == '\0') {
        free(standard);
        standard = xstrdup(default_standard(language));
    }
    if (!standard_matches_language(standard, language)) {
        set_error(error, error_size,
                  "mmcw.toml: standard `%s` does not match language `%s`",
                  standard, language_name(language));
        goto fail;
    }

    project->root = xstrdup(root);
    project->manifest_path = xstrdup(manifest_path);
    project->name = name;
    project->version = version;
    project->standard = standard;
    project->language = language;
    free(content);
    return true;

fail:
    free(content);
    free(name);
    free(version);
    free(standard);
    return false;
}

bool project_find(const char *start, Project *project,
                  char *error, size_t error_size)
{
    char *current = NULL;
    if (start == NULL) {
        current = current_directory();
        if (current == NULL) {
            set_error(error, error_size,
                      "could not read current directory: %s",
                      strerror(errno));
            return false;
        }
    } else {
        current = xstrdup(start);
    }

    for (;;) {
        char *manifest_path = path_join(current, "mmcw.toml");
        if (is_file(manifest_path)) {
            bool ok = load_project(current, manifest_path, project,
                                   error, error_size);
            free(manifest_path);
            free(current);
            return ok;
        }
        free(manifest_path);

        if (strcmp(current, "/") == 0) {
            break;
        }

        char *parent = path_dirname(current);
        if (strcmp(parent, current) == 0) {
            free(parent);
            break;
        }
        free(current);
        current = parent;
    }

    set_error(error, error_size,
              "could not find `mmcw.toml` in `%s` or any parent directory",
              start == NULL ? "the current directory" : start);
    free(current);
    return false;
}

void project_free(Project *project)
{
    if (project == NULL) {
        return;
    }

    free(project->root);
    free(project->manifest_path);
    free(project->name);
    free(project->version);
    free(project->standard);
    project->root = NULL;
    project->manifest_path = NULL;
    project->name = NULL;
    project->version = NULL;
    project->standard = NULL;
}
