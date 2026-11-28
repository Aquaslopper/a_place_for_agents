# Deep-scenario evidence: interior tile fix

These frames are from the headless deep scenario (`tools/headless/run.py
--scenario deep`), captured after the interior walls/floors were re-sourced
from the retro chipsets.

- `20_shop_room.png` — Mira's Sundries. Walls are now warm brown SNES brick
  (`retro_Dungeon` 13,3) and the floor is woven grey-blue stone
  (`retro_Exterior` 7,10). Previously the walls were a modern lavender brick
  and a red/green confetti mosaic, and the floor a washed-out pale grey.
- `21_shop_dialog.png`, `22_shop_menu.png` — shop dialog and buy menu.
- `01..03` — boot / intro / town for context.

The scenario's later cavern-travel leg is a known test-driver navigation
timeout (the follower heads north instead of west toward Hollow Hill); it is
not a rendering or world-generation defect and is out of scope for this change.
