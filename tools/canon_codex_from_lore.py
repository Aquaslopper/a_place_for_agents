#!/usr/bin/env python3
"""Build assets/story/canon_codex.txt from the Alderich and Erathor lore repos.

Usage: python3 tools/canon_codex_from_lore.py <AlderichDir> <ErathorDir> [out]
Defaults: /tmp/lore/Alderich /tmp/lore/Erathor assets/story/canon_codex.txt

Every lore document in both worlds is split at its headings (Markdown) or
items (JSON datasets) into codex entries the game loads at runtime and shows
in the journal CANON tab. Some entries stay locked until their commission
chapter is complete. Meta/presentation files (AGENTS, CHANGELOG, site, tools)
are excluded; all actual world content is included.
"""
import json
import re
import sys
from pathlib import Path

EXCLUDE_DIRS = {".github", "tools", "site"}
EXCLUDE_FILES = {"AGENTS.md", "CHANGELOG.md", "CONTRIBUTING.md"}

UNLOCK_RULES = [
    ("quest-the-southern-convoy", "CQ_SOUTHERN_CONVOY"),
    ("quest-the-westward-lamps", "CQ_WESTWARD_LAMPS"),
    ("quest-the-lantern-of-mira", "CQ_LANTERN_OF_MIRA"),
    ("quest-the-iron-crown", "CQ_IRON_CROWN_ROAD"),
    ("quest-the-snapped-bow", "CQ_IRON_CROWN_ROAD"),
    ("the-ward-of-the-true-word", "CQ_A_NAME_NOT_SPENT"),
    ("the-lamps-of-the-veil", "CQ_LANTERN_OF_MIRA"),
    ("the-barrow-watch", "CQ_SIXTY_SECOND_LAMP"),
    ("tale-007", "CQ_ASSESSMENT"),
    ("tale-008", "CQ_SIXTY_SECOND_LAMP"),
    ("embervein-price", "CQ_EMBERWATCH_CONVOY"),
    ("the-open-letter", "CQ_A_NAME_NOT_SPENT"),
]


def unlock_for(rel):
    for needle, quest in UNLOCK_RULES:
        if needle in rel.lower():
            return quest
    return "-1"


def shore_for(world, rel):
    low = rel.lower()
    if "far-shore" in low or "far_shore" in low or "open-letter" in low or "rival" in low \
            or "dimming-and-parallels" in low:
        return "Both shores"
    return world


def clean_line(line):
    line = re.sub(r"!\[([^\]]*)\]\([^)]*\)", r"\1", line)
    line = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", line)
    line = line.replace("`", "").replace("**", "").replace("__", "")
    line = re.sub(r"^>\s?", "", line)
    line = re.sub(r"^[-*+]\s+", "", line)
    line = re.sub(r"^\d+[.)]\s+", "", line)
    line = line.strip()
    if re.match(r"^\|?[\s:|-]+\|?$", line):  # markdown table separator row
        return ""
    if line.startswith("|") and line.endswith("|"):
        cells = [c.strip() for c in line.strip("|").split("|")]
        line = " - ".join(c for c in cells if c)
    return line.strip()


def truncate(text, limit=1800):
    if len(text) <= limit:
        return text
    cut = text.rfind(". ", 0, limit)
    if cut < limit // 2:
        cut = limit
    return text[:cut].rstrip() + "."


def md_entries(world, rel, text):
    entries = []
    title = None
    body = []

    def flush():
        if title is None:
            return
        cleaned = [clean_line(l) for l in body]
        merged = "\n".join(cleaned)
        merged = re.sub(r"\n{3,}", "\n\n", merged).strip()
        if len(merged) < 40:
            return
        entries.append({
            "title": re.sub(r"\s+", " ", title).strip(),
            "shore": shore_for(world, rel),
            "unlock": unlock_for(rel),
            "source": f"{world}/{rel}",
            "body": truncate(merged),
        })

    first_heading = Path(rel).stem.replace("-", " ").title()
    for line in text.splitlines():
        m = re.match(r"^(#{1,3})\s+(.+)$", line)
        if m:
            flush()
            title = m.group(2).strip()
            body = []
        else:
            if title is None:
                title = first_heading
            body.append(line)
    flush()
    return entries


