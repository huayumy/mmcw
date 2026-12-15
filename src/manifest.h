#ifndef MMCW_MANIFEST_H
#define MMCW_MANIFEST_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    LANGUAGE_C,
    LANGUAGE_CPP
} Language;

typedef struct {
    char *root;
    char *manifest_path;
    char *name;
    char *version;
    char *standard;
    Language language;
} Project;

bool project_find(const char *start, Project *project,
                  char *error, size_t error_size);
void project_free(Project *project);

bool is_valid_package_name(const char *name);
bool standard_matches_language(const char *standard, Language language);
const char *language_name(Language language);
const char *default_standard(Language language);
char *identifier_from_name(const char *name);

#endif
