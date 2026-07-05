#pragma once

/*
 * Run a program sharing aye's terminal, so interactive children like sudo
 * can read a password and Ctrl-C behaves sanely.
 *
 *   exec_argv : NULL-terminated argv, argv[0] looked up on PATH.
 *   exec_sh   : run `sh -c cmd`.
 *
 * Returns: >= 0 child's exit status (0 = success), -1 spawn failure, 130 =
 * interrupted (Ctrl-C) -> caller should abort the whole run.
 */
int exec_argv(char *const argv[]);
int exec_sh(const char *cmd);

/* True after Ctrl-C; long loops should check and stop. */
int proc_interrupted(void);

/*
 * Output helpers for a consistent prompt style. ay_msg prints ":: <fmt>\n",
 * coloring ":: " bold blue on a tty (unless NO_COLOR is set).
 */
int want_color(void);
void ay_msg(const char *fmt, ...);
