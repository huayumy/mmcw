#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "build.h"
#include "manifest.h"
#include "new.h"
#include "platform.h"
#include "proc.h"
#include "util.h"
#include "version.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    bool release;
    bool quiet;
    int program_start;
} RunOptions;

static void print_usage(FILE *stream)
{
    fprintf(stream,
            "mmcw %s - a Cargo-like project manager for C and C++\n"
            "\n"
            "Usage:\n"
            "  mmcw new <name> [options]       Create a new project\n"
            "  mmcw run [options] [--] [args]  Build and run the current project\n"
            "  mmcw build [options]            Build the current project\n"
            "  mmcw clean                      Remove build artifacts\n"
            "  mmcw help                       Show this help\n"
            "  mmcw version                    Show the version\n"
            "\n"
            "Run `mmcw <command> --help` for command-specific options.\n",
            MMCW_VERSION);
}

static void print_run_usage(FILE *stream)
{
    fputs(
        "Build and run the current project\n"
        "\n"
        "Usage: mmcw run [options] [--] [args...]\n"
        "\n"
        "Options:\n"
        "  -r, --release  Build with optimizations\n"
        "  -q, --quiet    Hide mmcw status messages\n"
        "  -h, --help     Print this help\n"
        "\n"
        "Arguments after `--` are passed to the program. The first non-option\n"
        "argument also starts the program arguments.\n",
        stream);
}

static void print_build_usage(FILE *stream)
{
    fputs(
        "Build the current project\n"
        "\n"
        "Usage: mmcw build [options]\n"
        "\n"
        "Options:\n"
        "  -r, --release  Build with optimizations\n"
        "  -q, --quiet    Hide mmcw status messages\n"
        "  -h, --help     Print this help\n",
        stream);
}

static void print_clean_usage(FILE *stream)
{
    fputs(
        "Remove mmcw build artifacts for the current project\n"
        "\n"
        "Usage: mmcw clean\n",
        stream);
}

static bool parse_run_args(int argc, char **argv, RunOptions *options,
                           char *error, size_t error_size, bool *show_help)
{
    options->release = false;
    options->quiet = false;
    options->program_start = argc;
    *show_help = false;

    for (int i = 0; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "--") == 0) {
            options->program_start = i + 1;
            return true;
        }
        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            *show_help = true;
            return true;
        }
        if (strcmp(arg, "-r") == 0 || strcmp(arg, "--release") == 0) {
            options->release = true;
            continue;
        }
        if (strcmp(arg, "-q") == 0 || strcmp(arg, "--quiet") == 0) {
            options->quiet = true;
            continue;
        }
        if (arg[0] == '-' && arg[1] != '\0') {
            snprintf(error, error_size,
                     "unknown option `%s` for `mmcw run` "
                     "(use `--` before program arguments)",
                     arg);
            return false;
        }

        options->program_start = i;
        return true;
    }

    return true;
}

static bool parse_build_args(int argc, char **argv, RunOptions *options,
                             char *error, size_t error_size, bool *show_help)
{
    options->release = false;
    options->quiet = false;
    options->program_start = argc;
    *show_help = false;

    for (int i = 0; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            *show_help = true;
            return true;
        }
        if (strcmp(arg, "-r") == 0 || strcmp(arg, "--release") == 0) {
            options->release = true;
            continue;
        }
        if (strcmp(arg, "-q") == 0 || strcmp(arg, "--quiet") == 0) {
            options->quiet = true;
            continue;
        }

        snprintf(error, error_size,
                 "unexpected argument `%s` for `mmcw build`", arg);
        return false;
    }

    return true;
}

static int command_run(int argc, char **argv)
{
    RunOptions options;
    char error[512];
    bool show_help = false;

    if (!parse_run_args(argc, argv, &options, error, sizeof(error),
                        &show_help)) {
        fprintf(stderr, "mmcw: error: %s\n\n", error);
        print_run_usage(stderr);
        return 2;
    }
    if (show_help) {
        print_run_usage(stdout);
        return 0;
    }

    char *invocation_dir = current_directory();
    if (invocation_dir == NULL) {
        fprintf(stderr, "mmcw: error: could not read current directory: %s\n",
                strerror(errno));
        return 1;
    }

    Project project;
    memset(&project, 0, sizeof(project));
    if (!project_find(invocation_dir, &project, error, sizeof(error))) {
        fprintf(stderr, "mmcw: error: %s\n", error);
        free(invocation_dir);
        return 1;
    }

    BuildOptions build_options;
    build_options.release = options.release;
    build_options.quiet = options.quiet;

    char *binary = NULL;
    if (build_project(&project, &build_options, &binary) != 0) {
        project_free(&project);
        free(invocation_dir);
        return 1;
    }

    if (!options.quiet) {
        printf("     Running `%s`\n", binary);
    }

    int program_count = argc - options.program_start;
    char **program_argv = xcalloc((size_t)program_count + 2,
                                  sizeof(*program_argv));
    program_argv[0] = binary;
    for (int i = 0; i < program_count; i++) {
        program_argv[i + 1] = argv[options.program_start + i];
    }
    program_argv[program_count + 1] = NULL;

    int status = proc_run(program_argv, invocation_dir);
    if (status < 0) {
        fprintf(stderr, "mmcw: error: could not run the program: %s\n",
                strerror(errno));
    }

    free(program_argv);
    free(binary);
    project_free(&project);
    free(invocation_dir);
    return status < 0 ? 1 : status;
}

