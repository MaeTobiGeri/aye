#pragma once

/*
 * Run a shell command inside an unshare(1)-based namespace sandbox.
 *
 *   workdir  : host directory the command needs read/write access to
 *              (bind-mounted at the same path inside the sandbox, becomes
 *              cwd).
 *   cmd      : shell command line executed with `sh -c` inside the sandbox.
 *   network  : 0 = no network at all (own empty net namespace),
 *              1 = share the host network (per-package whitelist).
 *
 * Returns the command's exit status (0 = success), or -1 if the sandbox
 * itself could not be launched.
 */
int sandbox_run(const char *workdir, const char *cmd, int network);
