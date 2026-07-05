#include "deps.h"

#include "aur.h"
#include "proc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_VIS 256

/* Strip a version constraint from a dep name (libfoo>=1.2 -> libfoo). */
static void strip_version(char *s)
{
    char *cut = strpbrk(s, "><=!");
    if (cut) *cut = '\0';
}

static int str_in_list(const char *name, char **list, int n)
{
    for (int i = 0; i < n; i++)
    {
        if (strcmp(list[i], name) == 0) return 1;
    }
    return 0;
}

/* snprintf over strncpy: NUL-terminates without tripping
 * -Wstringop-truncation. */
static void copy_bounded(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src);
}

/* Installed locally OR available from a repo; the install order builds
 * with -d (nodeps). */
static int pacman_has(const char *name)
{
    char base[128];
    copy_bounded(base, sizeof base, name);
    strip_version(base);

    char cmd[256];
    snprintf(cmd, sizeof cmd, "pacman -Qq -- '%s' >/dev/null 2>&1", base);
    if (exec_sh(cmd) == 0) return 1;
    snprintf(cmd, sizeof cmd, "pacman -Ssq -- '^%s$' >/dev/null 2>&1", base);
    return exec_sh(cmd) == 0;
}

/*
 * Walk `name`'s AUR deps depth-first; append each uninstalled, unseen AUR
 * package to `order` after its own deps. `visited` breaks cycles; `order`
 * doubles as the "already queued" set.
 *
 *   order    : caller's array (out)
 *   n        : length of order (in/out)
 *   max      : capacity of order
 *   visited  : names already entered (cycle/duplicate guard)
 *   nvis     : length of visited (in/out)
 */
static int resolve_r(const char *name, char **order, int *n, int max, char **visited, int *nvis)
{
    if (str_in_list(name, visited, *nvis)) return 0;
    if (*nvis >= MAX_VIS) return 0;
    visited[(*nvis)++] = strdup(name);

    AurPkg *pkg = aur_info(name);
    if (!pkg) return 0;

    for (int i = 0; i < pkg->ndepends; i++)
    {
        char base[128];
        copy_bounded(base, sizeof base, pkg->depends[i]);
        strip_version(base);

        if (pacman_has(base)) continue;
        if (str_in_list(base, order, *n)) continue;
        resolve_r(base, order, n, max, visited, nvis);
    }

    aur_pkg_free(pkg);
    free(pkg);

    if (!str_in_list(name, order, *n) && *n < max)
    {
        order[(*n)++] = strdup(name);
    }
    return 1;
}

int resolve_deps(const char *pkgname, char **order, int max_out)
{
    char *visited[MAX_VIS];
    int nvis = 0;
    int n = 0;

    resolve_r(pkgname, order, &n, max_out, visited, &nvis);

    for (int i = 0; i < nvis; i++)
    {
        free(visited[i]);
    }
    return n;
}
