/* The picture timer's records (mh2gs_ptime.hpp), without a GPU: with a clock the test moves, each part gets the time since the mark before, the
 * parts of a step add up to the step, a step past the room is not kept, an unset switch allocates and writes nothing, and the file's lines are
 * the ones the development tool that reads the file expects. Built with MH2GS_PTIME_CONTROL (a wrong measure: each part gets the time since the step began) the checks
 * of the parts fail: the control. */
#include "mh2gs_ptime.hpp"

#include <cmath>
#include <cstring>

static int failures;
#define CHECK(c) do { if (!(c)) { printf("mh2gs_ptime_test: line %d: %s\n", __LINE__, #c); failures++; } } while (0)

struct FakeClock
{
    double w = 1000.0, c = 50.0;
    double wall_ms() { return w; }
    double cpu_ms() { return c; }
};

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "mh2gs_ptime_test.out";
    {
        /* off: nothing kept, nothing written */
        Mh2PTime::Log<FakeClock> off;
        off.start(nullptr);
        off.begin(1, 2, 100, 3);
        off.mark(Mh2PTime::FEED, Mh2PTime::REAL);
        off.end(nullptr, 0);
        CHECK(!off.on && off.recs.empty() && off.marks.empty() && off.recs.capacity() == 0 && !off.dump());
        off.start("");
        CHECK(!off.on);
    }
    Mh2PTime::Log<FakeClock> lg;
    lg.max_recs = 2;
    lg.start(out);
    CHECK(lg.on);
    lg.mark(Mh2PTime::FEED, 0);   /* no step open: not kept */
    CHECK(lg.marks.empty());

    /* a step of two pictures: wall and CPU move apart where the thread waits */
    lg.begin(77, 2, 4646512, 2764);
    lg.clock.w += 0.25, lg.clock.c += 0.25;
    lg.mark(Mh2PTime::SPEC, Mh2PTime::NONE);
    lg.clock.w += 1.5, lg.clock.c += 1.0;
    lg.mark(Mh2PTime::FEED, Mh2PTime::REAL);
    lg.clock.w += 2.0, lg.clock.c += 0.125;
    lg.mark(Mh2PTime::WAIT, 0);
    lg.src(0, 'C');
    lg.clock.w += 3.0, lg.clock.c += 2.5;
    lg.mark(Mh2PTime::FEED, 0);
    lg.clock.w += 0.5, lg.clock.c += 0.5;
    lg.mark(Mh2PTime::REWIND, 1);
    lg.src(1, 'B');
    lg.src(9, 'X');   /* past the pictures kept: ignored */
    lg.clock.w += 4.0, lg.clock.c += 1.0;
    lg.mark(Mh2PTime::FEED, Mh2PTime::GOOD);
    const double gpu[Mh2PTime::NGPU] = {0.5, 0, 0, 1.25, 0, 0, 2.0, 0, 0, 0.125};
    lg.end(gpu, Mh2PTime::NGPU);
    lg.mark(Mh2PTime::OTHER, Mh2PTime::NONE);   /* after the end: not kept */

    CHECK(lg.recs.size() == 1 && lg.marks.size() == 6);
    if (lg.recs.size() == 1 && lg.marks.size() == 6)
    {
        const Mh2PTime::Rec &r = lg.recs[0];
        CHECK(r.vs == 77 && r.n == 2 && r.bytes == 4646512 && r.events == 2764 && r.first == 0 && r.count == 6);
        CHECK(std::fabs(r.total - 11.25) < 1e-9 && std::fabs(r.cpu - 5.375) < 1e-9);
        CHECK(!strcmp(r.src, "CB"));
        CHECK(lg.marks[0].seg == Mh2PTime::SPEC && lg.marks[0].pic == Mh2PTime::NONE && lg.marks[0].wall == 0.25f && lg.marks[0].cpu == 0.25f);
        CHECK(lg.marks[1].seg == Mh2PTime::FEED && lg.marks[1].pic == Mh2PTime::REAL && lg.marks[1].wall == 1.5f && lg.marks[1].cpu == 1.0f);
        CHECK(lg.marks[2].seg == Mh2PTime::WAIT && lg.marks[2].pic == 0 && lg.marks[2].wall == 2.0f && lg.marks[2].cpu == 0.125f);
        CHECK(lg.marks[3].wall == 3.0f && lg.marks[3].cpu == 2.5f && lg.marks[4].wall == 0.5f && lg.marks[5].pic == Mh2PTime::GOOD && lg.marks[5].wall == 4.0f);
        double sw = 0, sc = 0;
        for (const Mh2PTime::Mark &mk : lg.marks)
            sw += mk.wall, sc += mk.cpu;
        CHECK(std::fabs(sw - r.total) < 1e-6 && std::fabs(sc - r.cpu) < 1e-6);   /* the parts add up to the step */
        CHECK(r.gpu[0] == 0.5 && r.gpu[3] == 1.25 && r.gpu[9] == 0.125);
    }

    /* a second step with no picture, then one past the room: not kept, and its marks neither */
    lg.begin(79, 0, 10, 1);
    lg.clock.w += 1.0, lg.clock.c += 1.0;
    lg.mark(Mh2PTime::FEED, Mh2PTime::REAL);
    lg.end(nullptr, 0);
    lg.begin(81, 1, 10, 1);
    lg.mark(Mh2PTime::FEED, Mh2PTime::REAL);
    lg.end(nullptr, 0);
    CHECK(lg.recs.size() == 2 && lg.marks.size() == 7 && lg.recs[1].vs == 79 && lg.recs[1].count == 1 && lg.recs[1].src[0] == 0);

    /* the file */
    CHECK(lg.dump());
    FILE *f = fopen(out, "r");
    CHECK(f != nullptr);
    if (f)
    {
        char line[2048];
        CHECK(fgets(line, sizeof(line), f) && !strncmp(line, "pictime 2 steps;", 16));
        CHECK(fgets(line, sizeof(line), f) != nullptr);
        CHECK(!strcmp(line, "T vs=77 n=2 bytes=4646512 ev=2764 total=11.250 cpu=5.375 src=CB gpu=0.500000,0.000000,0.000000,1.250000,0.000000,0.000000,2.000000,0.000000,0.000000,0.125000 "
                            "seg=spec:-3:0.250/0.250,feed:-1:1.500/1.000,wait:0:2.000/0.125,feed:0:3.000/2.500,rewind:1:0.500/0.500,feed:-2:4.000/1.000\n"));
        CHECK(fgets(line, sizeof(line), f) && !strncmp(line, "T vs=79 n=0 bytes=10 ev=1 total=1.000 cpu=1.000 src=- gpu=", 58));
        CHECK(!fgets(line, sizeof(line), f));
        fclose(f);
        remove(out);
    }
    CHECK(!strcmp(Mh2PTime::seg_name(Mh2PTime::TAKE), "take") && Mh2PTime::TAKE + 1 == Mh2PTime::NSEG);   /* the moment's take: the last kind, so that a file written before it reads on */
    printf(failures ? "mh2gs_ptime_test: %d FAILED\n" : "mh2gs_ptime_test: all passed\n", failures);
    return failures != 0;
}
