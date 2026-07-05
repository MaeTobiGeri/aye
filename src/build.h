#pragma once

/*
 * Build inside the sandbox; install the finished artifact.
 *
 *   build_network : 0 = build phase offline (default), 1 = per-package
 *                   whitelist.
 *
 * Source fetch always has network; makepkg never runs on the host.
 */

char *build_pkg(const char *pkgname, const char *build_dir, int build_network);

int pacman_install(const char *pkg_path);

int build_and_install(const char *pkgname, const char *build_dir, int build_network);
