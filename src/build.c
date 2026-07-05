#include "build.h"
#include "sandbox.h"
#include "proc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>

/* Host-side command (git clone, pacman -U). Building never happens here.
 * Uses exec_sh so Ctrl-C aborts the run instead of dropping into the next
 * step, and so sudo can read the password from the terminal. */
static int run_host(const char *cmd) {
    printf(":: %s\n", cmd);
    fflush(stdout);
    return exec_sh(cmd);
}

static char *find_pkg(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return NULL;
    struct dirent *e;
    char *found = NULL;
    while ((e = readdir(d)) && !found) {
        /* .sig files also match ".pkg.tar"; require it not to end in .sig */
        if (strstr(e->d_name, ".pkg.tar")) {
            size_t l = strlen(e->d_name);
            if (l >= 4 && strcmp(e->d_name + l - 4, ".sig") == 0) continue;
            char path[1024];
            snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
            found = strdup(path);
        }
    }
    closedir(d);
    return found;
}

char *build_pkg(const char *pkgname, const char *build_dir, int build_network) {
    char cmd[1024];

    snprintf(cmd, sizeof cmd, "mkdir -p '%s'", build_dir);
    if (run_host(cmd) != 0) return NULL;

    char pkg_dir[512];
    snprintf(pkg_dir, sizeof pkg_dir, "%s/%s", build_dir, pkgname);

    /* Fetch the PKGBUILD repo on the host (git only, no build code runs). */
    struct stat st;
    if (stat(pkg_dir, &st) == 0)
        snprintf(cmd, sizeof cmd, "git -C '%s' pull --ff-only", pkg_dir);
    else
        snprintf(cmd, sizeof cmd,
            "git clone 'https://aur.archlinux.org/%s.git' '%s'",
            pkgname, pkg_dir);
    if (run_host(cmd) != 0) return NULL;
    if (proc_interrupted()) return NULL;

    /*
     * Install repo-provided (make)depends on the host up front. We build with
     * -d (nodeps) inside the sandbox because it has no pacman write access, so
     * the toolchain a package needs must already be present. AUR deps are
     * handled by the caller's install-order loop; this covers official-repo
     * deps. --printsrcinfo only reads the PKGBUILD, no build code runs.
     * ponytail: let makepkg parse deps; no PKGBUILD-sourcing parser here.
     */
    snprintf(cmd, sizeof cmd,
        "deps=$(cd '%s' && makepkg --printsrcinfo 2>/dev/null "
        "| sed -n 's/^\\s*\\(make\\)\\?depends = //p' | sed 's/[<>=].*//'); "
        "[ -z \"$deps\" ] || sudo pacman -S --asdeps --needed --noconfirm $deps",
        pkg_dir);
    if (run_host(cmd) != 0)
        fprintf(stderr, "aye: warning: could not pre-install repo deps for %s\n",
                pkgname);
    if (proc_interrupted()) return NULL;

    /*
     * Phase 1 - fetch & verify sources. Network ON (sources must download),
     * but still inside the sandbox so makepkg's prepare/source code is
     * contained. -o = --nobuild: download, extract, checksum-verify only.
     * -d = --nodeps: deps are resolved/installed on the host separately.
     */
    if (sandbox_run(pkg_dir,
            "makepkg -o -d --noconfirm --noprogressbar 2>&1", 1) != 0) {
        fprintf(stderr, "aye: source fetch/verify failed for %s\n", pkgname);
        return NULL;
    }

    /*
     * Phase 2 - build offline. Network OFF by default (build_network). Uses
     * the already-fetched $srcdir (-e = --noextract). Anything that tries to
     * reach the network now fails loudly instead of succeeding silently.
     */
    if (sandbox_run(pkg_dir,
            "makepkg -e -d --noconfirm --noprogressbar -f 2>&1",
            build_network) != 0) {
        fprintf(stderr, "aye: sandboxed build failed for %s%s\n", pkgname,
            build_network ? "" : " (needs build-time network? use --net)");
        return NULL;
    }

    return find_pkg(pkg_dir);
}

/* Artifacts-only handoff: the finished package is the only thing the host
 * sees. This is a plain pacman -U on an inspected artifact. */
int pacman_install(const char *pkg_path) {
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "sudo pacman -U --noconfirm '%s'", pkg_path);
    return run_host(cmd);
}

int build_and_install(const char *pkgname, const char *build_dir, int build_network) {
    char *pkg = build_pkg(pkgname, build_dir, build_network);
    if (!pkg) return 1;
    int rc = pacman_install(pkg);
    free(pkg);
    return rc;
}
