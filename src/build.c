#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "build.h"

#include "platform.h"
#include "proc.h"
#include "util.h"
#include "version.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static bool source_extension(const char *name, Language language)
{
    if (language == LANGUAGE_CPP) {
        return has_suffix(name, ".cpp") || has_suffix(name, ".cc") ||
               has_suffix(name, ".cxx") || has_suffix(name, ".C") ||
               has_suffix(name, ".c++");
    }
    return has_suffix(name, ".c");
}

static int collect_sources(const char *root, const char *relative_dir,
                           Language language, StrList *sources)
{
    char *absolute_dir = path_join(root, relative_dir);
    PlatformDir *dir = platform_dir_open(absolute_dir);
    if (dir == NULL) {
        int saved = errno;
        free(absolute_dir);
        errno = saved;
        return -1;
    }

    PlatformDirEntry entry;
    while (platform_dir_next(dir, &entry)) {
        if (entry.name[0] == '.') {
            platform_dir_entry_free(&entry);
            continue;
        }

        char *child_relative = path_join(relative_dir, entry.name);
        if (entry.is_dir) {
            if (collect_sources(root, child_relative, language, sources) != 0) {
                platform_dir_entry_free(&entry);
                free(child_relative);
                platform_dir_close(dir);
                free(absolute_dir);
                return -1;
            }
        } else if (entry.is_file &&
                   source_extension(entry.name, language)) {
            strlist_push(sources, child_relative);
        }

        platform_dir_entry_free(&entry);
        free(child_relative);
    }

    platform_dir_close(dir);
    free(absolute_dir);
    return 0;
}

static void append_words(Buffer *buffer, const StrList *words)
{
    for (size_t i = 0; i < words->len; i++) {
        if (i > 0) {
            buf_append_char(buffer, ' ');
        }
        buf_append(buffer, words->items[i]);
    }
}

static char *fingerprint_create(const Project *project,
                                const BuildOptions *options,
                                const StrList *compiler,
                                const StrList *linker,
                                const StrList *compile_flags,
                                const StrList *ldflags,
                                const StrList *ldlibs,
                                const StrList *sources)
{
    Buffer fingerprint;
    buf_init(&fingerprint);
    buf_appendf(&fingerprint, "mmcw=%s\n", MMCW_VERSION);
    buf_appendf(&fingerprint, "name=%s\n", project->name);
    buf_appendf(&fingerprint, "version=%s\n", project->version);
    buf_appendf(&fingerprint, "language=%s\n",
                language_name(project->language));
    buf_appendf(&fingerprint, "standard=%s\n", project->standard);
    buf_appendf(&fingerprint, "profile=%s\n",
                options->release ? "release" : "dev");

    buf_append(&fingerprint, "compiler=");
    append_words(&fingerprint, compiler);
    buf_append(&fingerprint, "\n");

    buf_append(&fingerprint, "linker=");
    append_words(&fingerprint, linker);
    buf_append(&fingerprint, "\n");

    buf_append(&fingerprint, "compile_flags=");
    append_words(&fingerprint, compile_flags);
    buf_append(&fingerprint, "\n");

    buf_append(&fingerprint, "ldflags=");
    append_words(&fingerprint, ldflags);
    buf_append(&fingerprint, "\n");

    buf_append(&fingerprint, "ldlibs=");
    append_words(&fingerprint, ldlibs);
    buf_append(&fingerprint, "\n");

    buf_append(&fingerprint, "sources=");
    for (size_t i = 0; i < sources->len; i++) {
        if (i > 0) {
            buf_append_char(&fingerprint, ',');
        }
        buf_append(&fingerprint, sources->items[i]);
    }
    buf_append_char(&fingerprint, '\n');

    return buf_take(&fingerprint);
}

static bool fingerprint_matches(const char *path, const char *expected,
                                size_t expected_len)
{
    size_t old_len = 0;
    int read_error = 0;
    char *old = read_file(path, &old_len, &read_error);
    if (old == NULL) {
        return false;
    }

    bool matches = old_len == expected_len &&
                   memcmp(old, expected, expected_len) == 0;
    free(old);
    return matches;
}

static bool mtime_after(const char *path, const char *reference)
{
    return platform_mtime_after(path, reference);
}

static char *normalize_depfile(const char *text)
{
    Buffer normalized;
    buf_init(&normalized);

    for (size_t i = 0; text[i] != '\0'; i++) {
        if (text[i] == '\\' && text[i + 1] == '\n') {
            buf_append_char(&normalized, ' ');
            i++;
        } else if (text[i] == '\\' && text[i + 1] == '\r' &&
                   text[i + 2] == '\n') {
            buf_append_char(&normalized, ' ');
            i += 2;
        } else {
            buf_append_char(&normalized, text[i]);
        }
    }

    return buf_take(&normalized);
}

