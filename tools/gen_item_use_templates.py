#!/usr/bin/env python3
"""Writes the item-use code templates (ItemUseTemplates.inc) from the disassembly.

    gen_item_use_templates.py <disassembly dir> [--dump] [--out ItemUseTemplates.inc]
                              [--annotations item_use_templates.yaml]

Reads the item-use module's text in the order landstalker_us.asm includes it (code/items/
itemdispatch.asm, the two jump tables in code/pointertables/items, itemuse1.asm, the LightableRooms
incbin, itemuse2.asm, itempostuse.asm), the ItemMenuSelect code of code/inventory/
itemmenuassets.asm, landstalker_us.lst (each line's address) and landstalker_us.bin (its bytes).

Each handler the tables name (PreUseItemTable's {bra.w handler, id, $FF} entries, PostUseItemTable's
$80|id entries) becomes a code shape: each instruction's bytes, with holes where the values are,
and its mnemonic and operands as the disassembly writes them. A handler's code is its global
label's block, with the data it indexes (DeathStatueItemBonus) and without code no path reaches
(_orphanDogForm, kept as unreachable code). Handlers with the same shape share a template. Each
template's YAML pattern (the pass's Do and Data) and binders are written by hand in the
annotations file, keyed by the shape's first handler (Pre000: item 0's pre-use, Post027: item 27's
post-use); this script joins them and checks that every template has one.

It also writes the module's fixed routines (UseItem, PrintNothingHappenedString, the EkeEke heal,
CheckIfRoomIsLit, CheckForLifestock, ConsumeItem, the exits, RunItemPostUse, _orphanDogForm) and
ItemMenuSelect's extra texts, with holes for their values, by which liblandstalker finds them by
their code.

--dump prints each shape with its handlers' hole values, for writing the annotations.

The output is committed as data. Its correctness is proven by liblandstalker's item-use tests (every
handler of all six releases matches exactly one template, reads back to the same files from the ROM
and the disassembly, and writes back to the same bytes and text), not trusted.
"""
import argparse
import collections
import pathlib
import re
import sys

import yaml

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from gen_condition_templates import BRANCH, MACROS, G_FLAGS, c_string, hexw, long, read_listing, split_operands, word  # noqa: E402
from gen_room_action_templates import read_lines, sizes_of  # noqa: E402

EXITS = ("ReturnSuccess", "ReturnFailure", "ReturnSuccessAndEnablePostUse")
# The module's routines a handler branches to: matched by their own templates
MODULE_ROUTINES = ("ConsumeItem", "EkeEkeHealthRecover", "CheckIfRoomIsLit", "CheckForLifestock", "PrintNothingHappenedString")
# The fixed routines, by first label: (name, the label after them, holes: {line index: base name})
FIXED = [
    ("UseItem", "PrintNothingHappenedString"),
    ("PrintNothingHappenedString", None),
    ("EkeEkeHealthRecover", "ItemUseDetoxGrass"),
    ("CheckIfRoomIsLit", None),
    ("CheckForLifestock", "ItemUseShortcake"),
    ("ConsumeItem", "ReturnSuccessAndEnablePostUse"),
    ("ReturnSuccessAndEnablePostUse", "RunItemPostUse"),
    ("RunItemPostUse", "PostUseGarlic"),
]
# The values of the fixed routines: (routine, mnemonic, operand index) -> hole base; others fixed
FIXED_HOLES = {
    ("PrintNothingHappenedString", "move.w"): "s",
    ("EkeEkeHealthRecover", "cmpi.w"): "least",
    ("EkeEkeHealthRecover", "move.w"): "least",
    ("CheckForLifestock", "moveq"): "slots",
    ("CheckForLifestock", "cmpi.b#ITM_LIFESTOCK"): "item",
    ("CheckForLifestock", "dc.w"): "snd",
}
# The places the module's code takes a list's address: a foreign hole (read, never written)
PC_LISTS = {"PreUseItemTable": "_pre", "PostUseItemTable": "_post", "LightableRooms": "_lit"}


