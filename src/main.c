#include "aur.h"
#include "build.h"
#include "config.h"
#include "deps.h"
#include "proc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUILD_DIR AYE_BUILD_DIR
#define MAX_DEPS AYE_MAX_DEPS

static void usage(void)
{
    fprintf(stderr,
            "usage: aye -S <package> [--net]   install from AUR (sandboxed)\n"
            "       aye -Ss <query>            search AUR\n"
            "\n"
            "  --net   whitelist network access during the build phase for this\n"
            "          package (default: build runs fully offline in the sandbox)\n");
}

static int cmd_search(const char *query)
{
    int count = 0;
    AurPkg *pkgs = aur_search(query, &count);

    if (!pkgs || count == 0)
    {
        printf("No results for '%s'\n", query);
        aur_free(pkgs, count);
        return 1;
    }

    for (int i = 0; i < count; i++)
    {
        printf("aur/%s %s\n    %s\n",
               pkgs[i].name ? pkgs[i].name : "?",
               pkgs[i].version ? pkgs[i].version : "?",
               pkgs[i].description ? pkgs[i].description : "");
    }

    aur_free(pkgs, count);
    return 0;
}

static int cmd_install(const char *pkgname, int build_network)
{
    AurPkg *info = aur_info(pkgname);
    if (!info)
    {
        fprintf(stderr, "aye: package '%s' not found in AUR\n", pkgname);
        return 1;
    }
    ay_msg(
        "Resolving AUR dependencies for %s %s...", info->name, info->version ? info->version : "");
    aur_pkg_free(info);
    free(info);

    char *order[MAX_DEPS];
    int n = resolve_deps(pkgname, order, MAX_DEPS);
    if (n == 0)
    {
        fprintf(stderr, "aye: dependency resolution failed\n");
        return 1;
    }

    ay_msg("Install order (%d):", n);
    for (int i = 0; i < n; i++)
    {
        printf("   %d  %s\n", i + 1, order[i]);
    }

    int rc = 0;
    for (int i = 0; i < n; i++)
    {
        ay_msg("Building (%d/%d): %s...", i + 1, n, order[i]);
        if (build_and_install(order[i], BUILD_DIR, build_network) != 0)
        {
            if (proc_interrupted())
            {
                fprintf(stderr, "aye: interrupted, aborting.\n");
            }
            else
            {
                fprintf(stderr, "aye: failed to install %s\n", order[i]);
            }
            rc = 1;
            break;
        }
    }

    for (int i = 0; i < n; i++)
    {
        free(order[i]);
    }
    return rc;
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        usage();
        return 1;
    }

    if (strcmp(argv[1], "-Ss") == 0)
    {
        if (argc < 3)
        {
            usage();
            return 1;
        }
        return cmd_search(argv[2]);
    }

    if (strcmp(argv[1], "-S") == 0)
    {
        const char *pkg = NULL;
        int build_network = AYE_DEFAULT_BUILD_NETWORK;
        for (int i = 2; i < argc; i++)
        {
            if (strcmp(argv[i], "--net") == 0)
            {
                build_network = 1;
            }
            else if (!pkg)
            {
                pkg = argv[i];
            }
        }
        if (!pkg)
        {
            usage();
            return 1;
        }
        return cmd_install(pkg, build_network);
    }

    usage();
    return 1;
}
