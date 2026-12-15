#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "new.h"

#include "manifest.h"
#include "platform.h"
#include "proc.h"
#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    Language language;
    const char *standard;
    bool no_git;
} NewOptions;

static void print_new_usage(FILE *stream)
{
    fputs(
        "Create a new C or C++ project\n"
        "\n"
        "Usage: mmcw new <name> [options]\n"
        "\n"
        "Options:\n"
        "  -l, --lang <c|cpp>  Project language (default: c)\n"
        "      --std <std>     Language standard (default: c17 / c++17)\n"
        "      --no-git        Do not initialize a Git repository\n"
        "  -h, --help          Print this help\n",
        stream);
}

static bool take_option_value(int argc, char **argv, int *index,
                              const char *option, const char **value,
                              char *error, size_t error_size)
{
    if (*index + 1 >= argc) {
        snprintf(error, error_size, "option `%s` requires a value", option);
        return false;
    }

    *index += 1;
    *value = argv[*index];
    return true;
}

static bool parse_new_args(int argc, char **argv, NewOptions *options,
                           char *error, size_t error_size)
{
    options->name = NULL;
    options->language = LANGUAGE_C;
    options->standard = NULL;
    options->no_git = false;

    bool end_of_options = false;
    for (int i = 0; i < argc; i++) {
        const char *arg = argv[i];

        if (!end_of_options && strcmp(arg, "--") == 0) {
            end_of_options = true;
            continue;
        }

        if (!end_of_options && (strcmp(arg, "-h") == 0 ||
                                strcmp(arg, "--help") == 0)) {
            print_new_usage(stdout);
            exit(0);
        }

        if (!end_of_options && strcmp(arg, "--no-git") == 0) {
            options->no_git = true;
            continue;
        }

        const char *value = NULL;
        if (!end_of_options && (strcmp(arg, "-l") == 0 ||
                                strcmp(arg, "--lang") == 0)) {
            if (!take_option_value(argc, argv, &i, arg, &value,
                                   error, error_size)) {
                return false;
            }
        } else if (!end_of_options && strncmp(arg, "--lang=", 7) == 0) {
            value = arg + 7;
        } else if (!end_of_options && strcmp(arg, "--std") == 0) {
            if (!take_option_value(argc, argv, &i, arg, &value,
                                   error, error_size)) {
                return false;
            }
            options->standard = value;
            continue;
        } else if (!end_of_options && strncmp(arg, "--std=", 6) == 0) {
            options->standard = arg + 6;
            continue;
        } else if (!end_of_options && arg[0] == '-' && arg[1] != '\0') {
            snprintf(error, error_size, "unknown option `%s` for `mmcw new`",
                     arg);
            return false;
        } else {
            if (options->name != NULL) {
                snprintf(error, error_size,
                         "unexpected argument `%s` (project name is `%s`)",
                         arg, options->name);
                return false;
            }
            options->name = arg;
            continue;
        }

        if (strcmp(value, "c") == 0) {
            options->language = LANGUAGE_C;
        } else if (strcmp(value, "cpp") == 0 ||
                   strcmp(value, "c++") == 0 ||
                   strcmp(value, "cxx") == 0) {
            options->language = LANGUAGE_CPP;
        } else {
            snprintf(error, error_size,
                     "unsupported language `%s` (expected `c` or `cpp`)",
                     value);
            return false;
        }
    }

    if (options->name == NULL) {
        snprintf(error, error_size, "missing project name");
        return false;
    }
    if (!is_valid_package_name(options->name)) {
        snprintf(error, error_size,
                 "invalid project name `%s` "
                 "(use letters, digits, `_`, `-`; max 64 characters)",
                 options->name);
        return false;
    }

    if (options->standard == NULL) {
        options->standard = default_standard(options->language);
    }
    if (!standard_matches_language(options->standard, options->language)) {
        snprintf(error, error_size,
                 "standard `%s` does not match language `%s`",
                 options->standard, language_name(options->language));
        return false;
    }

    return true;
}

