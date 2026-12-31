#!/usr/bin/env python3
"""Build src/lore_data.hpp from the vendored Alderich + Erathor lore JSON.

The lore markdown/JSON under lore/alderich and lore/erathor is the source of
truth (copied from the two lore repositories - see lore/README.md). This
script distils a small, fixed set of readable entries (places, peoples,
factions, ruins, artifacts, bestiary, people, rumours) into a header-only
table so the game needs no runtime file IO for the Codex page - the same
compiled-in approach as the quest/item tables in src/core.cpp.

Usage:
    python3 tools/build_lore_codex.py          # write src/lore_data.hpp
    python3 tools/build_lore_codex.py --check  # exit 1 if the header is stale

The output is deterministic: fixed input file order, JSON array order kept.
"""

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ALDERICH = ROOT / "lore" / "alderich" / "data"
ERATHOR = ROOT / "lore" / "erathor" / "data"
OUT = ROOT / "src" / "lore_data.hpp"

MAX_TEXT = 560  # chars; the Codex detail panel clips/wraps what it shows

_REPLACEMENTS = {
    "\u2018": "'", "\u2019": "'", "\u201c": '"', "\u201d": '"',
    "\u2013": "-", "\u2014": "-", "\u2026": "...", "\u2022": "-",
    "\u00a0": " ", "\u00b7": "-", "\u2192": "->",
}


