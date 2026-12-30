/* The in-between pictures' sources taken from a timer file, a development measure (vsync_rf in mh2gs.cpp). Part of the port (CC0 1.0).
 *
 * MH2GS_SRCREC=FILE[:V0:V1] (development builds only; a release build has no call of it and does not name it): FILE is the file a run of
 * MH2GS_PICTIME wrote (mh2gs_ptime.hpp). Its lines `T vs=<the library's VSync count> n=<pictures> ... src=<one letter a picture> ...` are read
 * once. In a later run, a picture of a step whose VSync the file holds is drawn from the source the file names for its place in the step: C (the
 * pass's moment) or B (the plan's vertices), whatever its moment is when the picture comes. The steps' mix of sources is then the recorded run's,
 * so that a time measure of another switch does not move it. A letter that is not C or B (M, b, S) is not forced: that picture is live. A step the
 * file does not hold, and a picture beyond the file's count for its step, are live. V0 and V1 (default 5100 and 7800) bound the steps a second
 * count is kept for, those whose chain is 4,000,000 bytes or more. A development tool reads nothing of this: it is the library's own. */
#ifndef MH2GS_SRCREC_HPP
#define MH2GS_SRCREC_HPP

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

namespace Mh2SrcRec
{
/* the letter a recorded source forces: C for C, B for B or b, 0 for the others (live) */
inline char forced_of(char rec)
{
#ifdef MH2GS_SRCREC_CONTROL
    /* a wrong rule (the control): the letters swapped */
    return rec == 'C' ? 'B' : (rec == 'B' || rec == 'b') ? 'C' : char(0);
#else
    return rec == 'C' ? 'C' : (rec == 'B' || rec == 'b') ? 'B' : char(0);
#endif
}

/* one line of the file: `T vs=N n=N ... src=XXXXX ...`; false for any other line or a src of another length than n */
inline bool parse_line(const char *line, uint64_t &vs, std::string &src)
{
    unsigned long long v = 0;
    unsigned n = 0;
    if (sscanf(line, "T vs=%llu n=%u", &v, &n) != 2)
        return false;
    const char *p = strstr(line, " src=");
    if (!p)
        return false;
    p += 5;
    size_t len = 0;
    while (p[len] && p[len] != ' ' && p[len] != '\n' && p[len] != '\r')
        len++;
    if (len != n || (len == 1 && p[0] == '-'))
        return false;
    vs = v;
    src.assign(p, len);
    return true;
}

struct Record
{
    std::unordered_map<uint64_t, std::string> steps;
    size_t lines = 0;

    bool load(const char *path)
    {
        FILE *f = fopen(path, "r");
        if (!f)
            return false;
        std::string buf;
        char chunk[4096];
        while (fgets(chunk, sizeof(chunk), f))
        {
            buf += chunk;
            if (buf.empty() || buf.back() != '\n')
                continue;   /* a line longer than the chunk: read on */
            uint64_t vs;
            std::string s;
            if (parse_line(buf.c_str(), vs, s))
            {
                steps[vs] = s;
                lines++;
            }
            buf.clear();
        }
        fclose(f);
        return lines > 0;
    }

    /* the recorded letters of the step of VSync vs, or null when the file does not hold it */
    const std::string *find(uint64_t vs) const
    {
        auto it = steps.find(vs);
        return it == steps.end() ? nullptr : &it->second;
    }

    /* the letter picture k of that step is drawn from: C or B, or 0 (live: no step, k beyond the step's count, or a letter that does not force) */
    char forced(uint64_t vs, size_t k) const
    {
        const std::string *s = find(vs);
        return s && k < s->size() ? forced_of((*s)[k]) : char(0);
    }
};
}   // namespace Mh2SrcRec

#endif