static bool dependencies_are_newer(const char *root, const char *dep_path,
                                   const char *object_path)
{
    size_t length = 0;
    int read_error = 0;
    char *raw = read_file(dep_path, &length, &read_error);
    (void)length;
    if (raw == NULL) {
        return true;
    }

    char *normalized = normalize_depfile(raw);
    free(raw);

    char *colon = strchr(normalized, ':');
    if (colon == NULL) {
        free(normalized);
        return true;
    }

    char *deps = colon + 1;
    char *newline = strchr(deps, '\n');
    if (newline != NULL) {
        *newline = '\0';
    }

    bool any = false;
    bool stale = false;
    char *cursor = deps;

    while (*cursor != '\0' && !stale) {
        while (*cursor != '\0' && isspace((unsigned char)*cursor)) {
            cursor++;
        }
        if (*cursor == '\0') {
            break;
        }

        Buffer token;
        buf_init(&token);
        while (*cursor != '\0' && !isspace((unsigned char)*cursor)) {
            if (*cursor == '\\' && cursor[1] != '\0') {
                buf_append_char(&token, cursor[1]);
                cursor += 2;
            } else {
                buf_append_char(&token, *cursor);
                cursor++;
            }
        }

        if (token.len > 0) {
            any = true;
            char *dependency = path_join(root, buf_data(&token));
            if (!path_exists(dependency) ||
                mtime_after(dependency, object_path)) {
                stale = true;
            }
            free(dependency);
        }
        buf_free(&token);
    }

    free(normalized);
    return !any || stale;
}

static char *object_path_for_source(const char *build_dir,
                                    const char *source)
{
    Buffer object;
    buf_init(&object);
    buf_append(&object, build_dir);
    buf_append(&object, "/obj/");
    buf_append(&object, source);
    buf_append(&object, ".o");
    return buf_take(&object);
}

static bool object_is_current(const char *root, const char *source,
                              const char *object, const char *dep_path)
{
    char *object_absolute = path_join(root, object);
    char *dep_absolute = path_join(root, dep_path);
    char *source_absolute = path_join(root, source);

    bool current = is_file(object_absolute) && is_file(dep_absolute);
    if (current && mtime_after(source_absolute, object_absolute)) {
        current = false;
    }
    if (current &&
        dependencies_are_newer(root, dep_absolute, object_absolute)) {
        current = false;
    }

    free(object_absolute);
    free(dep_absolute);
    free(source_absolute);
    return current;
}

static char **compile_argv(const StrList *compiler,
                           const StrList *compile_flags,
                           const char *dep_path, const char *source,
                           const char *object)
{
    size_t capacity = compiler->len + compile_flags->len + 10;
    char **argv = xcalloc(capacity, sizeof(*argv));
    size_t index = 0;

    for (size_t i = 0; i < compiler->len; i++) {
        argv[index++] = compiler->items[i];
    }
    for (size_t i = 0; i < compile_flags->len; i++) {
        argv[index++] = compile_flags->items[i];
    }
    argv[index++] = "-MMD";
    argv[index++] = "-MP";
    argv[index++] = "-MF";
    argv[index++] = (char *)dep_path;
    argv[index++] = "-c";
    argv[index++] = (char *)source;
    argv[index++] = "-o";
    argv[index++] = (char *)object;
    argv[index] = NULL;
    return argv;
}

static int compile_source(const char *root, const StrList *compiler,
                          const StrList *compile_flags, const char *source,
                          const char *object, const char *dep_path)
{
    char *object_absolute = path_join(root, object);
    char *parent = path_dirname(object_absolute);
    if (mkdir_p(parent) != 0) {
        fprintf(stderr, "mmcw: error: could not create `%s`: %s\n",
                parent, strerror(errno));
        free(parent);
        free(object_absolute);
        return -1;
    }
    free(parent);
    free(object_absolute);

    char **argv = compile_argv(compiler, compile_flags, dep_path,
                               source, object);
    int status = proc_run(argv, root);
    free(argv);
    return status;
}

static int link_project(const char *root, const StrList *linker,
                        const StrList *ldflags, const StrList *ldlibs,
                        const StrList *objects, const char *binary)
{
    size_t capacity = linker->len + objects->len + ldflags->len +
                      ldlibs->len + 6;
    char **argv = xcalloc(capacity, sizeof(*argv));
    size_t index = 0;

    for (size_t i = 0; i < linker->len; i++) {
        argv[index++] = linker->items[i];
    }
    for (size_t i = 0; i < ldflags->len; i++) {
        argv[index++] = ldflags->items[i];
    }
    for (size_t i = 0; i < objects->len; i++) {
        argv[index++] = objects->items[i];
    }
    argv[index++] = "-o";
    argv[index++] = (char *)binary;
    for (size_t i = 0; i < ldlibs->len; i++) {
        argv[index++] = ldlibs->items[i];
    }
    argv[index] = NULL;

    int status = proc_run(argv, root);
    free(argv);
    return status;
}

