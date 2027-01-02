/* What this renderer (mh2tex.cpp) and a development build's second one both do for texture packs, once. Part of the port (CC0 1.0).
 *
 * Text, not a header: each part is taken in where it stood in mh2tex.cpp, named by a macro, so that the released library is byte for byte what it was. The names it uses are the taker's:
 *   FILES      the system's and the library's headers; files by UTF-8 paths, the machine's free memory, the clock, the hashes of a key
 *   NAMES      a PNG's alpha and the GS's; is this a key's name
 *   PACKFILE   a file of a pack, and a DDS file's header (FILES)
 *   INDEX      inside a struct with opt (pack_dirs, threads, progress, progress_user), c (pack_files, pack_misnamed, preload...), files, order, loaded_bytes, budget_bytes, load_mutex, load_cv,
 *              load_queue, load_stop and log(): the packs' folders read, a file decoded, the preload, the queue for the threads, a file found by its name
 *   START      m (that struct): the budget, the preload and the threads */

#ifdef MH2TEX_TAKE_FILES
#undef MH2TEX_TAKE_FILES
#ifdef _WIN32
std::wstring wide(const std::string &s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1)
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
std::string narrow(const wchar_t *w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
#endif

bool file_exists(const std::string &p)
{
#ifdef _WIN32
    return GetFileAttributesW(wide(p).c_str()) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    return stat(p.c_str(), &st) == 0;
#endif
}

bool make_dir(const std::string &p)
{
#ifdef _WIN32
    return CreateDirectoryW(wide(p).c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
#else
    return mkdir(p.c_str(), 0777) == 0 || errno == EEXIST;
#endif
}

/* Makes every folder of the path that is missing. The parts that cannot be made (a drive, a network share's name)
 * are not an error if the whole path is there in the end. */
bool make_dirs(const std::string &p)
{
    for (size_t i = 1; i <= p.size(); i++)
        if (i == p.size() || p[i] == '/' || p[i] == '\\')
        {
            std::string part = p.substr(0, i);
            if (part.size() > 1 && part.back() != ':' && !file_exists(part))
                make_dir(part);
        }
    return file_exists(p);
}

bool rename_file(const std::string &from, const std::string &to)
{
#ifdef _WIN32
    return MoveFileExW(wide(from).c_str(), wide(to).c_str(), 0) != 0;
#else
    return rename(from.c_str(), to.c_str()) == 0;
#endif
}

void remove_file(const std::string &p)
{
#ifdef _WIN32
    DeleteFileW(wide(p).c_str());
#else
    unlink(p.c_str());
#endif
}

/* The whole file (UTF-8 path); false if it cannot be read. `limit` > 0 reads at most that many bytes (a header). */
bool read_file(const std::string &p, std::vector<uint8_t> &out, size_t limit = 0)
{
#ifdef _WIN32
    FILE *f = _wfopen(wide(p).c_str(), L"rb");
#else
    FILE *f = fopen(p.c_str(), "rb");
#endif
    if (!f)
        return false;
    size_t size = limit;
    if (!limit)
    {
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        size = n > 0 ? size_t(n) : 0;
    }
    out.resize(size);
    size_t got = size ? fread(out.data(), 1, size, f) : 0;
    fclose(f);
    out.resize(got);
    return limit ? got > 0 : got == size;
}

/* The physical memory the machine has free right now, in bytes; 0 if it cannot tell. */
uint64_t available_memory()
{
#ifdef _WIN32
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    return GlobalMemoryStatusEx(&ms) ? uint64_t(ms.ullAvailPhys) : 0;
#else
    if (FILE *f = fopen("/proc/meminfo", "r"))   /* MemAvailable counts the cache the system gives back */
    {
        char line[256];
        unsigned long long kb = 0;
        while (fgets(line, sizeof(line), f))
            if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1)
                break;
        fclose(f);
        if (kb)
            return uint64_t(kb) << 10;
    }
    long pages = sysconf(_SC_AVPHYS_PAGES), size = sysconf(_SC_PAGESIZE);
    return pages > 0 && size > 0 ? uint64_t(pages) * uint64_t(size) : 0;
#endif
}

/* This process's memory now and at its peak, in bytes (0 if unknown). */
void process_memory(uint64_t &now, uint64_t &peak)
{
    now = peak = 0;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc;
    pmc.cb = sizeof(pmc);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
    {
        now = pmc.WorkingSetSize;
        peak = pmc.PeakWorkingSetSize;
    }
#else
    if (FILE *f = fopen("/proc/self/status", "r"))
    {
        char line[256];
        unsigned long long kb = 0;
        while (fgets(line, sizeof(line), f))
        {
            if (sscanf(line, "VmRSS: %llu kB", &kb) == 1)
                now = kb << 10;
            else if (sscanf(line, "VmHWM: %llu kB", &kb) == 1)
                peak = kb << 10;
        }
        fclose(f);
    }
#endif
}

/* All files below dir, as full paths. */
void list_files(const std::string &dir, std::vector<std::string> &out)
{
#ifdef _WIN32
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(wide(dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do
    {
        std::string name = narrow(fd.cFileName);
        if (name == "." || name == "..")
            continue;
        std::string full = dir + "\\" + name;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            list_files(full, out);
        else
            out.push_back(full);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir.c_str());
    if (!d)
        return;
    while (dirent *e = readdir(d))
    {
        std::string name = e->d_name;
        if (name == "." || name == "..")
            continue;
        std::string full = dir + "/" + name;
        struct stat st;
        if (stat(full.c_str(), &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode))
            list_files(full, out);
        else
            out.push_back(full);
    }
    closedir(d);
#endif
}

using Clock = std::chrono::steady_clock;
inline uint64_t ns_since(Clock::time_point t) { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t).count()); }

/* ---------------------------------------------------------------- hashing */

inline uint64_t rotl64(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }

inline uint64_t finish64(uint64_t h)
{
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ull;
    h ^= h >> 33;
    return h;
}

uint64_t hash_words(const uint32_t *p, size_t n, uint64_t seed)
{
    uint64_t h = seed ^ (uint64_t(n) * 0x9E3779B97F4A7C15ull);
    size_t i = 0;
    for (; i + 1 < n; i += 2)
    {
        uint64_t w = uint64_t(p[i]) | (uint64_t(p[i + 1]) << 32);
        h ^= w * 0xC2B2AE3D27D4EB4Full;
        h = rotl64(h, 31) * 0x9E3779B185EBCA87ull;
    }
    if (i < n)
    {
        h ^= uint64_t(p[i]) * 0xC2B2AE3D27D4EB4Full;
        h = rotl64(h, 31) * 0x9E3779B185EBCA87ull;
    }
    return finish64(h);
}

inline uint64_t mix(uint64_t h, uint64_t v)
{
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    return finish64(h);
}

#endif

#ifdef MH2TEX_TAKE_NAMES
#undef MH2TEX_TAKE_NAMES
/* The GS's alpha 128 is a full one; in a PNG 255 is. */
inline uint8_t alpha_to_png(uint32_t a) { return a >= 128 ? 255 : uint8_t((a * 255 + 64) / 128); }
inline uint8_t alpha_from_png(uint32_t a) { return uint8_t((a * 128 + 127) / 255); }

/* FMT_WxH_16 hex digits[_16 hex digits], lower case (the name of a texture's key). */
bool valid_key_name(const std::string &n)
{
    static const char *const tags[] = {"c32", "c24", "c16", "t8", "t4", "t8h", "t4hl", "t4hh"};
    size_t us = n.find('_');
    if (us == std::string::npos)
        return false;
    bool tag = false;
    for (auto t : tags)
        tag = tag || n.compare(0, us, t) == 0;
    if (!tag)
        return false;
    size_t x = n.find('x', us + 1), us2 = n.find('_', us + 1);
    if (x == std::string::npos || us2 == std::string::npos || x > us2 || x == us + 1 || us2 == x + 1)
        return false;
    for (size_t i = us + 1; i < us2; i++)
        if (i != x && (n[i] < '0' || n[i] > '9'))
            return false;
    size_t rest = n.size() - us2 - 1;
    if (rest != 16 && rest != 33)
        return false;
    for (size_t i = us2 + 1; i < n.size(); i++)
    {
        bool hex = (n[i] >= '0' && n[i] <= '9') || (n[i] >= 'a' && n[i] <= 'f');
        if (i == us2 + 17 ? n[i] != '_' : !hex)
            return false;
    }
    return true;
}

#endif

#ifdef MH2TEX_TAKE_PACKFILE
#undef MH2TEX_TAKE_PACKFILE
enum FileState { UNLOADED = 0, LOADING = 1, READY = 2, FAILED = 3 };

/* A DDS file's top level, as it is uploaded. Only BC7 (DXGI_FORMAT_BC7_UNORM or _SRGB, in a DX10 header), one 4 x 4 block
 * to 16 bytes, the sizes a multiple of 4. The data after the header(s) is used as it is: no decoding. */
struct DdsInfo
{
    uint32_t w = 0, h = 0;
    size_t offset = 0, bytes = 0;
};

bool parse_dds(const uint8_t *d, size_t n, DdsInfo &out, std::string &why)
{
    auto u32 = [&](size_t o) { return uint32_t(d[o]) | uint32_t(d[o + 1]) << 8 | uint32_t(d[o + 2]) << 16 | uint32_t(d[o + 3]) << 24; };
    if (n < 128 || memcmp(d, "DDS ", 4) != 0 || u32(4) != 124 || u32(76) != 32)
    {
        why = "not a DDS file";
        return false;
    }
    if (memcmp(d + 84, "DX10", 4) != 0 || n < 148)
    {
        why = "only BC7 is read (a DDS file with a DX10 header)";
        return false;
    }
    uint32_t dxgi = u32(128);
    if (dxgi != 98 && dxgi != 99)
    {
        why = "only BC7 is read (DXGI format 98 or 99)";
        return false;
    }
    if (u32(128 + 4) != 3)
    {
        why = "not a 2D texture";
        return false;
    }
    out.h = u32(12);
    out.w = u32(16);
    if (!out.w || !out.h || out.w % 4 || out.h % 4 || out.w > 16384 || out.h > 16384)
    {
        why = "the size must be a multiple of 4 (and at most 16384)";
        return false;
    }
    out.offset = 148;
    out.bytes = size_t(out.w / 4) * (out.h / 4) * 16;
    if (n < out.offset + out.bytes)
    {
        why = "the file is shorter than its top level";
        return false;
    }
    return true;
}

bool has_ext(const std::string &p, const char *ext)
{
    size_t n = strlen(ext);
    if (p.size() < n)
        return false;
    for (size_t i = 0; i < n; i++)
        if (char(tolower((unsigned char)p[p.size() - n + i])) != ext[i])
            return false;
    return true;
}

struct PackFile
{
    std::string path;
    size_t pack = 0;               /* the pack it is from (the list's index) */
    std::atomic<int> state{UNLOADED};
    bool bc7 = false;              /* a .dds file: `rgba` holds the BC7 blocks (w x h texels, 16 bytes to 4 x 4) */
    std::vector<uint8_t> rgba;     /* READY: w x h, alpha in the GS's scale */
    uint32_t w = 0, h = 0;
    std::string error;             /* FAILED */
    bool failure_logged = false;
    bool bad_shape = false;        /* its size is not a whole multiple of its texture's (a key fixes the texture's size) */
    uint64_t last_use = 0;
};

#endif

#ifdef MH2TEX_TAKE_INDEX
#undef MH2TEX_TAKE_INDEX
    void index_packs()
    {
        size_t misnamed = 0, misnamed_logged = 0;
        for (size_t pi = 0; pi < opt.pack_dirs.size(); pi++)
        {
            const std::string &dir = opt.pack_dirs[pi];
            if (dir.empty())
                continue;
            if (!file_exists(dir))
            {
                log("texture pack: the folder %s does not exist; skipped", dir.c_str());
                continue;
            }
            std::vector<std::string> all;
            list_files(dir, all);
            std::sort(all.begin(), all.end());
            size_t added = 0, shadowed = 0, dup = 0;
            for (auto &p : all)
            {
                size_t slash = p.find_last_of("/\\");
                std::string name = p.substr(slash == std::string::npos ? 0 : slash + 1);
                if (name.size() < 5)
                    continue;
                std::string ext = name.substr(name.size() - 4);
                for (auto &ch : ext)
                    ch = char(tolower((unsigned char)ch));
                if (ext != ".png" && ext != ".dds")
                    continue;
                std::string stem = name.substr(0, name.size() - 4);
                for (auto &ch : stem)
                    ch = char(tolower((unsigned char)ch));
                if (!valid_key_name(stem))
                {
                    misnamed++;
                    if (misnamed_logged++ < 5)
                        log("texture pack: %s is not named like a texture's key (FMT_WxH_texels[_palette]); skipped", p.c_str());
                    continue;
                }
                auto found = files.find(stem);
                if (found != files.end())
                {
                    if (found->second->pack == pi)
                        dup++;
                    else
                        shadowed++;
                    continue;
                }
                std::unique_ptr<PackFile> f(new PackFile);
                f->path = p;
                f->pack = pi;
                f->bc7 = ext == ".dds";
                order.push_back(f.get());
                files.emplace(stem, std::move(f));
                added++;
            }
            log("texture pack %zu: %zu files in %s%s%s", pi + 1, added, dir.c_str(),
                shadowed ? " (some are served by an earlier pack)" : "", dup ? " (a name found twice uses the first path)" : "");
        }
        c.pack_files = files.size();
        c.pack_misnamed = misnamed;
        if (misnamed > 5)
            log("texture pack: %zu more files are not named like a texture's key; skipped", misnamed - 5);
        log("texture pack: %zu files from %zu packs", files.size(), opt.pack_dirs.size());
    }

    /* Decodes (a PNG) or reads (a DDS) the file into memory. Called on any thread: it touches the file alone and the
     * byte count. READY or FAILED when it returns. */
    void load_file(PackFile *f)
    {
        if (f->bc7)
        {
            std::vector<uint8_t> raw;
            DdsInfo info;
            std::string why;
            if (!read_file(f->path, raw))
                why = "unreadable";
            else if (parse_dds(raw.data(), raw.size(), info, why))
            {
                f->rgba.assign(raw.begin() + info.offset, raw.begin() + info.offset + info.bytes);
                f->w = info.w;
                f->h = info.h;
                loaded_bytes += f->rgba.size();
                f->state.store(READY, std::memory_order_release);
                return;
            }
            f->error = why;
            f->state.store(FAILED, std::memory_order_release);
            return;
        }
        int w = 0, h = 0, n = 0;
        uint8_t *px = stbi_load(f->path.c_str(), &w, &h, &n, 4);
        if (!px)
        {
            const char *why = stbi_failure_reason();
            f->error = why ? why : "unreadable";
            f->state.store(FAILED, std::memory_order_release);
            return;
        }
        f->rgba.assign(px, px + size_t(w) * h * 4);
        stbi_image_free(px);
        for (size_t i = 3; i < f->rgba.size(); i += 4)
            f->rgba[i] = alpha_from_png(f->rgba[i]);
        f->w = uint32_t(w);
        f->h = uint32_t(h);
        loaded_bytes += f->rgba.size();
        f->state.store(READY, std::memory_order_release);
    }

    /* The memory the file will take once loaded, from its header; 0 if it cannot be read (load_file will say why). */
    uint64_t decoded_size(const PackFile *f)
    {
        if (f->bc7)
        {
            std::vector<uint8_t> head;
            if (!read_file(f->path, head, 20) || head.size() < 20 || memcmp(head.data(), "DDS ", 4) != 0)
                return 0;
            uint32_t h = uint32_t(head[12]) | uint32_t(head[13]) << 8 | uint32_t(head[14]) << 16 | uint32_t(head[15]) << 24;
            uint32_t w = uint32_t(head[16]) | uint32_t(head[17]) << 8 | uint32_t(head[18]) << 16 | uint32_t(head[19]) << 24;
            return uint64_t(w) * h;
        }
        int w = 0, h = 0, n = 0;
        if (!stbi_info(f->path.c_str(), &w, &h, &n))
            return 0;
        return uint64_t(w) * uint64_t(h) * 4;
    }

    void load_worker()
    {
        for (;;)
        {
            PackFile *f;
            {
                std::unique_lock<std::mutex> l(load_mutex);
                load_cv.wait(l, [this] { return load_stop || !load_queue.empty(); });
                if (load_stop)
                    return;
                f = load_queue.front();
                load_queue.pop_front();
            }
            load_file(f);
        }
    }

    size_t thread_count() const
    {
        unsigned n = opt.threads ? opt.threads : std::thread::hardware_concurrency();
        if (!opt.threads)
            n = n > 1 ? n - 1 : 1;   /* the game and the renderer keep a core */
        return n < 1 ? 1 : (n > 16 ? 16 : n);
    }

    /* Decodes the enabled packs before the game starts, in the list's order, as far as the budget goes (the files
     * that do not fit are left, and load when first drawn). Several threads; a line of progress each second. */
    void preload()
    {
        size_t total = order.size();
        auto t0 = Clock::now();
        std::atomic<size_t> next{0}, done{0}, loaded{0}, left_out{0}, failed{0};
        std::atomic<uint64_t> reserved{0};
        size_t nthreads = std::min(total, thread_count());
        if (opt.threads == 0 && nthreads < total)
            nthreads = std::min(total, size_t(std::thread::hardware_concurrency() ? std::thread::hardware_concurrency() : 1));
        if (nthreads > 16)
            nthreads = 16;
        log("texture pack: preloading %zu files (budget %llu MB, %zu threads)", total, (unsigned long long)(budget_bytes >> 20), nthreads);
        auto work = [&] {
            for (;;)
            {
                size_t i = next.fetch_add(1);
                if (i >= total)
                    return;
                PackFile *f = order[i];
                uint64_t sz = decoded_size(f);
                /* The budget is tested and reserved in one step: two threads that read the same reserved bytes
                 * cannot both take the last room (tested and added in two steps, each could, and the preload kept
                 * a file more than the budget for each other thread). */
                uint64_t cur = reserved.load();
                bool fits;
                do
                    fits = !(sz && cur + sz > budget_bytes);
                while (fits && !reserved.compare_exchange_weak(cur, cur + sz));
                if (!fits)
                {
                    left_out++;
                }
                else
                {
                    f->state.store(LOADING, std::memory_order_relaxed);
                    load_file(f);
                    if (f->state.load(std::memory_order_acquire) == READY)
                        loaded++;
                    else
                        failed++;
                }
                done++;
            }
        };
        std::vector<std::thread> th;
        for (size_t t = 0; t < nthreads; t++)
            th.emplace_back(work);
        auto last = Clock::now();
        while (done.load() < total)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if (Clock::now() - last >= std::chrono::seconds(1) && done.load() < total)
            {
                last = Clock::now();
                log("texture pack: preloaded %zu of %zu files (%llu MB)", done.load(), total, (unsigned long long)(loaded_bytes.load() >> 20));
                if (opt.progress)
                    opt.progress(uint32_t(done.load()), uint32_t(total), opt.progress_user);
            }
        }
        for (auto &t : th)
            t.join();
        for (PackFile *f : order)   /* the files that did not fit are as they were before */
            if (f->state.load(std::memory_order_relaxed) == LOADING)
                f->state.store(UNLOADED, std::memory_order_relaxed);
        c.preloaded = loaded;
        c.preload_left_out = left_out;
        c.preload_failed = failed;
        c.preload_bytes = loaded_bytes.load();
        c.preload_ns = ns_since(t0);
        uint64_t mem_now, mem_peak;
        process_memory(mem_now, mem_peak);
        log("texture pack: preloaded %zu files (%llu MB) in %.2f s; %zu left for when they are drawn%s%s; the process holds %llu MB (peak %llu MB)",
            loaded.load(), (unsigned long long)(loaded_bytes.load() >> 20), c.preload_ns / 1e9, left_out.load(), failed ? ", " : "",
            failed ? (std::to_string(failed.load()) + " could not be read").c_str() : "", (unsigned long long)(mem_now >> 20),
            (unsigned long long)(mem_peak >> 20));
        if (opt.progress)
            opt.progress(uint32_t(total), uint32_t(total), opt.progress_user);
    }

    void queue_load(PackFile *f)
    {
        f->state.store(LOADING, std::memory_order_relaxed);
        {
            std::lock_guard<std::mutex> l(load_mutex);
            load_queue.push_back(f);
        }
        load_cv.notify_one();
    }

    void evict()
    {
        uint64_t budget = budget_bytes;
        while (loaded_bytes.load() > budget)
        {
            PackFile *oldest = nullptr;
            for (auto &kv : files)
            {
                PackFile *f = kv.second.get();
                if (f->state.load(std::memory_order_acquire) == READY && !f->rgba.empty() &&
                    (!oldest || f->last_use < oldest->last_use))
                    oldest = f;
            }
            if (!oldest)
                return;
            loaded_bytes -= oldest->rgba.size();
            std::vector<uint8_t>().swap(oldest->rgba);
            oldest->state.store(UNLOADED, std::memory_order_relaxed);
        }
    }

    PackFile *find_file(const std::string &name)
    {
        std::string low = name;
        for (auto &ch : low)
            ch = char(tolower((unsigned char)ch));
        auto it = files.find(low);
        return it == files.end() ? nullptr : it->second.get();
    }

#endif

#ifdef MH2TEX_TAKE_START
#undef MH2TEX_TAKE_START
            m.budget_bytes = uint64_t(m.opt.cache_mb) << 20;
            uint64_t avail = available_memory();
            if (avail && m.budget_bytes > avail / 2)
            {
                m.log("texture pack: the memory budget %llu MB is held to %llu MB, half of what the machine has free",
                      (unsigned long long)(m.budget_bytes >> 20), (unsigned long long)(avail / 2 >> 20));
                m.budget_bytes = avail / 2;
            }
            if (m.opt.preload)
                m.preload();
            for (size_t t = 0, n = m.thread_count(); t < n; t++)
                m.load_threads.emplace_back([&m] { m.load_worker(); });
#endif
