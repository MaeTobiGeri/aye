#pragma once

/*
 * Topologically ordered AUR install list for `pkgname`. `order` is filled
 * with strings the caller frees individually; returns the count, or 0 on
 * failure. Deps already provided by pacman, or already in the order, are
 * skipped. AUR deps come before the package itself, so a left-to-right
 * iteration is a valid install order.
 */
int resolve_deps(const char *pkgname, char **order, int max_out);
