#pragma once

#include <stddef.h>

/* depends is owned; free via aur_pkg_free. */
typedef struct
{
    char *name;
    char *version;
    char *description;
    char **depends;
    int ndepends;
} AurPkg;

/* NULL + *count=0 on failure or no results; caller frees with aur_free. */
AurPkg *aur_search(const char *query, int *count);

/* Caller owns via aur_pkg_free + free. */
AurPkg *aur_info(const char *name);

/* Frees owned fields; does not free `pkg` itself. */
void aur_pkg_free(AurPkg *pkg);

void aur_free(AurPkg *pkgs, int count);
