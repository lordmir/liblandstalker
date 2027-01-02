#!/usr/bin/env python3
"""Writes the dialogue scripts' routine signatures (DialogueHelpers.inc) from the disassembly.

    gen_dialogue_helpers.py <disassembly dir> [--out DialogueHelpers.inc]

The dialogue modules (the character, cutscene-dialogue, shop and special-item functions:
code/script/<lang>/...) call the game's routines by bsr, jsr and jmp. liblandstalker's ROM reader
(DialogueCode.cpp) finds each routine by its own code, not by its address: a signature is the
routine's first instructions' bytes, as each release's ROM holds them, with the bytes that differ
by where code sits masked ("??": branch and call displacements, pc-relative and absolute code
addresses). A signature is extended, instruction by instruction (past the routine's end if need
be), until it occurs exactly once in every release's ROM, at the routine's address. A release whose
code differs from the others' gets its own variant. Each routine's variants are written with the
releases they come from (for the reader only a comment: it takes whichever variant the ROM holds
once).

Reads landstalker_<r>.lst (each line's address and its bytes' count) and landstalker_<r>.bin for
the six releases (us, eur, de, fr, jp, beta). The output is committed as data, as the other
generators' is; liblandstalker's dialogue tests prove it on the six ROMs.
"""
import argparse
import pathlib
import re
import sys

RELEASES = ["us", "eur", "de", "fr", "jp", "beta"]

# The routines the dialogue modules call or jump to (bsr, jsr/jmp through the j_ table, a
# ScriptJump to a routine outside the modules), by the disassembly's label. Where a module calls a
# j_ entry, the routine is the entry's target.
ROUTINES = [
    "HandleProgressDependentDialogue", "CheckFlagAndDisplayMessage", "HandleYesNoPrompt", "GetYesNoAnswer",
    "SetFlagBitOnTalking", "TestFlagBit", "SetFlagBit", "ScriptSleep", "HandleChurchInteraction",
    "HandleShopInteraction", "DisplayItemPriceMessage", "CheckIfItemIsOwned", "RunTextCmd", "ClearTextbox",
    "RestartBGM", "TestPlayerStatus", "GetRemainingItemAllowedCount", "CheckAndConsumeItem",
    "GetItemShopSellPrice", "NoMoneyEffect", "RestoreFromNoMoneyEffect", "RemoveStatus", "UpdateEkeEke",
    "CurePaletteEffect", "ScriptFadeToBlack", "ScriptFadeFromBlack", "SpellBook", "GainItem", "GetItemArticle",
    "GetItemUseString", "GetItemFoundString",
    "RemoveGold", "GetGold", "GenerateRandomNumber", "RestoreBGM", "SaveGame", "DisplayIslandMap", "LoadRoom",
    "InitRoomDisplayAndFadeIn", "EndGame",
]
# Routines a release doesn't have (FR and DE alone pick an article, and its strings by it)
OPTIONAL = {"GetItemArticle", "GetItemUseString", "GetItemFoundString"}
BRANCHES = re.compile(r"^(bra|bsr|b(cc|cs|eq|ne|ge|gt|le|lt|hi|ls|pl|mi|vc|vs)|db(f|ra|cc|cs|eq|ne|ge|gt|le|lt|hi|ls|pl|mi))(\.[swb])?$")
MAX_BYTES = 96
MIN_BYTES = 8
# Routines whose signature must reach a given length: DisplayItemPriceMessage's form (one inline
# string id, or FR and DE's one per article: move.w (g_TextItemSlot1).l,d0; bsr.w GetItemArticle)
# comes after its first three instructions
MIN_BYTES_FOR = {"DisplayItemPriceMessage": 16}
# Routines whose moveq and move.l immediates are data liblandstalker writes back (rules.yaml's
# CurePalette): masked too, so that the routine is still found with others
VALUES = {"CurePaletteEffect"}


def read_listing(path):
    """Labels' addresses, and the instruction lines: (address, size, mnemonic, operands)."""
    labels, lines = {}, []
    for raw in path.read_text(errors="replace").splitlines():
        m = re.match(r"^([0-9A-F]{8}) ((?:[0-9A-F]{4} ?)*)\s+(.*)$", raw.rstrip("\r"))
        if not m:
            continue
        address = int(m.group(1), 16)
        data = m.group(2).split()
        rest = m.group(3).split(";")[0].strip()
        lab = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):(.*)$", rest)
        if lab:
            labels.setdefault(lab.group(1), address)
            rest = lab.group(2).strip()
        if not data:
            continue
        parts = rest.split(None, 1)
        mnemonic = parts[0].lower() if parts else ""
        operands = parts[1] if len(parts) > 1 else ""
        lines.append((address, 2 * len(data), mnemonic, operands))
    lines.sort()
    # Merge a line's continuation (long data wraps onto lines with the same text)
    return labels, lines


