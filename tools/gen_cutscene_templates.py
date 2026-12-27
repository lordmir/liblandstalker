#!/usr/bin/env python3
"""Writes the cutscene reader's tables (CutsceneTemplates.inc) from the disassembly.

    gen_cutscene_templates.py <disassembly dir> [--templates cutscene_templates.yaml]
                              [--out landstalker/src/cutscenes/CutsceneTemplates.inc]

The cutscene module is code/scripthandling/dialogueactionjumptable.asm (the dispatcher and its
bra.w slots), dialogueactions.asm (the CSA_xxxx handlers, DA) and dialogueactionshelpers.asm
(DAH). The output holds:

- the statement templates (cutscene_templates.yaml, as text: CutsceneCode.cpp reads it);
- the values of the names the templates and the readers use: every `equ` under code/include (the
  RAM, the entity fields and their bits, the constants; they are the same in all six releases);
- each label of the module, in the module's order, with its address in each release's listing
  (landstalker_<release>.lst, in RomOffsets::Region order: JP US UK FR DE US_BETA), and whether
  it labels data, so a ROM's code is read with the disassembly's names;
- each routine outside the module the module calls or jumps to, with its address per release.

The output is committed as data: run this again when the module or the templates change. Its
correctness is proven by liblandstalker's cutscene tests (every handler and helper of all six
releases reads with no Raw, ReadAsm equals ReadRom, write-back is byte-identical), not trusted.
"""
import argparse
import pathlib
import re
import sys

RELEASES = ["jp", "us", "eur", "fr", "de", "beta"]  # RomOffsets::Region order
MODULE_FILES = ["dialogueactionjumptable.asm", "dialogueactions.asm", "dialogueactionshelpers.asm"]
LABEL = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*):")


def parse_number(text, symbols):
    text = text.strip()
    try:
        return int(eval_expr(text, symbols))
    except Exception:
        return None


def eval_expr(text, symbols):
    t = text.replace("$", "0x").replace("%", "0b")
    def name(m):
        n = m.group(0)
        if n.startswith("0x") or n.startswith("0b") or n[0].isdigit():
            return n
        if n not in symbols:
            raise KeyError(n)
        return str(symbols[n])
    t = re.sub(r"[A-Za-z_][A-Za-z0-9_]*|0x[0-9A-Fa-f]+|0b[01]+|\d+", name, t)
    return eval(t, {"__builtins__": {}})


def read_defines(root):
    """name -> value for every equ under code/include (landstalker.inc's includes, the US ones)."""
    raw = {}
    order = []
    inc = root / "code" / "include"
    files = [inc / "ram.inc", inc / "vdp.inc", inc / "structs" / "entity.inc"] + sorted((inc / "constants").glob("*.inc"))
    for f in files:
        for line in f.read_text(errors="replace").splitlines():
            line = line.split(";")[0]
            m = re.match(r"^\s*([A-Za-z_][A-Za-z0-9_]*):?\s+equ\s+(.+?)\s*$", line)
            if m and m.group(1) not in raw:
                raw[m.group(1)] = m.group(2)
                order.append((m.group(1), f.name))
    values = {}
    for _ in range(4):
        for name, text in raw.items():
            if name in values:
                continue
            try:
                values[name] = int(eval_expr(text, values))
            except Exception:
                pass
    return values, order


def read_listing(path, module=False):
    """Label addresses; module: only the cutscene module's (from CutsceneDispatch's module line to
    the next module after the jump table's, DA's and DAH's), as local names repeat across modules."""
    labels = {}
    inside = not module
    ends = 0
    for raw in path.read_text(errors="replace").splitlines():
        if module:
            if not inside:
                if re.search(r"\bCutsceneDispatch\s+module\b", raw):
                    inside = True
                continue
            m = re.search(r"\b([A-Za-z_]\w*)\s+module\b", raw.split(";")[0])
            if m and m.group(1) not in ("CutsceneDispatch", "DialogueActions", "DialogueActionsHelpers"):
                break
        m = re.match(r"^([0-9A-F]{8}) ((?:[0-9A-F]{2}(?:[0-9A-F]{2})? )*)\s*(.*)$", raw.rstrip("\r"))
        if not m:
            continue
        rest = m.group(3).strip()
        lab = LABEL.match(rest)
        if lab:
            labels.setdefault(lab.group(1), int(m.group(1), 16))
    return labels


