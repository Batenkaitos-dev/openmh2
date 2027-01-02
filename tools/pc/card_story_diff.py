#!/usr/bin/env python3
"""The story on two memory cards compared: equal, only gained, or lost. The proof that a card is never set back.

    python3 tools/pc/card_story_diff.py BEFORE.ps2 AFTER.ps2 [--slot 0..2]    exit 0: equal, 1: only gained, 2: something was lost, 3: a card or a slot cannot be read
    python3 tools/pc/card_story_diff.py CARD.ps2 --self-test                  the control: the card against itself, with a bit set and with a bit cleared

The words of the story, by their places in include/save.h (SaveData): what is a set of bits (the event flags, the cleared quests, the monsters hunted) or only grows (hunter rank, the
village's facilities, the points given) is judged; what comes and goes with the days (the requests, their timers, the season) is told as "changed" and judges nothing. Only names,
numbers of bits and counts are printed. The cards are read and never written.
"""
import argparse
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools/pc/ps2fp/cardtools"))
import mccard  # noqa: E402
import savelib  # noqa: E402

SLOTS = 3
BITS = ["flags", "clearedQuests", "monsterFlags", "offerKindsUsed"]
GROWS = ["hrPoints", "hr", "facilityLevel", "offerPoints", "offerKindPoints", "drillQuests"]
TELLS = ["season", "offerQuests", "offerMilePoints", "giftCount", "awayFromVillage", "lastPersistentEm"]
SIZES = {"u8": "B", "s8": "b", "u16": "H", "s16": "h", "u32": "I", "s32": "i"}


def places():
    """Each word's place, its number's form and how many there are, from include/save.h."""
    text = open(os.path.join(ROOT, "include/save.h"), encoding="utf-8").read()
    text = text[:text.index("} SaveData;")]
    text = text[text.rindex("typedef struct SaveData"):]
    out = {}
    for t, name, n, at in re.findall(r"^\s*(\w+) (\w+)(?:\[(\d+)\])?;\s*/\* (0x[0-9A-Fa-f]+)", text, re.M):
        if t in SIZES:
            out[name] = (int(at, 16), SIZES[t], int(n or 1))
    missing = [w for w in BITS + GROWS + TELLS if w not in out]
    if missing:
        sys.exit("include/save.h has no place for: " + " ".join(missing))
    return out


def slots(path):
    """The saves on a card: slot, the save's words in plain."""
    try:
        card = mccard.Card(path)
    except (OSError, AssertionError, struct.error) as e:
        print("not a memory card: %s (%s)" % (path, e))
        sys.exit(3)
    out = {}
    for k in range(SLOTS):
        try:
            raw = card.read_file("BISLPM-66280MH2/play%02d.bin" % k)
        except (AssertionError, KeyError, FileNotFoundError, TypeError, IndexError, StopIteration):
            continue
        if raw is None or len(raw) < savelib.CHAR_SIZE:
            continue
        plain, _, _, want, got = savelib.dec(raw)
        if want != got:
            print("%s, slot %d: its sum is wrong, not read" % (path, k))
            continue
        if plain[savelib.BODY]:                        # SaveData.used
            out[k] = plain[savelib.BODY:]
    return out


def word(save, place):
    at, form, n = place
    return struct.unpack_from("<%d%s" % (n, form), save, at)


def compare(a, b, where):
    """0 equal, 1 gained, 2 lost; what differs goes into the lines."""
    verdict, lines = 0, []
    for name in BITS:
        width = 8 * struct.calcsize(where[name][1])
        x, y = word(a, where[name]), word(b, where[name])
        plus = [width * i + k for i, (p, q) in enumerate(zip(x, y)) for k in range(width) if q & ~p & (1 << k)]
        less = [width * i + k for i, (p, q) in enumerate(zip(x, y)) for k in range(width) if p & ~q & (1 << k)]
        if plus:
            verdict = max(verdict, 1)
            lines.append("gained: %s %s" % (name, " ".join(map(str, plus))))
        if less:
            verdict = 2
            lines.append("LOST: %s %s" % (name, " ".join(map(str, less))))
    for name in GROWS:
        for i, (p, q) in enumerate(zip(word(a, where[name]), word(b, where[name]))):
            if p != q:
                verdict = max(verdict, 1 if q > p else 2)
                lines.append("%s: %s[%d]" % ("gained" if q > p else "LOST", name, i))
    for name in TELLS:
        if word(a, where[name]) != word(b, where[name]):
            lines.append("changed: %s" % name)
    return verdict, lines


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("before")
    p.add_argument("after", nargs="?")
    p.add_argument("--slot", type=int)
    p.add_argument("--self-test", action="store_true")
    o = p.parse_args()
    where, before = places(), slots(o.before)
    if not before:
        print("no save on %s" % o.before)
        return 3
    if o.self_test:
        save = before[min(before)]
        at = where["flags"][0]
        free = next(k for k in range(8 * 88) if not save[at + k // 8] >> k % 8 & 1)
        full = next(k for k in range(8 * 88) if save[at + k // 8] >> k % 8 & 1)
        bad = 0
        for what, k, want in (("the card against itself", None, 0), ("a flag set", free, 1), ("a flag cleared", full, 2)):
            other = bytearray(save)
            if k is not None:
                other[at + k // 8] ^= 1 << k % 8
            got, lines = compare(save, bytes(other), where)
            bad += got != want
            print("%s: %s %s" % (what, ("equal", "gained", "lost")[got], "; ".join(lines)))
        print("self-test: %s" % ("OK" if not bad else "%d WRONG" % bad))
        return 3 if bad else 0
    if not o.after:
        p.error("two cards, or --self-test")
    after, verdict = slots(o.after), 0
    for k in sorted(before) if o.slot is None else [o.slot]:
        if k not in before or k not in after:
            print("slot %d: %s" % (k, "no save before" if k not in before else "LOST: the save is gone"))
            verdict = 3 if k not in before else 2
            continue
        got, lines = compare(before[k], after[k], where)
        verdict = max(verdict, got)
        for l in lines:
            print("slot %d: %s" % (k, l))
        print("slot %d: %s" % (k, ("equal", "only gained", "LOST")[got]))
    return verdict


if __name__ == "__main__":
    sys.exit(main())
