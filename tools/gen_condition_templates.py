#!/usr/bin/env python3
"""Writes the WaitForCondition code templates (ConditionTemplates.inc) from the disassembly.

    gen_condition_templates.py <disassembly dir> [--dump] [--out ConditionTemplates.inc]
                               [--annotations condition_templates.yaml]

Reads code/scripthandling/triggeractions.asm (each TA_xx handler's lines), landstalker_us.lst
(each line's address) and landstalker_us.bin (its bytes), and turns every handler into a code
shape: each instruction's bytes, with "holes" where the handler's values are (immediates, flag
and item ids, sounds, sprite slots), and its mnemonic and operands as the disassembly writes
them. Handlers with the same shape share a template. Each template's YAML pattern and binders
(how the holes become the condition's values and back) are written by hand in the annotations
file, keyed by the template's first handler; this script joins them and checks that every
template has one.

--dump prints each shape with its handlers' hole values, for writing the annotations.

The output is committed as data, as gen_flag_labels.py's is: run this again when the handlers
change. Its correctness is proven by liblandstalker's conditions tests (every handler of all six
releases matches exactly one template, and reads back as written), not trusted.
"""
import argparse
import collections
import pathlib
import re
import sys

import yaml

PLAYER_X = 0xFF5400
SPRITE1_X = 0xFF5480
SPRITE_SIZE = 0x80
G_FLAGS = 0xFF1000

# The RAM the handlers read at fixed addresses, by name: these stay fixed bytes in a shape
FIXED_RAM = {
    "Player_X": 0xFF5400, "Player_Y": 0xFF5401, "Player_SubX": 0xFF5402, "Player_SubY": 0xFF5403,
    "Player_RotationAndSize": 0xFF5404, "Player_Z": 0xFF5412, "Player_Z+1": 0xFF5413,
    "Player_FallRate": 0xFF5420, "Player_Action": 0xFF542C, "Player_Action+1": 0xFF542D,
    "Player_PrevAction": 0xFF542E, "Player_SpriteUnderneath": 0xFF5430, "Player_CombatFlags": 0xFF5438,
    "Player_FloorHeight": 0xFF5439, "g_ControllerPlayback": 0xFF12DE, "g_ControllerPlaybackTimer": 0xFF12DF,
    "g_PlayerHurtTimer": 0xFF1142, "g_PlayerAnimation": 0xFF1145, "g_TriggerSprite2LastPos": 0xFF12F0,
}
# Entity fields the handlers read at absolute sprite addresses (SpriteN_Field), by offset
SPRITE_FIELDS = {
    "X": 0x00, "Y": 0x01, "SubX": 0x02, "InteractFlags": 0x0C, "Z": 0x12, "FallRate": 0x20,
    "Action": 0x2C, "SpriteUnderneath": 0x30, "FloorHeight": 0x39, "CurrentHealth": 0x3E, "HitBoxZEnd": 0x54,
}
# How a hole is named, by what the instruction compares with
TARGET_NAMES = {
    "Player_X": "x", "Player_Y": "y", "Player_SubX": "sub", "Player_SubY": "sy", "Player_Z": "z",
    "Player_Z+1": "zl", "Player_FloorHeight": "fh", "g_ControllerPlayback": "pb", "g_ControllerPlaybackTimer": "pt",
    "Player_SpriteUnderneath": "pu", "d0": "k", "d1": "q", "(a0)": "k",
}
MACROS = {"TestFlag": 0x0839, "SetFlag": 0x08F9, "ClearFlag": 0x08B9}
BRANCH = re.compile(r"^(bra|bsr|b(?:hi|ls|cc|cs|ne|eq|vc|vs|pl|mi|ge|lt|gt|le))\.([sw])$")


def parse_number(text):
    text = text.strip()
    if text.startswith("$"):
        return int(text[1:], 16)
    return int(text)


def read_source(path):
    """The handlers: TA label -> list of ("label", name) / ("code", mnemonic, operands, text)."""
    blocks = collections.OrderedDict()
    current = None
    for raw in path.read_text().splitlines():
        line = raw.split(";")[0].rstrip()
        if not line.strip():
            continue
        label = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):", line)
        if label:
            name = label.group(1)
            if name.startswith("TA_"):
                current = blocks.setdefault(name, [])
            elif name.startswith("_ta") and current is not None:
                current.append(("label", name))
            else:
                current = None
            continue
        if current is None or not line[0].isspace():
            continue
        parts = line.strip().split(None, 1)
        mnemonic = parts[0]
        if mnemonic == "modend":
            current = None
            continue
        operands = split_operands(parts[1]) if len(parts) > 1 else []
        current.append(("code", mnemonic, operands, line.strip()))
    return blocks


