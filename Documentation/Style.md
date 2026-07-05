# aye -- C Style Guide

This document defines the coding style used throughout `aye`. Every file in
`src/` conforms to it, and the project's `.clang-format` enforces it
mechanically -- run `clang-format -i src/*.c src/*.h` before committing and
the formatter will canonicalize the layout. The rules below exist so a
stranger (or future-you) reading any file never has to guess a convention,
because the same one applies everywhere.

---

## 1. Braces -- Allman

The opening brace of every function, `typedef struct`/`enum`, and control
statement (`if` / `else` / `for` / `while` / `switch` / `do`) sits on its own
line, aligned with the statement above it. `else` starts on its own line,
never `} else {`.

```c
static int do_thing(int x)
{
    if (x > 0)
    {
        return x;
    }
    else
    {
        return -x;
    }
}
```

Bodies with more than one statement always get braces. A single short guard
-- an early `return`, `break`, or `continue` -- may sit on the same line as
the keyword, with no braces:

```c
if (!p) return NULL;
if (exec_sh(cmd) == 0) return 1;
```

Anything heavier than a one-statement guard gets braced and broken across
lines.

## 2. Indentation and whitespace

- **4 spaces, no tabs**, everywhere.
- No trailing whitespace on any line.
- Statements inside a block indent one level (4 spaces) from the opening
  brace.
- Line continuations (split function signatures, long calls) align to the
  first argument after the opening paren:
  ```c
  if (sandbox_run(pkg_dir,
                  "makepkg -o -d --noconfirm --noprogressbar 2>&1", 1) != 0)
  ```
- One blank line between functions and to separate logical sections within
  a function. No more than two blank lines in a row.

## 3. Naming

- **Variables and functions:** `snake_case`.
- **Types (struct / enum / typedef):** `PascalCase` ending in a noun
  describing what the type represents: `AurPkg`, `Buf`.
- **Macros and constants:** `UPPER_CASE` (`AYE_BUILD_DIR`, `MAX_VIS`).
- **File-scope helpers** that aren't part of a module's public API are
  `static`. Headers only declare what other modules need to call.
- Pointer asterisks bind to the **name**, not the type:
  ```c
  char *p;          /* good */
  char* p;          /* wrong */
  ```

## 4. Conditions and truthiness

- **Pointers in a boolean context are bare:**
  ```c
  if (!p) return NULL;
  if (pkgs) { ... }
  ```
- **Integers and return codes use explicit comparison:**
  ```c
  if (n == 0) ...
  if (exec_sh(cmd) == 0) ...
  if (rc != CURLE_OK) ...
  ```
- The `strcmp` family returns 0 on equality -- always compare against 0:
  ```c
  if (strcmp(a, b) == 0)   /* good */
  if (!strcmp(a, b))       /* discouraged -- relies on a non-obvious 0 */
  ```

## 5. Includes

Order, top to bottom, in three groups separated by blank lines:

1. **The matching own header** (`foo.h` in `foo.c`), first -- clang-format's
   `MainIncludeRegexp` puts it there automatically. Files without a matching
   header (e.g., `main.c`) start directly with group 2.
2. **Other project headers** (`"..."`), alphabetized.
3. **System headers** (`<...>`), alphabetized by full path, so
   `<sys/wait.h>` sorts after `<string.h>`.
4. **Third-party headers** (`<curl/...>`), their own block, alphabetized.

Example from `aur.c`:

```c
#include "aur.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>
```

All headers use `#pragma once` instead of include guards.

## 6. Comments

- **`/* ... */` for everything.** `//` line comments are not used in this
  codebase.
- Comments explain **why**, not what. The code already says what.
- Block comments above non-trivial functions state the contract or the
  reasoning behind the design. Trivial functions need no comment.

## 7. Functions

- Return type and `static` on the same line as the function name; the
  opening brace on the next line:
  ```c
  static int pacman_has(const char *name)
  {
      ...
  }
  ```
- Keep functions short and single-purpose.
- Prefer small static helpers (`strip_version`, `str_in_list`,
  `copy_bounded`) over copy-pasted blocks. Three near-identical loops in
  three callers become one helper in one place.

## 8. Types and memory

- Use `size_t` for sizes and lengths, never `int`.
- Use explicit-width types (`uint32_t`, etc.) when the width matters.
- Avoid casts unless crossing a real interface boundary. The exec-argv
  literal cast `(char *)cmd` -- a string literal stored in a `char *const`
  array -- is a legitimate cast; "being clever" elsewhere is not.
- Initialize structs with `{ 0 }` (spaced braces), not `{0}`.
- Every `malloc` / `realloc` / `strdup` result is checked. On `realloc`,
  assign to a temporary so the original is preserved on failure:
  ```c
  char *nd = realloc(buf, newsize);
  if (!nd)
  {
      return -1;   /* buf is still valid; caller frees it */
  }
  buf = nd;
  ```
- Prefer returning a status code over crashing. `NULL` / `-1` signal
  failure where the API already does.
- Every dynamic array/strings owned by a struct gets a dedicated `*_free`
  function. The caller frees what the callee allocated; the callee frees
  what it allocated and no longer owns.

## 9. Output and user-facing messages

- All user-facing progress output goes through `ay_msg()` (proc.h): the
  `:: ` prefix is rendered bold blue on a tty, plain otherwise, and
  `NO_COLOR` is respected.
- Error diagnostics go to `stderr` with the `aye: ` prefix, via plain
  `fprintf(stderr, ...)`. Regular `printf` is only for non-prompt data
  (search results, the install-order list).
- Never print the raw shell command a step runs; print a friendly label
  ("Cloning %s from AUR...", "Installing built package...") and let the
  child's own output speak for itself. Errors point at the failure, not
  the plumbing.

## 10. Builds and self-checks

- The project builds clean with `-Wall -Wextra -O2`; warnings are bugs.
- `make check` (the sandbox selftest) must pass -- any change to
  `sandbox.c` runs it before commit.
- Non-trivial logic gets one runnable self-check (an
  `#ifdef SANDBOX_SELFTEST` `main()`, or a single small `test_*.c`), no
  framework. Small, fails loud if the logic breaks.

## 11. How to enforce

- **Before committing**, run:
  ```sh
  clang-format -i src/*.c src/*.h
  make && make check
  ```
  The `.clang-format` file at the repo root defines every layout rule in
  this document in machine-checkable form. If the formatter's output and
  this document ever disagree, the formatter wins (and this document needs
  updating).
- If a rule genuinely doesn't fit a piece of code, change the rule here
  and in `.clang-format`, not just in the code.
