# Growth chronicle

## 2026-11-28 — full mouse control

Click-to-move everywhere the hero walks: left-click pathfinds on the World Map, in towns, in rooms (already present) and in dungeons; pressing any movement key hands the stick back to the player. Clicking a town, door, NPC, chest, rune stone, staircase or interactive prop (well, noticeboard, commons stones) queues a walk and fires the matching interaction on arrival — clicking a building's body routes to its door and enters. At sea, left-click sets a helm course; any key takes the wheel back; F (or the FERRY HUD button) whistles the dock. Right-click is interact/confirm everywhere; it backs out of battle sub-menus, the pause menu, the shop, the inn and the sound room, and skips dialogue text. The [M] World Map closes on any click; on-screen HUD chips (MAP / MENU, plus FERRY at sea; MENU alone in rooms, dungeons and towns) give the pause menu and map a mouse-only path, and the pause menu gained a clickable Return button plus wheel-scroll on the Commons page. Battle commands, spells, items and targets are hover-selected and click-cast; the pointing-hand cursor appears over drawButton controls. Verification: tools/link_check.py OK (21 objects) and tools/verify_world.py PASS (140 maps, 10 seeds); in-game click feel is untested on real hardware this pass.

## 2026-11-28 — continents that cross the line

adapted into runtime tiles.

ArMM1998 — Zelda-like tilesets and sprites, CC0 1.0 (public domain). OpenGameArt. Overworld, objects, characters, NPCs and cave sheets.
MrBeast — Worldmap/Overworld tileset, CC-BY 3.0, commissioned by OpenGameArt. Worldmap terrain, mountain ranges and animated water/coast strip. Attribution: "Worldmap/Overworld tileset" by MrBeast, commissioned by OpenGameArt.org, licensed under CC-BY 3.0.
The primary overworld chipset remains the vendored OpenRTP ChipSet/World.png / retro_World.png (see above).
