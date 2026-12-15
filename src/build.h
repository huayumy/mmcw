#ifndef MMCW_BUILD_H
#define MMCW_BUILD_H

#include "manifest.h"

#include <stdbool.h>

typedef struct {
    bool release;
    bool quiet;
} BuildOptions;

/*
 * Build a project. On success, *binary_path receives an allocated absolute
 * path to the executable. The caller owns it.
 */
int build_project(Project *project, const BuildOptions *options,
                  char **binary_path);

#endif
