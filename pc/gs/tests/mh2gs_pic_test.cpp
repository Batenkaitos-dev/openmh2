/* The vertex worker's buffers read only through mh2gs_pic (pc/gs/mh2gs_pic.hpp), without a GPU: a stand-in worker that
 * says which step its batch is for and records the waits. Part of the port (CC0 1.0).
 *
 *   mh2gs_pic_test [control]
 *
 * Without an argument every case must come out right. With `control` the cases are run against the read as it was before the accessor
 * (the buffer taken directly, with no check of the step and no wait): its checks must then fail, which shows that the test can fail.
 * Exit status 0 when it came out as it must. */
#include <cstdio>

#include "../mh2gs_pic.hpp"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

struct FakeWorker
{
    bool started = false;
    uint64_t step = 0;
    int waited = -1;   /* the last picture waited for */
    bool made_for(uint64_t s) const { return started && s == step; }
    void wait(size_t k) { waited = (int)k; }
};

/* The old read, kept for the control only: the buffer, with no check and no wait. */
static const std::vector<uint8_t> *old_pic(FakeWorker &w, const std::vector<std::vector<uint8_t>> &bufs, uint64_t step, size_t k)
{
    (void)w;
    (void)step;
    return k < bufs.size() ? &bufs[k] : nullptr;
}

template <class R> static void cases(R read)
{
    std::vector<std::vector<uint8_t>> bufs(4, std::vector<uint8_t>(16, 0));
    FakeWorker w;
    /* a step the worker was never started for: refused, and nothing waited for */
    CHECK(read(w, bufs, 7, 1) == nullptr);
    CHECK(w.waited == -1);
    /* the worker started for step 7: picture 2 of step 7 is handed out after its wait */
    w.started = true;
    w.step = 7;
    const std::vector<uint8_t> *p = read(w, bufs, 7, 2);
    CHECK(p == &bufs[2]);
    CHECK(w.waited == 2);
    /* step 8 reads before the worker is started for it: the buffers are step 7's, refused */
    w.waited = -1;
    CHECK(read(w, bufs, 8, 1) == nullptr);
    CHECK(w.waited == -1);
    /* an earlier step's number against the worker's batch of step 8: refused */
    w.step = 8;
    CHECK(read(w, bufs, 7, 1) == nullptr);
    /* a picture past the step's buffers: refused */
    CHECK(read(w, bufs, 8, 4) == nullptr);
}

int main(int argc, char **argv)
{
    const bool control = argc > 1;
    const char *form = "release";
    if (control)
        cases(old_pic);
    else
        cases([](FakeWorker &w, const std::vector<std::vector<uint8_t>> &b, uint64_t s, size_t k) { return mh2gs_pic(w, b, s, k); });
    if (control) {
        printf("mh2gs_pic_test (%s build) control: %d checks failed (must be more than 0)\n", form, failures);
        return failures > 0 ? 0 : 1;
    }
    printf("mh2gs_pic_test (%s build): %d checks failed\n", form, failures);
    return failures == 0 ? 0 : 1;
}
