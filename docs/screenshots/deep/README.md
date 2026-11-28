# Deep-scenario evidence

Headless deep scenario (`tools/headless/run.py --scenario deep`), captured after
the interior tile fix AND the building-facade rebuild.

- `03_town.png` — Elmswick exterior. Buildings are now multi-story SNES facades
  composed from the retro_Exterior chipset (shingled roofs, two stories of framed
  windows, recessed doorways, stone foundations) instead of flat cottage icons.
- `20_shop_room.png` — Mira's Sundries interior: warm brown brick walls
  (retro_Dungeon 13,3) and grey-blue stone floor (retro_Exterior 7,10).
- `21_shop_dialog.png`, `22_shop_menu.png` — shop dialog and buy menu; the full
  enter-building -> room -> shop -> exit flow passes.
- `01..02` — boot / intro for context.

Building variety across the world is shown in `docs/visual_audit/town_variety.png`
(six generated towns) and the facade-vs-Lufia comparison in
`docs/visual_audit/facade_vs_lufia.png`.

The scenario's later cavern-travel leg is a known test-driver navigation timeout
(the follower heads north instead of west toward Hollow Hill); it is not a
rendering or world-generation defect and is out of scope for this change.
