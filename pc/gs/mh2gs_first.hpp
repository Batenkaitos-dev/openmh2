/*
 * The first start's shaders: the pipeline hashes (Granite's, of paraLLEl-GS's own variants: a program with its specialization
 * constants and state) that the title, the menus, character creation and the first minute of the town draw with, at every
 * super-sampling rate and with the double-resolution picture on and off. On a start with no pipeline cache file they are
 * compiled first (patch 0008, GSOptions::precompile_first) and the host waits for them before its first picture.
 * Renderer configuration only: no data of the game. Made by development runs with the precompile off (PGS_SKIP_COMPILATION_TASKS=1)
 * and the driver's own shader cache off, from their "Stalled compile" lines (every compile there takes more than 5 ms): the
 * compute pipelines of 10 runs (ssaa 1, 2, 4, 8 and 16, each with the double-resolution picture off and on), 55 hashes.
 */
#pragma once
#include <stdint.h>

static const uint64_t mh2gs_first_set[] = {
    0x03b4d2bbdf1d9483ull,
    0x06c10f55a71473e2ull,
    0x06c47555a717570bull,
    0x08534114de807a6eull,
    0x0856a714de835d97ull,
    0x0f672455abf98f64ull,
    0x0f6a8a55abfc728dull,
    0x0fe3b06dd6f5f204ull,
    0x10f95614e36595f0ull,
    0x10fcbc14e3687919ull,
    0x161711af39f1e768ull,
    0x1994f4b04854d8ceull,
    0x1c0a5a0c08cb3411ull,
    0x23c4cea2dc7c5ed0ull,
    0x29d28b6de5a264c7ull,
    0x2b9d8f13a065cfa0ull,
    0x366a967e82305cbdull,
    0x3f303f2e6e000984ull,
    0x4467feef0edb1adfull,
    0x46ea6d7c30d79d98ull,
    0x5029ed66ce63b298ull,
    0x56196c9be1a381f4ull,
    0x56d07bae449465e0ull,
    0x570b43890b986d8full,
    0x5ea7b99be674aabdull,
    0x61f0efb015db01d3ull,
    0x67439a9beb50d91eull,
    0x6850992ca4210568ull,
    0x6a03d3fccab7c2bbull,
    0x6df0f545ba205ef9ull,
    0x7008479bf05034b7ull,
    0x7463dfd379df2855ull,
    0x7c19527d0e9df59dull,
    0x83bf54ec835664c5ull,
    0x959d84147e61df64ull,
    0xa2362149854e100eull,
    0xb0b1f193611f4fbfull,
    0xb0fd48e41c3af10full,
    0xb7109780b562b0feull,
    0xbde2958e94dd6254ull,
    0xc24cd8e426080b3cull,
    0xc2503ee4260aee65ull,
    0xd04d285b82834e4bull,
    0xd9db748a0f653dbeull,
    0xdcc27eb93581c0e0ull,
    0xdcd4bd7ec4516adeull,
    0xdcd8237ec4544e07ull,
    0xdda8293c672f555aull,
    0xe57ad27ec9368660ull,
    0xe57e387ec9396989ull,
    0xe85d04b898980254ull,
    0xf5e7416dc83df9a9ull,
    0xf6bddffe80dff323ull,
    0xf8b4e0d3afef2fe3ull,
    0xfe83226dcd1a680aull,
};
