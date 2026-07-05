#pragma once

/*
 * Sane, safe defaults, in C.
 * This is the hardcoded default layer. A Lua override layer (later) will read
 * into the same values; nothing here should require a config file to exist.
 */

/* Where AUR packages are cloned and built. */
#define AYE_BUILD_DIR "/tmp/aye-build"

/* Default network posture for the build phase: 0 = no network (the safe
 * default from the docs). Per-package whitelisting flips this to 1. */
#define AYE_DEFAULT_BUILD_NETWORK 0

#define AYE_MAX_DEPS 64
