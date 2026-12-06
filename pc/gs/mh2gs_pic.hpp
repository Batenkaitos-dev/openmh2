/* The vertex worker's buffers (vsync_rf and vsync_single in mh2gs.cpp). Part of the port (CC0 1.0).
 *
 * For the in-between pictures of a step that the GS thread does not make itself, the vertex worker writes the step's data at each
 * picture's alpha into a buffer of its own, one a picture. A buffer is read only through mh2gs_pic: it refuses a step the worker was not
 * started for (its buffers then hold an earlier step's data, or none) and a picture past the step's buffers, and it waits for the worker
 * to finish the picture before it hands the buffer out. A release that read a buffer without the wait drew an earlier step's bytes, and
 * read past the end of a shorter one (the fault of 1.1.0 to 1.1.3, mended in mh2gs_feed.hpp). Keep every read of the buffers here, in both
 * builds, so that tests/mh2gs_pic_test.cpp sees the rule. */
#ifndef MH2GS_PIC_HPP
#define MH2GS_PIC_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

/* W has made_for(step), true when the worker's batch is the one started for that step, and wait(k), which returns once picture k is
 * made. STEP is the caller's step number (Mid::nvs); the batch carries the one it was started with. nullptr: refused. */
template <class W>
static inline const std::vector<uint8_t> *mh2gs_pic(W &worker, const std::vector<std::vector<uint8_t>> &bufs, uint64_t step, size_t k)
{
    if (k >= bufs.size() || !worker.made_for(step))
        return nullptr;
    worker.wait(k);
    return &bufs[k];
}

#endif
