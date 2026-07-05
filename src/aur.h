#pragma once
#include <stddef.h>

typedef struct {
    char *name;
    char *version;
    char *description;
    char **depends;  
    int   ndepends;
} AurPkg;


AurPkg *aur_search(const char *query, int *count);
AurPkg *aur_info(const char *name);

void aur_pkg_free(AurPkg *pkg);
void aur_free(AurPkg *pkgs, int count);