def read_listing_bytes(path):
    """read_listing, with lines of odd byte counts (dc.b) counted as holding bytes."""
    labels, code = {}, []
    for raw in path.read_text(errors="replace").splitlines():
        m = re.match(r"^([0-9A-F]{8}) ((?:[0-9A-F]{2,4} ?)*)\s+(.*)$", raw.rstrip("\r"))
        if not m:
            continue
        address = int(m.group(1), 16)
        data = m.group(2).strip()
        rest = m.group(3).strip()
        lab = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):", rest)
        if lab and not data:
            labels.setdefault(lab.group(1), address)
        if lab and data:
            labels.setdefault(lab.group(1), address)
        if data:
            code.append(address)
    return labels, sorted(set(code))


def module_items(root, labels, code):
    """The module's ("label"/"code"/"gap") items and their (item, address, size), in ROM order."""
    main_text = (root / "landstalker_us.asm").read_text()
    files = ["code/items/itemdispatch.asm", "code/pointertables/items/items_preusejmptable.asm",
             "code/pointertables/items/items_postusejmptable.asm", "code/items/itemuse1.asm", None,
             "code/items/itemuse2.asm", "code/items/itempostuse.asm"]
    for f in files:
        if f:
            assert f in main_text, f
    items, sized = [], []
    starts = {"code/items/itemdispatch.asm": labels["UseItem"], "code/pointertables/items/items_preusejmptable.asm": labels["PreUseItemTable"],
              "code/pointertables/items/items_postusejmptable.asm": labels["PostUseItemTable"],
              "code/items/itemuse1.asm": labels["ItemUseEkeEke"], "code/items/itemuse2.asm": labels["ItemUseGarlic"],
              "code/items/itempostuse.asm": labels["RunItemPostUse"]}
    for f in files:
        if f is None:
            items.append("gap")
            continue
        fi = []
        cond = None
        for it in read_lines(root / f):
            if it[0] == "code" and ":" in it[1]:
                # "Label:dc.b ..." (no space after the colon)
                name, mnemonic = it[1].split(":", 1)
                fi.append(("label", name))
                it = ("code", mnemonic, it[2], it[3].split(":", 1)[1])
            if it[0] == "code" and it[1].lower() == "if":
                cond = it[2][0]
                continue
            if it[0] == "code" and it[1].lower() == "endif":
                cond = None
                continue
            if cond and it[0] == "code":
                it = ("code", it[1], it[2], it[3], cond)
            fi.append(it)
        ends = [labels["LightableRooms"]] if f.endswith("itemuse1.asm") else []
        s = sizes_of(fi, starts[f], code, ends)
        items += [(f, it) for it in fi]
        sized += s
    return items, sized


class Shape:
    def __init__(self):
        self.lines = []      # (label, rom, mnemonic, operands)
        self.values = {}
        self.counts = collections.Counter()
        self.local = {}

    def hole(self, base, value):
        self.counts[base] += 1
        name = "%s%d" % (base, self.counts[base])
        self.values[name] = value
        return name

    def target(self, label, own):
        if label in EXITS or label in MODULE_ROUTINES and label not in own:
            return label
        if label.startswith("_"):
            if label not in self.local:
                self.local[label] = "L%d" % (len(self.local) + 1)
            return self.local[label]
        return label


def absolute(op):
    inner = re.match(r"^\((.+)\)\.l$", op)
    return inner.group(1) if inner else None


