#!/usr/bin/env python3
"""Writes the room actions' code templates (RoomActionTemplates.inc) from the disassembly.

    gen_room_action_templates.py <disassembly dir> [--dump] [--out RoomActionTemplates.inc]
                                 [--annotations room_action_templates.yaml]

Reads DoCustomRoomActions' text (code/maps/customroomactions1.asm, then the BigTreeLocations
incbin, then code/maps/customroomactions2.asm, in the order landstalker_us.asm includes them),
landstalker_us.lst (each line's address) and landstalker_us.bin (its bytes). The chain is guarded
branches: cmpi.w #room,(g_CurrentRoom).l or (g_OriginalRoom).l, or cmpi.b #track,(g_BGM).l, then
bne to the next guard. Each branch's body (the code between its bne and the next guard) becomes a
code shape: each instruction's bytes, with holes where the values are, and its mnemonic and
operands as the disassembly writes them. Bodies with the same shape share a template. Each
template's YAML pattern (the entry, without its room) and binders are written by hand in the
annotations file, keyed by the template's first entry (E00: the chain's first branch); this script
joins them and checks that every template has one.

It also writes the helpers' templates (HideSpriteAtD0, MoveSprite, SetSpriteZ, SetSpriteFacing,
SetSpriteRotationAnimFlags, j_HideSprite, HideSprite, MoveSpriteOffscreen): their bytes, with
their branches and calls, by which liblandstalker finds them in a ROM by their code, not by their
address.

--dump prints each shape with its entries' hole values, for writing the annotations.

The output is committed as data, as gen_condition_templates.py's is. Its correctness is proven by
liblandstalker's room actions tests (every entry of all six releases matches exactly one template,
reads back as the golden file, and writes back to the same bytes and text), not trusted.
"""
import argparse
import collections
import pathlib
import re
import sys

import yaml

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from gen_condition_templates import (BRANCH, MACROS, G_FLAGS, SPRITE1_X, SPRITE_SIZE, c_string, hexw, long,  # noqa: E402
                                     read_listing, split_operands, word)

CHAIN = "DoCustomRoomActions"
GUARD_RAM = {"g_CurrentRoom": "room", "g_OriginalRoom": "original_room", "g_BGM": "music"}
EXITS = {"EndCustomRoomAction": "_done", "_Done": "_done"}
# The routines the chain calls, and where their code is: (file, first label, the label after them)
HELPERS = [
    ("HideSpriteAtD0", "code/maps/roomspriteflags.asm", "HideSpriteAtD0", "MoveSprite"),
    ("MoveSprite", "code/maps/roomspriteflags.asm", "MoveSprite", "SetSpriteZ"),
    ("SetSpriteZ", "code/maps/roomspriteflags.asm", "SetSpriteZ", None),
    ("SetSpriteFacing", "code/maps/roomspriteflags.asm", "SetSpriteFacing", "CheckRoomFlagsToHideSprites"),
    ("SetSpriteRotationAnimFlags", "code/maps/loadroomsprites.asm", "SetSpriteRotationAnimFlags", "GetSpriteDims"),
    ("j_HideSprite", "code/sprites/spritefuncsjumptable2.asm", "j_HideSprite", "j_RunEnemyAI"),
    ("MoveSpriteOffscreen", "code/gamelogic/ai/enemyaicommon.asm", "MoveSpriteOffscreen", "HideSprite"),
    ("HideSprite", "code/gamelogic/ai/enemyaicommon.asm", "HideSprite", "FinishGhostRespawn"),
]
HELPER_NAMES = {h[0] for h in HELPERS}
# SetSpriteZ ends at its rts: the unreferenced FallRate setter after it has no label
HELPER_ENDS_AT_RTS = {"SetSpriteZ"}
FIXED_RAM = {"Player_X": "x", "Player_Y": "y", "g_ControllerPlayback": "pb"}


def read_lines(path):
    """("label", name) / ("code", mnemonic, operands, text) items of a file."""
    out = []
    for raw in path.read_text().splitlines():
        line = raw.split(";")[0].rstrip()
        if not line.strip():
            continue
        label = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):?(\s+(.*))?$", line)
        if not line[0].isspace() and label:
            rest = (label.group(3) or "").strip()
            if rest in ("module",) or rest.startswith("include") or rest.startswith("incbin"):
                continue
            out.append(("label", label.group(1)))
            if rest:
                parts = rest.split(None, 1)
                out.append(("code", parts[0], split_operands(parts[1]) if len(parts) > 1 else [], rest))
            continue
        parts = line.strip().split(None, 1)
        if parts[0] == "modend":
            continue
        out.append(("code", parts[0], split_operands(parts[1]) if len(parts) > 1 else [], line.strip()))
    return out


