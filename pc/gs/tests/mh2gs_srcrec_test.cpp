/* The reader of a timer file's sources (mh2gs_srcrec.hpp), without a GPU: the file's step lines are read, the other lines and a src of another
 * length than the step's count are left, the letter a picture is drawn from follows the file for C and B (and b) and is live for the others, a
 * step the file does not hold and a picture beyond its count are live, and a long line is read whole. Built with MH2GS_SRCREC_CONTROL (the
 * letters swapped) the checks of the letters fail: the control. */
#include "mh2gs_srcrec.hpp"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("mh2gs_srcrec_test: line %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "mh2gs_srcrec_test.out";
    {
        uint64_t vs = 0;
        std::string s;
        CHECK(Mh2SrcRec::parse_line("T vs=5101 n=5 bytes=4794416 ev=2777 total=36.338 cpu=29.770 src=CCBBC gpu=0.0 seg=spec:-3:0.729/0.191\n", vs, s));
        CHECK(vs == 5101 && s == "CCBBC");
        CHECK(!Mh2SrcRec::parse_line("pictime 4270 steps; ms; seg=kind:picture:wall/cpu\n", vs, s));
        CHECK(!Mh2SrcRec::parse_line("T vs=7 n=4 bytes=1 ev=1 total=1 cpu=1 src=CCC gpu=0 seg=x:0:1/1\n", vs, s));   /* three letters for four pictures */
        CHECK(!Mh2SrcRec::parse_line("T vs=8 n=0 bytes=1 ev=1 total=1 cpu=1 src=- gpu=0 seg=x:0:1/1\n", vs, s));   /* no picture */
        CHECK(!Mh2SrcRec::parse_line("T vs=9 n=2 bytes=1 ev=1 total=1 cpu=1 gpu=0\n", vs, s));   /* no src */
    }
    {
        FILE *f = fopen(out, "w");
        if (!f)
        {
            printf("mh2gs_srcrec_test: cannot write %s\n", out);
            return 1;
        }
        fprintf(f, "pictime 3 steps\n");
        fprintf(f, "T vs=100 n=5 bytes=4000000 ev=1 total=1 cpu=1 src=CBbSM gpu=0 seg=x:0:1/1\n");
        fprintf(f, "T vs=102 n=4 bytes=4000000 ev=1 total=1 cpu=1 src=CCCC gpu=0 seg=");
        for (int i = 0; i < 1500; i++)   /* a line far longer than the reader's chunk */
            fprintf(f, "wait:%d:1.000/1.000,", i % 5);
        fprintf(f, "x:0:1/1\n");
        fprintf(f, "T vs=104 n=1 bytes=1 ev=1 total=1 cpu=1 src=B gpu=0 seg=x:0:1/1\n");
        fclose(f);
    }
    Mh2SrcRec::Record r;
    CHECK(r.load(out));
    CHECK(r.lines == 3 && r.steps.size() == 3);
    /* the letters: C forces C, B and b force B, S and M are live */
    CHECK(r.forced(100, 0) == 'C');
    CHECK(r.forced(100, 1) == 'B');
    CHECK(r.forced(100, 2) == 'B');
    CHECK(r.forced(100, 3) == 0);
    CHECK(r.forced(100, 4) == 0);
    /* a picture beyond the step's count, and a step the file does not hold: live */
    CHECK(r.forced(100, 5) == 0);
    CHECK(r.forced(101, 0) == 0);
    CHECK(r.find(101) == nullptr && r.find(102) != nullptr && r.find(102)->size() == 4);
    CHECK(r.forced(102, 3) == 'C');   /* the long line was read whole */
    CHECK(r.forced(104, 0) == 'B');
    /* a file that is not there, or holds no step line, is not a record */
    Mh2SrcRec::Record none;
    CHECK(!none.load("mh2gs_srcrec_no_such_file.txt"));
    CHECK(none.forced(100, 0) == 0);
    if (failures)
        printf("mh2gs_srcrec_test: %d checks failed\n", failures);
    else
        printf("mh2gs_srcrec_test: all checks passed\n");
    return failures ? 1 : 0;
}
