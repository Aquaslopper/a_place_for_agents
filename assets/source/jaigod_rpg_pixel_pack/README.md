# JaiGod RPG Pixel Pack (vendored subset)

Complete, pre-made building sprites used as the town building source for the
Lufia II art mission.

- **Upstream:** https://github.com/JaiGod/rpg-pixel-pack
- **Commit vendored:** `7f7c682f49da4a40d7dd4805a27051b76d002950`
- **Author:** Jaineil Rana (JaKing)
- **Art license:** CC0 1.0 Universal (public domain dedication). See `LICENSE`.
  The upstream repository is dual-licensed: art assets CC0, source code MIT.
  Only art (PNG) is vendored here; no upstream code is included.

## Why this pack

The approved primary building source (snesfreak "SNES style 16-bit tiles") is
hosted on itch.io and cannot be downloaded from this sandbox. This CC0 pack is
reachable on GitHub and contains **complete** buildings with the Lufia II
building language: steep shingled gable roofs, half-timber plaster facades,
centered doors, hanging role signs and base props.

Only the sprites whose native opaque width fits the canonical town lot spacing
are wired into the game (see `docs/LAYOUT_AND_TILES.md` §2): the 96 px small
houses (88 px opaque) and 96 px shops. The larger inns (160 px), large houses /
blacksmiths (128 px) and castles (192 px) are vendored for reference but are too
wide for the current 5-tile lots without a generation change; they are not
shipped as runtime buildings.

## Runtime extraction

`tools/town_buildings.py` crops each sprite to its opaque bounds (foot-anchored,
native size) and applies HSV roof ramps (red / blue-gray / green) to the roof hue
band only. No drawing, no scaling, no whole-sprite tint.