static int write_generated_file(const char *project_dir, const char *path,
                                const char *contents, size_t length)
{
    char *full_path = path_join(project_dir, path);
    int result = write_file(full_path, contents, length);
    if (result != 0) {
        fprintf(stderr, "mmcw: error: could not write `%s`: %s\n",
                full_path, strerror(errno));
    }
    free(full_path);
    return result;
}

static void append_c_main(Buffer *source, const char *identifier,
                          const char *macro)
{
    buf_append(source, "#include <stdio.h>\n\n#include \"");
    buf_append(source, identifier);
    buf_append(source,
               ".h\"\n"
               "\n"
               "int main(int argc, char **argv) {\n"
               "    const char *name = argc > 1 ? argv[1] : \"world\";\n"
               "\n"
               "    printf(\"Hello, %s! This is %s v%s.\\n\",\n"
               "           name, ");
    buf_append(source, macro);
    buf_append(source,
               "_NAME, ");
    buf_append(source, macro);
    buf_append(source,
               "_VERSION);\n"
               "    return 0;\n"
               "}\n");
}

static void append_cpp_main(Buffer *source, const char *identifier,
                            const char *macro)
{
    buf_append(source, "#include <iostream>\n#include <string>\n\n#include \"");
    buf_append(source, identifier);
    buf_append(source,
               ".hpp\"\n"
               "\n"
               "int main(int argc, char **argv) {\n"
               "    const std::string name = argc > 1 ? argv[1] : \"world\";\n"
               "\n"
               "    std::cout << \"Hello, \" << name << \"! This is \" << ");
    buf_append(source, macro);
    buf_append(source, "_NAME\n              << \" v\" << ");
    buf_append(source, macro);
    buf_append(source,
               "_VERSION << \".\\n\";\n"
               "    return 0;\n"
               "}\n");
}

static void append_makefile(Buffer *makefile, const char *name,
                            Language language, const char *standard)
{
#ifdef _WIN32
    const char *default_cc = "gcc";
    const char *default_cxx = "g++";
#else
    const char *default_cc = "cc";
    const char *default_cxx = "c++";
#endif

    Buffer target;
    buf_init(&target);
    buf_append(&target, name);
    buf_append(&target, platform_exe_suffix());

    if (language == LANGUAGE_CPP) {
        buf_appendf(makefile,
                    "CXX ?= %s\n"
                    "override CPPFLAGS += -Iinclude\n"
                    "CXXFLAGS ?= -std=%s -Wall -Wextra -Wpedantic\n",
                    default_cxx, standard);
        buf_appendf(makefile, "TARGET := %s\n", buf_data(&target));
        buf_append(makefile,
                   "BUILD_DIR := build\n"
                   "SRCS := $(shell find src -name '*.cpp')\n"
                   "OBJS := $(patsubst src/%.cpp,$(BUILD_DIR)/%.o,$(SRCS))\n"
                   "DEPS := $(OBJS:.o=.d)\n"
                   "\n"
                   ".PHONY: all run clean\n"
                   "\n"
                   "all: $(BUILD_DIR)/$(TARGET)\n"
                   "\n"
                   "$(BUILD_DIR)/$(TARGET): $(OBJS)\n"
                   "\t@mkdir -p $(dir $@)\n"
                   "\t$(CXX) $(OBJS) -o $@ $(LDFLAGS) $(LDLIBS)\n"
                   "\n"
                   "$(BUILD_DIR)/%.o: src/%.cpp\n"
                   "\t@mkdir -p $(dir $@)\n"
                   "\t$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@\n"
                   "\n"
                   "run: all\n"
                   "\t./$(BUILD_DIR)/$(TARGET)\n"
                   "\n"
                   "clean:\n"
                   "\trm -rf $(BUILD_DIR)\n"
                   "\n"
                   "-include $(DEPS)\n");
    } else {
        buf_appendf(makefile,
                    "CC ?= %s\n"
                    "override CPPFLAGS += -Iinclude\n"
                    "CFLAGS ?= -std=%s -Wall -Wextra -Wpedantic\n",
                    default_cc, standard);
        buf_appendf(makefile, "TARGET := %s\n", buf_data(&target));
        buf_append(makefile,
                   "BUILD_DIR := build\n"
                   "SRCS := $(shell find src -name '*.c')\n"
                   "OBJS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SRCS))\n"
                   "DEPS := $(OBJS:.o=.d)\n"
                   "\n"
                   ".PHONY: all run clean\n"
                   "\n"
                   "all: $(BUILD_DIR)/$(TARGET)\n"
                   "\n"
                   "$(BUILD_DIR)/$(TARGET): $(OBJS)\n"
                   "\t@mkdir -p $(dir $@)\n"
                   "\t$(CC) $(OBJS) -o $@ $(LDFLAGS) $(LDLIBS)\n"
                   "\n"
                   "$(BUILD_DIR)/%.o: src/%.c\n"
                   "\t@mkdir -p $(dir $@)\n"
                   "\t$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@\n"
                   "\n"
                   "run: all\n"
                   "\t./$(BUILD_DIR)/$(TARGET)\n"
                   "\n"
                   "clean:\n"
                   "\trm -rf $(BUILD_DIR)\n"
                   "\n"
                   "-include $(DEPS)\n");
    }

    buf_free(&target);
}

