#!/usr/bin/env python3
"""Writes the enemy AI templates (EnemyAiTemplates.inc) from the disassembly.

    gen_enemy_ai_templates.py <disassembly dir> [--out EnemyAiTemplates.inc]
                              [--annotations enemy_ai_templates.yaml] [--bodies enemy_ai]

For each module the annotations name (enemy_ai_templates.yaml: the ported routines of the AI
bank, and ai_common), reads landstalker_us.lst (each line's address, label and text) and
landstalker_us.bin (its bytes) from the module's first label to the label after it, and writes
its template: each line in order, a label or an instruction (its bytes as hex, its mnemonic and
operands as the disassembly writes them), with the module's values as holes ({name:k} in the
bytes, {name} in the operand: the immediate of the instruction at the address the annotations
give). The bytes of the AI bank are the same in all six releases, so the template's addresses
are every release's. It writes each module's canonical Lua body (<bodies>/<Module>.lua) beside
its template, which the archive's entities/enemy_ai/<Module>.lua mirrors.

Routines whose code is the same but for their values share: a module whose annotations say
"like: <Model>" (an earlier module) has the model's values, at the same lines of its own code, which
must be the model's line for line (but for the routines' names in labels and branches, and the
values); "body: <Name>" takes the body from <bodies>/<Name>.lua, its "$ROUTINE" the module's name
(by default <Module>.lua, as it is). Each value's stock value (the US binary's operand: the AI bank is
the same bytes in all six releases) goes beside it (EnemyAi::StockParams).

(CB12) A module's annotations may say "include: [{start, end, file}]": the lines from the label start
to the label end are an included file's (the listing has them in place: the Stone Warrior's
ScreenShake, Nole's TeleportBesidePlayer), whose values another reader keeps (entities/combat.yaml):
the template has one "include" line there, as the module's file has it, and no bytes of its own. A
value may be a table's dc.w entry (Ifrit's pits), and a label may share its line with the data after it.

The output is committed as data. Its correctness is proven by liblandstalker's enemy AI tests
(each release's ROM and disassembly read through the templates to the same values, written back
to the same bytes and text), not trusted.
"""
import argparse
import pathlib
import re
import sys

import yaml

LINE = re.compile(r"^([0-9A-F]{8}) ((?:[0-9A-F]{2,4} ?)*)\s*(.*)$")


def split_operands(text):
    out, depth, cur = [], 0, ""
    for ch in text:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
            continue
        cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def listing(path):
    """(address, has_bytes, label or None, mnemonic, operands) for each line, in order."""
    out = []
    for raw in path.read_text(errors="replace").splitlines():
        m = LINE.match(raw.rstrip("\r"))
        if not m:
            continue
        address = int(m.group(1), 16)
        data = m.group(2).strip()
        text = m.group(3).split(";")[0].rstrip()
        if not text.strip():
            continue
        lab = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):\s*$", text)
        if lab and not data:
            out.append((address, False, lab.group(1), None, None))
            continue
        if not data:
            continue
        # (CB12) A label sharing its line with the data after it ("IfritCoordinates:dc.w $1B1D"):
        # the label, then the line's instruction
        inline = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):(\S.*|\s+\S.*)$", text)
        if inline:
            out.append((address, False, inline.group(1), None, None))
            text = inline.group(2)
        parts = text.strip().split(None, 1)
        out.append((address, True, None, parts[0].lower(), split_operands(parts[1]) if len(parts) > 1 else []))
    return out


def hole(mnemonic, word, name):
    """The hole's token and operand kind for an instruction's immediate."""
    if mnemonic in ("addq.b", "addq.w", "addq.l", "subq.b", "subq.w", "subq.l"):
        return "{%s:q=%04x}" % (name, word & ~0x0E00), "q", 0
    if mnemonic == "dc.w":
        return "{%s:w}" % name, "w", 0
    if mnemonic.endswith(".b"):
        return "{%s:b}" % name, "b", 2
    if mnemonic.endswith(".w"):
        return "{%s:w}" % name, "w", 2
    raise SystemExit("no immediate hole for " + mnemonic)


