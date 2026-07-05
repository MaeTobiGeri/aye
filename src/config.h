#pragma once

/* Hardcoded defaults -- lowest layer; no config file needed. */

#define AYE_BUILD_DIR "/tmp/aye-build"

/* 0 = build offline (default); --net flips to 1. */
#define AYE_DEFAULT_BUILD_NETWORK 0

/* One slot per AUR package (not per dep). */
#define AYE_MAX_DEPS 64