def generalise(lines, rom, fixed_name=None):
    """lines: (label or None, item, address, size). fixed_name: a fixed routine's (holes only per FIXED_HOLES)."""
    shape = Shape()
    own = {it[2][1] for _, it, _, _ in lines if it[0] == "label"} if False else set()
    for _, it, _, _ in lines:
        if it[1][0] == "label":
            own.add(it[1][1])
    pending = ""
    for _, (f, item), address, size in lines:
        if item[0] == "label":
            if item[1].startswith("_"):
                pending = shape.target(item[1], own)
            continue
        _, mnemonic, operands, text = item[:4]
        cond = item[4] if len(item) > 4 else ""
        b = rom[address:address + size]
        m = mnemonic.lower()
        rom_text, ops = None, list(operands)
        br = BRANCH.match(m)

        def imm_hole(base, kind, value):
            return shape.hole(base, value)
        if br:
            target = shape.target(operands[0], own)
            if br.group(2) == "w":
                rom_text = "%s {->%s}" % (hexw(b, 0, 2), target)
            else:
                rom_text = "%02x {->%s:s}" % (b[0], target)
            ops = ["{->%s}" % target]
        elif m == "dbf":
            target = shape.target(operands[1], own)
            rom_text = "%s {->%s}" % (hexw(b, 0, 2), target)
            ops = [operands[0], "{->%s}" % target]
        elif m in ("jsr", "jmp") and absolute(operands[0]):
            callee = absolute(operands[0])
            rom_text = "%s {call:%s}" % (hexw(b, 0, 2), callee)
            ops = ["({call:%s}).l" % callee]
        elif m == "jmp" and operands[0] == "(a0)":
            rom_text = hexw(b, 0, size)
        elif m == "lea" and re.match(r"^\w+\(pc\)$", operands[0]) and operands[0][:-4] in PC_LISTS:
            hole = PC_LISTS[operands[0][:-4]]
            shape.values[hole] = word(b, 2)
            rom_text = "%s {%s:w}" % (hexw(b, 0, 2), hole)
            ops = ["{%s}(pc)" % hole, operands[1]]
        elif mnemonic in MACROS:
            assert word(b, 0) == MACROS[mnemonic] and size == 8, text
            if fixed_name:
                rom_text = hexw(b, 0, size)
            else:
                hole = shape.hole("f", (long(b, 4) - G_FLAGS) * 8 + word(b, 2))
                rom_text = "%s {%s:f}" % (hexw(b, 0, 2), hole)
                ops = ["{%s}" % hole]
        elif m == "dc.w":
            key = (fixed_name, "dc.w")
            if fixed_name and key not in FIXED_HOLES:
                rom_text = hexw(b, 0, size)
            else:
                hole = shape.hole(FIXED_HOLES.get(key, "snd"), word(b, 0))
                rom_text = "{%s:w}" % hole
                ops = ["{%s}" % hole]
        elif m == "dc.b" and not fixed_name:
            hole = shape.hole("t", b[0])
            rom_text = "{%s:B}" % hole
            ops = ["{%s}" % hole]
        elif m == "dcb.b" and not fixed_name:
            hole = shape.hole("t", b[0])
            assert all(x == b[0] for x in b), (text, size, b.hex(), hex(address))
            rom_text = " ".join("{%s:B}" % hole for _ in range(size))
            ops = [operands[0], "{%s}" % hole]
        elif m == "moveq" and (not fixed_name or (fixed_name, "moveq") in FIXED_HOLES):
            hole = shape.hole(FIXED_HOLES.get((fixed_name, "moveq"), "n"), b[1])
            rom_text = "%02x {%s:B}" % (b[0], hole)
            ops = ["#{%s}" % hole, operands[1]]
        elif m in ("move.b", "move.w", "cmpi.b", "cmpi.w", "andi.b", "andi.w", "subi.b", "subi.w", "btst") \
                and operands and operands[0].startswith("#"):
            key = (fixed_name, m)
            key2 = (fixed_name, m + operands[0])
            if fixed_name and key not in FIXED_HOLES and key2 not in FIXED_HOLES:
                rom_text = hexw(b, 0, size)
            else:
                kind = "w" if m.endswith(".w") else "b"
                value = word(b, 2) if kind == "w" else word(b, 2) & 0xFF
                dest = operands[1]
                base = FIXED_HOLES.get(key2, FIXED_HOLES.get(key)) if fixed_name else None
                if base is None:
                    ab = absolute(dest) or ""
                    base = {"g_CurrentRoom": "r", "Player_X": "x", "Player_Y": "y", "Player_FloorHeight": "fh",
                            "g_GoldenStatueTimer": "tm", "Player_CurrentHealth": "hp"}.get(ab)
                    if base is None:
                        base = {"andi": "m", "subi": "sub", "btst": "bit", "cmpi": "c"}.get(m.split(".")[0], "k")
                        if m.startswith("move") and dest == "d1":
                            base = "q"
                        if m.startswith("move") and dest == "d6":
                            base = "rnd"
                hole = shape.hole(base, value)
                rom_text = "%s {%s:%s}" % (hexw(b, 0, 2), hole, kind)
                if size > 4:
                    rom_text += " " + hexw(b, 4, size - 4)
                ops = ["#{%s}" % hole, dest]
        if rom_text is None:
            rom_text = hexw(b, 0, size)
        shape.lines.append((pending + ("?" + cond if cond else ""), rom_text, m, ops))
        pending = ""
    return shape