def split_operands(text):
    out, depth, cur = [], 0, ""
    for c in text.strip():
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        if c == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += c
    if cur.strip():
        out.append(cur.strip())
    return out


def read_listing(path):
    """Label addresses and the addresses of lines that hold bytes."""
    labels, code = {}, []
    for raw in path.read_text(errors="replace").splitlines():
        m = re.match(r"^([0-9A-F]{8}) ((?:[0-9A-F]{4} ?)*)\s+(.*)$", raw.rstrip("\r"))
        if not m:
            continue
        address = int(m.group(1), 16)
        data = m.group(2).strip()
        rest = m.group(3).strip()
        lab = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):", rest)
        if lab and not data:
            labels.setdefault(lab.group(1), address)
        if data:
            code.append(address)
    return labels, sorted(set(code))


class Shape:
    def __init__(self):
        self.lines = []      # (label, rom, mnemonic, operands)
        self.holes = []      # hole names in order
        self.values = {}     # hole -> value (this handler's)
        self.binders = []    # (kind, var, expr) auto read/write/where
        self.counts = collections.Counter()
        self.local = {}      # source label -> template label

    def hole(self, base, value):
        self.counts[base] += 1
        name = "%s%d" % (base, self.counts[base])
        self.holes.append(name)
        self.values[name] = value
        return name

    def target(self, label):
        if label in ("_met", "_notMet"):
            return label
        if label not in self.local:
            self.local[label] = "L%d" % (len(self.local) + 1)
        return self.local[label]


def word(b, i):
    return (b[i] << 8) | b[i + 1]


def long(b, i):
    return (word(b, i) << 16) | word(b, i + 2)


def hexw(b, i, n):
    return "".join("%02x" % x for x in b[i:i + n])