def stock_value(kind, data, offset):
    """The operand's value in the stock code's bytes"""
    if kind == "q":
        count = (((data[0] << 8) | data[1]) >> 9) & 7
        return count or 8
    if kind == "b":
        return data[offset + 1]
    return (data[offset] << 8) | data[offset + 1]


def like_values(module, span, model, model_span, model_values):
    """The values of a module whose code is model's but for the names and values: model's, each at
    the same line of span"""
    if len(span) != len(model_span):
        raise SystemExit("%s isn't like %s: %d lines, not %d" % (module, model, len(span), len(model_span)))
    holes = {v["at"] for v in model_values.values()}
    # The labels by position: a local label may be named for what the routine does with it
    # (_tryPause, _tryRush), the routine's own for the routine (EnemyAI_Golem1, EnemyAI_Golem2)
    names = {m[2]: l[2] for l, m in zip(span, model_span) if l[2] and m[2]}
    rename = lambda o: re.sub(r"[A-Za-z_][A-Za-z0-9_]*", lambda w: names.get(w.group(0), w.group(0)), o)
    for (address, has, label, mnemonic, operands), (m_address, m_has, m_label, m_mnemonic, m_operands) in zip(span, model_span):
        same = has == m_has and bool(label) == bool(m_label) and (not label or label.startswith("_") == m_label.startswith("_")) and \
            (not label or label.startswith("_") or label == m_label.replace(model, module)) and mnemonic == m_mnemonic
        if same and has:
            ops = [rename(o) for o in (m_operands or [])]
            same = len(ops) == len(operands) and all(
                a == b or (k == 0 and m_address in holes) for k, (a, b) in enumerate(zip(operands, ops)))
        if not same:
            raise SystemExit("%s at $%06X isn't like %s at $%06X" % (module, address, model, m_address))
    at = {l[0]: n for n, l in enumerate(model_span) if l[1]}
    out = {}
    for name, v in model_values.items():
        copied = dict(v)
        copied["at"] = span[at[v["at"]]][0]
        out[name] = copied
    return out


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    tools = pathlib.Path(__file__).resolve().parent
    ap = argparse.ArgumentParser()
    ap.add_argument("disasm")
    ap.add_argument("--annotations", default=str(tools / "enemy_ai_templates.yaml"))
    ap.add_argument("--bodies", default=str(tools / "enemy_ai"))
    ap.add_argument("--out", default=str(tools.parent / "landstalker/src/enemy_ai/EnemyAiTemplates.inc"))
    args = ap.parse_args()
    root = pathlib.Path(args.disasm)
    lines = listing(root / "landstalker_us.lst")
    rom = (root / "landstalker_us.bin").read_bytes()
    notes = yaml.safe_load(pathlib.Path(args.annotations).read_text())
    out = ["// Generated by tools/gen_enemy_ai_templates.py from the disassembly (landstalker_us.lst and .bin),",
           "// tools/enemy_ai_templates.yaml and tools/enemy_ai/*.lua: do not edit. EnemyAi.cpp's templates and",
           "// canonical bodies.", ""]
    tables = []
    spans = {}
    for module, note in notes.items():
        start = next(i for i, l in enumerate(lines) if l[2] == note["start"])
        end = next(i for i, l in enumerate(lines) if l[2] == note["end"] and i > start)
        span = lines[start:end]
        # (CB12) An included file's lines (the listing has them in place: ScreenShake in the Stone
        # Warrior's code, TeleportBesidePlayer in Nole's), whose values are another reader's
        # (entities/combat.yaml's): one "include" line, as the module's file has it
        for inc in note.get("include", []):
            first_inc = next(i for i, l in enumerate(span) if l[2] == inc["start"])
            last_inc = next(i for i, l in enumerate(span) if l[2] == inc["end"] and i > first_inc)
            span = span[:first_inc] + [(span[first_inc][0], True, None, "include", ['"%s"' % inc["file"]])] + span[last_inc:]
        spans[module] = span
        if "like" in note:
            model = note["like"]
            note["values"] = like_values(module, span, model, spans[model], notes[model]["values"])
        at_value = {v["at"]: (name, v.get("constant", "")) for name, v in note["values"].items()}
        used = set()
        entries = []
        # How the params file writes each value: in hex ('x') where the disassembly does ("#$60", an
        # ACT_ constant), else in decimal ('d': "#1000", a BHVS_ constant, an addq's count)
        formats = {}
        stock = {}
        code = [l for l in span if l[1]]
        first = code[0][0]
        last = lines[end][0]
        for n, (address, has, label, mnemonic, operands) in enumerate(span):
            if not has:
                entries.append('        { %s, 0x%06X, "", "", {} },' % (c_string(label), address))
                continue
            if mnemonic == "include":
                # (no bytes of its own: the included code is another shape's)
                entries.append('        { "", 0x%06X, "", "include", { %s } },' % (address, c_string(operands[0])))
                continue
            nxt = next((l[0] for l in span[n + 1:] if l[1]), last)
            size = nxt - address
            data = rom[address:address + size]
            ops = list(operands)
            if address in at_value:
                name, _ = at_value[address]
                used.add(address)
                word = (data[0] << 8) | data[1]
                token, kind, offset = hole(mnemonic, word, name)
                stock[name] = stock_value(kind, data, offset)
                if kind == "q":
                    rom_text = token + ("" if size == 2 else " " + data[2:].hex())
                else:
                    width = 2
                    if kind == "b" and data[offset] != 0:
                        raise SystemExit("%s: %s's byte immediate isn't a word's low byte" % (module, name))
                    rom_text = data[:offset].hex() + " " + token + (" " + data[offset + width:].hex() if size > offset + width else "")
                if mnemonic in ("dc.w", "dc.b"):
                    # (CB12) a table's entry (Ifrit's pits): the data itself
                    if len(ops) != 1:
                        raise SystemExit("%s: %s at $%06X isn't one entry" % (module, name, address))
                    formats[name] = "x" if ops[0].startswith("$") else "d"
                    ops[0] = "{%s}" % name
                else:
                    if not ops or not ops[0].startswith("#"):
                        raise SystemExit("%s: %s at $%06X isn't an immediate" % (module, name, address))
                    text = ops[0][1:]
                    formats[name] = "x" if text.startswith("$") or text.startswith("ACT_") else "d"
                    ops[0] = "#{%s}" % name
            else:
                rom_text = data.hex()
            entries.append('        { "", 0x%06X, %s, %s, { %s } },' % (
                address, c_string(rom_text.strip()), c_string(mnemonic), ", ".join(c_string(o) for o in ops)))
        missing = set(at_value) - used
        if missing:
            raise SystemExit("%s: no instruction at %s" % (module, ", ".join("$%06X" % a for a in sorted(missing))))
        body = (pathlib.Path(args.bodies) / (note.get("body", module) + ".lua")).read_text().replace("$ROUTINE", module)
        # Give each table static storage independent of initializer-list temporaries.
        out.append("constexpr Line lines_%s[] = {" % module)
        out.extend(entries)
        out.append("};")
        values = "{}"
        if note["values"]:
            values = "values_" + module
            out.append("constexpr ValueNote %s[] = {" % values)
        for name, v in note["values"].items():
            # (a table index's range: min and max, which the stock value must be within)
            if "min" in v or "max" in v:
                low, high = v.get("min", 0), v.get("max", 0xFFFF)
                if not low <= stock[name] <= high:
                    raise SystemExit("%s: %s's stock value %d isn't within %d-%d" % (module, name, stock[name], low, high))
                out.append("        { %s, %s, '%s', %d, %d, %d }," % (c_string(name), c_string(v.get("constant", "")), formats[name], stock[name],
                                                                    low, high))
                continue
            out.append("        { %s, %s, '%s', %d }," % (c_string(name), c_string(v.get("constant", "")), formats[name], stock[name]))
        if note["values"]:
            out.append("};")
        out.append('constexpr char body_%s[] = R"LUA(' % module + body + ')LUA";')
        tables.append("    { %s, %s, 0x%06X, 0x%06X, lines_%s, %s, body_%s }," % (
            c_string(module), c_string(note["file"]), first, last, module, values, module))
    out.append("constexpr Template TEMPLATES[] = {")
    out.extend(tables)
    out.append("};")
    pathlib.Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    pathlib.Path(args.out).write_text("\n".join(out) + "\n")


if __name__ == "__main__":
    sys.exit(main())
