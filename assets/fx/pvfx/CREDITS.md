# Battle FX provenance

The effect sheets in this directory are taken from **PVFX Foundry 1.0** by
Pixel VFX Studio (https://nerijs.itch.io/pvfx-foundry, package mirrored at
https://github.com/wsk-builds/pvfx-foundry). The rendered sprite sheets and
their metadata are dedicated to the public domain under **CC0 1.0 Universal**;
see `LICENSE.txt` for the exact scope. Attribution is appreciated, not
required. Suggested credit:

> VFX from PVFX Foundry by Pixel VFX Studio

The `strict` style tier is used: limited palette, banded light and binary
alpha. Each sheet is 8 columns of fixed-size cells, row-major, one file per
effect; the cell size, anchor, frame count and frame timing the game reads are
listed in `src/battle_fx.hpp`.