def generalise(tid, items, rom_bytes, start, sizes, ram):
    shape = Shape()
    address = start
    pending_label = ""
    for item in items:
        if item[0] == "label":
            pending_label = shape.target(item[1])
            continue
        _, mnemonic, operands, text = item
        size = sizes[id(item)]
        b = rom_bytes[address:address + size]
        m = mnemonic.lower()
        rom, ops = None, list(operands)

        def abs_operand(op):
            inner = re.match(r"^\((.+)\)\.l$", op)
            return inner.group(1) if inner else None

        def sprite_hole(op, at):
            # (SpriteN_Field[+k]).l: a hole holding the address, read as a slot
            name = abs_operand(op)
            sm = re.match(r"^Sprite(\d+)_([A-Za-z]+)(\+1)?$", name or "")
            if not sm:
                return None
            value = long(b, at)
            offset = (value - SPRITE1_X) % SPRITE_SIZE
            hole = shape.hole("e", value)
            slot = "s" + hole[1:]
            shape.binders.append(("read", slot, "(%s-%d)/%d" % (hole, SPRITE1_X + offset, SPRITE_SIZE)))
            shape.binders.append(("write", hole, "%d+%s*%d" % (SPRITE1_X + offset, slot, SPRITE_SIZE)))
            shape.binders.append(("where", "%s>=0&&%s<=14" % (slot, slot), "names a sprite slot past the game's 15 (0-14)"))
            return hole

        def fixed_abs(op):
            name = abs_operand(op)
            return name in FIXED_RAM

        def imm_name(dest):
            name = abs_operand(dest) or dest
            if name in TARGET_NAMES:
                return TARGET_NAMES[name]
            if re.match(r"^Sprite\d+_SpriteUnderneath$", name):
                return "u"
            if re.match(r"^Sprite\d+_CurrentHealth$", name):
                return "hp"
            if re.match(r"^\$[0-9A-F]+\(a0\)$", dest) or dest == "CurrentHealth(a0)":
                return "k"
            return "k"

        br = BRANCH.match(m)
        if br:
            target = shape.target(operands[0])
            if br.group(2) == "w":
                rom = "%s {->%s}" % (hexw(b, 0, 2), target)
            else:
                rom = "%02x {->%s:s}" % (b[0], target)
            ops = ["{->%s}" % target]
        elif m == "dbf":
            target = shape.target(operands[1])
            rom = "%s {->%s}" % (hexw(b, 0, 2), target)
            ops = [operands[0], "{->%s}" % target]
        elif mnemonic in MACROS:
            assert word(b, 0) == MACROS[mnemonic] and size == 8, (tid, text)
            flag = (long(b, 4) - G_FLAGS) * 8 + word(b, 2)
            hole = shape.hole("f", flag)
            rom = "%s {%s:f}" % (hexw(b, 0, 2), hole)
            ops = ["{%s}" % hole]
        elif m == "dc.w":
            hole = shape.hole("snd", word(b, 0))
            rom = "{%s:w}" % hole
            ops = ["{%s}" % hole]
        elif m == "jsr":
            name = abs_operand(operands[0])
            rom = "%s {call:%s}" % (hexw(b, 0, 2), name)
        elif m == "moveq":
            hole = shape.hole("n", b[1])
            rom = "%02x {%s:B}" % (b[0], hole)
            ops = ["#{%s}" % hole, operands[1]]
        elif m in ("cmpi.b", "cmpi.w", "andi.b", "andi.w", "subi.b", "move.b", "btst") and operands[0].startswith("#"):
            kind = "w" if m.endswith(".w") else "b"
            dest = operands[1]
            if m == "move.b" and re.match(r"^#ITM_", operands[0]):
                base = "item"
            elif m == "btst":
                base = "bit"
            elif m == "move.b":
                base = "k"
            elif m.startswith("cmpi.w") and abs_operand(dest) == "Player_X":
                base = "xy"
            elif m.startswith("cmpi.w") and abs_operand(dest) == "Player_SubX":
                base = "sxy"
            else:
                base = imm_name(dest)
            value = word(b, 2)
            hole = shape.hole(base, value if kind == "w" else value & 0xFF)
            parts = [hexw(b, 0, 2), "{%s:%s}" % (hole, kind)]
            rest = 4
            if base == "xy":
                n = hole[2:]
                shape.binders += [("read", "x" + "c" + n, "%s>>8" % hole), ("read", "y" + "c" + n, "%s&255" % hole),
                                  ("write", hole, "xc%s*256+yc%s" % (n, n))]
            if base == "sxy":
                n = hole[3:]
                shape.binders += [("read", "sxc" + n, "%s>>8" % hole), ("read", "syc" + n, "%s&255" % hole),
                                  ("write", hole, "sxc%s*256+syc%s" % (n, n))]
            if base in ("u", "pu"):
                n = hole[len(base):]
                var = ("o" if base == "u" else "po") + n
                shape.binders += [("read", var, "%s/%d-1" % (hole, SPRITE_SIZE)), ("write", hole, "(%s+1)*%d" % (var, SPRITE_SIZE)),
                                  ("where", "%s>=0&&%s<=14" % (var, var), "names a sprite slot past the game's 15 (0-14)")]
            dop = dest
            if abs_operand(dest) and not fixed_abs(dest):
                sh = sprite_hole(dest, rest)
                assert sh, (tid, text)
                parts.append("{%s:l}" % sh)
                dop = "({%s}).l" % sh
                rest += 4
            elif re.match(r"^\$[0-9A-F]+\(a0\)$", dest):
                disp = word(b, rest)
                if disp >= SPRITE_SIZE:
                    dh = shape.hole("d", disp)
                    slot = "t" + dh[1:]
                    off = disp % SPRITE_SIZE
                    shape.binders += [("read", slot, "%s/%d" % (dh, SPRITE_SIZE)), ("write", dh, "%s*%d+%d" % (slot, SPRITE_SIZE, off)),
                                      ("where", "%s>=0&&%s<=14" % (slot, slot), "names a sprite slot past the game's 15 (0-14)")]
                    parts.append("{%s:w}" % dh)
                    dop = "{%s}(a0)" % dh
                    rest += 2
            if rest < size:
                parts.append(hexw(b, rest, size - rest))
            rom = " ".join(parts)
            ops = ["#{%s}" % hole, dop]
        elif m in ("tst.b", "tst.w", "lea", "move.b", "move.w", "cmp.b", "bclr") and not (m == "lea" and operands[-1] == "a0") and any(
                abs_operand(o) and not fixed_abs(o) and re.match(r"^Sprite\d+_", abs_operand(o)) for o in operands):
            idx = next(i for i, o in enumerate(operands) if abs_operand(o) and re.match(r"^Sprite\d+_", abs_operand(o)))
            at = 2
            sh = sprite_hole(operands[idx], at)
            assert sh, (tid, text)
            parts = [hexw(b, 0, 2), "{%s:l}" % sh]
            if at + 4 < size:
                parts.append(hexw(b, at + 4, size - at - 4))
            rom = " ".join(parts)
            ops[idx] = "({%s}).l" % sh
        elif m in ("tst.b", "bclr") and re.match(r"^\$[0-9A-F]+\(a0\)$", operands[-1]) and word(b, size - 2) >= SPRITE_SIZE:
            disp = word(b, size - 2)
            dh = shape.hole("d", disp)
            slot = "t" + dh[1:]
            off = disp % SPRITE_SIZE
            shape.binders += [("read", slot, "%s/%d" % (dh, SPRITE_SIZE)), ("write", dh, "%s*%d+%d" % (slot, SPRITE_SIZE, off)),
                              ("where", "%s>=0&&%s<=14" % (slot, slot), "names a sprite slot past the game's 15 (0-14)")]
            rom = "%s {%s:w}" % (hexw(b, 0, size - 2), dh)
            ops[-1] = "{%s}(a0)" % dh
        elif m in ("tst.b", "bclr") and operands[-1] == "FallRate(a0)" and tid == "TA_00":
            # The scan's first slot, written with the field's name: a slot hole like the others
            disp = word(b, size - 2)
            dh = shape.hole("d", disp)
            slot = "t" + dh[1:]
            shape.binders += [("read", slot, "%s/%d" % (dh, SPRITE_SIZE)), ("write", dh, "%s*%d+%d" % (slot, SPRITE_SIZE, disp % SPRITE_SIZE)),
                              ("where", "%s>=0&&%s<=14" % (slot, slot), "names a sprite slot past the game's 15 (0-14)")]
            rom = "%s {%s:w}" % (hexw(b, 0, size - 2), dh)
            ops[-1] = "{%s}(a0)" % dh
        elif m == "bset" and operands[0] == "d0":
            fb = long(b, 2) - G_FLAGS
            hole = shape.hole("fb", fb)
            rom = "%s {%s:a}" % (hexw(b, 0, 2), hole)
            ops[1] = "({%s}).l" % hole
        elif m == "move.b" and abs_operand(operands[0]) and abs_operand(operands[0]).startswith("g_Flags+"):
            fb = long(b, 2) - G_FLAGS
            hole = shape.hole("fb", fb)
            rom = "%s {%s:a}" % (hexw(b, 0, 2), hole)
            ops[0] = "({%s}).l" % hole
        if rom is None:
            # Fixed: every byte as the ROM has it
            rom = " ".join(hexw(b, i, 2) for i in range(0, size, 2))
        shape.lines.append((pending_label, rom, m if mnemonic not in MACROS else mnemonic.lower(), ops))
        pending_label = ""
        address += size
    return shape


