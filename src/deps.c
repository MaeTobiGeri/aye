#include "deps.h"
#include "aur.h"
#include "proc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int pacman_has(const char *name) {
    char base[128];
    strncpy(base, name, sizeof base - 1);
    base[sizeof base - 1] = '\0';
    char *cut;
    if ((cut = strpbrk(base, "><=!"))) *cut = '\0';

    char cmd[256];
    snprintf(cmd, sizeof cmd, "pacman -Qq -- '%s' >/dev/null 2>&1", base);
    if (exec_sh(cmd) == 0) return 1;
    snprintf(cmd, sizeof cmd, "pacman -Ssq -- '^%s$' >/dev/null 2>&1", base);
    return exec_sh(cmd) == 0;
}

static int already_queued(const char *name, char **order, int n) {
    for (int i = 0; i < n; i++) 
    {
        if (strcmp(order[i], name) == 0) return 1;
    }
        
    return 0;
}

static int resolve_r(const char *name, char **order, int *n, int max, char **visited, int *nvis) 
{
    for (int i = 0; i < *nvis; i++)
    {
        if (strcmp(visited[i], name) == 0) return 0;
    }

    visited[(*nvis)++] = strdup(name);

    AurPkg *pkg = aur_info(name);

    if (!pkg) return 0;

    for (int i = 0; i < pkg->ndepends; i++) {

        const char *dep = pkg->depends[i];
        char base[128];
        
        strncpy(base, dep, sizeof base - 1);
        base[sizeof base - 1] = '\0';

        char *cut;
        if ((cut = strpbrk(base, "><=!"))) 
        {
            *cut = '\0';
        }

        if (pacman_has(base)) continue;
        if (already_queued(base, order, *n)) continue;

        resolve_r(base, order, n, max, visited, nvis);
    }

    aur_pkg_free(pkg);
    free(pkg);

    if (!already_queued(name, order, *n) && *n < max) 
    {
        order[(*n)++] = strdup(name);
    }

    return 1;
}

int resolve_deps(const char *pkgname, char **order, int max_out) {
    char *visited[64];
    int nvis = 0; 
    int n = 0;

    resolve_r(pkgname, order, &n, max_out, visited, &nvis);

    for (int i = 0; i < nvis; i++) 
    {
        free(visited[i]);
    }
    return n;
}