static int command_build(int argc, char **argv)
{
    RunOptions options;
    char error[512];
    bool show_help = false;

    if (!parse_build_args(argc, argv, &options, error, sizeof(error),
                          &show_help)) {
        fprintf(stderr, "mmcw: error: %s\n\n", error);
        print_build_usage(stderr);
        return 2;
    }
    if (show_help) {
        print_build_usage(stdout);
        return 0;
    }

    char *cwd = current_directory();
    if (cwd == NULL) {
        fprintf(stderr, "mmcw: error: could not read current directory: %s\n",
                strerror(errno));
        return 1;
    }

    Project project;
    memset(&project, 0, sizeof(project));
    if (!project_find(cwd, &project, error, sizeof(error))) {
        fprintf(stderr, "mmcw: error: %s\n", error);
        free(cwd);
        return 1;
    }

    BuildOptions build_options;
    build_options.release = options.release;
    build_options.quiet = options.quiet;

    char *binary = NULL;
    int result = build_project(&project, &build_options, &binary);
    free(binary);
    project_free(&project);
    free(cwd);
    return result == 0 ? 0 : 1;
}

static int command_clean(int argc, char **argv)
{
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_clean_usage(stdout);
            return 0;
        }
        fprintf(stderr, "mmcw: error: unexpected argument `%s` for "
                        "`mmcw clean`\n\n", argv[i]);
        print_clean_usage(stderr);
        return 2;
    }

    char *cwd = current_directory();
    if (cwd == NULL) {
        fprintf(stderr, "mmcw: error: could not read current directory: %s\n",
                strerror(errno));
        return 1;
    }

    Project project;
    char error[512];
    memset(&project, 0, sizeof(project));
    if (!project_find(cwd, &project, error, sizeof(error))) {
        fprintf(stderr, "mmcw: error: %s\n", error);
        free(cwd);
        return 1;
    }
    free(cwd);

    char *target = path_join(project.root, ".mmcw");
    if (!path_exists(target)) {
        printf("     Nothing to clean\n");
        free(target);
        project_free(&project);
        return 0;
    }

    if (remove_tree(target) != 0) {
        fprintf(stderr, "mmcw: error: could not remove `%s`: %s\n",
                target, strerror(errno));
        free(target);
        project_free(&project);
        return 1;
    }

    printf("     Removed `%s`\n", target);
    free(target);
    project_free(&project);
    return 0;
}

static int dispatch(int argc, char **argv)
{
    if (argc < 2) {
        print_usage(stderr);
        return 2;
    }

    const char *command = argv[1];
    if (strcmp(command, "new") == 0) {
        return command_new(argc - 2, argv + 2);
    }
    if (strcmp(command, "run") == 0) {
        return command_run(argc - 2, argv + 2);
    }
    if (strcmp(command, "build") == 0) {
        return command_build(argc - 2, argv + 2);
    }
    if (strcmp(command, "clean") == 0) {
        return command_clean(argc - 2, argv + 2);
    }
    if (strcmp(command, "help") == 0 || strcmp(command, "--help") == 0 ||
        strcmp(command, "-h") == 0) {
        print_usage(stdout);
        return 0;
    }
    if (strcmp(command, "version") == 0 || strcmp(command, "--version") == 0 ||
        strcmp(command, "-V") == 0) {
        printf("mmcw %s\n", MMCW_VERSION);
        return 0;
    }

    fprintf(stderr, "mmcw: error: unknown command `%s`\n\n", command);
    print_usage(stderr);
    return 2;
}

int main(int argc, char **argv)
{
    platform_init();

#ifdef _WIN32
    int wide_argc = 0;
    char **wide_argv = platform_utf8_argv(&wide_argc);
    if (wide_argv == NULL) {
        fprintf(stderr, "mmcw: error: could not read the command line\n");
        return 1;
    }
    argc = wide_argc;
    argv = wide_argv;
#endif

    int result = dispatch(argc, argv);

#ifdef _WIN32
    platform_free_utf8_argv(argv);
#endif

    return result;
}