def shape_key(shape):
    # The binders too: a sprite field's hole holds an address whose field the binder knows
    return repr(([(l[0], l[1], l[2], l[3]) for l in shape.lines], shape.binders))


def c_string(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("disasm")
    ap.add_argument("--dump", action="store_true")
    ap.add_argument("--out")
    ap.add_argument("--annotations", default=str(pathlib.Path(__file__).resolve().parent / "condition_templates.yaml"))
    args = ap.parse_args()
    root = pathlib.Path(args.disasm)
    blocks = read_source(root / "code" / "scripthandling" / "triggeractions.asm")
    labels, code = read_listing(root / "landstalker_us.lst")
    rom = (root / "landstalker_us.bin").read_bytes()

    shapes = collections.OrderedDict()
    for tid, items in blocks.items():
        start = labels[tid]
        sizes, address = {}, start
        code_items = [item for item in items if item[0] == "code"]
        for n, item in enumerate(code_items):
            if item[1] in MACROS:
                size = 8
            else:
                # The listing leaves out the macros' lines: the next listed line is past them
                macros = 0
                while n + 1 + macros < len(code_items) and code_items[n + 1 + macros][1] in MACROS:
                    macros += 1
                nxt = next(a for a in code if a > address)
                assert address in code, (tid, item, hex(address))
                size = nxt - address - 8 * macros
                if item[1].lower() == "trap":
                    size = 2
            sizes[id(item)] = size
            address += size
        shape = generalise(tid, items, rom, start, sizes, None)
        key = shape_key(shape)
        if key not in shapes:
            shapes[key] = (shape, [])
        shapes[key][1].append((tid, shape.values))

    if args.dump:
        for n, (key, (shape, users)) in enumerate(shapes.items()):
            print("=== %s  (%d) %s" % (users[0][0], len(users), " ".join(u[0] for u in users)))
            for line in shape.lines:
                print("   %-4s %-28s %-10s %s" % (line[0], line[1], line[2], ",".join(line[3])))
            for b in shape.binders:
                print("   binder", b)
            for tid, values in users:
                print("   %s: %s" % (tid, " ".join("%s=%X" % kv for kv in values.items())))
        print("%d handlers, %d shapes" % (sum(len(u) for _, u in shapes.values()), len(shapes)), file=sys.stderr)
        return

    notes = yaml.safe_load(pathlib.Path(args.annotations).read_text())
    out = []
    out.append("// Generated by tools/gen_condition_templates.py from the disassembly's triggeractions.asm, the US")
    out.append("// listing and ROM, and tools/condition_templates.yaml (the patterns). Do not edit: edit those.")
    used = set()
    for key, (shape, users) in shapes.items():
        first = users[0][0]
        if first not in notes:
            sys.exit("no annotation for the shape of %s (%s)" % (first, " ".join(u[0] for u in users)))
        note = notes[first]
        used.add(first)
        if sorted(note.get("ids", [])) != sorted(u[0] for u in users):
            sys.exit("%s's annotation lists %s, the shape is used by %s" % (first, note.get("ids"), [u[0] for u in users]))
        # alias: {s2: s1} - holes the handler keeps equal (e.g. one sprite's fields): the auto binders
        # of s2 are written in s1, and s2 is no variable of its own
        alias = note.get("alias", {})

        def rename(expr):
            for a, b in alias.items():
                expr = re.sub(r"\b%s\b" % a, b, expr)
            return expr
        auto_reads = [(v, e) for k, v, e in shape.binders if k == "read" and v not in alias]
        auto_writes = [(v, rename(e)) for k, v, e in shape.binders if k == "write"]
        auto_wheres = []
        for k, v, e in shape.binders:
            if k == "where" and (rename(v), e) not in auto_wheres:
                auto_wheres.append((rename(v), e))
        # The annotations' read and write entries replace the auto ones of the same name
        def merged(auto, extra):
            names = [x[0] for x in extra]
            return [x for x in auto if x[0] not in names] + extra
        reads = merged(auto_reads, [tuple(x) for x in note.get("read", [])])
        writes = merged(auto_writes, [tuple(x) for x in note.get("write", [])])
        wheres = auto_wheres + [tuple(x) for x in note.get("where", [])]
        out.append("{")
        out.append("    %s, // %s" % (c_string(first), " ".join(u[0] for u in users)))
        out.append("    {")
        for label, romtext, mnemonic, ops in shape.lines:
            out.append("        { %s, %s, %s, { %s } }," % (c_string(label), c_string(romtext), c_string(mnemonic), ", ".join(c_string(o) for o in ops)))
        out.append("    },")
        for title, pairs in (("read", reads), ("write", writes), ("where", wheres)):
            out.append("    { %s }," % ", ".join("{ %s, %s }" % (c_string(str(a)), c_string(str(b))) for a, b in pairs))
        out.append("    %s" % c_string(note["pattern"].strip() + "\n"))
        out.append("},")
    unused = set(notes) - used
    if unused:
        sys.exit("annotations for no shape: %s" % sorted(unused))
    text = "\n".join(out) + "\n"
    if args.out:
        pathlib.Path(args.out).write_text(text)
    else:
        sys.stdout.write(text)
    print("%d handlers, %d templates" % (sum(len(u) for _, u in shapes.values()), len(shapes)), file=sys.stderr)


if __name__ == "__main__":
    main()