def flatten_value(key, v):
    if isinstance(v, str):
        return f"{key}: {v}" if v else ""
    if isinstance(v, (int, float, bool)):
        return f"{key}: {v}"
    if isinstance(v, list):
        parts = [flatten_value("", x) for x in v]
        return f"{key}: {', '.join(p for p in parts if p)}" if parts else ""
    if isinstance(v, dict):
        parts = [flatten_value(k, x) for k, x in v.items()]
        return f"{key}: {'; '.join(p for p in parts if p)}" if key else "; ".join(p for p in parts if p)
    return ""


def json_entries(world, rel, data):
    entries = []

    def add(title, body):
        body = re.sub(r"\s+", " ", body).strip()
        if len(body) < 30 or not title:
            return
        entries.append({
            "title": re.sub(r"\s+", " ", str(title)).strip(),
            "shore": shore_for(world, rel),
            "unlock": unlock_for(rel),
            "source": f"{world}/{rel}",
            "body": truncate(body),
        })

    def walk(node, path=""):
        if isinstance(node, dict):
            title = None
            for k in ("name", "title", "id", "town", "creature", "spell"):
                if k in node and isinstance(node[k], str):
                    title = node[k]
                    break
            if title:
                parts = [flatten_value(k, v) for k, v in node.items()
                         if k not in ("name", "title", "id") or title not in str(v)]
                add(title, ". ".join(p for p in parts if p))
                return
            for k, v in node.items():
                walk(v, f"{path}/{k}")
        elif isinstance(node, list):
            for i, item in enumerate(node):
                if isinstance(item, str):
                    add(path.strip("/").split("/")[-1].replace("_", " ").title() + f" {i + 1}", item)
                else:
                    walk(item, path)
        elif isinstance(node, str):
            add(path.strip("/").split("/")[-1].replace("_", " ").title(), node)

    walk(data)
    return entries


def collect(world, root):
    out = []
    for path in sorted(root.rglob("*")):
        rel = path.relative_to(root).as_posix()
        if any(part in EXCLUDE_DIRS for part in path.relative_to(root).parts):
            continue
        if path.name in EXCLUDE_FILES or path.suffix not in (".md", ".json"):
            continue
        if path.name == "index.md":
            continue
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        if path.suffix == ".md":
            out.extend(md_entries(world, rel, text))
        else:
            try:
                out.extend(json_entries(world, rel, json.loads(text)))
            except json.JSONDecodeError:
                continue
    return out


def main():
    alderich = Path(sys.argv[1] if len(sys.argv) > 1 else "/tmp/lore/Alderich")
    erathor = Path(sys.argv[2] if len(sys.argv) > 2 else "/tmp/lore/Erathor")
    out_path = Path(sys.argv[3] if len(sys.argv) > 3 else "assets/story/canon_codex.txt")
    entries = collect("Alderich", alderich) + collect("Erathor", erathor)
    seen = set()
    unique = []
    for e in entries:
        key = (e["title"].lower(), e["body"][:80])
        if key in seen:
            continue
        seen.add(key)
        unique.append(e)
    lines = [
        "# canon_codex.txt - the combined Alderich / Erathor codex.",
        "# Generated by tools/canon_codex_from_lore.py from the two lore",
        "# repositories; loaded at runtime by src/canon.cpp and shown in the",
        "# journal CANON tab. Entries with unlock=CQ_* appear only after that",
        "# commission chapter is complete; unlock=-1 entries are open from the start.",
        "",
    ]
    for e in unique:
        lines.append("@codex")
        lines.append(f"title={e['title']}")
        lines.append(f"shore={e['shore']}")
        lines.append(f"unlock={e['unlock']}")
        lines.append(f"source={e['source']}")
        lines.append("body=" + e["body"].replace("\n\n", "\n\n"))
        lines.append("")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote {len(unique)} codex entries to {out_path} "
          f"({out_path.stat().st_size // 1024} KiB)")


if __name__ == "__main__":
    main()