def module_labels(root):
    """The module's labels in order: (name, is_data), and the names its code branches to."""
    out, targets = [], set()
    for name in MODULE_FILES:
        for raw in (root / "code" / "scripthandling" / name).read_text().splitlines():
            line = raw.split(";")[0].rstrip()
            lab = LABEL.match(line)
            rest = line
            if lab:
                rest = line[lab.end():].strip()
                out.append((lab.group(1), rest.startswith("dc.")))
            parts = rest.strip().split(None, 1)
            if len(parts) == 2 and re.match(r"^(jsr|jmp|bsr|bra|b[a-z][a-z])(\.[sw])?$", parts[0]):
                operand = parts[1].strip()
                m = re.match(r"^\(([A-Za-z_][A-Za-z0-9_]*)\)\.l$", operand) or re.match(r"^([A-Za-z_][A-Za-z0-9_]*)$", operand)
                if m:
                    targets.add(m.group(1))
    return out, targets


def c_string(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("disasm")
    here = pathlib.Path(__file__).resolve().parent
    ap.add_argument("--templates", default=str(here / "cutscene_templates.yaml"))
    ap.add_argument("--out", default=str(here.parent / "landstalker" / "src" / "cutscenes" / "CutsceneTemplates.inc"))
    args = ap.parse_args()
    root = pathlib.Path(args.disasm)

    symbols, order = read_defines(root)
    labels, targets = module_labels(root)
    listings = [read_listing(root / ("landstalker_%s.lst" % r)) for r in RELEASES]
    module_listings = [read_listing(root / ("landstalker_%s.lst" % r), True) for r in RELEASES]
    names = {n for n, _ in labels}
    externals = sorted(t for t in targets if t not in names)
    for t in externals:
        if any(t not in l for l in listings):
            sys.exit("no address for %s in a listing" % t)

    text = pathlib.Path(args.templates).read_text()
    chunks = []
    rest = text
    while rest:
        cut = rest[:12000]
        if len(rest) > 12000:
            cut = cut[:cut.rfind("\n") + 1]
        chunks.append(cut)
        rest = rest[len(cut):]

    o = []
    o.append("// Generated by tools/gen_cutscene_templates.py from the disassembly and tools/cutscene_templates.yaml:")
    o.append("// do not edit. Included by CutsceneCode.cpp only.")
    o.append("")
    o.append("namespace {")
    o.append("")
    o.append("// tools/cutscene_templates.yaml")
    o.append("const char* const TEMPLATES_YAML[] = {")
    for c in chunks:
        o.append('R"CSYAML(' + c + ')CSYAML",')
    o.append("};")
    o.append("")
    o.append("struct SymbolDef { const char* name; int64_t value; };")
    o.append("// The names under code/include and their values (the same in all six releases)")
    o.append("const SymbolDef SYMBOLS[] = {")
    for name, _ in order:
        if name in symbols:
            o.append("    { %s, 0x%X }," % (c_string(name), symbols[name] & 0xFFFFFFFF))
    o.append("};")
    o.append("")
    o.append("struct LabelDef { const char* name; bool data; uint32_t address[6]; };")
    o.append("// The module's labels in its order (the jump table's, DA's, DAH's), each one's address per release")
    o.append("// (JP US UK FR DE US_BETA; 0: not in that release's build)")
    o.append("const LabelDef MODULE_LABELS[] = {")
    for name, data in labels:
        addrs = ", ".join("0x%06X" % l.get(name, 0) for l in module_listings)
        o.append("    { %s, %s, { %s } }," % (c_string(name), "true" if data else "false", addrs))
    # The module's end: the next label after its last one, in each listing
    ends = []
    for l, m in zip(listings, module_listings):
        last = max(m[n] for n in names if n in m)
        ends.append(min(a for a in l.values() if a > last))
    o.append("    { \"_ModuleEnd\", false, { %s } }," % ", ".join("0x%06X" % e for e in ends))
    o.append("};")
    o.append("")
    o.append("// The routines outside the module its code calls or jumps to, each one's address per release")
    o.append("const LabelDef EXTERNALS[] = {")
    for name in externals:
        addrs = ", ".join("0x%06X" % l[name] for l in listings)
        o.append("    { %s, false, { %s } }," % (c_string(name), addrs))
    o.append("};")
    o.append("")
    o.append("} // namespace")
    pathlib.Path(args.out).write_text("\n".join(o) + "\n")
    print("%d symbols, %d labels, %d externals, %d template bytes" % (len(order), len(labels), len(externals), len(text)))


if __name__ == "__main__":
    main()
