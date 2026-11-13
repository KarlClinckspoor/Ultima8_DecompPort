#!/usr/bin/env python3
"""Read STATE.OUT, the state dump --dump writes (docs/EQUIVALENCE.md section 4).

  u8state.py STATE.OUT             one line per checkpoint: index, game ms, kind, section lengths
  u8state.py --diff A B            the first checkpoint and section where A and B differ

--diff compares checkpoint by checkpoint and, in each, section by section (by position and
tag), and names the first difference: the checkpoint (index, game ms, kind), the section, the
byte offset in it and, where the layout is fixed, the field. Exit code 0 when the files are
equal record for record, 1 when they differ, 2 when one cannot be read. Standard library only.
"""
import argparse, struct, sys

KINDS = {0: "light", 1: "full", 2: "save", 3: "final"}
MAX_ITEMS = 9216

# Fixed layouts: (name, width) in order.
FIELDS = {
    "SEED": [("GetRandomSeed", 4), ("rand state", 4)],
    "CAM ": [("_x", 2), ("_y", 2), ("_z", 1), ("_h", 2), ("_v", 2), ("_roof", 2), ("centeredOn", 2),
             ("quakeMagnitude", 1), ("quakeX", 1), ("quakeY", 1), ("quakeDX", 1), ("quakeDY", 1),
             ("catchingAvatar", 1)],
    "MAP ": [("map", 2), ("avatar x", 2), ("avatar y", 2), ("avatar z", 1), ("avatar map", 1)],
    "CALL": [("pumps", 4), ("events", 4)] + [("values tag %d" % t, 4) for t in range(1, 6)]
            + [("checkpoints", 4)],
}
TIME_BASE = [("systemTimer ticks", 4), ("theCurrentTick", 4)]
TIME_GAMETIME = [("loops", 4), ("pause", 2), ("hourChanged", 1)]
TIME_ANIM = [("f_38", 4), ("f_3c", 4), ("f_40", 4), ("f_44", 4), ("f_48", 4), ("f_4c", 1), ("f_4d", 1)]
ITEM_ARRAYS = [("xArray", 2), ("yArray", 2), ("zArray", 1), ("typeArray", 2), ("frameArray", 1),
               ("statusArray", 2), ("qArray", 2), ("npcNumArray", 1), ("mapNumArray", 1),
               ("nextArray", 2)]


class Bad(Exception):
    pass


def read(path):
    """[(index, game_ms, kind, [(tag, bytes)])]"""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 8 or data[:4] != b"U8ST":
        raise Bad("%s is not a STATE.OUT" % path)
    version, _ = struct.unpack_from("<HH", data, 4)
    if version != 1:
        raise Bad("%s: version %d, this reads 1" % (path, version))
    at, out = 8, []
    while at < len(data):
        if data[at:at + 4] != b"CHK " or at + 13 > len(data):
            raise Bad("%s: no checkpoint at byte %d" % (path, at))
        index, ms, kind = struct.unpack_from("<IIB", data, at + 4)
        at += 13
        sections = []
        while True:
            if at + 8 > len(data):
                raise Bad("%s: checkpoint %d is cut short" % (path, index))
            tag = data[at:at + 4].decode("latin-1")
            (length,) = struct.unpack_from("<I", data, at + 4)
            at += 8
            if tag == "END ":
                break
            if at + length > len(data):
                raise Bad("%s: section %s of checkpoint %d is cut short" % (path, tag, index))
            sections.append((tag, data[at:at + length]))
            at += length
        out.append((index, ms, kind, sections))
    return out


def walk(fields, offset):
    at = 0
    for name, width in fields:
        if offset < at + width:
            return name
        at += width
    return None


def field(tag, body, offset):
    """What lies at offset in a section, where that is known."""
    if tag in FIELDS:
        return walk(FIELDS[tag], offset)
    if tag == "TIME":
        fields = list(TIME_BASE)
        rest = len(body) - 8
        if rest in (7, 30):
            fields += TIME_GAMETIME
        if rest in (23, 30):
            fields += TIME_ANIM
        return walk(fields, offset)
    if tag == "ITEM" and offset > 0:
        at = 1
        for name, width in ITEM_ARRAYS:
            if offset < at + MAX_ITEMS * width:
                return "%s[%d]" % (name, (offset - at) // width)
            at += MAX_ITEMS * width
    if tag == "NPC " and offset > 0:
        return "npc %d byte %d" % ((offset - 1) // 49, (offset - 1) % 49)
    if tag == "FLAG":
        return "flag byte 0x%03x" % offset
    if tag == "SCR ":
        if offset < 64000:
            return "pixel x %d y %d" % (offset % 320, offset // 320)
        return "palette entry %d" % ((offset - 64000) // 3)
    return None


def describe(cp):
    index, ms, kind, _ = cp
    return "checkpoint %d (game %d ms, %s)" % (index, ms, KINDS.get(kind, "kind %d" % kind))


def show(path):
    for cp in read(path):
        parts = " ".join("%s=%d" % (tag.strip(), len(body)) for tag, body in cp[3])
        print("%5d %10d %-5s %s" % (cp[0], cp[1], KINDS.get(cp[2], str(cp[2])), parts))
    return 0


def diff(a_path, b_path):
    a, b = read(a_path), read(b_path)
    for ca, cb in zip(a, b):
        if ca[:3] != cb[:3]:
            print("first difference: %s in A, %s in B" % (describe(ca), describe(cb)))
            return 1
        for i in range(max(len(ca[3]), len(cb[3]))):
            if i >= len(ca[3]) or i >= len(cb[3]):
                print("first difference: %s: A has %d sections, B %d" % (describe(ca), len(ca[3]), len(cb[3])))
                return 1
            (ta, ba), (tb, bb) = ca[3][i], cb[3][i]
            if ta != tb:
                print("first difference: %s: section %d is %r in A, %r in B" % (describe(ca), i, ta, tb))
                return 1
            if ba != bb:
                if len(ba) != len(bb):
                    print("first difference: %s, section %s: length %d in A, %d in B"
                          % (describe(ca), ta, len(ba), len(bb)))
                    return 1
                off = next(j for j in range(len(ba)) if ba[j] != bb[j])
                what = field(ta, ba, off)
                print("first difference: %s, section %s, byte %d%s: A %02x, B %02x"
                      % (describe(ca), ta, off, " (%s)" % what if what else "", ba[off], bb[off]))
                return 1
    if len(a) != len(b):
        print("first difference: A has %d checkpoints, B %d (equal up to there)" % (len(a), len(b)))
        return 1
    print("equal: %d checkpoints" % len(a))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--diff", action="store_true", help="compare two files")
    a = ap.parse_args()
    try:
        if a.diff:
            if len(a.files) != 2:
                ap.error("--diff takes two files")
            return diff(*a.files)
        return max(show(f) for f in a.files)
    except (Bad, OSError) as e:
        print("u8state: %s" % e, file=sys.stderr)
        return 2


sys.exit(main())
