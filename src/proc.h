#pragma once

/*
 * Run a program directly (no shell) sharing aye's terminal, so interactive
 * children like sudo can read a password and Ctrl-C behaves sanely.
 *
 * exec_argv : NULL-terminated argv, argv[0] is looked up on PATH.
 * exec_sh   : run `sh -c cmd` (for pipelines that genuinely need a shell).
 *
 * Return value:
 *    >= 0  child's exit status (0 = success)
 *    -1    could not spawn
 *   130    child was interrupted (Ctrl-C) -> caller should abort the whole run
 */
int exec_argv(char *const argv[]);
int exec_sh(const char *cmd);

/* True once the user has pressed Ctrl-C. Long loops should check this and stop. */
int proc_interrupted(void);
