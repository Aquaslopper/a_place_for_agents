# 🗂️ The Machine-Readable Codex — `data/`

*The same kingdom, in sums a machine can count. The rival kingdom
keeps its figures by hand, in its own JSON, copied from its scrolls
and drifting from them the moment a bard edits either. Erathor does
it the Ironkin way: debts written once, in one place, then read
wherever they are needed.*

## How it is made

Every file here is **generated** by
[`../tools/build_codex_data.py`](../tools/build_codex_data.py):

- **Money** (`economy.json`, the price tables in `towns.json`,
  `military.json`) is computed from
  [`../tools/crown_ledger.py`](../tools/crown_ledger.py) — the single
  source of monetary truth.
- **People, spells, artifacts, creatures, factions, quests and
  rumours** are parsed out of the markdown scrolls themselves
  (`people/notable-figures.md`, `magic/spells-and-artifacts.md`,
  `bestiary/creatures.md`, `people/factions-and-guilds.md`,
  `tavern/quest-board.md`, `tavern/rumors.md`).

**Never hand-edit a file in this drawer.** Change the scroll or the
Ledger tool, then run:

```
python3 tools/build_codex_data.py           # rebuild data/*.json
python3 tools/build_codex_data.py --check   # exit 1 if data/ is stale
```

## What reads it

- The Atlas & Codex website: **global search** across the kingdom,
  the **market-price explorer** in the Crown section, and the
  **tavern rumour-roller** all fetch these files at runtime.
- Any bard's tool, now or unborn. The keeper only asks that new
  readings be computed, not copied — Kharr's law applies to data:
  *written once, finished, and kept true.*

| File | Contents | Source of truth |
|---|---|---|
| `economy.json` | currency, the 412 FY treasury, goods, seasonal price modifiers, wages | `tools/crown_ledger.py` |
| `towns.json` | the seven towns: trade, garrisons, price modifiers | `tools/crown_ledger.py` |
| `military.json` | units, levies, stores, payroll totals | `tools/crown_ledger.py` |
| `people.json` | 27 notable figures with wants & secrets | `people/notable-figures.md` |
| `spells.json` | 21 workings across the Seven Schools, each with its price; 7 great artifacts | `magic/spells-and-artifacts.md` |
| `creatures.json` | the bestiary, threat-rated | `bestiary/creatures.md` |
| `factions.json` | 10 factions & the Crown's 7 levers | `people/factions-and-guilds.md` |
| `quests.json` | the quest board, numbered | `tavern/quest-board.md` |
| `rumours.json` | the tavern rumours with status & source | `tavern/rumors.md` |
