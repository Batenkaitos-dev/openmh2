/* Texture packs in our own renderer (mh2hw.cpp): the names, the files and their loading. Part of the port (CC0 1.0).
 *
 * A texture's name is the one today's renderer gives it (pc/gs/mh2tex.hpp): its format, its size, a hash of its texels as the game has them and one of its palette, so a pack works in
 * both. The folders, the files and the preload are that code's own text (mh2tex_shared.inc). Ours are the key, which the decoder makes when it meets a texture for the first time (it keeps no texture
 * that the game drew itself), and what the card gets (mh2hw.cpp, take_textures). */
#ifndef MH2HW_PACKS_HPP
#define MH2HW_PACKS_HPP

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#define STBI_WINDOWS_UTF8
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2
#endif
#include <psapi.h>
#else
#include <cerrno>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#include "../gs/third_party/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#ifdef _WIN32
#define STBIW_WINDOWS_UTF8
#endif
#include "../gs/third_party/stb/stb_image_write.h"

namespace mh2hw_packs
{
#define MH2TEX_TAKE_FILES
#include "../gs/mh2tex_shared.inc"
#define MH2TEX_TAKE_NAMES
#include "../gs/mh2tex_shared.inc"
#define MH2TEX_TAKE_PACKFILE
#include "../gs/mh2tex_shared.inc"

struct Options
{
    std::vector<std::string> pack_dirs;
    uint32_t cache_mb = 1024, threads = 0;
    bool preload = true;
    void (*progress)(uint32_t done, uint32_t total, void *user) = nullptr;
    void *progress_user = nullptr;
    void (*log)(const char *line, void *user) = nullptr;
    void *log_user = nullptr;
};
struct Counts { uint64_t pack_files = 0, pack_misnamed = 0, preloaded = 0, preload_left_out = 0, preload_failed = 0, preload_bytes = 0, preload_ns = 0, bad = 0; };

/* The packs in use. All of it but the loading is the renderer's thread's. */
struct Packs
{
    Options opt;
    Counts c;
    std::unordered_map<std::string, std::unique_ptr<PackFile>> files;
    std::mutex load_mutex;
    std::condition_variable load_cv;
    std::deque<PackFile *> load_queue;
    bool load_stop = false;
    std::vector<std::thread> load_threads;
    std::vector<PackFile *> order;
    std::atomic<uint64_t> loaded_bytes{0};
    uint64_t budget_bytes = 0, use_clock = 0;

    void log(const char *fmt, ...)
    {
        char buf[600];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        if (opt.log)
            opt.log(buf, opt.log_user);
        else
            fprintf(stderr, "%s\n", buf);
    }
#define MH2TEX_TAKE_INDEX
#include "../gs/mh2tex_shared.inc"

