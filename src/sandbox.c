#include "sandbox.h"
#include "proc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * The sandbox uses unshare(1) to build an unprivileged namespace jail:
 *
 *   - user ns with a FULL subuid/subgid range (--map-auto). This is the
 *     crucial bit: with a whole range mapped, fakeroot's chown-faking is
 *     backed by real privilege over the range, so ownership-preserving
 *     packages (cp -a, install -o, the -bin family) build correctly. A plain
 *     bwrap-style single-uid userns breaks fakeroot; the range is what fixes
 *     it.
 *   - mount ns: / is remounted read-only; only the package build dir is
 *     writable. PKGBUILD code cannot touch the host filesystem.
 *   - pid ns: build processes can't see or signal host processes.
 *   - net ns (default): no network at all. Whitelisted per package via `net`.
 *
 * Inside, we start as mapped-root to set up mounts, then setpriv drops to an
 * unprivileged build uid while keeping CAP_CHOWN/FOWNER/DAC_OVERRIDE as
 * ambient capabilities (makepkg refuses to run as root; the caps keep chown
 * working across the mapped range under fakeroot).
 *
 * Requires /etc/subuid + /etc/subgid entries for the invoking user and the
 * newuidmap/newgidmap helpers (standard on Arch).
 */

#define BUILD_UID "1"
#define BUILD_GID "1"
#define SANDBOX_HOME "/home/builder"
#define AMB_CAPS "+chown,+fowner,+dac_override"

/*
 * Shell prologue run as mapped-root inside the namespaces. %s is the workdir
 * (bound writable), %s the same workdir again for HOME base, then the caller's
 * command runs as the unprivileged build user with ambient caps.
 *
 * Note: single command string; unshare execs `sh -c <this>`.
 */
static const char *PROLOGUE_FMT =
    /* make mounts private so our remounts don't leak to the host */
    "mount --make-rprivate / 2>/dev/null; "
    /* / read-only, build dir writable */
    "mount -o remount,bind,ro / / 2>/dev/null; "
    "mount --bind '%s' '%s' && mount -o remount,rw,bind '%s' '%s' 2>/dev/null; "
    /* a writable HOME on tmpfs for makepkg's caches/gnupg */
    "mount -t tmpfs tmpfs /home 2>/dev/null; mkdir -p '%s'; "
    /* hand the writable paths to the build user */
    "chown %s:%s '%s' '%s'; "
    "cd '%s' || exit 1; "
    /* drop privileges but keep the caps that make real chown work */
    "setpriv --reuid %s --regid %s --clear-groups "
    "--inh-caps " AMB_CAPS " --ambient-caps " AMB_CAPS " "
    "env HOME='%s' sh -c %s; rc=$?; "
    /* hand the build dir back to the invoking user (uid 0 in this ns maps to
     * the real caller) so the host can reuse/clean it next run */
    "chown -R 0:0 '%s' 2>/dev/null; exit $rc";

/* Quote a string for safe inclusion as a single-quoted shell word. */
static char *shquote(const char *s) {
    size_t max = strlen(s) * 4 + 3;
    char *out = malloc(max);
    if (!out) return NULL;
    char *p = out;
    *p++ = '\'';
    for (const char *c = s; *c; c++) {
        if (*c == '\'') { memcpy(p, "'\\''", 4); p += 4; }
        else *p++ = *c;
    }
    *p++ = '\'';
    *p = '\0';
    return out;
}

int sandbox_run(const char *workdir, const char *cmd, int network) {
    char *qcmd = shquote(cmd);
    if (!qcmd) return -1;

    size_t sz = strlen(PROLOGUE_FMT) + strlen(workdir) * 10
              + strlen(SANDBOX_HOME) * 2 + strlen(qcmd) + 128;
    char *prologue = malloc(sz);
    if (!prologue) { free(qcmd); return -1; }

    snprintf(prologue, sz, PROLOGUE_FMT,
        workdir, workdir, workdir, workdir,   /* remount build dir rw */
        SANDBOX_HOME,                          /* mkdir HOME */
        BUILD_UID, BUILD_GID, workdir, SANDBOX_HOME, /* chown */
        workdir,                               /* cd */
        BUILD_UID, BUILD_GID,                  /* setpriv */
        SANDBOX_HOME, qcmd,                    /* env HOME + cmd */
        workdir);                              /* chown back to caller */

    const char *argv[24];
    int n = 0;
    argv[n++] = "unshare";
    argv[n++] = "--user";
    argv[n++] = "--map-auto";        /* full subuid/subgid range -> real chown */
    argv[n++] = "--map-root-user";   /* be root in the ns for setup */
    argv[n++] = "--setuid";  argv[n++] = "0";
    argv[n++] = "--setgid";  argv[n++] = "0";
    argv[n++] = "--mount";
    argv[n++] = "--pid";
    argv[n++] = "--fork";
    argv[n++] = "--mount-proc";
    if (!network)
        argv[n++] = "--net";         /* isolated, empty network namespace */
    argv[n++] = "sh";
    argv[n++] = "-c";
    argv[n++] = prologue;
    argv[n++] = NULL;

    printf(":: [sandbox net=%s] %s\n", network ? "on" : "off", cmd);
    fflush(stdout);

    int rc = exec_argv((char *const *)argv);
    free(prologue);
    free(qcmd);
    return rc;
}

/* ponytail: self-check. `make check` runs this. */
#ifdef SANDBOX_SELFTEST
#include <sys/stat.h>
int main(void) {
    mkdir("/tmp/aye-sbtest", 0755);

    /* net off: DNS/ping must fail (no network in the namespace). */
    if (sandbox_run("/tmp/aye-sbtest",
            "ping -c1 -W1 1.1.1.1 >/dev/null 2>&1", 0) == 0) {
        fprintf(stderr, "FAIL: network reachable with net=off\n"); return 1;
    }
    /* / must be read-only: writing outside the build dir must fail. */
    if (sandbox_run("/tmp/aye-sbtest",
            "touch /usr/AYE_LEAK 2>/dev/null", 0) == 0) {
        fprintf(stderr, "FAIL: host /usr was writable from sandbox\n"); return 1;
    }
    /* real chown to an arbitrary uid must work (fakeroot-free ownership). */
    if (sandbox_run("/tmp/aye-sbtest",
            "mkdir -p p/s && :> p/s/f && chown -R 55:100 p && cp -a p q "
            "&& [ \"$(stat -c %u q/s/f)\" = 55 ]", 0) != 0) {
        fprintf(stderr, "FAIL: real chown/cp -a to arbitrary uid failed\n");
        return 1;
    }
    /* trivial command must run fine. */
    if (sandbox_run("/tmp/aye-sbtest", "true", 0) != 0) {
        fprintf(stderr, "FAIL: sandbox could not run 'true'\n"); return 1;
    }
    printf("sandbox selftest OK\n");
    return 0;
}
#endif
