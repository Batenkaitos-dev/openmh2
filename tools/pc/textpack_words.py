#!/usr/bin/env python3
"""A text pack of made-up words, and what a run drew with it.

    python3 tools/pc/textpack_words.py make STRINGS.TSV PACK [--also KEY=TEXT ...] [--long N]
    python3 tools/pc/textpack_words.py read STRINGS.TSV DRAWN.LOG ...

`make` fills in every string of STRINGS.TSV (textpack.py strings, from the user's own copy) with a word of its own: W and the number
of its row, W0042. The codes, the line ends and the $ of the original stay where they are; every other run of characters becomes the
word. So a drawn line names the rows it was made from. Nothing of the game's is in the pack but hashes and codes.

`read` takes the logs of a development core (MH2_TEXT_DRAWN=FILE: every different string that was drawn, after the pack) and
counts the strings with a Japanese character in them. It prints none of the game's text: a string is shown as its key, with the
rows of STRINGS.TSV whose original stands in it, by number. The exit status is 1 when a row's original was drawn.

Standard library only.
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import textpack as tp          # noqa: E402
import textpack_table as tt    # noqa: E402

JAPANESE = re.compile("[\u3041-\u3096\u30a1-\u30fa\u4e00-\u9fff]")   # kana and kanji: signs and full-width digits are no words


def rows_of(path):
    """[(number, key, sig, original bytes)] of a strings.tsv."""
    out = []
    with open(path, "rb") as f:
        data = f.read()
    for num, raw in tt.split_lines(data):
        if not raw or raw[:1] == b"#":
            continue
        k, sig, orig, _ = raw.decode("utf-8").split("\t")
        out.append((len(out), k, sig, tp.text_to_bytes(orig, tp.Charmap(), "%s:%d" % (path, num))))
    return out


def words(b, word):
    """The made-up text of an original: its codes, line ends and $ in their places, the word for all else."""
    out = bytearray()
    i = 0
    open_run = ended = False   # ended: a percent code stands right before
    n = len(b)
    while i < n:
        c = b[i]
        if c == 0x7E and b[i + 1:i + 2] and b[i + 1:i + 2] in b"~%":
            code = b[i:i + 2]
        elif c == 0x7E and b[i + 1:i + 2] and b[i + 1:i + 2] in b"ABC":
            code = b[i:i + 4] if b[i + 2:i + 4].isdigit() else b[i:i + 2]
        elif c == 0x25 and b[i + 1:i + 2] == b"%":
            code = b"%%"
        elif c == 0x25:
            code = b[i:tt.code_end(b, i)[0]]
        elif c in b"\n$":
            code = b[i:i + 1]
        else:
            if not open_run:
                if ended:
                    out += b"/"   # a %1 of the game's own ends here
                out += word
                open_run = True
            i += 2 if (0x81 <= c <= 0x9F or c >= 0xE0) and i + 1 < n else 1
            continue
        out += code
        i += len(code)
        open_run = False
        ended = code[:1] == b"%" and code != b"%%" and not tt.code_end(code, 0)[1]
    return bytes(out)


def make(args):
    cm = tp.Charmap()
    lines = []
    for num, k, sig, b in rows_of(args.strings):
        word = b"W%04d" % num
        text = words(b, word.ljust(args.long, b"x"))
        if len(text) >= tt.TEXT_LIMIT:
            text = words(b, word)
        line = (k + "\t" + sig + "\t").encode("ascii") + tt.tsv_text(text, cm).encode("utf-8")
        why = tt.check_entry(line, {}, set())[2]
        if why:
            raise SystemExit("row %d (%s): %s" % (num, k, why))
        lines.append(line)
    for extra in args.also:
        key, _, text = extra.partition("=")
        lines = [ln for ln in lines if not ln.startswith(key.encode())]
        lines.append(("%s\t-\t%s" % (key, text)).encode("ascii"))
    os.makedirs(args.pack, exist_ok=True)
    with open(os.path.join(args.pack, "pack.ini"), "w", encoding="utf-8", newline="\n") as f:
        f.write("name = Made-up words\n")
    with open(os.path.join(args.pack, "text.tsv"), "wb") as f:
        f.write(b"\n".join(lines) + b"\n")
    print("words: %d rows in %s" % (len(lines), args.pack))


def read(args):
    rows = rows_of(args.strings)
    whole = {b: n for n, k, s, b in rows}
    # the words of the originals between their codes, long enough to be told apart
    parts = {}
    for n, k, s, b in rows:
        for part in re.split(rb"~[ABC](?:\d\d|%\d*d)|~~|~%|%[-+ #0-9.]*[a-zA-Z]?|\n|\$", b):
            if len(part) >= 6 and part not in parts:
                parts[part] = n
    seen = {}
    drawn = made = 0
    for log in args.logs:
        with open(log, encoding="ascii") as f:
            for line in f:
                k, _, t = line.rstrip("\n").partition("\t")
                if k in seen:
                    continue
                b = tp.text_to_bytes(re.sub(r"\\x[0-9A-F]{2}", lambda m: m.group(0).lower(), t), tp.Charmap(), log)
                drawn += 1
                made += bool(re.search(rb"W\d{4}", b))
                if JAPANESE.search(b.decode("cp932", "replace")):
                    seen[k] = (b, os.path.basename(log))
    left = kept = 0
    for k, (b, log) in seen.items():
        hits = [whole[b]] if b in whole else sorted({n for p, n in parts.items() if p in b})
        if hits:
            left += 1
            if left <= args.most:
                print("left: %s (%s) rows %s" % (k, log, " ".join("%d" % h for h in hits[:8])))
        else:
            kept += 1
    print("read: %d different strings drawn, %d with a word of the pack, %d with a row's original in them, %d Japanese from elsewhere" % (drawn, made, left, kept))
    return 1 if left else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make")
    m.add_argument("strings")
    m.add_argument("pack")
    m.add_argument("--also", action="append", default=[], metavar="KEY=TEXT", help="one more row, for a string without %% codes")
    m.add_argument("--long", type=int, default=0, metavar="N", help="words of N characters, for the buffers' ends")
    r = sub.add_parser("read")
    r.add_argument("strings")
    r.add_argument("logs", nargs="+")
    r.add_argument("--most", type=int, default=40, metavar="N", help="lines printed")
    args = ap.parse_args()
    if args.cmd == "make":
        make(args)
        return 0
    return read(args)


if __name__ == "__main__":
    sys.exit(main())