def shape_key(shape):
    return repr([(l[0], l[1], l[2], l[3]) for l in shape.lines])


def table(items, path, rom, address):
    """The table's (id, handler label): the ids from the ROM's bytes (dc.b ITM_x / $80|ITM_x)."""
    rows = [fi[1] for fi in items if fi != "gap" and fi[0] == path and fi[1][0] == "code"]
    out = []
    for i in range(0, len(rows), 2):
        bra = rows[i]
        if bra[1].lower() != "bra.w":
            break
        a = address + 3 * i
        assert word(rom, a) == 0x6000 and rom[a + 5] == 0xFF, hex(a)
        out.append((rom[a + 4] & 0x7F, bra[2][0]))
    return out


def blocks_of(items, sized):
    """Global label -> its (label, item, address, size) lines, in order; and the label order."""
    by_id = {}
    k = 0
    lines = []
    for f_it in items:
        if f_it == "gap":
            lines.append(("gap", None, 0, 0))
            continue
        f, it = f_it
        if it[0] == "label":
            lines.append((None, (f, it), 0, 0))
        else:
            _, address, size = sized[k]
            k += 1
            lines.append((None, (f, it), address, size))
    blocks = collections.OrderedDict()
    current = None
    for line in lines:
        if line[0] == "gap":
            current = None
            continue
        f, it = line[1]
        if it[0] == "label" and not it[1].startswith("_"):
            current = blocks.setdefault(it[1], [])
        if current is not None:
            current.append(line)
    return blocks