def clean(text):
    """Fold text to the printable-ASCII glyphs of the SNES pixel font."""
    if text is None:
        return ""
    s = str(text)
    for src, dst in _REPLACEMENTS.items():
        s = s.replace(src, dst)
    out = []
    for ch in s:
        if 32 <= ord(ch) <= 126:
            out.append(ch)
        elif ch in "\n\t":
            out.append(" ")
        # Accented letters/emoji/symbols outside the font atlas are dropped.
    s = " ".join("".join(out).split())
    if len(s) > MAX_TEXT:
        cut = s.rfind(" ", 0, MAX_TEXT)
        s = s[: cut if cut > MAX_TEXT // 2 else MAX_TEXT] + "..."
    return s


def join_parts(*parts):
    s = " ".join(p for p in (clean(x) for x in parts) if p)
    # Source fields often end with "." and the templates add one more.
    while ".. " in s:
        s = s.replace(".. ", ". ")
    if s.endswith(".."):
        s = s[:-1]
    return s


def load(realm_dir, filename, key):
    with open(realm_dir / filename, encoding="utf-8") as fh:
        data = json.load(fh)
    rows = data[key]
    if not isinstance(rows, list):
        raise SystemExit(f"{filename}: expected list under {key!r}")
    return rows


def alderich_entries():
    e = []
    for t in load(ALDERICH, "towns.json", "towns"):
        notable = ", ".join(t.get("notable") or [])
        services = t.get("services") or {}
        e.append(("Alderich", "Places", t["name"], join_parts(
            t.get("description"),
            f"Region: {t.get('region', '')}. Type: {t.get('type', '')}.",
            f"Population: {t.get('population', '')}.",
            f"Notable: {notable}." if notable else "",
            f"Inn: {services.get('inn', '')}.",
            f"Faith: {services.get('faith', '')}.",
        )))
    for p in load(ALDERICH, "peoples.json", "peoples"):
        e.append(("Alderich", "Peoples", p["name"], join_parts(
            p.get("description"),
            f"Homeland: {p.get('homeland', '')}.",
            f"Custom: {p.get('custom', '')}.",
            f"Saying: {p.get('saying', '')}",
        )))
    for f in load(ALDERICH, "factions.json", "factions"):
        e.append(("Alderich", "Factions", f["name"], join_parts(
            f.get("description"),
            f"Type: {f.get('type', '')}. Leader: {f.get('leader', '')}.",
            f"Sigil: {f.get('sigil', '')}.",
        )))
    for r in load(ALDERICH, "ruins.json", "ruins"):
        e.append(("Alderich", "Ruins", r["name"], join_parts(
            r.get("description"),
            f"Region: {r.get('region', '')}. Threat: {r.get('threatLabel', '')}.",
            f"Defence: {r.get('defence', '')}.",
            f"Access: {r.get('access', '')}.",
            f"Price: {r.get('price', '')}.",
        )))
    for a in load(ALDERICH, "artifacts.json", "artifacts"):
        e.append(("Alderich", "Artifacts", a["name"], join_parts(
            a.get("description"),
            f"Type: {a.get('type', '')}. Tier: {a.get('tier', '')}.",
            f"Power: {a.get('power', '')}.",
            f"Curse: {a.get('curse')}." if a.get("curse") else "",
        )))
    for m in load(ALDERICH, "monsters.json", "monsters"):
        loot = ", ".join(m.get("loot") or [])
        e.append(("Alderich", "Bestiary", m["name"], join_parts(
            m.get("description"),
            f"Kind: {m.get('category', '')}.",
            f"Loot: {loot}." if loot else "",
        )))
    return e


def erathor_entries():
    e = []
    for t in load(ERATHOR, "towns.json", "towns"):
        exports = ", ".join(t.get("exports") or [])
        imports = ", ".join(t.get("imports") or [])
        e.append(("Erathor", "Places", t["name"], join_parts(
            f"Tax yield: {t.get('tax_yield_lanterns', '')} lanterns a year.",
            f"Exports: {exports}.",
            f"Imports: {imports}.",
            f"Garrison: {t.get('garrison', '')}.",
            t.get("note", ""),
        )))
    for p in load(ERATHOR, "people.json", "people"):
        e.append(("Erathor", "People", p["name"], join_parts(
            p.get("who"),
            f"Wants: {p.get('wants', '')}.",
            f"Keeps hidden: {p.get('keeps_hidden', '')}.",
        )))
    for f in load(ERATHOR, "factions.json", "factions"):
        e.append(("Erathor", "Factions", f["faction"], join_parts(
            f"Stands for: {f.get('stands_for', '')}.",
            f"Against: {f.get('against', '')}.",
            f"Entry point: {f.get('entry_point', '')}.",
        )))
    for c in load(ERATHOR, "creatures.json", "creatures"):
        e.append(("Erathor", "Bestiary", c["creature"], join_parts(
            c.get("notes"),
            f"Habitat: {c.get('habitat', '')}. Threat: {c.get('threat', '')}.",
        )))
    for a in load(ERATHOR, "spells.json", "artifacts"):
        e.append(("Erathor", "Artifacts", a["name"], join_parts(
            a.get("does"),
            f"Wants: {a.get('wants', '')}.",
        )))
    for r in load(ERATHOR, "rumours.json", "rumours"):
        heard = f"Heard: {r.get('heard')}. " if r.get("heard") else ""
        e.append(("Erathor", "Rumours", r["title"], join_parts(
            r.get("text"),
            f"({heard}Status: {r.get('status', '')}.)",
        )))
    return e


def rumours():
    out = []
    for r in load(ERATHOR, "rumours.json", "rumours"):
        title = clean(str(r["title"]).rstrip("."))
        heard = f" Heard at {r.get('heard', '').replace('Heard at ', '')}." if r.get("heard") else ""
        out.append(join_parts(f"{title}.", r.get("text"), heard))
    return out


def cstr(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def render(entries, rumour_lines):
    lines = [
        "// lore_data.hpp - GENERATED by tools/build_lore_codex.py. Do not hand-edit.",
        "//",
        "// Distilled from the vendored lore in lore/alderich/data and",
        "// lore/erathor/data (upstream: Aquaslopper/Alderich and",
        "// Aquaslopper/Erathor; see lore/README.md for provenance).",
        "// Header-only on purpose: the Codex page and the town noticeboard",
        "// read these tables, so no runtime file IO (or web-bundle change)",
        "// is needed. Regenerate after updating the vendored lore:",
        "//     python3 tools/build_lore_codex.py",
        "#pragma once",
        "",
        "struct LoreEntry {",
        "    const char* realm;    // \"Alderich\" or \"Erathor\"",
        "    const char* category; // Places / Peoples / Factions / Ruins / ...",
        "    const char* name;",
        "    const char* text;",
        "};",
        "",
        "inline const LoreEntry kLoreEntries[] = {",
    ]
    for realm, category, name, text in entries:
        lines.append(
            f"    {{ {cstr(clean(realm))}, {cstr(clean(category))}, "
            f"{cstr(clean(name))}, {cstr(text)} }},"
        )
    lines += [
        "};",
        f"constexpr int kLoreEntryCount = {len(entries)};",
        "",
        "// Erathor tavern rumours, one per town noticeboard reading.",
        "inline const char* kLoreRumours[] = {",
    ]
    for rumour in rumour_lines:
        lines.append(f"    {cstr(rumour)},")
    lines += [
        "};",
        f"constexpr int kLoreRumourCount = {len(rumour_lines)};",
        "",
    ]
    return "\n".join(lines)


def main(argv):
    entries = alderich_entries() + erathor_entries()
    rumour_lines = rumours()
    for realm, category, name, text in entries:
        if not name or not text:
            raise SystemExit(f"empty entry: {realm}/{category}/{name!r}")
    rendered = render(entries, rumour_lines)
    if "--check" in argv:
        current = OUT.read_text(encoding="utf-8") if OUT.exists() else ""
        if current != rendered:
            print("src/lore_data.hpp is stale; run tools/build_lore_codex.py",
                  file=sys.stderr)
            return 1
        print(f"lore_data.hpp up to date ({len(entries)} entries, "
              f"{len(rumour_lines)} rumours)")
        return 0
    OUT.write_text(rendered, encoding="utf-8")
    print(f"wrote {OUT.relative_to(ROOT)}: {len(entries)} entries, "
          f"{len(rumour_lines)} rumours")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