static void append_readme(Buffer *readme, const char *name,
                          Language language, const char *standard)
{
    buf_append(readme, "# ");
    buf_append(readme, name);
    buf_append(readme,
               "\n"
               "\n"
               "A project generated by `mmcw`, a Cargo-like build tool for C and C++.\n"
               "\n"
               "- Language: ");
    buf_append(readme, language == LANGUAGE_CPP ? "C++" : "C");
    buf_append(readme, " (");
    buf_append(readme, standard);
    buf_append(readme,
               ")\n"
               "- Version: 0.1.0\n"
               "\n"
               "## Run\n"
               "\n"
               "```sh\n"
               "mmcw run\n"
               "mmcw run -- Alice\n"
               "```\n"
               "\n"
               "## Build\n"
               "\n"
               "```sh\n"
               "mmcw build\n"
               "mmcw build --release\n"
               "```\n"
               "\n"
               "The executable is written to `.mmcw/debug/");
    buf_append(readme, name);
    buf_append(readme, platform_exe_suffix());
    buf_append(readme,
               "` or `.mmcw/release/");
    buf_append(readme, name);
    buf_append(readme, platform_exe_suffix());
    buf_append(readme,
               "`.\n"
               "\n"
               "A generated `Makefile` is also available:\n"
               "\n"
               "```sh\n"
               "make\n"
               "make run\n"
               "```\n"
               "\n"
               "## Layout\n"
               "\n"
               "```text\n"
               ".\n"
               "├── include/       Public headers\n"
               "├── src/           Sources\n"
               "├── Makefile\n"
               "├── mmcw.toml      Project manifest\n"
               "└── README.md\n"
               "```\n"
               "\n"
               "Add C source files under `src/` and `mmcw run` will compile them\n"
               "automatically. Header dependencies are tracked for incremental builds.\n");
}

static void run_git_init(const char *project_dir)
{
    char *git_argv[] = {
        "git", "-C", (char *)project_dir, "init", "-q", NULL
    };
    int status = proc_run_quiet(git_argv, NULL);
    if (status == 0) {
        return;
    }
    if (status == 127 || status < 0) {
        fprintf(stderr,
                "mmcw: warning: Git is not installed; skipped `git init`\n");
    } else {
        fprintf(stderr,
                "mmcw: warning: `git init` failed with exit status %d\n",
                status);
    }
}

