#pragma once

/*
 * Build a package fully inside the sandbox and install the finished artifact.
 *
 *   build_network : 0 = build phase runs with no network (safe default),
 *                   1 = per-package whitelist, network allowed during build.
 *
 * The source-fetch phase always has network (sources must be downloaded), but
 * the build phase honors build_network. makepkg never runs on the host; only
 * the finished .pkg.tar artifact is copied over and installed.
 */
int build_and_install(const char *pkgname, const char *build_dir, int build_network);
char *build_pkg(const char *pkgname, const char *build_dir, int build_network);
int pacman_install(const char *pkg_path);