def sizes_of(items, start, code, ends):
    """Each code item's address and size. ends: address -> where the code before a gap stops."""
    out = []
    address = start
    code_items = [i for i in items if i[0] == "code"]
    for n, item in enumerate(code_items):
        if item[1] in MACROS:
            size = 8
        else:
            macros = 0
            while n + 1 + macros < len(code_items) and code_items[n + 1 + macros][1] in MACROS:
                macros += 1
            assert address in code, (item, hex(address))
            nxt = next(a for a in code if a > address)
            limit = min([e for e in ends if e > address] or [nxt])
            size = min(nxt, limit) - address - 8 * macros
        out.append((item, address, size))
        address += size
    return out


class Shape:
    def __init__(self):
        self.lines = []      # (label, rom, mnemonic, operands)
        self.holes = []
        self.values = {}
        self.binders = []    # (kind, var, expr)
        self.counts = collections.Counter()
        self.local = {}

    def hole(self, base, value):
        self.counts[base] += 1
        name = "%s%d" % (base, self.counts[base])
        self.holes.append(name)
        self.values[name] = value
        return name

    def target(self, label, own):
        if label in EXITS:
            return EXITS[label]
        if label in HELPER_NAMES and label not in own:
            return label
        if label not in self.local:
            self.local[label] = "L%d" % (len(self.local) + 1)
        return self.local[label]


def slot_binders(shape, hole, base, field_offset):
    slot = "s" + hole
    shape.binders.append(("read", slot, "(%s-%d)/%d" % (hole, base + field_offset, SPRITE_SIZE)))
    shape.binders.append(("write", hole, "%d+%s*%d" % (base + field_offset, slot, SPRITE_SIZE)))
    shape.binders.append(("where", "%s>=0&&%s<=14" % (slot, slot), "names a sprite slot past the game's 15 (0-14)"))