static void load_environment_words(const char *name, StrList *out)
{
    const char *value = getenv(name);
    if (value != NULL) {
        split_words(value, out);
    }
}

static void load_tool(const char *environment_name, const char *fallback,
                      StrList *out)
{
    const char *value = getenv(environment_name);
    if (value == NULL || value[0] == '\0') {
        value = fallback;
    }
    split_words(value, out);
    if (out->len == 0) {
        strlist_push(out, fallback);
    }
}

int build_project(Project *project, const BuildOptions *options,
                  char **binary_path)
{
    if (binary_path != NULL) {
        *binary_path = NULL;
    }

    int result = 1;
    double started = platform_now_seconds();

    StrList compiler;
    StrList linker;
    StrList compile_flags;
    StrList ldflags;
    StrList ldlibs;
    StrList sources;
    StrList objects;
    strlist_init(&compiler);
    strlist_init(&linker);
    strlist_init(&compile_flags);
    strlist_init(&ldflags);
    strlist_init(&ldlibs);
    strlist_init(&sources);
    strlist_init(&objects);

    char *build_dir_relative = NULL;
    char *build_dir_absolute = NULL;
    char *binary_relative = NULL;
    char *binary_absolute = NULL;
    char *fingerprint_path = NULL;
    char *fingerprint = NULL;
    bool *stale = NULL;

    build_dir_relative = xstrdup(options->release
                                     ? ".mmcw/release"
                                     : ".mmcw/debug");
    build_dir_absolute = path_join(project->root, build_dir_relative);
    if (mkdir_p(build_dir_absolute) != 0) {
        fprintf(stderr, "mmcw: error: could not create `%s`: %s\n",
                build_dir_absolute, strerror(errno));
        goto cleanup;
    }

    char *obj_dir = path_join(build_dir_absolute, "obj");
    if (mkdir_p(obj_dir) != 0) {
        fprintf(stderr, "mmcw: error: could not create `%s`: %s\n",
                obj_dir, strerror(errno));
        free(obj_dir);
        goto cleanup;
    }
    free(obj_dir);

    char *source_dir = path_join(project->root, "src");
    bool source_dir_exists = is_dir(source_dir);
    free(source_dir);
    if (!source_dir_exists) {
        fprintf(stderr, "mmcw: error: source directory `src` does not exist\n");
        goto cleanup;
    }

    if (collect_sources(project->root, "src", project->language,
                        &sources) != 0) {
        fprintf(stderr, "mmcw: error: could not read sources under `src`: %s\n",
                strerror(errno));
        goto cleanup;
    }
    strlist_sort(&sources);

    if (sources.len == 0) {
        fprintf(stderr, "mmcw: error: no %s source files found under `src`\n",
                project->language == LANGUAGE_CPP ? "C++" : "C");
        goto cleanup;
    }

#ifdef _WIN32
    const char *default_c = "gcc";
    const char *default_cpp = "g++";
#else
    const char *default_c = "cc";
    const char *default_cpp = "c++";
#endif

    load_tool(project->language == LANGUAGE_CPP ? "CXX" : "CC",
              project->language == LANGUAGE_CPP ? default_cpp : default_c,
              &compiler);
    load_tool(project->language == LANGUAGE_CPP ? "CXX" : "CC",
              project->language == LANGUAGE_CPP ? default_cpp : default_c,
              &linker);

    char standard_flag[128];
    snprintf(standard_flag, sizeof(standard_flag), "-std=%s",
             project->standard);
    strlist_push(&compile_flags, standard_flag);
    strlist_push(&compile_flags, "-Wall");
    strlist_push(&compile_flags, "-Wextra");
    strlist_push(&compile_flags, "-Wpedantic");
    if (options->release) {
        strlist_push(&compile_flags, "-O2");
        strlist_push(&compile_flags, "-DNDEBUG");
    } else {
        strlist_push(&compile_flags, "-g");
    }

    char *include_dir = path_join(project->root, "include");
    if (is_dir(include_dir)) {
        strlist_push(&compile_flags, "-Iinclude");
    }
    free(include_dir);

    load_environment_words("CPPFLAGS", &compile_flags);
    load_environment_words(project->language == LANGUAGE_CPP
                               ? "CXXFLAGS"
                               : "CFLAGS",
                           &compile_flags);
    load_environment_words("LDFLAGS", &ldflags);
    load_environment_words("LDLIBS", &ldlibs);

    for (size_t i = 0; i < sources.len; i++) {
        strlist_push_owned(&objects,
                           object_path_for_source(build_dir_relative,
                                                  sources.items[i]));
    }

    Buffer binary_name;
    buf_init(&binary_name);
    buf_append(&binary_name, build_dir_relative);
    buf_append_char(&binary_name, '/');
    buf_append(&binary_name, project->name);
    buf_append(&binary_name, platform_exe_suffix());
    binary_relative = buf_take(&binary_name);
    binary_absolute = path_join(project->root, binary_relative);

    fingerprint_path = path_join(build_dir_absolute, ".fingerprint");
    fingerprint = fingerprint_create(project, options, &compiler, &linker,
                                     &compile_flags, &ldflags, &ldlibs,
                                     &sources);
    bool rebuild_all = !fingerprint_matches(fingerprint_path, fingerprint,
                                            strlen(fingerprint));

    stale = xcalloc(sources.len, sizeof(*stale));
    bool any_stale = rebuild_all;
    if (rebuild_all) {
        for (size_t i = 0; i < sources.len; i++) {
            stale[i] = true;
        }
    } else {
        for (size_t i = 0; i < sources.len; i++) {
            char *object_absolute = path_join(project->root, objects.items[i]);
            char *dep_relative = xmalloc(strlen(objects.items[i]) + 3);
            sprintf(dep_relative, "%s.d", objects.items[i]);
            char *dep_absolute = path_join(project->root, dep_relative);

            stale[i] = !object_is_current(project->root, sources.items[i],
                                          objects.items[i], dep_relative);
            any_stale = any_stale || stale[i];

            free(object_absolute);
            free(dep_relative);
            free(dep_absolute);
        }
    }

    bool need_link = rebuild_all || !is_file(binary_absolute);
    if (!need_link) {
        for (size_t i = 0; i < sources.len; i++) {
            char *object_absolute = path_join(project->root, objects.items[i]);
            if (mtime_after(object_absolute, binary_absolute)) {
                need_link = true;
            }
            free(object_absolute);
            if (need_link) {
                break;
            }
        }
    }

    if (any_stale && !options->quiet) {
        printf("   Compiling %s v%s (%s)\n", project->name, project->version,
               project->root);
    }

    for (size_t i = 0; i < sources.len; i++) {
        if (!stale[i]) {
            continue;
        }

        char *dep_relative = xmalloc(strlen(objects.items[i]) + 3);
        sprintf(dep_relative, "%s.d", objects.items[i]);
        int status = compile_source(project->root, &compiler, &compile_flags,
                                    sources.items[i], objects.items[i],
                                    dep_relative);
        free(dep_relative);

        if (status != 0) {
            if (status > 0) {
                fprintf(stderr,
                        "mmcw: error: could not compile `%s` "
                        "(compiler exited with status %d)\n",
                        project->name, status);
            } else {
                fprintf(stderr,
                        "mmcw: error: could not start the compiler: %s\n",
                        strerror(errno));
            }
            goto cleanup;
        }
        need_link = true;
    }

    if (need_link) {
        int status = link_project(project->root, &linker, &ldflags, &ldlibs,
                                  &objects, binary_relative);
        if (status != 0) {
            if (status > 0) {
                fprintf(stderr,
                        "mmcw: error: could not link `%s` "
                        "(linker exited with status %d)\n",
                        project->name, status);
            } else {
                fprintf(stderr,
                        "mmcw: error: could not start the linker: %s\n",
                        strerror(errno));
            }
            goto cleanup;
        }
    }

    if (write_file(fingerprint_path, fingerprint, strlen(fingerprint)) != 0) {
        fprintf(stderr,
                "mmcw: warning: could not write build fingerprint: %s\n",
                strerror(errno));
    }

    double finished = platform_now_seconds();
    if (!options->quiet) {
        printf("    Finished `%s` profile [%s] target(s) in %.2fs\n",
               options->release ? "release" : "dev",
               options->release ? "optimized" : "unoptimized + debuginfo",
               finished - started);
    }

    if (binary_path != NULL) {
        *binary_path = binary_absolute;
        binary_absolute = NULL;
    }
    result = 0;

cleanup:
    strlist_free(&compiler);
    strlist_free(&linker);
    strlist_free(&compile_flags);
    strlist_free(&ldflags);
    strlist_free(&ldlibs);
    strlist_free(&sources);
    strlist_free(&objects);
    free(stale);
    free(build_dir_relative);
    free(build_dir_absolute);
    free(binary_relative);
    free(binary_absolute);
    free(fingerprint_path);
    free(fingerprint);
    return result;
}
