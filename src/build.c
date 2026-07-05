#include "build.h"

#include "proc.h"
#include "sandbox.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Host-side commands only (git, pacman). Never makepkg here. exec_sh keeps
 * Ctrl-C sane and lets sudo read the password from the terminal. */
static int run_host(const char *cmd)
{
    fflush(stdout);
    return exec_sh(cmd);
}

/* Returns the finished .pkg.tar.* in dir, skipping .sig files (which also
 * match ".pkg.tar"). Caller frees. */
static char *find_pkg(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return NULL;

    char *found = NULL;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && found == NULL)
    {
        if (!strstr(e->d_name, ".pkg.tar")) continue;
        size_t l = strlen(e->d_name);
        if (l >= 4 && strcmp(e->d_name + l - 4, ".sig") == 0) continue;

        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        found = strdup(path);
    }
    closedir(d);
    return found;
}

char *build_pkg(const char *pkgname, const char *build_dir, int build_network)
{
    char cmd[1024];

    ay_msg("Preparing build directory...");
    snprintf(cmd, sizeof cmd, "mkdir -p '%s'", build_dir);
    if (run_host(cmd) != 0)
    {
        fprintf(stderr, "aye: could not create build directory '%s'\n", build_dir);
        return NULL;
    }

    char pkg_dir[512];
    snprintf(pkg_dir, sizeof pkg_dir, "%s/%s", build_dir, pkgname);

    /* git only -- no build code runs on the host. */
    struct stat st;
    if (stat(pkg_dir, &st) == 0)
    {
        ay_msg("Updating %s from AUR...", pkgname);
        snprintf(cmd, sizeof cmd, "git -C '%s' pull --ff-only", pkg_dir);
    }
    else
    {
        ay_msg("Cloning %s from AUR...", pkgname);
        snprintf(
            cmd, sizeof cmd, "git clone 'https://aur.archlinux.org/%s.git' '%s'", pkgname, pkg_dir);
    }
    if (run_host(cmd) != 0)
    {
        fprintf(stderr, "aye: could not fetch PKGBUILD for %s\n", pkgname);
        return NULL;
    }
    if (proc_interrupted()) return NULL;

    /*
     * Install repo (make)depends on the host up front. The sandbox builds
     * with -d (nodeps) because it has no pacman write access, so the
     * toolchain must already be present. AUR deps come from the caller's
     * install-order loop; this covers official-repo deps.
     *
     * A later makepkg -o fails loudly if a genuinely needed dep is still
     * missing, so a non-zero exit here is a note, not an abort.
     */
    ay_msg("Installing repo dependencies for %s...", pkgname);
    snprintf(cmd,
             sizeof cmd,
             "deps=$(cd '%s' && makepkg --printsrcinfo 2>/dev/null "
             "| sed -n 's/^\\s*\\(make\\)\\?depends = //p' | sed 's/[<>=].*//'); "
             "[ -z \"$deps\" ] || sudo pacman -S --asdeps --needed --noconfirm $deps",
             pkg_dir);
    if (run_host(cmd) != 0)
    {
        ay_msg("Note: some repo deps deferred; makepkg will report if missing.");
    }
    if (proc_interrupted()) return NULL;

    /* Phase 1 - fetch & verify sources. Network ON (sources must download),
     * still sandboxed so prepare/source code is contained. -o = --nobuild,
     * -d = --nodeps. */
    if (sandbox_run(pkg_dir, "makepkg -o -d --noconfirm --noprogressbar 2>&1", 1) != 0)
    {
        fprintf(stderr, "aye: source fetch/verify failed for %s\n", pkgname);
        return NULL;
    }

    /* Phase 2 - build offline. Uses the already-fetched $srcdir (-e =
     * --noextract). With net off, anything reaching the network fails
     * loudly instead of succeeding silently. */
    if (sandbox_run(pkg_dir, "makepkg -e -d --noconfirm --noprogressbar -f 2>&1", build_network) !=
        0)
    {
        fprintf(stderr,
                "aye: sandboxed build failed for %s%s\n",
                pkgname,
                build_network ? "" : " (needs build-time network? use --net)");
        return NULL;
    }

    return find_pkg(pkg_dir);
}

/* Artifacts-only handoff: pacman -U on the inspected .pkg.tar. */
int pacman_install(const char *pkg_path)
{
    ay_msg("Installing built package...");
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "sudo pacman -U --noconfirm '%s'", pkg_path);
    return run_host(cmd);
}

int build_and_install(const char *pkgname, const char *build_dir, int build_network)
{
    char *pkg = build_pkg(pkgname, build_dir, build_network);
    if (!pkg) return 1;
    int rc = pacman_install(pkg);
    free(pkg);
    return rc;
}