def generalise(name, lines, rom_bytes, gap_label=None, fixed=False):
    """lines: (item or "gap", address, size). fixed: a helper's (every byte fixed but branches)."""
    shape = Shape()
    own = {item[1] for item, _, _ in lines if item != "gap" and item[0] == "label"}
    pending = ""
    previous = None
    for item, address, size in lines:
        if item == "gap":
            shape.lines.append(("", "{gap}", "{gap}", []))
            continue
        if item[0] == "label":
            pending = shape.target(item[1], own)
            continue
        _, mnemonic, operands, text = item
        b = rom_bytes[address:address + size]
        m = mnemonic.lower()
        rom, ops = None, list(operands)

        def absolute(op):
            inner = re.match(r"^\((.+)\)\.l$", op)
            return inner.group(1) if inner else None

        def sprite(op, at):
            sm = re.match(r"^Sprite(\d+)_([A-Za-z]+)$", absolute(op) or "")
            if not sm:
                return None
            value = long(b, at)
            offset = (value - SPRITE1_X) % SPRITE_SIZE
            hole = shape.hole("e", value)
            slot_binders(shape, hole, SPRITE1_X, offset)
            return hole

        def a0_disp(op, at):
            # (SPRITE_SIZE*k+Field)(a0) etc.: a slot k >= 1 from Sprite1 (a0); the field fixed
            if not op.endswith("(a0)") or op == "(a0)":
                return None
            disp = word(b, at)
            if disp < SPRITE_SIZE:
                return None
            hole = shape.hole("d", disp)
            slot = "s" + hole
            off = disp % SPRITE_SIZE
            shape.binders += [("read", slot, "%s/%d" % (hole, SPRITE_SIZE)), ("write", hole, "%s*%d+%d" % (slot, SPRITE_SIZE, off)),
                              ("where", "%s>=1&&%s<=14" % (slot, slot), "names a sprite slot past the game's 15 (0-14)")]
            return hole

        br = BRANCH.match(m)
        if fixed and not br and m not in ("jsr", "jmp", "dbf"):
            rom = " ".join(hexw(b, i, 2) for i in range(0, size, 2))
        elif br:
            target = shape.target(operands[0], own)
            if br.group(2) == "w":
                rom = "%s {->%s}" % (hexw(b, 0, 2), target)
            else:
                rom = "%02x {->%s:s}" % (b[0], target)
            ops = ["{->%s}" % target]
        elif m == "dbf":
            target = shape.target(operands[1], own)
            rom = "%s {->%s}" % (hexw(b, 0, 2), target)
            ops = [operands[0], "{->%s}" % target]
        elif m in ("jsr", "jmp") and absolute(operands[0]):
            callee = absolute(operands[0])
            rom = "%s {call:%s}" % (hexw(b, 0, 2), callee)
            ops = ["({call:%s}).l" % callee]
        elif m == "jmp" and re.match(r"^[A-Za-z_]\w*\(pc\)$", operands[0]):
            callee = operands[0][:-4]
            rom = "%s {->%s}" % (hexw(b, 0, 2), callee)
            ops = ["{->%s}(pc)" % callee]
        elif mnemonic in MACROS:
            assert word(b, 0) == MACROS[mnemonic] and size == 8, (name, text)
            flag = (long(b, 4) - G_FLAGS) * 8 + word(b, 2)
            hole = shape.hole("f", flag)
            rom = "%s {%s:f}" % (hexw(b, 0, 2), hole)
            ops = ["{%s}" % hole]
            m = mnemonic.lower()
        elif m == "lea" and gap_label and operands[0] == "%s(pc)" % gap_label:
            hole = shape.hole("_list", word(b, 2))
            rom = "%s {%s:w}" % (hexw(b, 0, 2), hole)
            ops = ["{%s}(pc)" % hole, operands[1]]
        elif m == "move.w" and previous and previous[0] == "lea" and gap_label and previous[1][0] == "%s(pc)" % gap_label:
            # The scan's count, one less than the list's: RoomData's
            hole = shape.hole("_count", word(b, 2))
            rom = "%s {%s:w}" % (hexw(b, 0, 2), hole)
            ops = ["#{%s}" % hole, operands[1]]
        elif m == "moveq":
            hole = shape.hole("n", b[1])
            rom = "%02x {%s:B}" % (b[0], hole)
            ops = ["#{%s}" % hole, operands[1]]
        elif m in ("move.b", "move.w", "cmpi.b", "cmpi.w", "andi.b", "ori.b") and operands[0].startswith("#") \
                and not operands[0].startswith("#($FF-") and not (m == "ori.b" and operands[1].endswith("(a1)")):
            kind = "w" if m.endswith(".w") else "b"
            dest = operands[1]
            value = word(b, 2) if kind == "w" else word(b, 2) & 0xFF
            base = {"d0": "k", "d1": "q"}.get(dest)
            if base is None:
                base = FIXED_RAM.get(absolute(dest) or "", "v")
            if m.startswith("andi"):
                base = "m"
            if m.startswith("cmpi") and dest == "d0":
                base = "c"
            hole = shape.hole(base, value)
            parts = [hexw(b, 0, 2), "{%s:%s}" % (hole, kind)]
            rest = 4
            dop = dest
            ab = absolute(dest)
            if ab and ab.startswith("g_Flags+"):
                fb = shape.hole("fb", long(b, rest) - G_FLAGS)
                parts.append("{%s:a}" % fb)
                dop = "({%s}).l" % fb
                rest += 4
            elif ab and re.match(r"^Sprite\d+_", ab):
                sh = sprite(dest, rest)
                parts.append("{%s:l}" % sh)
                dop = "({%s}).l" % sh
                rest += 4
            else:
                dh = a0_disp(dest, rest)
                if dh:
                    parts.append("{%s:w}" % dh)
                    dop = "{%s}(a0)" % dh
                    rest += 2
            if rest < size:
                parts.append(hexw(b, rest, size - rest))
            rom = " ".join(parts)
            ops = ["#{%s}" % hole, dop]
        elif m in ("tst.b", "move.b") and absolute(operands[0]) and absolute(operands[0]).startswith("g_Flags+"):
            fb = shape.hole("fb", long(b, 2) - G_FLAGS)
            rom = "%s {%s:a}" % (hexw(b, 0, 2), fb)
            if size > 6:
                rom += " " + hexw(b, 6, size - 6)
            ops[0] = "({%s}).l" % fb
        elif m in ("clr.w", "bclr", "lea") and any(re.match(r"^Sprite\d+_", absolute(o) or "") for o in operands) \
                and not (m == "lea" and operands[-1] in ("a0", "a5")):
            idx = next(i for i, o in enumerate(operands) if re.match(r"^Sprite\d+_", absolute(o) or ""))
            at = size - 4 if m != "lea" else 2
            sh = sprite(operands[idx], at)
            parts = [hexw(b, 0, at), "{%s:l}" % sh]
            if at + 4 < size:
                parts.append(hexw(b, at + 4, size - at - 4))
            rom = " ".join(parts)
            ops[idx] = "({%s}).l" % sh
        elif m in ("bset",) and operands[0].startswith("#"):
            dh = a0_disp(operands[1], size - 2)
            if dh:
                rom = "%s {%s:w}" % (hexw(b, 0, size - 2), dh)
                ops[1] = "{%s}(a0)" % dh
        if rom is None:
            rom = " ".join(hexw(b, i, 2) for i in range(0, size, 2))
        shape.lines.append((pending, rom, m, ops))
        pending = ""
        previous = (m, operands)
    return shape