def masked(rom, address, size, mnemonic, operands):
    """The line's bytes as tokens, "??" where they depend on where code sits."""
    b = [("%02x" % rom[address + i]) for i in range(size)]
    if BRANCHES.match(mnemonic):
        if size == 2:
            b[1] = "??"
        else:
            b[2:] = ["??"] * (size - 2)
    elif mnemonic in ("jsr", "jmp", "lea", "pea") and size > 2:
        if "(pc)" in operands or ").l" in operands or ").w" in operands or not operands.startswith("("):
            b[2:] = ["??"] * (size - 2)
    elif re.search(r"#[A-Za-z_]", operands) and mnemonic.endswith(".l") and size >= 6:
        # A code address as an immediate long (move.l #Label,...)
        b[2:6] = ["??"] * 4
    return b


def signature(rom, lines, start_index, count, values=False):
    tokens = []
    for (address, size, mnemonic, operands) in lines[start_index:start_index + count]:
        b = masked(rom, address, size, mnemonic, operands)
        if values and operands.startswith("#") and mnemonic in ("moveq", "move.l"):
            b = b[:1] + ["??"] if mnemonic == "moveq" else b[:2] + ["??"] * (size - 2)
        tokens.extend(b)
    return tokens


def find_all(rom, tokens):
    want = [None if t == "??" else int(t, 16) for t in tokens]
    # The first fixed byte, for a quick scan
    first = next(i for i, v in enumerate(want) if v is not None)
    hits = []
    data = bytes(rom)
    pos = data.find(bytes([want[first]]), first)
    n = len(want)
    while pos != -1:
        at = pos - first
        if at >= 0 and at + n <= len(data) and all(v is None or data[at + i] == v for i, v in enumerate(want)):
            hits.append(at)
            if len(hits) > 1:
                return hits
        pos = data.find(bytes([want[first]]), pos + 1)
    return hits


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("disasm")
    ap.add_argument("--out", default=str(pathlib.Path(__file__).resolve().parent.parent / "landstalker/src/dialogue/DialogueHelpers.inc"))
    args = ap.parse_args()
    base = pathlib.Path(args.disasm)
    roms, listings = {}, {}
    for r in RELEASES:
        roms[r] = (base / ("landstalker_%s.bin" % r)).read_bytes()
        listings[r] = read_listing(base / ("landstalker_%s.lst" % r))

    out = []
    for name in ROUTINES:
        variants = []  # (tokens, [releases])
        for r in RELEASES:
            labels, lines = listings[r]
            if name not in labels:
                if name in OPTIONAL:
                    continue
                sys.exit("%s: %s has no %s" % (name, r, name))
            address = labels[name]
            index = next((i for i, l in enumerate(lines) if l[0] == address), None)
            if index is None:
                sys.exit("%s: %s has no code at $%06X" % (name, r, address))
            # A variant another release gave that this ROM holds once, at the address, does
            for tokens, rels in variants:
                hits = find_all(roms[r], tokens)
                if hits == [address]:
                    rels.append(r)
                    break
            else:
                count = 1
                while True:
                    tokens = signature(roms[r], lines, index, count, name in VALUES)
                    if len(tokens) > MAX_BYTES:
                        sys.exit("%s: %s's signature isn't unique within %d bytes" % (name, r, MAX_BYTES))
                    if len(tokens) >= MIN_BYTES_FOR.get(name, MIN_BYTES) and find_all(roms[r], tokens) == [address]:
                        break
                    count += 1
                variants.append((tokens, [r]))
        # Every variant must be found nowhere in a release that has another (one routine per ROM)
        for tokens, rels in variants:
            for r in RELEASES:
                if r in rels:
                    continue
                hits = find_all(roms[r], tokens)
                labels = listings[r][0]
                if hits and (name not in labels or hits != [labels[name]]):
                    sys.exit("%s: a variant of %s is found in %s at %s" % (name, "/".join(rels), r, hits))
        out.append((name, variants))

    text = ["// Generated by tools/gen_dialogue_helpers.py from the disassembly's listings and the six releases'",
            "// ROMs. Do not edit: run the script. Each routine the dialogue modules call, by its label, with the",
            "// signatures of its code (each found exactly once in the releases named, at the routine).",
            "#ifdef DIALOGUE_HELPERS"]
    for name, variants in out:
        text.append("{ \"%s\", {" % name)
        for tokens, rels in variants:
            words = " ".join("".join(tokens[i:i + 2]) for i in range(0, len(tokens), 2))
            text.append("    \"%s\", // %s" % (words, " ".join(rels)))
        text.append("} },")
    text.append("#endif")
    pathlib.Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    pathlib.Path(args.out).write_text("\n".join(text) + "\n")
    print("wrote %d routines to %s" % (len(out), args.out))


if __name__ == "__main__":
    main()
