/* The pipeline cache's file (pc/gs/mh2gs_pcache.hpp), without a GPU. Part of the port (CC0 1.0).
 *   mh2gs_pcache_test [control]
 * Without an argument every case must come out right: a missing file reads as empty; a file written reads back the same
 * bytes; a second write replaces the first whole (shorter than it); no .tmp file is left; a write into a folder that does
 * not exist fails and leaves nothing; nothing empty is written. With `control` the second write is left out (the writer off):
 * the checks that read the second content must then fail, and the run says so. */
#include "mh2gs_pcache.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int failures;

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        failures++;
        printf("mh2gs_pcache_test: FAIL: %s\n", what);
    }
}

static bool exists(const std::string &p)
{
    FILE *f = Mh2PipelineCache::open(p, false);
    if (f)
        fclose(f);
    return f != nullptr;
}

int main(int argc, char **argv)
{
    const bool control = argc > 1 && !strcmp(argv[1], "control");
    char name[64];
    snprintf(name, sizeof(name), "mh2gs_pcache_test_%s.bin", control ? "control" : "run");
    const std::string path = name;
    remove(path.c_str());
    remove((path + ".tmp").c_str());

    check(Mh2PipelineCache::read_file(path).empty(), "a missing file reads as empty");

    std::vector<uint8_t> a(100000), b(777);
    for (size_t i = 0; i < a.size(); i++)
        a[i] = uint8_t(i * 7 + 3);
    for (size_t i = 0; i < b.size(); i++)
        b[i] = uint8_t(255 - i);

    check(Mh2PipelineCache::write_file(path, a.data(), a.size()), "the first write");
    check(Mh2PipelineCache::read_file(path) == a, "the first content reads back");
    check(!exists(path + ".tmp"), "no .tmp after the first write");

    const int before = failures;
    if (!control)
        check(Mh2PipelineCache::write_file(path, b.data(), b.size()), "the second write");
    check(Mh2PipelineCache::read_file(path) == b, "the second, shorter content replaces the first whole");
    check(!exists(path + ".tmp"), "no .tmp after the second write");
    const int second = failures - before;

    const std::string nowhere = "mh2gs_pcache_test_no_such_folder/x.bin";
    check(!Mh2PipelineCache::write_file(nowhere, b.data(), b.size()), "a write into a missing folder fails");
    check(!exists(nowhere) && !exists(nowhere + ".tmp"), "and leaves nothing");
    check(!Mh2PipelineCache::write_file(path + ".empty", b.data(), 0) && !exists(path + ".empty"), "nothing empty is written");

    remove(path.c_str());
    if (control)
    {
        if (second == 0 || failures != second)
        {
            printf("mh2gs_pcache_test control: FAIL: with the second write left out, %d checks of it failed and %d others\n", second,
                   failures - second);
            return 1;
        }
        printf("mh2gs_pcache_test control: OK (%d checks failed with the second write left out, as they must)\n", second);
        return 0;
    }
    if (failures)
        return 1;
    printf("mh2gs_pcache_test: OK\n");
    return 0;
}