def shape_key(shape):
    return repr(([(l[0], l[1], l[2], l[3]) for l in shape.lines], shape.binders))


def entries(items, sized):
    """The chain's branches: (guard key, guard value, body (item, address, size) list, continues)."""
    address_of = {id(item): (a, s) for item, a, s in sized}
    out = []
    i = 0
    n = len(items)
    # Skip to the chain's first label
    while not (items[i][0] == "label" and items[i][1] == CHAIN):
        i += 1
    i += 1
    while i < n:
        item = items[i]
        if item[0] == "label":
            i += 1
            continue
        if item[1].lower() == "nop":
            return out
        guard, bne = items[i], items[i + 1]
        g = re.match(r"^\((\w+)\)\.l$", guard[2][1])
        assert guard[1].lower() in ("cmpi.w", "cmpi.b") and g and g.group(1) in GUARD_RAM, guard
        assert bne[1].lower() in ("bne.s", "bne.w"), bne
        next_label = bne[2][0]
        a, s = address_of[id(guard)]
        b = address_of[id(bne)]
        i += 2
        body = []
        while not (items[i] != "gap" and items[i][0] == "label" and items[i][1] == next_label):
            it = items[i]
            if it == "gap":
                body.append(("gap", 0, 0))
            elif it[0] == "label":
                body.append((it, 0, 0))
            else:
                body.append((it,) + address_of[id(it)])
            i += 1
        out.append((GUARD_RAM[g.group(1)], guard, (a, s), bne, b, body))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("disasm")
    ap.add_argument("--dump", action="store_true")
    ap.add_argument("--out")
    ap.add_argument("--annotations", default=str(pathlib.Path(__file__).resolve().parent / "room_action_templates.yaml"))
    args = ap.parse_args()
    root = pathlib.Path(args.disasm)
    labels, code = read_listing(root / "landstalker_us.lst")
    rom = (root / "landstalker_us.bin").read_bytes()

    # The chain: file 1, the gap (the main file's incbin between the two includes), file 2
    main_text = (root / "landstalker_us.asm").read_text()
    inc = re.search(r"^(\w+):\s+include\s+\"(code/maps/customroomactions1\.asm)\"\s*\n(\w+):\s+incbin\s+\"[^\"]+\"\s*\n(\w+):\s+include\s+\"(code/maps/customroomactions2\.asm)\"",
                    main_text, re.M)
    assert inc, "the main file doesn't include the room actions as this expects"
    gap_label, second = inc.group(3), inc.group(4)
    file1 = read_lines(root / inc.group(2))
    file2 = read_lines(root / inc.group(5))
    ends = [labels[gap_label]]
    sized1 = sizes_of(file1, labels[CHAIN] if file1[0] == ("label", CHAIN) else labels[inc.group(1)], code, ends)
    sized2 = sizes_of(file2, labels[second], code, [])
    items = file1 + ["gap"] + file2
    sized = sized1 + sized2
    chain = entries(items, sized)

    shapes = collections.OrderedDict()
    for n, (key, guard, _, bne, _, body) in enumerate(chain):
        eid = "E%02d" % n
        shape = generalise(eid, body, rom, gap_label)
        k = shape_key(shape)
        if k not in shapes:
            shapes[k] = (shape, [])
        shapes[k][1].append((eid, shape.values, guard[3]))

    helpers = []
    for hname, path, first, after in HELPERS:
        hitems = read_lines(root / path)
        start = next(i for i, it in enumerate(hitems) if it == ("label", first))
        end = len(hitems)
        if after:
            end = next(i for i, it in enumerate(hitems) if it == ("label", after))
        block = hitems[start:end]
        if hname in HELPER_ENDS_AT_RTS:
            stop = next(i for i, it in enumerate(block) if it[0] == "code" and it[1] == "rts")
            block = block[:stop + 1]
        hsized = sizes_of(block, labels[first], code, [])
        lines, k = [], 0
        for it in block:
            if it[0] == "label":
                lines.append((it, 0, 0))
            else:
                lines.append(hsized[k])
                k += 1
        helpers.append((hname, generalise(hname, lines, rom, None, fixed=True)))

    if args.dump:
        for key, (shape, users) in shapes.items():
            print("=== %s  (%d) %s" % (users[0][0], len(users), " ".join(u[0] for u in users)))
            for line in shape.lines:
                print("   %-4s %-34s %-10s %s" % (line[0], line[1], line[2], ",".join(line[3])))
            for b in shape.binders:
                print("   binder", b)
            for eid, values, guard in users:
                print("   %s: %s   [%s]" % (eid, " ".join("%s=%X" % kv for kv in values.items()), guard))
        for hname, shape in helpers:
            print("=== helper %s" % hname)
            for line in shape.lines:
                print("   %-4s %-34s %-10s %s" % (line[0], line[1], line[2], ",".join(line[3])))
        print("%d entries, %d shapes" % (len(chain), len(shapes)), file=sys.stderr)
        return

    notes = yaml.safe_load(pathlib.Path(args.annotations).read_text())
    out = ["// Generated by tools/gen_room_action_templates.py from the disassembly's customroomactions1.asm and",
           "// customroomactions2.asm, the helpers' code, the US listing and ROM, and",
           "// tools/room_action_templates.yaml (the patterns). Do not edit: edit those.",
           "#ifdef ROOM_ACTION_HELPERS"]
    for hname, shape in helpers:
        out.append("{")
        out.append("    %s," % c_string(hname))
        out.append("    {")
        for label, romtext, mnemonic, ops in shape.lines:
            out.append("        { %s, %s, %s, { %s } }," % (c_string(label), c_string(romtext), c_string(mnemonic), ", ".join(c_string(o) for o in ops)))
        out.append("    },")
        out.append("    {}, {}, {}, \"\"")
        out.append("},")
    out.append("#else")
    used = set()
    for key, (shape, users) in shapes.items():
        first = users[0][0]
        if first not in notes:
            sys.exit("no annotation for the shape of %s (%s)" % (first, " ".join(u[0] for u in users)))
        note = notes[first]
        used.add(first)
        if sorted(note.get("ids", [])) != sorted(u[0] for u in users):
            sys.exit("%s's annotation lists %s, the shape is used by %s" % (first, note.get("ids"), [u[0] for u in users]))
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

        def merged(auto, extra):
            names = [x[0] for x in extra]
            return [x for x in auto if x[0] not in names] + extra
        reads = merged(auto_reads, [tuple(x) for x in note.get("read", [])])
        writes = merged(auto_writes, [tuple(x) for x in note.get("write", [])])
        wheres = auto_wheres + [tuple(x) for x in note.get("where", [])]
        name = first + ("*" if note.get("preferred") else "")
        out.append("{")
        out.append("    %s, // %s" % (c_string(name), " ".join(u[0] for u in users)))
        out.append("    {")
        for label, romtext, mnemonic, ops in shape.lines:
            out.append("        { %s, %s, %s, { %s } }," % (c_string(label), c_string(romtext), c_string(mnemonic), ", ".join(c_string(o) for o in ops)))
        out.append("    },")
        for title, pairs in (("read", reads), ("write", writes), ("where", wheres)):
            out.append("    { %s }," % ", ".join("{ %s, %s }" % (c_string(str(a)), c_string(str(b))) for a, b in pairs))
        out.append("    %s" % c_string(note["pattern"].strip() + "\n"))
        out.append("},")
    out.append("#endif")
    unused = set(notes) - used
    if unused:
        sys.exit("annotations for no shape: %s" % sorted(unused))
    text = "\n".join(out) + "\n"
    if args.out:
        pathlib.Path(args.out).write_text(text)
    else:
        sys.stdout.write(text)
    print("%d entries, %d templates, %d helpers" % (len(chain), len(shapes), len(helpers)), file=sys.stderr)


if __name__ == "__main__":
    main()
