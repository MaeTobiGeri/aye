#include "proc.h"

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * Why this exists: system() forces SIGINT/SIGQUIT to SIG_IGN in the parent
 * while the child runs, so pressing Ctrl-C killed one command and aye
 * happily marched on to the next (next dep, next build phase) -- "only stops
 * parts". It also layered an extra `sh -c` between aye and interactive tools.
 *
 * Here aye keeps default SIGINT handling. Ctrl-C reaches the whole
 * foreground process group: the child dies AND aye records the interrupt,
 * so the caller aborts the entire run. Children share aye's real
 * stdin/stdout/stderr, so sudo can read the password off the controlling
 * terminal normally.
 */

static volatile sig_atomic_t g_interrupted = 0;

static void on_sigint(int sig)
{
    (void)sig;
    g_interrupted = 1;
}

int proc_interrupted(void)
{
    return g_interrupted;
}

static void install_handler_once(void)
{
    static int done = 0;
    if (done) return;
    done = 1;

    struct sigaction sa = {0};
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* no SA_RESTART: let waitpid return EINTR */
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGQUIT, &sa, NULL);
}

static int spawn(char *const argv[])
{
    install_handler_once();
    fflush(stdout);
    fflush(stderr);

    pid_t pid = fork();
    if (pid < 0)
    {
        perror("aye: fork");
        return -1;
    }
    if (pid == 0)
    {
        /* reset to SIG_DFL so Ctrl-C kills the child, not just notifies us */
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        execvp(argv[0], argv);
        fprintf(stderr, "aye: exec %s: %s\n", argv[0], strerror(errno));
        _exit(127);
    }

    int status;
    for (;;)
    {
        pid_t w = waitpid(pid, &status, 0);
        if (w == pid) break;
        if (w < 0 && errno == EINTR)
        {
            /* Ctrl-C hit us too; keep waiting for the child to actually
             * exit. */
            continue;
        }
        if (w < 0)
        {
            perror("aye: waitpid");
            return -1;
        }
    }

    if (WIFSIGNALED(status))
    {
        int s = WTERMSIG(status);
        if (s == SIGINT || s == SIGQUIT)
        {
            g_interrupted = 1;
            return 130;
        }
        return 128 + s;
    }
    if (WIFEXITED(status))
    {
        /* An interrupted shell pipeline often exits 130 rather than dying
         * by signal; treat that as an interrupt too so the run aborts. */
        int rc = WEXITSTATUS(status);
        if (rc == 130 && g_interrupted) return 130;
        return rc;
    }
    return -1;
}

int exec_argv(char *const argv[])
{
    return spawn(argv);
}

int exec_sh(const char *cmd)
{
    char *const argv[] = {"sh", "-c", (char *)cmd, NULL};
    return spawn(argv);
}

int want_color(void)
{
    static int c = -1;
    if (c < 0)
    {
        const char *nc = getenv("NO_COLOR");
        c = isatty(fileno(stdout)) && !(nc && *nc);
    }
    return c;
}

void ay_msg(const char *fmt, ...)
{
    fputs(want_color() ? "\033[1;34m::\033[0m " : ":: ", stdout);
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
    fflush(stdout);
}