def reachable(lines):
    """The lines of a handler block its entry reaches (local branches and fall-through)."""
    labels = {}
    for i, (_, (f, it), _, _) in enumerate(lines):
        if it[0] == "label":
            labels[it[1]] = i
    seen = set()
    todo = [0]
    while todo:
        i = todo.pop()
        while i < len(lines) and i not in seen:
            seen.add(i)
            it = lines[i][1][1]
            if it[0] == "label":
                i += 1
                continue
            m = it[1].lower()
            br = BRANCH.match(m)
            if br and it[2][0] in labels:
                todo.append(labels[it[2][0]])
            if m in ("rts", "jmp") or (br and br.group(1) == "bra"):
                break
            i += 1
    return seen


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("disasm")
    ap.add_argument("--dump", action="store_true")
    ap.add_argument("--out")
    ap.add_argument("--annotations", default=str(pathlib.Path(__file__).resolve().parent / "item_use_templates.yaml"))
    args = ap.parse_args()
    root = pathlib.Path(args.disasm)
    labels, code = read_listing_bytes(root / "landstalker_us.lst")
    rom = (root / "landstalker_us.bin").read_bytes()
    items, sized = module_items(root, labels, code)
    blocks = blocks_of(items, sized)
    pre = table(items, "code/pointertables/items/items_preusejmptable.asm", rom, labels["PreUseItemTable"])
    post = table(items, "code/pointertables/items/items_postusejmptable.asm", rom, labels["PostUseItemTable"])
    consts = {}
    for raw in (root / "code/constants/items.inc").read_text().splitlines() if (root / "code/constants/items.inc").exists() else []:
        m = re.match(r"^(ITM_\w+)\s*(?:equ|=)\s*\$?([0-9A-Fa-f]+)", raw.strip())
        if m:
            consts[m.group(1)] = int(m.group(2), 16)

    handlers = []  # (id, pass, label, lines)
    for ident, label in pre:
        handlers.append(("Pre", ident, label))
    for ident, label in post:
        handlers.append(("Post", ident, label))
    shapes = collections.OrderedDict()
    for pas, ident, label in handlers:
        lines = list(blocks[label])
        # The data it indexes
        names = list(blocks.keys())
        nxt = names.index(label) + 1
        if nxt < len(names) and names[nxt] == "DeathStatueItemBonus":
            lines += blocks["DeathStatueItemBonus"]
        seen = reachable(lines)
        keep = [l for i, l in enumerate(lines) if i in seen or l[1][1][0] == "code" and l[1][1][1].lower().startswith("dc")
                or l[1][1] == ("label", "DeathStatueItemBonus")]
        shape = generalise(keep, rom)
        k = shape_key(shape)
        if k not in shapes:
            shapes[k] = (shape, [])
        shapes[k][1].append(("%s%03d" % (pas, ident), shape.values, label))
        # A release without the define: the shape without its conditional lines
        conds = sorted({l[0].split("?", 1)[1] for l in shape.lines if "?" in l[0]})
        for cond in conds:
            keep2 = [l for l in keep if not (l[1][1][0] == "code" and len(l[1][1]) > 4 and l[1][1][4] == cond)]
            variant = generalise(keep2, rom)
            k2 = shape_key(variant) + cond
            if k2 not in shapes:
                shapes[k2] = (variant, [])
            shapes[k2][1].append(("%s%03d-%s" % (pas, ident, cond), variant.values, label))

    fixed = []
    for name, after in FIXED:
        lines = []
        names = list(blocks.keys())
        i = names.index(name)
        while True:
            lines += blocks[names[i]]
            i += 1
            if after is None or i >= len(names) or names[i] == after or names[i] in [h[2] for h in handlers]:
                break
        if name == "ReturnSuccessAndEnablePostUse":
            pass
        fixed.append((name, generalise(lines, rom, fixed_name=name)))
    # Unreachable code: the lines of handler blocks no path reaches
    orphan = []
    for pas, ident, label in handlers:
        lines = blocks[label]
        seen = reachable(lines)
        rest = [l for i, l in enumerate(lines) if i not in seen and not (l[1][1][0] == "code" and (l[1][1][1].lower().startswith("dc") or ":" in l[1][1][1]))
                and l[1][1] != ("label", "DeathStatueItemBonus")]
        if rest:
            orphan.append(("Unreachable", generalise(rest, rom, fixed_name="Unreachable")))
    fixed += orphan
    # ItemMenuSelect's extra texts: from the use string's print to _imsDone, and the three printers
    menu_lines = read_lines(root / "code/inventory/itemmenuassets.asm")
    menu_lines = menu_lines[menu_lines.index(("label", "ItemMenuSelect")):]
    lst_start = labels["ItemMenuSelect"]
    msized = sizes_of(menu_lines, lst_start, code, [])
    k = 0
    mlines = []
    for it in menu_lines:
        if it[0] == "label":
            mlines.append((None, ("m", it), 0, 0))
        else:
            _, a, s = msized[k]
            k += 1
            mlines.append((None, ("m", it), a, s))
    start = next(i for i, l in enumerate(mlines) if l[1][1][0] == "code" and l[1][1][1].lower() == "jsr" and "j_GetItemUseStringIdx" in l[1][1][2][0])
    stop = next(i for i, l in enumerate(mlines) if l[1][1] == ("label", "_imsDone"))
    texts_from = next(i for i, l in enumerate(mlines) if l[1][1] == ("label", "_printExploredPercent"))
    texts_to = next(i for i, l in enumerate(mlines) if l[1][1] == ("label", "BuildOwnedItemList"))

    def menu_shape(lines):
        shape = Shape()
        own = {l[1][1][1] for l in lines if l[1][1][0] == "label"}
        pending = ""
        for _, (f, item), address, size in lines:
            if item[0] == "label":
                pending = shape.target(item[1], own)
                continue
            _, mnemonic, operands, text = item
            b = rom[address:address + size]
            m = mnemonic.lower()
            ops = list(operands)
            br = BRANCH.match(m)
            if br and operands[0] == "*+4":
                rom_text = hexw(b, 0, size)
            elif br:
                target = shape.target(operands[0], own)
                rom_text = "%s {->%s}" % (hexw(b, 0, 2), target) if br.group(2) == "w" else "%02x {->%s:s}" % (b[0], target)
                ops = ["{->%s}" % target]
            elif m == "dbf":
                target = shape.target(operands[1], own)
                rom_text = "%s {->%s}" % (hexw(b, 0, 2), target)
                ops = [operands[0], "{->%s}" % target]
            elif m in ("jsr", "jmp") and absolute(operands[0]):
                callee = absolute(operands[0])
                rom_text = "%s {call:%s}" % (hexw(b, 0, 2), callee)
                ops = ["({call:%s}).l" % callee]
            elif m in ("cmpi.b", "move.w", "mulu.w", "divu.w") and operands[0].startswith("#") and operands[1] in ("d0", "d7"):
                kind = "b" if m == "cmpi.b" else "w"
                base = {"cmpi.b": "item", "move.w": "w", "mulu.w": "scale", "divu.w": "div"}[m]
                hole = shape.hole(base, word(b, 2) & (0xFF if kind == "b" else 0xFFFF))
                rom_text = "%s {%s:%s}" % (hexw(b, 0, 2), hole, kind)
                ops = ["#{%s}" % hole, operands[1]]
            elif m == "cmpi.l" and operands[0].startswith("#"):
                hole = shape.hole("cap", long(b, 2))
                rom_text = "%s {%s:l}" % (hexw(b, 0, 2), hole)
                ops = ["#{%s}" % hole, operands[1]]
            elif m == "moveq":
                hole = shape.hole("n", b[1])
                rom_text = "%02x {%s:B}" % (b[0], hole)
                ops = ["#{%s}" % hole, operands[1]]
            else:
                rom_text = hexw(b, 0, size)
            shape.lines.append((pending, rom_text, m, ops))
            pending = ""
        return shape
    # The bra.w *+4 lands on _imsDone: name it
    select = mlines[start:stop + 1] + [mlines[stop + 1]]
    fixed.append(("MenuSelect", menu_shape(select)))
    fixed.append(("MenuTexts", menu_shape(mlines[texts_from:texts_to])))

    if args.dump:
        for key, (shape, users) in shapes.items():
            print("=== %s  (%d) %s" % (users[0][0], len(users), " ".join(u[0] for u in users)))
            for line in shape.lines:
                print("   %-4s %-34s %-10s %s" % (line[0], line[1], line[2], ",".join(line[3])))
            for uid, values, label in users:
                print("   %s (%s): %s" % (uid, label, " ".join("%s=%X" % kv for kv in values.items())))
        for name, shape in fixed:
            print("=== fixed %s" % name)
            for line in shape.lines:
                print("   %-4s %-34s %-10s %s" % (line[0], line[1], line[2], ",".join(line[3])))
            print("   values:", " ".join("%s=%X" % kv for kv in shape.values.items()))
        print("%d handlers, %d shapes, %d fixed" % (len(handlers), len(shapes), len(fixed)), file=sys.stderr)
        return

    notes = yaml.safe_load(pathlib.Path(args.annotations).read_text())
    out = ["// Generated by tools/gen_item_use_templates.py from the disassembly's item-use module (itemdispatch.asm, the",
           "// two jump tables, itemuse1.asm, itemuse2.asm, itempostuse.asm), ItemMenuSelect (itemmenuassets.asm), the",
           "// US listing and ROM, and tools/item_use_templates.yaml (the patterns). Do not edit: edit those.",
           "#ifdef ITEM_USE_FIXED"]

    def emit(name, shape, reads=(), writes=(), wheres=(), pattern=""):
        out.append("{")
        out.append("    %s," % c_string(name))
        out.append("    {")
        for label, romtext, mnemonic, ops in shape.lines:
            label = label.split("?")[0]
            out.append("        { %s, %s, %s, { %s } }," % (c_string(label), c_string(romtext), c_string(mnemonic),
                                                          ", ".join(c_string(o) for o in ops)))
        out.append("    },")
        for pairs in (reads, writes, wheres):
            out.append("    { %s }," % ", ".join("{ %s, %s }" % (c_string(str(a)), c_string(str(b))) for a, b in pairs))
        out.append("    %s" % c_string(pattern))
        out.append("},")
    for name, shape in fixed:
        emit(name, shape)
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
        name = first + ("*" if note.get("preferred") else "")
        emit(name, shape, [tuple(x) for x in note.get("read", [])], [tuple(x) for x in note.get("write", [])],
             [tuple(x) for x in note.get("where", [])], note["pattern"].strip() + "\n")
    out.append("#endif")
    unused = set(notes) - used
    if unused:
        sys.exit("annotations for no shape: %s" % sorted(unused))
    text = "\n".join(out) + "\n"
    if args.out:
        pathlib.Path(args.out).write_text(text)
    else:
        sys.stdout.write(text)
    print("%d handlers, %d templates, %d fixed" % (len(handlers), len(shapes), len(fixed)), file=sys.stderr)


if __name__ == "__main__":
    main()
