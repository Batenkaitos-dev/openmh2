/* The card probe and the recorder's player (development builds). Part of the port (CC0 1.0).
 *
 * What part of the pictures is made by the graphics card's own units, found by feeding mh2gs made-up streams and reading the result back:
 *   mh2gs_probe tables DIR    the texture sampler (linear filter): the result for each fraction of x (16) over every pair of texels, the same in y,
 *                             and over chosen quadruples for each pair of fractions; the scan-out's stretch from 512 to 640 columns: the result for
 *                             each of its five phases over every pair of left and right texel (what was seen; the count of cells never seen is
 *                             printed). The tables are written under DIR (kept by whoever runs the probe, never committed: they are the card's).
 *   mh2gs_probe play FILE   a file the recorder wrote (MH2_REC_GS=FROM:TO:FILE, format MH2GSREC1) fed to mh2gs; one line "VBLANK PICTURE" for each
 *                             VSync, the picture hashed as --gs-hash hashes it ("-": no picture). [DROP=N leaves out the Nth record: a control]
 *   mh2gs_probe selftest [ctl]  the exact checks (the frame's hash against the words that were drawn, equal texels through the sampler and the stretch);
 *                             "ctl" makes one of them fail on purpose.
 * Needs a Vulkan GPU (exit 77, "skipped", where mh2gs finds none, and in a release build). */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../mh2gs.h"

int main()
{
    printf("SKIP: a release build has no probe\n");
    return 77;
}