int command_new(int argc, char **argv)
{
    NewOptions options;
    char error[512];
    if (!parse_new_args(argc, argv, &options, error, sizeof(error))) {
        fprintf(stderr, "mmcw: error: %s\n\n", error);
        print_new_usage(stderr);
        return 2;
    }

    const char *name = options.name;
    const char *project_dir = name;
    if (path_exists(project_dir)) {
        fprintf(stderr,
                "mmcw: error: destination `%s` already exists\n",
                project_dir);
        return 1;
    }

    if (mkdir_p(project_dir) != 0) {
        fprintf(stderr, "mmcw: error: could not create `%s`: %s\n",
                project_dir, strerror(errno));
        return 1;
    }

    char *source_dir = path_join(project_dir, "src");
    char *include_dir = path_join(project_dir, "include");
    if (mkdir_p(source_dir) != 0 || mkdir_p(include_dir) != 0) {
        fprintf(stderr, "mmcw: error: could not create project directories: %s\n",
                strerror(errno));
        free(source_dir);
        free(include_dir);
        remove_tree(project_dir);
        return 1;
    }
    free(source_dir);
    free(include_dir);

    char *identifier = identifier_from_name(name);
    char *upper = xstrdup(identifier);
    for (char *cursor = upper; *cursor != '\0'; cursor++) {
        *cursor = (char)toupper((unsigned char)*cursor);
    }

    int result = 0;
    Buffer file;

    buf_init(&file);
    buf_appendf(&file,
                "[package]\n"
                "name = \"%s\"\n"
                "version = \"0.1.0\"\n"
                "language = \"%s\"\n"
                "standard = \"%s\"\n",
                name, language_name(options.language), options.standard);
    if (result == 0 &&
        write_generated_file(project_dir, "mmcw.toml",
                             buf_data(&file), file.len) != 0) {
        result = 1;
    }
    buf_free(&file);

    if (result == 0) {
        static const char gitignore[] =
            "/.mmcw/\n"
            "/build/\n"
            "*.o\n"
            "*.d\n"
            "*.exe\n";
        if (write_generated_file(project_dir, ".gitignore",
                                 gitignore, sizeof(gitignore) - 1) != 0) {
            result = 1;
        }
    }

    if (result == 0) {
        buf_init(&file);
        buf_appendf(&file,
                    "#ifndef %s_H\n"
                    "#define %s_H\n"
                    "\n"
                    "#define %s_NAME \"%s\"\n"
                    "#define %s_VERSION \"0.1.0\"\n"
                    "\n"
                    "#endif /* %s_H */\n",
                    upper, upper, upper, name, upper, upper);
        const char *header_extension =
            options.language == LANGUAGE_CPP ? "hpp" : "h";
        char *header_name = xmalloc(strlen(identifier) +
                                    strlen(header_extension) + 2);
        sprintf(header_name, "%s.%s", identifier, header_extension);
        char *header_path = path_join("include", header_name);
        if (write_generated_file(project_dir, header_path,
                                 buf_data(&file), file.len) != 0) {
            result = 1;
        }
        free(header_path);
        free(header_name);
        buf_free(&file);
    }

    if (result == 0) {
        buf_init(&file);
        if (options.language == LANGUAGE_CPP) {
            append_cpp_main(&file, identifier, upper);
        } else {
            append_c_main(&file, identifier, upper);
        }
        const char *main_extension =
            options.language == LANGUAGE_CPP ? "cpp" : "c";
        char *main_name = xmalloc(strlen(identifier) +
                                  strlen(main_extension) + 2);
        sprintf(main_name, "%s.%s", identifier, main_extension);
        char *main_path = path_join("src", main_name);
        if (write_generated_file(project_dir, main_path,
                                 buf_data(&file), file.len) != 0) {
            result = 1;
        }
        free(main_path);
        free(main_name);
        buf_free(&file);
    }

    if (result == 0) {
        buf_init(&file);
        append_makefile(&file, name, options.language, options.standard);
        if (write_generated_file(project_dir, "Makefile",
                                 buf_data(&file), file.len) != 0) {
            result = 1;
        }
        buf_free(&file);
    }

    if (result == 0) {
        buf_init(&file);
        append_readme(&file, name, options.language, options.standard);
        if (write_generated_file(project_dir, "README.md",
                                 buf_data(&file), file.len) != 0) {
            result = 1;
        }
        buf_free(&file);
    }

    free(identifier);
    free(upper);

    if (result != 0) {
        remove_tree(project_dir);
        return 1;
    }

    if (!options.no_git) {
        run_git_init(project_dir);
    }

    printf("     Created `%s` project (%s, %s)\n\n",
           name, language_name(options.language), options.standard);
    printf("  Next steps:\n");
    printf("    cd %s\n", name);
    printf("    mmcw run\n");
    return 0;
}