    /* reads the folders and the files; false: there is nothing in them */
    bool open()
    {
        Packs &m = *this;
        m.index_packs();
        if (m.files.empty())
            return false;
#define MH2TEX_TAKE_START
#include "../gs/mh2tex_shared.inc"
        return true;
    }
    ~Packs()
    {
        {
            std::lock_guard<std::mutex> l(load_mutex);
            load_stop = true;
        }
        load_cv.notify_all();
        for (auto &t : load_threads)
            t.join();
    }
    /* The file for a texture, by its whole name or by the one without its palette, or null; it is asked for when it is not in memory yet. */
    PackFile *file_for(const std::string &exact, const std::string &base)
    {
        PackFile *f = find_file(exact);
        if (!f)
            f = find_file(base);
        if (f)
            want(f);
        return f;
    }
    void want(PackFile *f)
    {
        f->last_use = ++use_clock;
        if (f->state.load(std::memory_order_acquire) == UNLOADED)
            queue_load(f);
    }
    /* Whether a file that was read can stand for a texture of w x h texels. Once said in the log when not. */
    bool fits(PackFile *f, uint32_t w, uint32_t h, uint32_t most, bool bc7_ok)
    {
        const char *why = f->state.load(std::memory_order_acquire) == FAILED ? f->error.c_str()
                          : !f->w || f->w % w || f->h % h || f->w / w != f->h / h ? "its size is no whole multiple of the texture's (1x, 2x, 4x ...)"
                          : f->w > most || f->h > most ? "it is larger than the graphics card takes"
                          : f->bc7 && !bc7_ok ? "this graphics card does not sample BC7" : nullptr;
        if (why && !f->failure_logged)
        {
            f->failure_logged = true;
            c.bad++;
            log("texture pack: %s (%ux%u, for a texture of %ux%u): %s; the original is drawn", f->path.c_str(), f->w, f->h, w, h, why);
        }
        return !why;
    }
};

/* The game's textures written to files (the setting texture_dump), one PNG a texture under the name a pack gives it, by a thread. A file that is there is left alone. */
struct Dump
{
    struct Job { std::string path; uint32_t w, h; std::vector<uint32_t> px; };
    std::string dir;
    uint32_t limit = 20000;
    std::unordered_map<std::string, bool> known;
    std::mutex mu;
    std::condition_variable cv;
    std::deque<Job> queue;
    bool stop = false;
    std::atomic<uint64_t> written{0}, there{0}, failed{0};
    std::thread th;

    Dump(const char *d, uint32_t most) : dir(d), limit(most ? most : 20000)
    {
        make_dirs(dir);
        th = std::thread([this] { work(); });
    }
    ~Dump()
    {
        {
            std::lock_guard<std::mutex> l(mu);
            stop = true;
        }
        cv.notify_all();
        th.join();       /* what waits is written first */
    }
    void add(const std::string &name, uint32_t w, uint32_t h, const uint32_t *px)
    {
        if (known.size() >= limit || !known.emplace(name, true).second)
            return;
        {
            std::lock_guard<std::mutex> l(mu);
            queue.push_back({dir + "/" + name + ".png", w, h, std::vector<uint32_t>(px, px + size_t(w) * h)});
        }
        cv.notify_one();
    }
    void work()
    {
        for (;;)
        {
            Job j;
            {
                std::unique_lock<std::mutex> l(mu);
                cv.wait(l, [this] { return stop || !queue.empty(); });
                if (queue.empty())
                    return;
                j = std::move(queue.front());
                queue.pop_front();
            }
            if (file_exists(j.path))
            {
                there++;
                continue;
            }
            for (uint32_t &p : j.px)
                p = (p & 0xFFFFFF) | uint32_t(alpha_to_png(p >> 24)) << 24;
            const std::string tmp = j.path + ".tmp";
            if (stbi_write_png(tmp.c_str(), int(j.w), int(j.h), 4, j.px.data(), int(j.w * 4)) && rename_file(tmp, j.path))
                written++;
            else
            {
                remove_file(tmp);
                failed++;
            }
        }
    }
};

/* a texture's two names: with its palette, and without it (mh2tex.cpp, make_key) */
struct Name { std::string exact, base; };
inline Name name_of(uint32_t psm, uint32_t w, uint32_t h, const std::vector<uint32_t> &texels, uint32_t texa, const uint32_t *palette, uint32_t colours)
{
    const char *const tag = psm == 0x00 ? "C32" : psm == 0x01 ? "C24" : psm == 0x13 ? "T8" : psm == 0x14 ? "T4" : "C16";
    char buf[96];
    snprintf(buf, sizeof(buf), "%s_%ux%u_%016llx", tag, w, h, (unsigned long long)hash_words(texels.data(), texels.size(), mix(mix(psm, w), mix(h, texa))));
    Name n;
    n.base = n.exact = buf;
    if (colours)
    {
        snprintf(buf, sizeof(buf), "_%016llx", (unsigned long long)hash_words(palette, colours, 0xC1075EED));
        n.exact += buf;
    }
    return n;
}
}
#endif
