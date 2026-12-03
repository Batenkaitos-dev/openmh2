/* The renderer's pipeline cache on disk: the compiled shaders of the graphics card kept in a file of the player's data folder
 * (mh2gs_config.pipeline_cache_path), so that a start after the first finds them made. Part of the port (CC0 1.0).
 *
 * Why: paraLLEl-GS compiles each shader variant at its first use. With super-sampling the variants are large, and a variant
 * compiled while the game draws holds that picture back (the log's "Stalled compile", up to about half a second each on a
 * first start), while the sound goes on. The driver keeps a cache of its own, but not every driver does, a driver's update
 * empties it, and its size is limited. The file holds what Granite's Device::get_pipeline_cache_data gives: the graphics
 * card's cache identity (pipelineCacheUUID), a hash of the data and the data; Device::init_pipeline_cache checks both, so a
 * file of another card or driver, or a damaged one, is ignored and a fresh cache made.
 *
 * Writing: to PATH.tmp, then a rename over PATH, so a session that ends in the middle leaves the earlier file whole. */
#ifndef MH2GS_PCACHE_HPP
#define MH2GS_PCACHE_HPP

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace Mh2PipelineCache
{
/* A file larger than this is not read (it is not one of ours). */
static const size_t MAX_BYTES = size_t(1) << 30;

#ifdef _WIN32
inline std::wstring wide(const std::string &s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1)
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
#endif

inline FILE *open(const std::string &path, bool write)
{
#ifdef _WIN32
    return _wfopen(wide(path).c_str(), write ? L"wb" : L"rb");
#else
    return fopen(path.c_str(), write ? "wb" : "rb");
#endif
}

/* The whole file (a UTF-8 path); empty when it is missing, unreadable, empty or larger than MAX_BYTES. */
inline std::vector<uint8_t> read_file(const std::string &path)
{
    std::vector<uint8_t> out;
    FILE *f = open(path, false);
    if (!f)
        return out;
    if (fseek(f, 0, SEEK_END) == 0)
    {
        long n = ftell(f);
        if (n > 0 && size_t(n) <= MAX_BYTES && fseek(f, 0, SEEK_SET) == 0)
        {
            out.resize(size_t(n));
            if (fread(out.data(), 1, out.size(), f) != out.size())
                out.clear();
        }
    }
    fclose(f);
    return out;
}

/* Writes the bytes to path.tmp and renames it over path. false when any step fails (path is then as it was). */
inline bool write_file(const std::string &path, const uint8_t *data, size_t size)
{
    if (path.empty() || !data || !size)
        return false;
    const std::string tmp = path + ".tmp";
    FILE *f = open(tmp, true);
    if (!f)
        return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = fflush(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
#ifdef _WIN32
    ok = ok && MoveFileExW(wide(tmp).c_str(), wide(path).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    if (!ok)
        DeleteFileW(wide(tmp).c_str());
#else
    ok = ok && rename(tmp.c_str(), path.c_str()) == 0;
    if (!ok)
        remove(tmp.c_str());
#endif
    return ok;
}
}

#endif
