// room.cpp — authentic SNES building interiors (Lufia II-style non-rectangular
// floor plans, 2-row perspective walls, 47-mask ceiling rims & CC0 OpenRTP furniture)
#include "game.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

enum IntCell : uint8_t {
    IC_VOID = 0,     // outer black void / solid ceiling cap
    IC_WALL_U = 1,   // upper row of 2-row perspective vertical wall face
    IC_WALL_L = 2,   // lower wainscot row of 2-row perspective vertical wall face
    IC_FLOOR = 3,    // primary walkable room floor
    IC_FLOOR_ALT = 4,// secondary walkable floor (dais / kitchen / bedroom inlay)
    IC_EXIT = 5      // south entry doorway threshold (walkable exit trigger)
};

enum IntWallStyle {
    WS_PLASTER = 0,     // cols 14..17, rows 2..3  (cream plaster + timber wainscot)
    WS_CREAM_BRICK = 1, // cols 14..17, rows 4..5  (warm ashlar sandstone)
    WS_PURPLE_STONE = 2,// cols 14..17, rows 0..1  (stately manor stone)
    WS_DARK_STONE = 3,  // cols 14..17, rows 6..7  (charcoal forge stone)
    WS_MOSS_STONE = 4,  // cols 14..17, rows 8..9  (rustic weathered stone)
    WS_KEEP_STONE = 5   // cols 14..17, rows 10..11 (royal castle ashlar)
};

enum IntFloorStyle {
    FS_PLANK = 0,       // honey vertical planks (12, 2)
    FS_WOOD_PANEL = 1,  // smooth warm tan hardwood (7, 6)
    FS_PARQUET = 2,     // woven herringbone parquet (18, 3)
    FS_WARM_STONE = 3,  // cream ashlar flagstone (12, 5)
    FS_MARBLE = 4,      // bright inlaid palace marble (10, 6) + (13, 5)
    FS_SLATE = 5,       // cool slate tiles (12, 0..1)
    FS_COBBLE = 6       // rustic dark cobble (7, 10)
};

struct RugRect {
    int x0, y0, x1, y1; // inclusive tile bounds
    bool crimson;       // true = gold-trimmed 9-slice crimson carpet, false = 47-mask teal rug
};

struct WallDecal {
    int col, row, cw, ch; // 16px tile coordinates inside snes_interior.png
    float tx, ty;         // top-left in room tile units
    bool animatedFire;
    bool torchGlow;
    bool coolGlow;
};

struct CarpetStair {
    int x0, y, w;
};

// Negative RoomProp::tex encodes CC0 snes_interior.png multi-tile cutouts cleanly,
// while preserving RoomProp struct untouched in game.hpp!
enum IntSpriteId {
    SP_FIREPLACE = 100,
    SP_STOVE,
    SP_BOOKSHELF_TALL,
    SP_BOOKSHELF_SM,
    SP_CABINET,
    SP_WARDROBE,
    SP_COUNTER_3,
    SP_COUNTER_1,
    SP_WHITE_TBL_3,
    SP_TABLE_LONG_H,
    SP_TABLE_LONG_V,
    SP_TABLE_SQ,
    SP_TABLE_ROUND,
    SP_BED_V,
    SP_BED_H,
    SP_PIANO,
    SP_CLOCK,
    SP_THRONE,
    SP_VELVET_CHAIR,
    SP_ARMOR_STATUE,
    SP_GODDESS,
    SP_PILLAR,
    SP_CRYSTAL_BALL,
    SP_VANITY,
    SP_DRINK_BAR,
    SP_DRAPES_RED,
    SP_OPEN_BOOK,
    SP_CANDLE,
    SP_BARREL,
    SP_LANTERN,
    SP_POT,
    SP_BUCKET,
    SP_STOOL,
    SP_CRATE,
    SP_ROAST,
    SP_SALAD,
    SP_WINE,
    SP_PLATES,
    SP_CHAIR_S,
    SP_CHAIR_N,
    SP_CHAIR_E,
    SP_CHAIR_W,
    SP_PLANT_FLOWER,
    SP_PLANT_PALM,
    SP_VASE,
    SP_SWORD,
    SP_HAMMER,
    SP_SHIELD,
    SP_ARMOR_BLUE,
    SP_HELM,
    SP_TUNIC,
    SP_POTIONS,
    SP_NECKLACE,
    SP_SCROLLS,
    SP_ANVIL_ASSET,
    SP_FORGE_COAL,
    SP_WOOD_STOOL_L,
    SP_PEW_H
};

struct IntSpriteRect {
    int col, row, cw, ch;
    bool tabletop; // sort slightly forward so items rest cleanly atop tables/counters
    bool glowWarm;
    bool glowFire;
    bool isShadowed;
    int padBot = 0; // exact bottom transparent padding in snes_interior.png for floor props
};

static IntSpriteRect spriteRectFor(int id) {
    switch (id) {
        case SP_FIREPLACE:      return {12, 13, 3, 3, false, true,  true,  false, 0};
        case SP_STOVE:          return {21,  0, 1, 2, false, true,  false, true,  0};
        case SP_BOOKSHELF_TALL: return {18,  0, 3, 3, false, false, false, false, 0};
        case SP_BOOKSHELF_SM:   return {27,  4, 1, 2, false, false, false, true,  7};
        case SP_CABINET:        return {28,  4, 1, 2, false, false, false, true,  7};
        case SP_WARDROBE:       return {29,  4, 1, 2, false, false, false, true,  7};
        case SP_COUNTER_3:      return {18,  6, 3, 1, false, false, false, true,  0};
        case SP_COUNTER_1:      return {21,  6, 1, 1, false, false, false, true,  0};
        case SP_WHITE_TBL_3:    return {18,  7, 3, 1, false, false, false, true,  0};
        case SP_TABLE_LONG_H:   return {25, 10, 3, 1, false, false, false, true,  0};
        case SP_TABLE_LONG_V:   return {24,  7, 1, 3, false, false, false, true,  0};
        case SP_TABLE_SQ:       return {28, 10, 1, 1, false, false, false, true,  0};
        case SP_TABLE_ROUND:    return {26,  7, 1, 1, false, false, false, true,  0};
        case SP_BED_V:          return {24, 10, 1, 2, false, false, false, true,  1};
        case SP_BED_H:          return {25, 11, 2, 1, false, false, false, true,  0};
        case SP_PIANO:          return {27, 11, 3, 1, false, false, false, true,  0};
        case SP_CLOCK:          return {29, 12, 1, 2, false, false, false, true,  7};
        case SP_THRONE:         return {27, 14, 3, 2, false, false, false, true,  0};
        case SP_VELVET_CHAIR:   return {26, 14, 1, 2, false, false, false, true,  0};
        case SP_ARMOR_STATUE:   return {27,  2, 1, 2, false, false, false, true,  1};
        case SP_GODDESS:        return {28,  2, 1, 2, false, false, false, true,  1};
        case SP_PILLAR:         return {29,  2, 1, 2, false, false, false, true,  1};
        case SP_CRYSTAL_BALL:   return {29, 10, 1, 1, false, false, false, true,  0};
        case SP_VANITY:         return {29,  8, 1, 2, false, false, false, true,  6};
        case SP_DRINK_BAR:      return {23,  8, 1, 2, false, false, false, true,  2};
        case SP_DRAPES_RED:     return {22,  4, 2, 3, false, false, false, false, 0};
        case SP_OPEN_BOOK:      return {25,  4, 1, 1, true,  false, false, false, 0};
        case SP_CANDLE:         return {24,  6, 1, 1, true,  true,  false, false, 0};
        case SP_BARREL:         return {25,  6, 1, 1, false, false, false, true,  0};
        case SP_LANTERN:        return {26,  6, 1, 1, true,  true,  false, false, 0};
        case SP_POT:            return {25,  7, 1, 1, false, false, false, true,  0};
        case SP_BUCKET:         return {25,  8, 1, 1, false, false, false, true,  1};
        case SP_STOOL:          return {26,  8, 1, 1, false, false, false, true,  2};
        case SP_CRATE:          return {25,  9, 1, 1, false, false, false, true,  0};
        case SP_ROAST:          return {27,  6, 1, 1, true,  false, false, false, 0};
        case SP_SALAD:          return {28,  6, 1, 1, true,  false, false, false, 0};
        case SP_WINE:           return {27,  7, 1, 1, true,  false, false, false, 0};
        case SP_PLATES:         return {28,  7, 1, 1, true,  false, false, false, 0};
        case SP_CHAIR_S:        return {27,  8, 1, 1, false, false, false, false, 1};
        case SP_CHAIR_N:        return {28,  8, 1, 1, false, false, false, false, 1};
        case SP_CHAIR_E:        return {27,  9, 1, 1, false, false, false, false, 1};
        case SP_CHAIR_W:        return {28,  9, 1, 1, false, false, false, false, 1};
        case SP_PLANT_FLOWER:   return {18,  9, 1, 1, false, false, false, true,  2};
        case SP_PLANT_PALM:     return {19,  9, 1, 1, false, false, false, true,  1};
        case SP_VASE:           return {26,  9, 1, 1, true,  false, false, false, 0};
        case SP_SWORD:          return {20,  8, 1, 1, true,  false, false, false, 0};
        case SP_HAMMER:         return {21,  8, 1, 1, true,  false, false, false, 0};
        case SP_SHIELD:         return {22,  8, 1, 1, true,  false, false, false, 0};
        case SP_ARMOR_BLUE:     return {20,  9, 1, 1, false, false, false, true,  1};
        case SP_HELM:           return {21,  9, 1, 1, true,  false, false, false, 0};
        case SP_TUNIC:          return {22,  9, 1, 1, false, false, false, true,  2};
        case SP_POTIONS:        return {20, 10, 1, 1, true,  false, false, false, 0};
        case SP_NECKLACE:       return {21, 10, 1, 1, true,  false, false, false, 0};
        case SP_SCROLLS:        return {22, 10, 1, 1, true,  false, false, false, 0};
        case SP_FORGE_COAL:     return {22,  7, 1, 1, false, true,  true,  false, 0};
        case SP_PEW_H:          return {18,  6, 3, 1, false, false, false, true,  0};
        default:                return {25,  6, 1, 1, false, false, false, true,  0};
    }
}

struct RoomPlan {
    int w = 0, h = 0;
    std::vector<uint8_t> cells;
    IntWallStyle wallStyle = WS_PLASTER;
    IntFloorStyle floorPrimary = FS_PLANK;
    IntFloorStyle floorAlt = FS_WOOD_PANEL;
    bool stoneRim = false; // true = carved dark masonry rim, false = crisp slate bevel rim
    bool hasArcaneCircle = false;
    float arcaneX = 0, arcaneY = 0;
    std::vector<RugRect> rugs;
    std::vector<WallDecal> decals;
    std::vector<CarpetStair> stairs;
    Color ambientWash{ 255, 255, 255, 255 };
};

static RoomPlan sPlan;

static bool planInBounds(const RoomPlan& p, int x, int y) {
    return x >= 0 && y >= 0 && x < p.w && y < p.h;
}

static uint8_t planCell(const RoomPlan& p, int x, int y) {
    if (!planInBounds(p, x, y)) return IC_VOID;
    return p.cells[(size_t)y * (size_t)p.w + (size_t)x];
}

static bool planWalkableCell(const RoomPlan& p, int x, int y) {
    uint8_t c = planCell(p, x, y);
    return c == IC_FLOOR || c == IC_FLOOR_ALT || c == IC_EXIT;
}

static void planFillFloor(RoomPlan& p, int x0, int y0, int x1, int y1, uint8_t val = IC_FLOOR) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (planInBounds(p, x, y))
                p.cells[(size_t)y * (size_t)p.w + (size_t)x] = val;
}

static void planCarveVoid(RoomPlan& p, int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (planInBounds(p, x, y))
                p.cells[(size_t)y * (size_t)p.w + (size_t)x] = IC_VOID;
}

// Automatically promote the 2 rows directly north of any walkable floor cell to
// IC_WALL_U (upper plaster/brick) and IC_WALL_L (lower wainscot/plinth),
// matching Lufia II's signature 32px 3/4 interior perspective walls!
static void planBakeWalls(RoomPlan& p) {
    for (int y = 0; y < p.h; ++y) {
        for (int x = 0; x < p.w; ++x) {
            if (planWalkableCell(p, x, y)) continue;
            if (y + 1 < p.h && planWalkableCell(p, x, y + 1)) {
                p.cells[(size_t)y * (size_t)p.w + (size_t)x] = IC_WALL_L;
            }
        }
    }
    for (int y = 0; y < p.h; ++y) {
        for (int x = 0; x < p.w; ++x) {
            if (p.cells[(size_t)y * (size_t)p.w + (size_t)x] != IC_VOID) continue;
            if (y + 1 < p.h && p.cells[(size_t)(y + 1) * (size_t)p.w + (size_t)x] == IC_WALL_L) {
                p.cells[(size_t)y * (size_t)p.w + (size_t)x] = IC_WALL_U;
            }
        }
    }
}

// 47-mask RM2K 8x8 quadrant autotile renderer operating on any 48x64 sub-block (ox, oy)
static void drawRm2kSub(const Texture2D& tex, float ox, float oy,
                        float sx, float sy,
                        bool hN, bool hE, bool hS, bool hW,
                        bool hNW, bool hNE, bool hSW, bool hSE,
                        Color tint = WHITE) {
    for (int qy = 0; qy < 2; ++qy) {
        for (int qx = 0; qx < 2; ++qx) {
            bool hs = (qx == 0) ? hW : hE;
            bool vs = (qy == 0) ? hN : hS;
            bool ds = (qx == 0) ? ((qy == 0) ? hNW : hSW) : ((qy == 0) ? hNE : hSE);
            float ux, uy;
            if (!hs && !vs) {
                ux = qx ? 40.0f : 0.0f;
                uy = qy ? 56.0f : 16.0f;
            } else if (!hs && vs) {
                ux = qx ? 40.0f : 0.0f;
                uy = 32.0f + qy * 8.0f;
            } else if (hs && !vs) {
                ux = 16.0f + qx * 8.0f;
                uy = qy ? 56.0f : 16.0f;
            } else if (!ds) {
                ux = 32.0f + qx * 8.0f;
                uy = qy * 8.0f;
            } else {
                ux = 16.0f + qx * 8.0f;
                uy = 32.0f + qy * 8.0f;
            }
            DrawTexturePro(tex, { ox + ux, oy + uy, 8.0f, 8.0f },
                           { sx + qx * 8.0f, sy + qy * 8.0f, 8.0f, 8.0f },
                           { 0, 0 }, 0.0f, tint);
        }
    }
}

static void drawFloorTile(const Texture2D& tex, IntFloorStyle fs, int x, int y, float sx, float sy) {
    int col = 12, row = 2;
    Color tint = WHITE;
    switch (fs) {
        case FS_PLANK:
            col = 12; row = 2;
            tint = Color{ 238, 224, 206, 255 };
            break;
        case FS_WOOD_PANEL:
            col = 7; row = 6;
            tint = ((x + y) & 1) ? Color{ 226, 206, 186, 255 } : Color{ 218, 198, 178, 255 };
            break;
        case FS_PARQUET:
            col = 18 + (x % 3); row = 3 + (y % 2);
            tint = Color{ 238, 228, 214, 255 };
            break;
        case FS_WARM_STONE:
            col = 12; row = 5;
            tint = ((x + y) & 1) ? Color{ 236, 232, 224, 255 } : Color{ 224, 219, 210, 255 };
            break;
        case FS_MARBLE:
            if (((x + y) & 1) == 0) { col = 10; row = 6; tint = Color{ 244, 246, 252, 255 }; }
            else { col = 13; row = 5; tint = Color{ 218, 222, 232, 255 }; }
            break;
        case FS_SLATE:
            col = 12; row = ((x * 7 + y * 13) & 1);
            tint = Color{ 206, 210, 218, 255 };
            break;
        case FS_COBBLE:
            col = 7; row = 10;
            tint = Color{ 196, 198, 206, 255 };
            break;
    }
    DrawTexturePro(tex, { col * 16.0f, row * 16.0f, 16.0f, 16.0f },
                   { sx, sy, 16.0f, 16.0f }, { 0, 0 }, 0.0f, tint);
    // Crisp subtle wood-plank alternating grain shading
    if (fs == FS_PLANK && ((x + y) & 1) == 0)
        DrawRectangle((int)sx, (int)sy, 16, 16, Fade(Color{ 48, 28, 14, 255 }, 0.06f));
}

static void drawWallFaceTile(const Texture2D& tex, IntWallStyle ws, int x, bool upper, float sx, float sy) {
    int baseRow = 2;
    switch (ws) {
        case WS_PLASTER:      baseRow = 2;  break;
        case WS_CREAM_BRICK:  baseRow = 4;  break;
        case WS_PURPLE_STONE: baseRow = 0;  break;
        case WS_DARK_STONE:   baseRow = 6;  break;
        case WS_MOSS_STONE:   baseRow = 8;  break;
        case WS_KEEP_STONE:   baseRow = 10; break;
    }
    int col = 14 + (x & 3);
    int row = baseRow + (upper ? 0 : 1);
    DrawTexturePro(tex, { col * 16.0f, row * 16.0f, 16.0f, 16.0f },
                   { sx, sy, 16.0f, 16.0f }, { 0, 0 }, 0.0f, WHITE);
    if (upper) {
        // Dark wood/stone cornice strip directly underneath the ceiling rim
        DrawRectangle((int)sx, (int)sy, 16, 2, Fade(BLACK, 0.34f));
    } else {
        // Subtle baseboard shadow band meeting the floor
        DrawRectangle((int)sx, (int)sy + 14, 16, 2, Fade(Color{ 16, 12, 18, 255 }, 0.42f));
    }
}

static void drawCrimsonCarpet9Slice(const Texture2D& tex, float ox, float oy, const RugRect& r) {
    for (int y = r.y0; y <= r.y1; ++y) {
        for (int x = r.x0; x <= r.x1; ++x) {
            int cx = (x == r.x0) ? 15 : ((x == r.x1) ? 17 : 16);
            int cy = (y == r.y0) ? 12 : ((y == r.y1) ? 14 : 13);
            if (r.x0 == r.x1) cx = 16;
            if (r.y0 == r.y1) cy = 13;
            DrawTexturePro(tex, { cx * 16.0f, cy * 16.0f, 16.0f, 16.0f },
                           { ox + x * 16.0f, oy + y * 16.0f, 16.0f, 16.0f },
                           { 0, 0 }, 0.0f, WHITE);
        }
    }
}

static void drawTealRugAuto(const Texture2D& tex, float ox, float oy, const RugRect& r) {
    auto inR = [&](int x, int y) { return x >= r.x0 && x <= r.x1 && y >= r.y0 && y <= r.y1; };
    for (int y = r.y0; y <= r.y1; ++y) {
        for (int x = r.x0; x <= r.x1; ++x) {
            drawRm2kSub(tex, 9 * 16.0f, 8 * 16.0f, ox + x * 16.0f, oy + y * 16.0f,
                        inR(x, y - 1), inR(x + 1, y), inR(x, y + 1), inR(x - 1, y),
                        inR(x - 1, y - 1), inR(x + 1, y - 1), inR(x - 1, y + 1), inR(x + 1, y + 1),
                        WHITE);
        }
    }
}

} // namespace

void roomBuild(Room& room, const Building& b, const Village& v) {
    room = Room{};
    sPlan = RoomPlan{};

    std::string vname = v.valid ? v.name : "Village";
    auto initGrid = [&](int w, int h, IntWallStyle ws, IntFloorStyle fp, IntFloorStyle fa, bool stoneRim) {
        room.w = w; room.h = h;
        sPlan.w = w; sPlan.h = h;
        sPlan.cells.assign((size_t)w * (size_t)h, IC_VOID);
        sPlan.wallStyle = ws;
        sPlan.floorPrimary = fp;
        sPlan.floorAlt = fa;
        sPlan.stoneRim = stoneRim;
    };
    auto addP = [&](int sp, float x, float y, bool solid = true, float w = 0.85f, float h = 0.72f) {
        room.props.push_back({ sp, x, y, solid, w, h });
    };
    auto addWall = [&](int col, int row, int cw, int ch, float tx, float ty,
                       bool fire = false, bool warmGlow = false, bool coolGlow = false) {
        sPlan.decals.push_back({ col, row, cw, ch, tx, ty, fire, warmGlow, coolGlow });
    };

    if (b.kind == 5) {
        // ============================================================
        // SHOP — Sundries & Gear Outfitter (wide sales floor + east armory alcove)
        // ============================================================
        initGrid(21, 14, WS_CREAM_BRICK, FS_PARQUET, FS_PLANK, false);
        room.kind = ROOM_SHOP;
        room.title = v.startVillage ? "Mira's Pit Parts" : (vname + " Sundries");
        g.roomNpcSprite = NS_MERCHANT;
        g.roomNpcFace = FACE_SHOPKEEPER;
        g.roomNpcName = v.startVillage ? "Mira the Trader" : "Village Trader";
        if (v.name == "Gullhaven") { room.title = "West Goods (declared and otherwise)"; g.roomNpcName = "Gullhaven Trader"; }
        else if (v.name == "Stonebridge") { room.title = "Stonebridge Steelworks Stores"; g.roomNpcName = "Tolka Ironvein, Bridge-Warden"; }
        else if (v.name == "Duskmere") { room.title = "Fenlight Stores"; g.roomNpcName = "Duskmere Boat-Wright"; }
        else if (v.name == "Highspire") { room.title = "Star-Charts & Components"; g.roomNpcName = "Highspire Factor"; }
        else if (v.name == "Emberwatch") { room.title = "Garrison Stores"; g.roomNpcName = "Emberwatch Quartermaster"; }
        else if (v.name == "Thornrest") { room.title = "Thornrest Woodcraft"; g.roomNpcName = "Thornrest Warden Trader"; }
        else if (v.name == "Aurenhold") { room.title = "Guilds' Row Sundries"; g.roomNpcName = "Guilds' Row Trader"; }
        else if (v.name == "Alderhelm") { room.title = "Alderhelm Market Stores"; g.roomNpcName = "Market Reeve"; }
        else if (v.name == "The Lamp Shore") { room.title = "Maren's Kiln"; g.roomNpcName = "Maren the Lampwright"; }
        else if (v.name == "Hollow Quay") { room.title = "Nightscale Counting-House Stall"; g.roomNpcName = "Kerrin of the Quays"; }
        else if (v.name == "Barrowgate") { room.title = "Watch Stores (no free trade south)"; g.roomNpcName = "Barrowgate Storekeeper"; }

        // Asymmetric L-shaped footprint: wide main hall + raised east armory wing + south foyer
        planFillFloor(sPlan, 2, 4, 13, 10, IC_FLOOR);
        planFillFloor(sPlan, 14, 5, 18, 10, IC_FLOOR_ALT);
        planFillFloor(sPlan, 7, 11, 9, 12, IC_FLOOR);
        sPlan.cells[12 * sPlan.w + 8] = IC_EXIT;
        planFillFloor(sPlan, 7, 12, 9, 12, IC_EXIT);
        planBakeWalls(sPlan);

        room.exitX = 8.5f; room.exitY = 12.1f;
        room.npcX = 7.5f;  room.npcY = 4.6f;

        // Ornate teal woven rug in customer area + crimson entry mat
        sPlan.rugs.push_back({ 4, 7, 11, 9, false });
        sPlan.rugs.push_back({ 7, 11, 9, 12, true });

        // Back wall windows, gear plaques, potion shelf & torches
        addWall(24, 1, 1, 1, 3.0f, 2.2f, false, false, true);  // sunlit window
        addWall(25, 0, 1, 1, 5.0f, 2.2f);                      // potion bottle shelf
        addWall(24, 2, 1, 1, 9.0f, 2.2f);                      // framed art
        addWall(24, 1, 1, 1, 11.0f, 2.2f, false, false, true); // sunlit window
        addWall(24, 0, 1, 1, 14.2f, 3.2f, false, true, false); // armory torch
        addWall(20, 8, 1, 1, 15.2f, 3.3f);                     // mounted sword
        addWall(22, 8, 1, 1, 16.3f, 3.3f);                     // mounted shield
        addWall(21, 8, 1, 1, 17.4f, 3.3f);                     // mounted hammer

        // Merchant L-counter + ledger book & wares
        addP(SP_COUNTER_3, 6.0f, 5.8f, true, 2.9f, 0.8f);
        addP(SP_COUNTER_3, 9.0f, 5.8f, true, 2.9f, 0.8f);
        addP(SP_COUNTER_1, 11.0f, 5.8f, true, 0.95f, 0.8f);
        addP(SP_OPEN_BOOK, 6.4f, 5.55f, false, 0.3f, 0.3f);
        addP(SP_POTIONS,   8.8f, 5.55f, false, 0.3f, 0.3f);
        addP(SP_NECKLACE,  10.8f, 5.55f, false, 0.3f, 0.3f);

        // Tall stockroom bookshelves behind keeper
        addP(SP_BOOKSHELF_SM, 2.5f, 4.1f, true, 0.9f, 0.8f);
        addP(SP_CABINET,      4.0f, 4.1f, true, 0.9f, 0.8f);
        addP(SP_BOOKSHELF_SM, 12.5f, 4.1f, true, 0.9f, 0.8f);
        addP(SP_DRINK_BAR,    10.4f, 4.1f, true, 0.9f, 0.8f);

        // East armory display mannequins & gear table
        addP(SP_ARMOR_BLUE, 15.0f, 5.6f, true, 0.9f, 0.8f);
        addP(SP_TUNIC,      16.6f, 5.6f, true, 0.9f, 0.8f);
        addP(SP_VANITY,     18.1f, 5.4f, true, 0.9f, 0.8f);
        addP(SP_TABLE_LONG_H, 16.5f, 8.2f, true, 2.8f, 0.85f);
        addP(SP_HELM,       15.6f, 7.95f, false, 0.3f, 0.3f);
        addP(SP_SCROLLS,    16.6f, 7.95f, false, 0.3f, 0.3f);
        addP(SP_CANDLE,     17.5f, 7.95f, false, 0.3f, 0.3f);

        // Supply barrels, crates & cozy potted plants
        addP(SP_BARREL, 2.5f, 9.8f, true, 0.8f, 0.7f);
        addP(SP_BARREL, 3.5f, 10.1f, true, 0.8f, 0.7f);
        addP(SP_CRATE,  2.5f, 8.8f, true, 0.8f, 0.7f);
        addP(SP_POT,    12.8f, 10.1f, true, 0.8f, 0.7f);
        addP(SP_PLANT_PALM, 2.6f, 5.7f, true, 0.7f, 0.6f);
        addP(SP_PLANT_FLOWER, 13.5f, 5.7f, false, 0.6f, 0.6f);
        addP(SP_PLANT_FLOWER, 6.2f, 10.2f, false, 0.6f, 0.6f);
        addP(SP_PLANT_FLOWER, 10.8f, 10.2f, false, 0.6f, 0.6f);
    } else if (b.kind == 6) {
        // ============================================================
        // INN — Tavern Fireplace Hall + Partitioned East Guest Dormitory
        // (inspired by Lufia II Elcid Inn E!)
        // ============================================================
        initGrid(23, 14, WS_PLASTER, FS_PLANK, FS_WOOD_PANEL, false);
        room.kind = ROOM_INN;
        room.title = v.startVillage ? "The Sleeping Stag Inn" : (vname + " Inn");
        g.roomNpcSprite = NS_MAYOR;
        g.roomNpcFace = FACE_INNKEEPER;
        g.roomNpcName = v.startVillage ? "Bren the Innkeep" : "Innkeeper";
        if (v.name == "Aurenhold") { room.title = "The Lantern's Rest"; g.roomNpcName = "Old Bram"; }
        else if (v.name == "Gullhaven") { room.title = "The Gull & Anchor"; g.roomNpcName = "Gull & Anchor Keeper"; }
        else if (v.name == "Stonebridge") { room.title = "The Keystone"; g.roomNpcName = "Keystone Keeper"; }
        else if (v.name == "Duskmere") { room.title = "The Fenlight"; g.roomNpcName = "Fenlight Keeper"; }
        else if (v.name == "Highspire") { room.title = "The Falling Star"; g.roomNpcName = "Falling Star Keeper"; }
        else if (v.name == "Thornrest") { room.title = "The Guests' Longhouse"; g.roomNpcName = "Longhouse Keeper"; }
        else if (v.name == "Emberwatch") { room.title = "The Last Wall"; g.roomNpcName = "Last Wall Keeper"; }
        else if (v.name == "Alderhelm") { room.title = "The Gilded Tree"; g.roomNpcName = "Gilded Tree Keeper"; }
        else if (v.name == "Stormhaven") { room.title = "The Sea-Lord's Rest"; g.roomNpcName = "Sea-Lord's Rest Keeper"; }
        else if (v.name == "Ironhold") { room.title = "The Deep Anvil Inn"; g.roomNpcName = "Deep Anvil Keeper"; }
        else if (v.name == "Thornwatch") { room.title = "The Holt's Edge"; g.roomNpcName = "Wardens' Guest-Keeper"; }
        else if (v.name == "Ravensbridge") { room.title = "The Silverflow Inn"; g.roomNpcName = "Silverflow Keeper"; }
        else if (v.name == "Silverford") { room.title = "The Toll-Bridge Inn"; g.roomNpcName = "Toll-Bridge Keeper"; }
        else if (v.name == "Saltmere") { room.title = "The Saltpan Inn"; g.roomNpcName = "Saltpan Keeper"; }
        else if (v.name == "Highcrag") { room.title = "The Weighhouse Inn"; g.roomNpcName = "Weighhouse Keeper"; }
        else if (v.name == "Mirrormere") { room.title = "The Still Water Rest"; g.roomNpcName = "Still Water Keeper"; }
        else if (v.name == "The Lamp Shore") { room.title = "Hearthkeepers' Rest House"; g.roomNpcName = "Hearthkeeper Bess"; }
        else if (v.name == "Thornhollow") { room.title = "The Charcoal-Burners' Hearth"; g.roomNpcName = "Charcoal Hearthkeeper"; }
        else if (v.name == "Hollow Quay") { room.title = "Quay Sheds (no licensed inn)"; g.roomNpcName = "Kerrin of the Quays"; }
        else if (v.name == "Barrowgate") { room.title = "The Last Gate Rest"; g.roomNpcName = "Last Gate Keeper"; }

        // West tavern & reception hall
        planFillFloor(sPlan, 2, 4, 14, 10, IC_FLOOR);
        // Protruding east guest bedroom wing separated by a 1-tile partition wall with open doorway!
        planFillFloor(sPlan, 16, 3, 20, 11, IC_FLOOR_ALT);
        planFillFloor(sPlan, 15, 7, 15, 8, IC_FLOOR_ALT); // interior archway corridor
        // Entry foyer
        planFillFloor(sPlan, 7, 11, 9, 12, IC_FLOOR);
        planFillFloor(sPlan, 7, 12, 9, 12, IC_EXIT);
        planBakeWalls(sPlan);

        room.exitX = 8.5f; room.exitY = 12.1f;
        room.npcX = 11.2f; room.npcY = 4.6f;

        // Crimson reception runner + cozy guestroom teal rug + doormat
        sPlan.rugs.push_back({ 8, 6, 13, 9, true });
        sPlan.rugs.push_back({ 17, 6, 19, 8, false });
        sPlan.rugs.push_back({ 7, 11, 9, 12, true });

        // North wall windows, curtains, wide painting & lantern sconces
        addWall(24, 1, 1, 1, 3.0f, 2.2f, false, false, true);
        addWall(24, 3, 2, 1, 10.2f, 2.1f);                     // landscape painting behind innkeep
        addWall(24, 0, 1, 1, 9.0f, 2.2f, false, true, false);  // wall torch
        addWall(24, 0, 1, 1, 13.5f, 2.2f, false, true, false);
        addWall(24, 1, 1, 1, 17.0f, 1.2f, false, false, true); // dorm windows
        addWall(24, 1, 1, 1, 19.0f, 1.2f, false, false, true);

        // Warm stone fireplace & iron kitchen stove in west hearth corner
        addP(SP_FIREPLACE, 6.2f, 4.0f, true, 2.8f, 0.85f);
        addP(SP_STOVE,     2.5f, 4.1f, true, 0.9f, 0.8f);
        addP(SP_BARREL,    2.4f, 5.6f, true, 0.8f, 0.7f);
        addP(SP_POT,       3.4f, 4.2f, true, 0.75f, 0.7f);

        // Reception desk & drink bar
        addP(SP_COUNTER_3, 11.2f, 5.7f, true, 2.9f, 0.8f);
        addP(SP_OPEN_BOOK, 10.5f, 5.45f, false, 0.3f, 0.3f);
        addP(SP_CANDLE,    12.0f, 5.45f, false, 0.3f, 0.3f);
        addP(SP_DRINK_BAR, 13.8f, 4.2f, true, 0.9f, 0.8f);
        addP(SP_BOOKSHELF_SM, 9.1f, 4.1f, true, 0.9f, 0.8f);

        // Lively tavern feast table with roast meat, salad, wine & chairs
        addP(SP_TABLE_LONG_H, 5.0f, 8.1f, true, 2.8f, 0.85f);
        addP(SP_ROAST,   4.1f, 7.85f, false, 0.3f, 0.3f);
        addP(SP_SALAD,   5.1f, 7.85f, false, 0.3f, 0.3f);
        addP(SP_WINE,    5.9f, 7.85f, false, 0.3f, 0.3f);
        addP(SP_CHAIR_S, 4.2f, 7.1f, false, 0.6f, 0.5f);
        addP(SP_CHAIR_S, 5.8f, 7.1f, false, 0.6f, 0.5f);
        addP(SP_CHAIR_N, 4.2f, 9.0f, false, 0.6f, 0.5f);
        addP(SP_CHAIR_N, 5.8f, 9.0f, false, 0.6f, 0.5f);
        addP(SP_PLANT_PALM, 14.0f, 9.8f, true, 0.7f, 0.6f);
        addP(SP_BARREL,  2.4f, 10.0f, true, 0.8f, 0.7f);

        // Partitioned East Guest Bunkroom (3 cozy beds + bedside tables + wardrobe!)
        addP(SP_BED_V,   16.7f, 4.2f, true, 0.9f, 1.4f);
        addP(SP_BED_V,   18.5f, 4.2f, true, 0.9f, 1.4f);
        addP(SP_WARDROBE,20.0f, 3.6f, true, 0.9f, 0.8f);
        addP(SP_BED_V,   16.7f, 10.4f, true, 0.9f, 1.4f);
        addP(SP_BED_V,   18.5f, 10.4f, true, 0.9f, 1.4f);
        addP(SP_TABLE_SQ,19.9f, 10.1f, true, 0.85f, 0.7f);
        addP(SP_LANTERN, 19.9f, 9.85f, false, 0.3f, 0.3f);
    } else if (b.kind == 7) {
        // ============================================================
        // TEMPLE / CHURCH — Grand T-Shaped Cathedral with Stepped Marble Apse
        // (inspired by Lufia II Elcid Church B!)
        // ============================================================
        initGrid(21, 15, WS_CREAM_BRICK, FS_WARM_STONE, FS_MARBLE, true);
        room.kind = ROOM_TEMPLE;
        room.title = v.startVillage ? "Elmswick Sanctuary" : (vname + " Sanctuary");
        g.roomNpcSprite = NS_PRIEST;
        g.roomNpcFace = FACE_ELDER;
        g.roomNpcName = v.startVillage ? "Brother Osric" : "Sanctuary Keeper";
        if (v.name == "Aurenhold") { room.title = "Temple of Aurel"; g.roomNpcName = "Mother Sella"; }
        else if (v.name == "Gullhaven") { room.title = "Shrine of Mora"; g.roomNpcName = "Mora Priest"; }
        else if (v.name == "Duskmere") { room.title = "Temple of Mora (marsh rite)"; g.roomNpcName = "Mora Marsh-Priest"; }
        else if (v.name == "Alderhelm") { room.title = "Sanctum of Solvar"; g.roomNpcName = "High Matron Elira"; }
        else if (v.name == "Stormhaven") { room.title = "Shrine of Thalor"; g.roomNpcName = "Thalor Priest"; }
        else if (v.name == "Mirrormere" || v.name == "The Lamp Shore") { room.title = "Shrine of Mira"; g.roomNpcName = "Maren the Lampwright"; }
        else if (v.name == "Ravensbridge") { room.title = "Hearth of Hesta"; g.roomNpcName = "Hearthkeeper Bess"; }
        else if (v.name == "Barrowgate") { room.title = "Shrine of Mira (road-weary)"; g.roomNpcName = "Gate Shrine Keeper"; }
        else if (v.name == "Ironhold" || v.name == "Highcrag") { room.title = "Shrine of Varr the Anvil"; g.roomNpcName = "Varr Shrine Keeper"; }

        // Narrow raised marble chancel apse in the north
        planFillFloor(sPlan, 5, 3, 15, 5, IC_FLOOR_ALT);
        // Wide pillared cathedral nave
        planFillFloor(sPlan, 2, 6, 18, 11, IC_FLOOR);
        // Protruding south narthex vestibule
        planFillFloor(sPlan, 9, 12, 11, 13, IC_FLOOR);
        planFillFloor(sPlan, 9, 13, 11, 13, IC_EXIT);
        planBakeWalls(sPlan);

        room.exitX = 10.5f; room.exitY = 13.1f;
        room.npcX = 10.5f;  room.npcY = 4.6f;

        // Grand continuous gold-trimmed crimson cathedral aisle runner + sanctuary carpet!
        sPlan.rugs.push_back({ 8, 3, 12, 5, true });
        sPlan.rugs.push_back({ 9, 6, 11, 13, true });
        sPlan.stairs.push_back({ 9, 6, 3 });

        // THREE radiant stained-glass cathedral windows + velvet altar drapes!
        addWall(24, 4, 1, 1, 7.0f, 1.15f, false, false, true);
        addWall(24, 4, 1, 1, 10.0f, 1.05f, false, false, true);
        addWall(24, 4, 1, 1, 13.0f, 1.15f, false, false, true);
        addWall(22, 4, 2, 2, 5.0f, 1.0f);                      // tall crimson drapes flanking apse
        addWall(22, 4, 2, 2, 14.0f, 1.0f);
        addWall(24, 4, 1, 1, 3.0f, 4.15f, false, false, true); // side chapel stained glass
        addWall(24, 4, 1, 1, 17.0f, 4.15f, false, false, true);
        addWall(24, 0, 1, 1, 8.6f, 1.3f, false, true, false);
        addWall(24, 0, 1, 1, 11.4f, 1.3f, false, true, false);

        // Goddess statue, white linen altar, open scripture & twin golden candelabras
        addP(SP_GODDESS,     10.5f, 3.5f, true, 0.9f, 0.8f);
        addP(SP_WHITE_TBL_3, 10.5f, 5.45f, true, 2.8f, 0.72f);
        addP(SP_OPEN_BOOK,   10.5f, 5.2f, false, 0.3f, 0.3f);
        addP(SP_CANDLE,      9.35f, 5.2f, false, 0.3f, 0.3f);
        addP(SP_CANDLE,      11.65f, 5.2f, false, 0.3f, 0.3f);
        addP(SP_PLANT_FLOWER, 6.4f, 3.8f, false, 0.6f, 0.6f);
        addP(SP_PLANT_FLOWER, 14.6f, 3.8f, false, 0.6f, 0.6f);
        addP(SP_PILLAR,       5.5f, 5.5f, true, 0.8f, 0.7f);
        addP(SP_PILLAR,       15.5f, 5.5f, true, 0.8f, 0.7f);

        // Wooden choir pews flanking the crimson aisle + nave columns
        for (int row = 0; row < 2; ++row) {
            float py = 8.0f + row * 2.1f;
            addP(SP_PEW_H, 5.4f, py, true, 2.8f, 0.68f);
            addP(SP_PEW_H, 15.6f, py, true, 2.8f, 0.68f);
        }
        addP(SP_PILLAR, 2.7f, 7.2f, true, 0.8f, 0.7f);
        addP(SP_PILLAR, 18.3f, 7.2f, true, 0.8f, 0.7f);
        addP(SP_PILLAR, 2.7f, 10.8f, true, 0.8f, 0.7f);
        addP(SP_PILLAR, 18.3f, 10.8f, true, 0.8f, 0.7f);
        addP(SP_BOOKSHELF_SM, 3.5f, 6.2f, true, 0.9f, 0.75f);
        addP(SP_PIANO,        16.8f, 6.3f, true, 2.2f, 0.75f); // chapel organ!
    } else if (b.kind == 9) {
        // ============================================================
        // CASTLE / ROYAL KEEP — 6-Room Interconnected Parcelyte Suite
        // Tight SNES scale (33x27) inspired by Lufia II Parcelyte Castle:
        //   F: North Summit Royal Throne Hall (raised dais + crimson carpet)
        //   C: NW Royal Library & Study       E: NE Royal Sleeping Chambers
        //   B: Central Colonnaded Gallery
        //   G: SW Armoury & Treasure Vault    D: SE Banquet & Council Hall
        //   A: South Gatehouse Entry Vestibule
        // ============================================================
        initGrid(33, 27, WS_KEEP_STONE, FS_MARBLE, FS_SLATE, true);
        room.kind = ROOM_HOUSE;
        bool isElmswickKeep = (vname == "Elmswick");
        room.title = isElmswickKeep ? "Elmswick Royal Keep" : (vname + " Keep — Royal Suite");
        g.roomNpcSprite = NS_ELDER;
        g.roomNpcFace = FACE_ELDER;
        g.roomNpcName = isElmswickKeep ? "King Aldric" : "Castellan Aldous";

        // F: North Summit Royal Throne Hall + raised dais (y=3..10, x=11..21)
        planFillFloor(sPlan, 13, 3, 19, 5, IC_FLOOR);
        planFillFloor(sPlan, 11, 6, 21, 10, IC_FLOOR);
        planFillFloor(sPlan, 11, 6, 12, 10, IC_FLOOR_ALT);
        planFillFloor(sPlan, 20, 6, 21, 10, IC_FLOOR_ALT);

        // C: NW Royal Library & Archive (x=2..8, y=5..10) + east archway to Throne Hall
        planFillFloor(sPlan, 2, 5, 8, 10, IC_FLOOR_ALT);
        planFillFloor(sPlan, 9, 8, 10, 9, IC_FLOOR);

        // E: NE Royal Sleeping Chambers (x=24..30, y=5..10) + west archway to Throne Hall
        planFillFloor(sPlan, 24, 5, 30, 10, IC_FLOOR_ALT);
        planFillFloor(sPlan, 22, 8, 23, 9, IC_FLOOR);

        // Central grand stair corridor (F <-> B) + twin outer wing stair corridors (C <-> G, E <-> D)
        planFillFloor(sPlan, 15, 11, 17, 14, IC_FLOOR);
        planFillFloor(sPlan, 5, 11, 6, 14, IC_FLOOR);
        planFillFloor(sPlan, 26, 11, 27, 14, IC_FLOOR);

        // B: Central Colonnaded Gallery (x=10..22, y=15..19)
        planFillFloor(sPlan, 10, 15, 22, 19, IC_FLOOR);

        // G: SW Armoury & Treasure Vault (x=2..7, y=15..19) + archway to Gallery
        planFillFloor(sPlan, 2, 15, 7, 19, IC_FLOOR_ALT);
        planFillFloor(sPlan, 8, 17, 9, 18, IC_FLOOR);

        // D: SE Royal Banquet & Council Hall (x=25..30, y=15..19) + archway to Gallery
        planFillFloor(sPlan, 25, 15, 30, 19, IC_FLOOR_ALT);
        planFillFloor(sPlan, 23, 17, 24, 18, IC_FLOOR);

        // A: South Gatehouse Entry Vestibule (x=13..19, y=23..25) + stair hall to Gallery
        planFillFloor(sPlan, 15, 20, 17, 22, IC_FLOOR);
        planFillFloor(sPlan, 13, 23, 19, 25, IC_FLOOR);
        planFillFloor(sPlan, 15, 25, 17, 25, IC_EXIT);

        planBakeWalls(sPlan);

        room.exitX = 16.5f; room.exitY = 24.9f;
        room.npcX = 16.5f;  room.npcY = 5.1f;

        // Grand imperial crimson carpet runner leading from South Gate right up to the Golden Throne!
        sPlan.rugs.push_back({ 14, 3, 18, 5, true });
        sPlan.rugs.push_back({ 15, 6, 17, 25, true });
        sPlan.rugs.push_back({ 25, 6, 29, 9, true });  // Royal bedroom plush crimson rug
        sPlan.rugs.push_back({ 3,  6, 7,  9, false }); // Library woven study rug
        sPlan.stairs.push_back({ 15, 6, 3 });
        sPlan.stairs.push_back({ 15, 13, 3 });
        sPlan.stairs.push_back({ 15, 21, 3 });
        sPlan.stairs.push_back({ 5, 13, 2 });
        sPlan.stairs.push_back({ 26, 13, 2 });

        // Wall decals: stained glass rose windows, crimson banners & blazing sconces across all rooms
        addWall(24, 4, 1, 1, 16.0f, 1.05f, false, false, true);
        addWall(22, 4, 2, 2, 13.1f, 1.0f);
        addWall(22, 4, 2, 2, 17.9f, 1.0f);
        addWall(24, 0, 1, 1, 14.3f, 1.3f, false, true, false);
        addWall(24, 0, 1, 1, 17.7f, 1.3f, false, true, false);
        addWall(24, 4, 1, 1, 5.0f,  3.1f, false, false, true);
        addWall(24, 4, 1, 1, 27.0f, 3.1f, false, false, true);
        addWall(24, 0, 1, 1, 11.4f, 13.3f, false, true, false);
        addWall(24, 0, 1, 1, 20.6f, 13.3f, false, true, false);
        addWall(24, 0, 1, 1, 3.4f,  13.3f, false, true, false);
        addWall(24, 0, 1, 1, 28.6f, 13.3f, false, true, false);
        addWall(24, 0, 1, 1, 13.5f, 21.3f, false, true, false);
        addWall(24, 0, 1, 1, 18.5f, 21.3f, false, true, false);

        // --- F: Royal Throne Hall ---
        addP(SP_THRONE,       16.5f, 3.8f, true, 2.4f, 0.9f);
        addP(SP_VELVET_CHAIR, 14.1f, 4.0f, true, 0.85f, 0.8f);
        addP(SP_VELVET_CHAIR, 18.9f, 4.0f, true, 0.85f, 0.8f);
        addP(SP_GODDESS,      11.8f, 6.4f, true, 0.9f, 0.8f);
        addP(SP_GODDESS,      21.2f, 6.4f, true, 0.9f, 0.8f);
        addP(SP_PILLAR,       13.5f, 7.6f, true, 0.8f, 0.7f);
        addP(SP_PILLAR,       19.5f, 7.6f, true, 0.8f, 0.7f);
        addP(SP_ARMOR_STATUE, 13.5f, 10.1f, true, 0.8f, 0.7f);
        addP(SP_ARMOR_STATUE, 19.5f, 10.1f, true, 0.8f, 0.7f);

        // --- C: NW Royal Library & Archive ---
        addP(SP_BOOKSHELF_TALL, 3.6f, 5.1f, true, 2.4f, 0.6f);
        addP(SP_BOOKSHELF_TALL, 7.2f, 5.1f, true, 2.4f, 0.6f);
        addP(SP_TABLE_ROUND,    5.5f, 7.8f, true, 1.0f, 0.85f);
        addP(SP_CRYSTAL_BALL,   5.5f, 7.3f, false, 0.5f, 0.5f);
        addP(SP_VELVET_CHAIR,   4.1f, 7.8f, true, 0.8f, 0.7f);
        addP(SP_PLANT_PALM,     2.6f, 9.8f, true, 0.7f, 0.6f);
        addP(SP_BOOKSHELF_SM,   7.8f, 9.9f, true, 0.9f, 0.6f);

        // --- E: NE Royal Sleeping Chambers ---
        addP(SP_BED_V,      25.3f, 6.2f, true, 0.95f, 1.5f);
        addP(SP_BED_V,      29.2f, 6.2f, true, 0.95f, 1.5f);
        addP(SP_TABLE_SQ,   27.3f, 5.7f, true, 0.85f, 0.7f);
        addP(SP_CANDLE,     27.3f, 5.2f, false, 0.4f, 0.4f);
        addP(SP_WARDROBE,   24.5f, 9.6f, true, 0.9f, 0.7f);
        addP(SP_CLOCK,      30.2f, 5.5f, true, 0.8f, 0.7f);
        addP(SP_PIANO,      28.8f, 9.8f, true, 2.1f, 0.75f);

        // --- B: Central Colonnaded Gallery ---
        addP(SP_PILLAR,       12.2f, 16.0f, true, 0.8f, 0.7f);
        addP(SP_PILLAR,       20.8f, 16.0f, true, 0.8f, 0.7f);
        addP(SP_PILLAR,       12.2f, 18.8f, true, 0.8f, 0.7f);
        addP(SP_PILLAR,       20.8f, 18.8f, true, 0.8f, 0.7f);
        addP(SP_ARMOR_STATUE, 14.0f, 15.6f, true, 0.8f, 0.7f);
        addP(SP_ARMOR_STATUE, 19.0f, 15.6f, true, 0.8f, 0.7f);
        addP(SP_PLANT_PALM,   10.7f, 15.6f, true, 0.7f, 0.6f);
        addP(SP_PLANT_PALM,   22.3f, 15.6f, true, 0.7f, 0.6f);

        // --- G: SW Armoury & Treasure Vault ---
        addP(SP_ARMOR_STATUE, 2.8f, 15.6f, true, 0.8f, 0.7f);
        addP(SP_ARMOR_STATUE, 4.1f, 15.6f, true, 0.8f, 0.7f);
        addP(SP_CABINET,      7.1f, 15.4f, true, 0.9f, 0.7f);
        addP(SP_CRATE,        2.7f, 18.8f, true, 0.8f, 0.7f);
        addP(SP_CRATE,        3.8f, 19.0f, true, 0.8f, 0.7f);
        addP(SP_BARREL,       2.7f, 17.6f, true, 0.8f, 0.7f);
        addP(SP_TABLE_SQ,     5.5f, 18.6f, true, 0.85f, 0.7f);
        addP(SP_OPEN_BOOK,    5.5f, 18.1f, false, 0.4f, 0.4f);

        // --- D: SE Royal Banquet & Council Hall ---
        addP(SP_TABLE_LONG_H, 27.6f, 17.4f, true, 2.8f, 0.85f);
        addP(SP_ROAST,        27.6f, 16.9f, false, 0.5f, 0.4f);
        addP(SP_WINE,         26.6f, 16.9f, false, 0.4f, 0.4f);
        addP(SP_PLATES,       28.6f, 16.9f, false, 0.4f, 0.4f);
        addP(SP_CHAIR_S,      26.8f, 16.4f, false, 0.6f, 0.5f);
        addP(SP_CHAIR_S,      28.4f, 16.4f, false, 0.6f, 0.5f);
        addP(SP_CHAIR_N,      26.8f, 18.4f, false, 0.6f, 0.5f);
        addP(SP_CHAIR_N,      28.4f, 18.4f, false, 0.6f, 0.5f);
        addP(SP_BARREL,       30.1f, 15.8f, true, 0.8f, 0.7f);
        addP(SP_PLANT_PALM,   30.1f, 19.0f, true, 0.7f, 0.6f);

        // --- A: South Gatehouse Entry Vestibule ---
        addP(SP_ARMOR_STATUE, 13.7f, 23.6f, true, 0.8f, 0.7f);
        addP(SP_ARMOR_STATUE, 19.3f, 23.6f, true, 0.8f, 0.7f);
        addP(SP_PLANT_PALM,   13.7f, 25.0f, true, 0.7f, 0.6f);
        addP(SP_PLANT_PALM,   19.3f, 25.0f, true, 0.7f, 0.6f);
    } else if (b.kind == 8) {
        // ============================================================
        // MANOR / ELDER'S HALL — Grand Library & Council Study
        // ============================================================
        initGrid(21, 14, WS_PURPLE_STONE, FS_WOOD_PANEL, FS_PARQUET, true);
        room.kind = ROOM_HOUSE;
        room.title = v.startVillage ? "Paddock Control" : (vname + " Manor");
        g.roomNpcSprite = NS_ELDER;
        g.roomNpcFace = FACE_ELDER;
        g.roomNpcName = v.startVillage ? "Chief Rowan" : "Town Elder";

        planFillFloor(sPlan, 2, 4, 18, 10, IC_FLOOR);
        planFillFloor(sPlan, 6, 3, 14, 4, IC_FLOOR_ALT); // north study bay
        planFillFloor(sPlan, 9, 11, 11, 12, IC_FLOOR);
        planFillFloor(sPlan, 9, 12, 11, 12, IC_EXIT);
        planBakeWalls(sPlan);

        room.exitX = 10.5f; room.exitY = 12.1f;
        room.npcX = 10.5f;  room.npcY = 4.9f;

        // Regal carpets: grand crimson council carpet + west reading teal rug
        sPlan.rugs.push_back({ 8, 5, 12, 10, true });
        sPlan.rugs.push_back({ 3, 7, 6, 9, false });
        sPlan.rugs.push_back({ 14, 7, 17, 9, false });
        sPlan.rugs.push_back({ 9, 11, 11, 12, true });

        // Floor-to-ceiling library shelves, red curtains, wide painting, clock & fireplace!
        addWall(24, 3, 2, 1, 9.5f, 1.1f);                      // grand landscape painting
        addWall(22, 4, 2, 2, 16.5f, 2.0f);                     // tall velvet drapes
        addWall(24, 1, 1, 1, 4.0f, 2.2f, false, false, true);  // study window
        addWall(24, 0, 1, 1, 7.6f, 1.3f, false, true, false);
        addWall(24, 0, 1, 1, 12.4f, 1.3f, false, true, false);

        addP(SP_BOOKSHELF_TALL, 7.5f, 3.8f, true, 2.7f, 0.7f);
        addP(SP_BOOKSHELF_TALL, 13.5f, 3.8f, true, 2.7f, 0.7f);
        addP(SP_FIREPLACE,      3.6f, 4.1f, true, 2.8f, 0.8f);
        addP(SP_CLOCK,          15.5f, 4.2f, true, 0.85f, 0.75f);
        addP(SP_VELVET_CHAIR,   10.5f, 3.9f, true, 0.85f, 0.75f);

        // Council desk with open chronicle & glowing brass candlesticks
        addP(SP_TABLE_LONG_H, 10.5f, 6.2f, true, 2.8f, 0.8f);
        addP(SP_OPEN_BOOK,    10.5f, 5.95f, false, 0.3f, 0.3f);
        addP(SP_CANDLE,        9.4f, 5.95f, false, 0.3f, 0.3f);
        addP(SP_CANDLE,       11.6f, 5.95f, false, 0.3f, 0.3f);

        // West parlor (round tea table + chairs) & East music parlor (grand piano + palm)
        addP(SP_TABLE_ROUND, 4.8f, 8.2f, true, 0.9f, 0.8f);
        addP(SP_VASE,        4.8f, 7.95f, false, 0.3f, 0.3f);
        addP(SP_CHAIR_E,     3.7f, 8.2f, false, 0.6f, 0.6f);
        addP(SP_CHAIR_W,     5.9f, 8.2f, false, 0.6f, 0.6f);
        addP(SP_PIANO,      16.2f, 7.9f, true, 2.4f, 0.85f);
        addP(SP_STOOL,      16.2f, 8.9f, false, 0.6f, 0.5f);
        addP(SP_PLANT_PALM,  2.6f, 10.0f, true, 0.7f, 0.6f);
        addP(SP_PLANT_PALM, 18.2f, 10.0f, true, 0.7f, 0.6f);
    } else if (b.kind == 10) {
        // ============================================================
        // SMITHY / FORGE — Charcoal Stone Workshop with Blazing Molten Hearth
        // ============================================================
        initGrid(19, 13, WS_DARK_STONE, FS_SLATE, FS_COBBLE, true);
        room.kind = ROOM_FORGE;
        room.title = v.startVillage ? "Bram's Works Garage" : (vname + " Smithy");
        g.roomNpcSprite = NS_SMITH;
        g.roomNpcFace = FACE_SMITH;
        g.roomNpcName = v.startVillage ? "Bram the Mechanic" : "Master Smith";
        if (v.name == "Aurenhold") { room.title = "Dawnbrand Smithy"; g.roomNpcName = "Master Khaz"; }
        else if (v.name == "Stonebridge") { room.title = "Ironvein Steelworks"; g.roomNpcName = "Master Tolka Ironvein"; }
        else if (v.name == "Ironhold") { room.title = "The Deep Anvil"; g.roomNpcName = "Dorn, Keeper of the Deep Anvil"; }
        else if (v.name == "Emberwatch") { room.title = "Marcher Ash-Steel Forge"; g.roomNpcName = "Garrison Smith"; }
        else if (v.name == "Highcrag") { room.title = "Weighhouse Forge"; g.roomNpcName = "Weighhouse Smith"; }

        // Main anvil workshop + recessed north hearth bay + east quench nook
        planFillFloor(sPlan, 2, 4, 16, 9, IC_FLOOR);
        planFillFloor(sPlan, 6, 3, 12, 4, IC_FLOOR_ALT);
        planFillFloor(sPlan, 8, 10, 10, 11, IC_FLOOR);
        planFillFloor(sPlan, 8, 11, 10, 11, IC_EXIT);
        planBakeWalls(sPlan);

        room.exitX = 9.5f; room.exitY = 11.1f;
        room.npcX = 11.2f; room.npcY = 5.2f;

        // Warm doormat only — stone floor shows soot, coals & sparks!
        sPlan.rugs.push_back({ 8, 10, 10, 11, true });

        // Mounted weapons, torches & dark shuttered vents
        addWall(24, 0, 1, 1, 3.0f, 2.2f, false, true, false);
        addWall(20, 8, 1, 1, 4.3f, 2.3f); // sword rack
        addWall(21, 8, 1, 1, 13.4f, 2.3f); // warhammer
        addWall(22, 8, 1, 1, 14.6f, 2.3f); // shield
        addWall(24, 0, 1, 1, 15.6f, 2.2f, false, true, false);

        // Blazing stone hearth + iron quench barrel & stove + anvil!
        addP(SP_FIREPLACE,  8.6f, 3.9f, true, 2.8f, 0.85f);
        addP(SP_BARREL,     6.5f, 4.1f, true, 0.8f, 0.7f);
        addP(SP_STOVE,     12.2f, 3.6f, true, 0.9f, 0.75f);
        addP(SP_ANVIL_ASSET, 6.2f, 6.2f, true, 1.1f, 0.8f);
        addP(SP_BUCKET,      4.7f, 6.2f, true, 0.8f, 0.7f); // quench tub

        // Trade counter & weapon workbenches
        addP(SP_COUNTER_3,  11.6f, 6.5f, true, 2.8f, 0.8f);
        addP(SP_SWORD,      10.8f, 6.25f, false, 0.3f, 0.3f);
        addP(SP_HELM,       12.3f, 6.25f, false, 0.3f, 0.3f);

        addP(SP_TABLE_LONG_V, 2.7f, 6.8f, true, 0.9f, 2.6f);
        addP(SP_HAMMER,       2.7f, 6.1f, false, 0.3f, 0.3f);
        addP(SP_LANTERN,      2.7f, 7.2f, false, 0.3f, 0.3f);

        addP(SP_ARMOR_STATUE, 15.8f, 4.8f, true, 0.85f, 0.8f);
        addP(SP_ARMOR_BLUE,   15.8f, 6.6f, true, 0.85f, 0.8f);
        addP(SP_BARREL,        3.0f, 9.1f, true, 0.8f, 0.7f);
        addP(SP_CRATE,         4.1f, 9.1f, true, 0.8f, 0.7f);
        addP(SP_CRATE,        15.2f, 9.1f, true, 0.8f, 0.7f);
        addP(SP_BARREL,       14.1f, 9.1f, true, 0.8f, 0.7f);
        addP(SP_LANTERN,       7.5f, 9.1f, false, 0.4f, 0.4f);
        addP(SP_LANTERN,      11.5f, 9.1f, false, 0.4f, 0.4f);
    } else {
        // ============================================================
        // COTTAGES — 5 Completely Distinct SNES Homes!
        // ============================================================
        room.kind = ROOM_HOUSE;
        int variant = std::abs(b.kind + (int)(b.tx * 3 + b.ty * 5)) % 5;
        static const char* kTitles[5] = {
            "Hearthside Cottage", "Baker's Cottage", "Scholar's Study",
            "Herbalist's Home",   "Timber Cabin"
        };
        static const char* kNames[5] = {
            "Townsfolk", "Hanna the Baker", "Sage Corwin", "Lyra the Herbalist", "Forester Bram"
        };
        room.title = kTitles[variant];
        static const int kNpcSprites[5] = { NS_VILLAGER0, NS_VILLAGER1, NS_ELDER, NS_VILLAGER2, NS_VILLAGER3 };
        static const int kNpcFaces[5]   = { FACE_VILLAGER0, FACE_VILLAGER1, FACE_MAGE, FACE_VILLAGER2, FACE_VILLAGER3 };
        g.roomNpcSprite = kNpcSprites[variant];
        g.roomNpcFace = kNpcFaces[variant];
        g.roomNpcName = kNames[variant];

        if (variant == 0) {
            // Variant 0: Classic Lufia II Fireplace Hearth Home (06_interior_house_fireplace.png!)
            initGrid(17, 13, WS_PLASTER, FS_PLANK, FS_WOOD_PANEL, false);
            planFillFloor(sPlan, 2, 4, 14, 9, IC_FLOOR);
            planCarveVoid(sPlan, 2, 4, 3, 4); // cozy stepped upper-left corner!
            planFillFloor(sPlan, 7, 10, 9, 11, IC_FLOOR);
            planFillFloor(sPlan, 7, 11, 9, 11, IC_EXIT);
            planBakeWalls(sPlan);
            room.exitX = 8.5f; room.exitY = 11.1f;
            room.npcX = 9.8f;  room.npcY = 5.4f;

            sPlan.rugs.push_back({ 6, 5, 11, 8, true });
            sPlan.rugs.push_back({ 7, 10, 9, 11, true });

            addWall(24, 1, 1, 1, 9.0f, 2.2f, false, false, true);
            addWall(24, 2, 1, 1, 11.0f, 2.2f);
            addWall(25, 1, 1, 1, 13.0f, 2.2f);

            addP(SP_FIREPLACE, 6.2f, 4.0f, true, 2.8f, 0.85f);
            addP(SP_BOOKSHELF_SM, 2.6f, 5.2f, true, 0.9f, 0.8f);
            addP(SP_BED_V,       13.6f, 4.9f, true, 0.9f, 1.4f);
            addP(SP_WARDROBE,    12.3f, 4.1f, true, 0.9f, 0.8f);
            addP(SP_TABLE_ROUND,  4.8f, 7.6f, true, 0.9f, 0.8f);
            addP(SP_VASE,         4.8f, 7.35f, false, 0.3f, 0.3f);
            addP(SP_CHAIR_E,      3.7f, 7.6f, false, 0.5f, 0.5f);
            addP(SP_CHAIR_W,      5.9f, 7.6f, false, 0.5f, 0.5f);
            addP(SP_POT,          2.6f, 9.1f, true, 0.7f, 0.6f);
            addP(SP_PLANT_FLOWER,13.8f, 9.1f, false, 0.6f, 0.6f);
        } else if (variant == 1) {
            // Variant 1: Baker's Kitchen & Dining Cottage
            initGrid(18, 13, WS_CREAM_BRICK, FS_PARQUET, FS_WARM_STONE, false);
            planFillFloor(sPlan, 2, 4, 8, 9, IC_FLOOR_ALT); // tiled kitchen west
            planFillFloor(sPlan, 9, 4, 15, 9, IC_FLOOR);    // warm dining east
            planFillFloor(sPlan, 10, 10, 12, 11, IC_FLOOR);
            planFillFloor(sPlan, 10, 11, 12, 11, IC_EXIT);
            planBakeWalls(sPlan);
            room.exitX = 11.5f; room.exitY = 11.1f;
            room.npcX = 6.2f;   room.npcY = 5.4f;

            sPlan.rugs.push_back({ 10, 5, 14, 8, false });
            sPlan.rugs.push_back({ 10, 10, 12, 11, true });

            addWall(24, 1, 1, 1, 5.0f, 2.2f, false, false, true);
            addWall(25, 0, 1, 1, 7.0f, 2.2f);
            addWall(24, 3, 2, 1, 11.0f, 2.1f);
            addWall(24, 1, 1, 1, 14.0f, 2.2f, false, false, true);

            addP(SP_STOVE,        2.8f, 4.1f, true, 0.9f, 0.8f);
            addP(SP_STOVE,        3.9f, 4.1f, true, 0.9f, 0.8f);
            addP(SP_CABINET,      8.1f, 4.1f, true, 0.9f, 0.8f);
            addP(SP_TABLE_LONG_H, 12.2f, 6.8f, true, 2.8f, 0.8f);
            addP(SP_ROAST,        11.3f, 6.55f, false, 0.3f, 0.3f);
            addP(SP_SALAD,        12.3f, 6.55f, false, 0.3f, 0.3f);
            addP(SP_WINE,         13.2f, 6.55f, false, 0.3f, 0.3f);
            addP(SP_CHAIR_S,      11.4f, 5.8f, false, 0.5f, 0.5f);
            addP(SP_CHAIR_S,      13.0f, 5.8f, false, 0.5f, 0.5f);
            addP(SP_CHAIR_N,      11.4f, 7.7f, false, 0.5f, 0.5f);
            addP(SP_CHAIR_N,      13.0f, 7.7f, false, 0.5f, 0.5f);
            addP(SP_BARREL,       2.6f, 8.9f, true, 0.8f, 0.7f);
            addP(SP_POT,          3.6f, 8.9f, true, 0.8f, 0.7f);
            addP(SP_BED_H,        6.2f, 8.9f, true, 1.8f, 0.85f);
            addP(SP_PLANT_FLOWER,14.8f, 4.8f, false, 0.6f, 0.6f);
        } else if (variant == 2) {
            // Variant 2: Scholar & Cartographer's Arcane Study
            initGrid(18, 13, WS_PURPLE_STONE, FS_WOOD_PANEL, FS_SLATE, true);
            planFillFloor(sPlan, 2, 4, 15, 9, IC_FLOOR);
            planFillFloor(sPlan, 7, 10, 9, 11, IC_FLOOR);
            planFillFloor(sPlan, 7, 11, 9, 11, IC_EXIT);
            planBakeWalls(sPlan);
            room.exitX = 8.5f; room.exitY = 11.1f;
            room.npcX = 8.8f;  room.npcY = 5.2f;

            sPlan.hasArcaneCircle = true;
            sPlan.arcaneX = 11.8f; sPlan.arcaneY = 6.2f;
            sPlan.rugs.push_back({ 3, 6, 7, 8, true });
            sPlan.rugs.push_back({ 7, 10, 9, 11, true });

            addWall(24, 0, 1, 1, 6.2f, 2.2f, false, true, false);
            addWall(24, 4, 1, 1, 8.5f, 2.2f, false, false, true);
            addWall(24, 0, 1, 1, 10.8f, 2.2f, false, true, false);

            addP(SP_BOOKSHELF_TALL, 3.8f, 4.0f, true, 2.7f, 0.75f);
            addP(SP_BOOKSHELF_TALL, 13.8f, 4.0f, true, 2.7f, 0.75f);
            addP(SP_CLOCK,          7.2f, 4.1f, true, 0.85f, 0.75f);
            addP(SP_CRYSTAL_BALL,  13.2f, 7.6f, true, 0.85f, 0.75f);
            addP(SP_TABLE_LONG_H,   5.2f, 7.1f, true, 2.8f, 0.8f);
            addP(SP_OPEN_BOOK,      4.5f, 6.85f, false, 0.3f, 0.3f);
            addP(SP_SCROLLS,        5.5f, 6.85f, false, 0.3f, 0.3f);
            addP(SP_CANDLE,         6.3f, 6.85f, false, 0.3f, 0.3f);
            addP(SP_CHAIR_N,        5.2f, 8.0f, false, 0.5f, 0.5f);
            addP(SP_BED_V,          2.6f, 8.2f, true, 0.9f, 1.3f);
            addP(SP_PLANT_PALM,    15.0f, 9.1f, true, 0.7f, 0.6f);
        } else if (variant == 3) {
            // Variant 3: Herbalist & Musician's Sunlit Cottage
            initGrid(18, 13, WS_PLASTER, FS_PLANK, FS_PARQUET, false);
            planFillFloor(sPlan, 2, 4, 15, 9, IC_FLOOR);
            planCarveVoid(sPlan, 13, 8, 15, 9); // charming notched south-east patio corner
            planFillFloor(sPlan, 6, 10, 8, 11, IC_FLOOR);
            planFillFloor(sPlan, 6, 11, 8, 11, IC_EXIT);
            planBakeWalls(sPlan);
            room.exitX = 7.5f; room.exitY = 11.1f;
            room.npcX = 8.4f;  room.npcY = 5.3f;

            sPlan.rugs.push_back({ 4, 5, 11, 8, false });
            sPlan.rugs.push_back({ 6, 10, 8, 11, true });

            addWall(24, 1, 1, 1, 3.0f, 2.2f, false, false, true);
            addWall(25, 0, 1, 1, 5.2f, 2.2f);
            addWall(26, 2, 1, 1, 11.0f, 2.2f);
            addWall(24, 1, 1, 1, 14.0f, 2.2f, false, false, true);

            addP(SP_PIANO,         8.2f, 4.1f, true, 2.5f, 0.8f);
            addP(SP_STOOL,         8.2f, 5.0f, false, 0.5f, 0.4f);
            addP(SP_VANITY,       12.4f, 4.1f, true, 0.9f, 0.8f);
            addP(SP_BED_H,        14.1f, 5.4f, true, 1.8f, 0.85f);
            addP(SP_PLANT_PALM,    2.6f, 4.6f, true, 0.7f, 0.6f);
            addP(SP_PLANT_FLOWER,  3.6f, 4.4f, false, 0.6f, 0.5f);
            addP(SP_PLANT_FLOWER,  2.6f, 8.9f, false, 0.6f, 0.5f);
            addP(SP_PLANT_FLOWER, 11.8f, 8.9f, false, 0.6f, 0.5f);
            addP(SP_TABLE_ROUND,   4.8f, 7.2f, true, 0.9f, 0.8f);
            addP(SP_POTIONS,       4.8f, 6.95f, false, 0.3f, 0.3f);
            addP(SP_CHAIR_E,       3.7f, 7.2f, false, 0.5f, 0.5f);
            addP(SP_CABINET,       5.2f, 4.1f, true, 0.9f, 0.8f);
        } else {
            // Variant 4: Twin-Room Partitioned Timber Cabin
            initGrid(20, 13, WS_MOSS_STONE, FS_PLANK, FS_WOOD_PANEL, true);
            planFillFloor(sPlan, 2, 4, 8, 9, IC_FLOOR_ALT);  // west bedroom
            planFillFloor(sPlan, 10, 4, 17, 9, IC_FLOOR);    // east living room
            planFillFloor(sPlan, 9, 7, 9, 8, IC_FLOOR);      // interior doorway
            planFillFloor(sPlan, 12, 10, 14, 11, IC_FLOOR);
            planFillFloor(sPlan, 12, 11, 14, 11, IC_EXIT);
            planBakeWalls(sPlan);
            room.exitX = 13.5f; room.exitY = 11.1f;
            room.npcX = 15.6f;  room.npcY = 5.4f;

            sPlan.rugs.push_back({ 4, 5, 7, 8, false });
            sPlan.rugs.push_back({ 11, 6, 16, 8, true });
            sPlan.rugs.push_back({ 12, 10, 14, 11, true });

            addWall(25, 1, 1, 1, 4.0f, 2.2f);
            addWall(25, 2, 1, 1, 6.2f, 2.2f);
            addWall(24, 1, 1, 1, 11.0f, 2.2f, false, false, true);
            addWall(24, 0, 1, 1, 16.0f, 2.2f, false, true, false);

            // West sleeping quarters
            addP(SP_BED_V,      2.7f, 4.9f, true, 0.9f, 1.4f);
            addP(SP_BED_V,      2.7f, 8.7f, true, 0.9f, 1.4f);
            addP(SP_WARDROBE,   7.8f, 4.1f, true, 0.9f, 0.8f);
            addP(SP_TABLE_SQ,   5.2f, 6.2f, true, 0.85f, 0.7f);
            addP(SP_LANTERN,    5.2f, 5.95f, false, 0.3f, 0.3f);

            // East hearth & dining room
            addP(SP_FIREPLACE, 13.5f, 4.0f, true, 2.8f, 0.85f);
            addP(SP_TABLE_ROUND,14.8f, 7.6f, true, 0.9f, 0.8f);
            addP(SP_PLATES,     14.8f, 7.35f, false, 0.3f, 0.3f);
            addP(SP_CHAIR_E,    13.7f, 7.6f, false, 0.5f, 0.5f);
            addP(SP_CHAIR_W,    15.9f, 7.6f, false, 0.5f, 0.5f);
            addP(SP_BARREL,     10.6f, 4.4f, true, 0.8f, 0.7f);
            addP(SP_CRATE,      10.6f, 9.1f, true, 0.8f, 0.7f);
            addP(SP_PLANT_FLOWER,16.8f, 9.1f, false, 0.6f, 0.5f);
        }
    }
}

int roomPropNear(const Room& room, float x, float y, float r) {
    float bestD = r * r;
    int best = -1;
    for (int i = 0; i < (int)room.props.size(); i++) {
        float dx = room.props[i].x - x, dy = room.props[i].y - y;
        float d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

bool roomBlocked(const Room& room, float x, float y, float r) {
    // Check 4 corners of collision circle against non-rectangular floor grid!
    if (sPlan.w == room.w && sPlan.h == room.h && !sPlan.cells.empty()) {
        const float ox[4] = { -r, r, -r, r };
        const float oy[4] = { -r * 0.75f, -r * 0.75f, r * 0.75f, r * 0.75f };
        for (int i = 0; i < 4; ++i) {
            int tx = (int)floorf(x + ox[i]);
            int ty = (int)floorf(y + oy[i]);
            if (!planWalkableCell(sPlan, tx, ty)) return true;
        }
    } else {
        bool inDoorGap = (fabsf(x - room.exitX) < 1.1f && y > room.h - 1.6f);
        if (x - r < 1.0f || x + r > room.w - 1.0f || y - r < 1.7f) return true;
        if (!inDoorGap && y + r > room.h - 1.0f) return true;
    }

    if (fabsf(x - room.npcX) < 0.44f + r && fabsf(y - room.npcY) < 0.36f + r) return true;

    for (const auto& p : room.props) {
        if (!p.solid) continue;
        if (fabsf(x - p.x) < p.w * 0.42f + r && fabsf(y - p.y) < p.h * 0.36f + r)
            return true;
    }
    return false;
}

static void roomOrigin(const Room& r, float& ox, float& oy) {
    float rw = (float)(r.w * TILE);
    float rh = (float)(r.h * TILE);
    if (rw <= (float)g.vw) {
        ox = floorf(((float)g.vw - rw) * 0.5f);
    } else {
        float camX = g.roomPx * TILE - (float)g.vw * 0.5f;
        camX = std::max(0.0f, std::min(rw - (float)g.vw, camX));
        ox = -floorf(camX);
    }
    if (rh <= (float)g.vh) {
        oy = floorf(((float)g.vh - rh) * 0.5f);
    } else {
        float camY = g.roomPy * TILE - (float)g.vh * 0.5f;
        camY = std::max(0.0f, std::min(rh - (float)g.vh, camY));
        oy = -floorf(camY);
    }
}

void enterBuilding(int buildingIndex) {
    if (!g.villageLoaded || buildingIndex < 0 || buildingIndex >= (int)g.village.buildings.size()) return;
    const Building& b = g.village.buildings[buildingIndex];

    g.travelMap = false;
    g.travelContext = 0;
    clearWalkTargets();

    roomBuild(g.room, b, g.village);
    g.room.buildingIndex = buildingIndex;
    g.roomPx = g.room.exitX;
    g.roomPy = g.room.exitY - 1.05f;
    g.roomFacing = 1;
    g.roomSideFlip = false;
    g.roomMoving = false;
    g.roomAnimT = 0;
    g.roomHasTarget = false;
    g.roomClickTalk = false;
    g.roomClickExit = false;

    if (g.village.startVillage) {
        g.shopTitle = "Mira's Pit Parts";
        g.innTitle  = "The Sleeping Stag";
    } else if (apfa::canonPlaceForName(g.village.name)) {
        g.shopTitle = g.room.title;
        g.innTitle  = g.room.title;
    } else {
        g.shopTitle = g.village.name + " Sundries";
        g.innTitle  = g.village.name + " Inn";
    }
    g.shopForge = false;

    g.mode = MODE_ROOM;
    g.fade = 1.0f; g.fadeDir = -1;
    playSoundIf(g.assets.door);
}

void exitRoom() {
    g.mode = townActive() ? MODE_TOWN : MODE_OVERWORLD;
    g.roomHasTarget = false;
    g.roomClickTalk = false;
    g.roomClickExit = false;
    clearWalkTargets();
    if (g.villageLoaded && g.room.buildingIndex >= 0 &&
        g.room.buildingIndex < (int)g.village.buildings.size()) {
        const Building& b = g.village.buildings[g.room.buildingIndex];
        int dtx = buildingDoorTx(b);
        int dty = buildingDoorTy(b);
        float ex = (float)dtx + 0.5f;
        float ey = (float)dty + 0.72f;
        if (!townActive()) {
            ex = g.owReturnX;
            ey = g.owReturnY;
        }
        g.px = ex;
        g.py = ey;
    }
    g.facing = 0;
    g.fade = 1.0f; g.fadeDir = -1;
    overworldSnapCamera();
    playSoundIf(g.assets.door);
}

static void talkToKeeper() {
    std::vector<DialogLine> lines;
    DialogAction act = DLG_NONE;
    if (g.room.kind == ROOM_SHOP) {
        g.shopForge = false;
        const char* shopLine = "\"Steel, salves, and sundries. Buying or selling?\"";
        if (g.village.name == "Stonebridge") shopLine = "\"Ironvein steel, ropework, mountain outfitting. Tolls counted twice.\"";
        else if (g.village.name == "Duskmere") shopLine = "\"Fen lamp-oil and poultices. Channels shift; guides know safe water.\"";
        else if (g.village.name == "The Lamp Shore") shopLine = "\"Clay Veil lamps and kiln-fired wicks. A name over every flame.\"";
        else if (g.village.name == "Hollow Quay") shopLine = "\"Manifests come in blank here. Figures only, if you please.\"";
        else if (g.village.name == "Barrowgate") shopLine = "\"Grain, salt pork, oil, iron. No free trade south of the gate.\"";
        lines.push_back({ g.roomNpcFace, g.roomNpcName, shopLine });
        act = DLG_SHOP;
    } else if (g.room.kind == ROOM_FORGE) {
        g.shopForge = true;
        g.shopTitle = g.room.title;
        const char* forgeLine = "\"Ore, ash and honest work. Weapons and armour, if you've the coin.\"";
        if (g.village.name == "Ironhold") forgeLine = "\"Same forge-fire, three shades greyer since Fademoon. Weigh twice.\"";
        else if (g.village.name == "Stonebridge") forgeLine = "\"Steel weighed twice, coin counted twice. The audit clause has teeth.\"";
        else if (g.village.name == "Aurenhold") forgeLine = "\"Dawnbrand work. It cuts wards, golem-stone, and excuses.\"";
        lines.push_back({ g.roomNpcFace, g.roomNpcName, forgeLine });
        act = DLG_SHOP;
    } else if (g.room.kind == ROOM_INN) {
        char buf[128];
        snprintf(buf, sizeof(buf), "\"A warm bed's %d gil, blankets included. Care to stay the night?\"", g.innCost);
        lines.push_back({ g.roomNpcFace, g.roomNpcName, buf });
        if (g.village.name == "The Lamp Shore")
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"Straw pallets. Speak your names at the threshold, and they stay with the house.\"" });
        else if (g.village.name == "Hollow Quay")
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"No licensed inn on this quay - sheds, ship crews, and the counting-house.\" " });
        else if (g.village.name == "Barrowgate")
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"Watch beds. The gate is barred at dusk, as it has been nineteen years.\" " });
        act = DLG_INN;
    } else if (g.room.kind == ROOM_TEMPLE) {
        auto& cs = g.canon;
        // Canon temple words are written in canon.cpp (canonTempleDialog).
        int templeReward = 0, templeQuest = -1;
        bool templeDone = false;
        const auto clines = apfa::canonTempleDialog(cs, g.roomNpcFace, g.roomNpcName,
                                                    templeReward, templeDone, templeQuest);
        if (!clines.empty()) {
            for (const auto& cl : clines)
                lines.push_back({ cl.face, cl.speaker, cl.text });
            if (templeDone && templeQuest >= 0) {
                g.gil += templeReward;
                g.eventLog.push_back(std::string("Commission complete: ") +
                                     apfa::canonQuestDef(templeQuest).title);
                g.eventLog.push_back(apfa::canonStoryProgressLine(g.canon));
                playSoundIf(g.assets.chime);
            } else if (templeQuest >= 0) {
                g.eventLog.push_back(std::string("Commission taken: ") +
                                     apfa::canonQuestDef(templeQuest).title);
            }
            act = DLG_TEMPLE;
        } else if (g.village.name == "Aurenhold") {
            lines.push_back({ g.roomNpcFace, g.roomNpcName,
                "\"The First Flame burns lower by the month, and no living royal name will be spent at a wick.\" " });
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"Let me tend your wounds. Figures first, sentences attributed.\"" });
            act = DLG_TEMPLE;
        } else if (g.village.name == "The Lamp Shore" || g.village.name == "Mirrormere") {
            lines.push_back({ g.roomNpcFace, g.roomNpcName,
                "\"One of forty-three lamps burned grey and drifted south against the current. Tobin's lamp. We do not surrender it.\" " });
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"Let me tend your wounds. A name over every wick here - entered, and kept.\"" });
            act = DLG_TEMPLE;
        } else if (g.village.name == "Alderhelm") {
            lines.push_back({ g.roomNpcFace, g.roomNpcName,
                "\"A name is not fuel. It is entered, bound, and kept until the debt is paid.\"" });
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"Let me tend your wounds.\"" });
            act = DLG_TEMPLE;
        } else {
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"Catch your breath and steady your hands. Let me tend your wounds.\"" });
            act = DLG_TEMPLE;
        }
    } else if (g.roomNpcFace == FACE_ELDER && g.villageLoaded && g.village.startVillage) {
        uint32_t sd = g.worldSeed;
        if (g.quests[QUEST_CROWN].state == QS_DONE) {
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"The Crown gleams once more in Elmswick. The whole circuit is yours.\"" });
            if (!g.frontierGuardian) {
                auto fc = apfa::owFrontierCavern(sd);
                std::string fhint = compassHint((float)g.currentTownOwTx, (float)g.currentTownOwTy,
                                                (float)fc.tx, (float)fc.ty);
                lines.push_back({ g.roomNpcFace, g.roomNpcName,
                    "\"If your crew wants a real test, head " + fhint + " to " + fc.name + " — a frontier guardian waits in its vault.\"" });
            } else
                lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"The far cavern's guardian has fallen, and our maps have grown.\"" });
        } else if (itemCount(IT_CROWN) > 0 || g.bossDefeated) {
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"You reclaimed the Crown of the Works from Elm Works Garage! Take this Dragon Scale plate and 500 gil!\"" });
            act = DLG_CROWN_REWARD;
        } else if (g.quests[QUEST_CROWN].state == QS_ACTIVE) {
            auto bc = apfa::owBossCastle(sd);
            std::string hint = compassHint((float)g.currentTownOwTx, (float)g.currentTownOwTy,
                                           (float)bc.tx, (float)bc.ty);
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"Exit any paddock gate onto the highway and run " + hint + " to Elm Works Garage.\"" });
        } else {
            auto bc = apfa::owBossCastle(sd);
            auto sc = apfa::owStartCavern(sd);
            std::string bhint = compassHint((float)g.currentTownOwTx, (float)g.currentTownOwTy,
                                            (float)bc.tx, (float)bc.ty);
            std::string shint = compassHint((float)g.currentTownOwTx, (float)g.currentTownOwTy,
                                            (float)sc.tx, (float)sc.ty);
            lines.push_back({ g.roomNpcFace, g.roomNpcName, "\"The rival Works Phantom seized Elm Works Garage to the " + bhint + " — with our Crown trophy inside.\"" });
            lines.push_back({ g.roomNpcFace, g.roomNpcName,
                heroJoined(1)
                    ? ("\"Check Hollow Tunnel " + shint + " of the paddock first to test your crew and hunt Star Metal.\"")
                    : ("\"Check Hollow Tunnel " + shint + " of the paddock first to reunite with " + std::string(heroDisplayName(g.party[1])) + " and tune up your crew.\"") });
            act = DLG_START_QUEST_CROWN;
        }
    } else {
        static const char* kHomeLines[5] = {
            "\"Sit by the hearth awhile! Nothing beats a warm fire after the mountain highway.\"",
            "\"Fresh rye loaves right out of the iron stove — pack rations before Millbrook Hairpin!\"",
            "\"I charted three new caves within two screens of the south gate just this morning.\"",
            "\"A sprig of meadow sage keeps your head clear inside the deep damp shrines.\"",
            "\"Chief Rowan keeps every sector split up in Paddock Control overlooking the square.\""
        };
        int idx = (g.room.buildingIndex >= 0) ? (g.room.buildingIndex % 5) : 0;
        lines.push_back({ g.roomNpcFace, g.roomNpcName, kHomeLines[idx] });
    }
    startDialog(lines, act);
}

void roomUpdate(float dt) {
    g.totalTime += dt;
    g.runTime += dt;

    Room& r = g.room;
    int kx = 0, ky = 0;
    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) kx -= 1;
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) kx += 1;
    if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W)) ky -= 1;
    if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) ky += 1;

    float speed = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 6.5f : 4.2f;
    g.roomMoving = false;

    if (kx != 0 || ky != 0) {
        g.roomHasTarget = false;
        g.roomClickTalk = false;
        g.roomClickExit = false;
        if (kx != 0 && ky != 0) kx = 0;
        if (kx != 0) { g.roomFacing = 2; g.roomSideFlip = (kx < 0); }
        else g.roomFacing = (ky < 0) ? 1 : 0;

        float nx = g.roomPx + kx * speed * dt;
        float ny = g.roomPy + ky * speed * dt;
        if (kx != 0 && !roomBlocked(r, nx, g.roomPy, 0.25f)) { g.roomPx = nx; g.roomMoving = true; }
        else if (ky != 0 && !roomBlocked(r, g.roomPx, ny, 0.25f)) { g.roomPy = ny; g.roomMoving = true; }
    } else if (g.roomHasTarget) {
        float dx = g.roomTargetX - g.roomPx;
        float dy = g.roomTargetY - g.roomPy;
        float dist = sqrtf(dx * dx + dy * dy);
        if (dist <= speed * dt + 0.14f) {
            if (!roomBlocked(r, g.roomTargetX, g.roomTargetY, 0.25f)) {
                g.roomPx = g.roomTargetX; g.roomPy = g.roomTargetY;
            }
            bool doTalk = g.roomClickTalk;
            bool doExit = g.roomClickExit;
            g.roomHasTarget = false; g.roomClickTalk = false; g.roomClickExit = false;
            if (doExit) { exitRoom(); return; }
            if (doTalk) { talkToKeeper(); return; }
        } else {
            float vx = dx / dist, vy = dy / dist;
            if (fabsf(vx) > fabsf(vy)) { g.roomFacing = 2; g.roomSideFlip = vx < 0; }
            else g.roomFacing = (vy < 0) ? 1 : 0;
            float nx = g.roomPx + vx * speed * dt;
            float ny = g.roomPy + vy * speed * dt;
            bool moved = false;
            if (!roomBlocked(r, nx, g.roomPy, 0.25f)) { g.roomPx = nx; moved = true; }
            if (!roomBlocked(r, g.roomPx, ny, 0.25f)) { g.roomPy = ny; moved = true; }
            g.roomMoving = moved;
            if (!moved) {
                bool doTalk = g.roomClickTalk;
                bool doExit = g.roomClickExit;
                g.roomHasTarget = false; g.roomClickTalk = false; g.roomClickExit = false;
                float ndx = g.roomPx - r.npcX, ndy = g.roomPy - r.npcY;
                if (doTalk && ndx * ndx + ndy * ndy < 3.4f * 3.4f) talkToKeeper();
                else if (doExit && g.roomPy > r.exitY - 1.5f) exitRoom();
            }
        }
    }

    if (g.roomMoving) g.roomAnimT += dt;

    if (g.roomPy >= r.exitY - 0.08f && fabsf(g.roomPx - r.exitX) < 1.35f) {
        exitRoom();
        return;
    }

    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB) ||
        IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
        openPauseMenu(MODE_ROOM);
        return;
    }

    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_E) || IsKeyPressed(KEY_ENTER)) {
        float dx = g.roomPx - r.npcX, dy = g.roomPy - r.npcY;
        if (dx * dx + dy * dy < 3.4f * 3.4f) {
            talkToKeeper();
        } else if (g.roomPy > r.exitY - 1.6f && fabsf(g.roomPx - r.exitX) < 1.8f) {
            exitRoom();
        } else {
            pushToast("Nothing to examine here.");
        }
        return;
    }

    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        Vector2 m = getVirtualMouse();
        float ox, oy; roomOrigin(r, ox, oy);
        float rx = (m.x - ox) / TILE;
        float ry = (m.y - oy) / TILE;

        if (fabsf(rx - r.npcX) < 1.5f && ry >= r.npcY - 1.2f && ry <= r.npcY + 2.6f) {
            float dx = g.roomPx - r.npcX, dy = g.roomPy - r.npcY;
            if (dx * dx + dy * dy < 3.4f * 3.4f) {
                talkToKeeper();
            } else {
                g.roomHasTarget = true;
                g.roomTargetX = r.npcX;
                g.roomTargetY = std::min(r.exitY - 1.2f, r.npcY + 2.3f);
                g.roomClickTalk = true;
                g.roomClickExit = false;
            }
            return;
        }
        if (ry >= r.exitY - 0.9f && ry <= r.exitY + 1.2f && fabsf(rx - r.exitX) < 1.6f) {
            g.roomHasTarget = true;
            g.roomTargetX = r.exitX;
            g.roomTargetY = r.exitY;
            g.roomClickExit = true;
            g.roomClickTalk = false;
            return;
        }
        if (planWalkableCell(sPlan, (int)floorf(rx), (int)floorf(ry))) {
            g.roomHasTarget = true;
            g.roomTargetX = rx;
            g.roomTargetY = ry;
            g.roomClickTalk = false;
            g.roomClickExit = false;
        }
    }
}

void roomDraw() {
    // Classic SNES pure dark void backdrop matching harmonized 47-mask ceiling rims
    ClearBackground(Color{ 8, 9, 13, 255 });
    const Room& r = g.room;
    const Texture2D& sheet = g.assets.snesInterior;
    float ox, oy;
    roomOrigin(r, ox, oy);

    if (sheet.id == 0 || sPlan.w != r.w || sPlan.h != r.h) {
        DrawRectangle((int)ox, (int)oy, r.w * TILE, r.h * TILE, Color{ 98, 72, 48, 255 });
        return;
    }

    auto isVoid = [&](int x, int y) -> bool {
        return planCell(sPlan, x, y) == IC_VOID;
    };

    // 1. Floor tiles, 2-row perspective vertical walls & 47-mask beveled ceiling rim!
    const float rimOx = sPlan.stoneRim ? (9 * 16.0f) : (6 * 16.0f);
    const float rimOy = 12 * 16.0f;
    for (int y = 0; y < sPlan.h; ++y) {
        for (int x = 0; x < sPlan.w; ++x) {
            float sx = ox + x * TILE;
            float sy = oy + y * TILE;
            uint8_t c = planCell(sPlan, x, y);
            if (c == IC_VOID) {
                // Only draw beveled ceiling rim where adjacent to room interior (walls or floor)
                bool adj = false;
                for (int dy = -1; dy <= 1 && !adj; ++dy)
                    for (int dx = -1; dx <= 1 && !adj; ++dx)
                        if ((dx || dy) && planCell(sPlan, x + dx, y + dy) != IC_VOID) adj = true;
                if (adj) {
                    drawRm2kSub(sheet, rimOx, rimOy, sx, sy,
                                isVoid(x, y - 1), isVoid(x + 1, y), isVoid(x, y + 1), isVoid(x - 1, y),
                                isVoid(x - 1, y - 1), isVoid(x + 1, y - 1),
                                isVoid(x - 1, y + 1), isVoid(x + 1, y + 1),
                                Color{ 210, 212, 224, 255 });
                }
            } else if (c == IC_WALL_U) {
                drawWallFaceTile(sheet, sPlan.wallStyle, x, true, sx, sy);
            } else if (c == IC_WALL_L) {
                drawWallFaceTile(sheet, sPlan.wallStyle, x, false, sx, sy);
            } else {
                IntFloorStyle fs = (c == IC_FLOOR_ALT) ? sPlan.floorAlt : sPlan.floorPrimary;
                drawFloorTile(sheet, fs, x, y, sx, sy);
                // Soft ambient-occlusion shadow where vertical walls or side borders meet the floor
                if (planCell(sPlan, x, y - 1) == IC_WALL_L)
                    DrawRectangle((int)sx, (int)sy, TILE, 4, Fade(BLACK, 0.28f));
                if (planCell(sPlan, x - 1, y) == IC_VOID)
                    DrawRectangle((int)sx, (int)sy, 3, TILE, Fade(BLACK, 0.22f));
                if (planCell(sPlan, x + 1, y) == IC_VOID)
                    DrawRectangle((int)sx + TILE - 2, (int)sy, 2, TILE, Fade(BLACK, 0.16f));
                // Clean stone lip between raised dais (alt) and lower nave
                if (c == IC_FLOOR && planCell(sPlan, x, y - 1) == IC_FLOOR_ALT &&
                    (r.kind == ROOM_TEMPLE || r.title.find("Throne") != std::string::npos)) {
                    DrawRectangle((int)sx, (int)sy, TILE, 3, Color{ 78, 74, 86, 255 });
                    DrawRectangle((int)sx, (int)sy + 3, TILE, 2, Fade(BLACK, 0.25f));
                }
            }
        }
    }

    // 2. Ornate Carpets, Woven Teal Rugs & Altar Stairs
    for (const auto& rug : sPlan.rugs) {
        if (rug.crimson) drawCrimsonCarpet9Slice(sheet, ox, oy, rug);
        else             drawTealRugAuto(sheet, ox, oy, rug);
    }
    for (const auto& st : sPlan.stairs) {
        for (int i = 0; i < st.w; ++i) {
            int cx = (i == 0) ? 15 : ((i == st.w - 1) ? 17 : 16);
            DrawTexturePro(sheet, { cx * 16.0f, 15 * 16.0f, 16.0f, 16.0f },
                           { ox + (st.x0 + i) * 16.0f, oy + st.y * 16.0f, 16.0f, 16.0f },
                           { 0, 0 }, 0.0f, WHITE);
        }
    }
    if (sPlan.hasArcaneCircle) {
        DrawTexturePro(sheet, { 21 * 16.0f, 12 * 16.0f, 48.0f, 48.0f },
                       { ox + sPlan.arcaneX * 16.0f - 24.0f, oy + sPlan.arcaneY * 16.0f - 8.0f, 48.0f, 48.0f },
                       { 0, 0 }, 0.0f, Fade(WHITE, 0.88f));
    }

    // Crisp subtle sunlit exit chevron glow at south doorway
    {
        float ex = ox + r.exitX * TILE;
        float ey = oy + r.exitY * TILE + 6.0f;
        DrawRectangle((int)(ex - 16), (int)(ey + 2), 32, 3, Color{ 238, 206, 134, 150 });
    }

    // 3. Wall-mounted decals (windows, stained glass, drapes, paintings, torches, mounted weapons)
    int fireFrame = (int)(g.totalTime * 7.5f) & 3;
    for (const auto& d : sPlan.decals) {
        float dx = floorf(ox + d.tx * TILE);
        float dy = floorf(oy + d.ty * TILE);
        float sw = d.cw * 16.0f, sh = d.ch * 16.0f;
        DrawTexturePro(sheet, { d.col * 16.0f, d.row * 16.0f, sw, sh },
                       { dx, dy, sw, sh }, { 0, 0 }, 0.0f, WHITE);
        if (d.coolGlow) {
            // Soft daylight / stained-glass light pool spilling onto the floor below the window!
            Color lc = (d.col == 24 && d.row == 4) ? Color{ 195, 210, 255, 255 } : Color{ 255, 246, 204, 255 };
            DrawRectangle((int)dx + 1, (int)(dy + sh + 16), (int)sw - 2, 18, Fade(lc, 0.14f));
        }
    }

    // 4. Y-sorted furniture props, keeper NPC & player hero
    struct SortItem { float fy; int type; int idx; };
    std::vector<SortItem> items;
    items.reserve(r.props.size() + 2);
    for (int i = 0; i < (int)r.props.size(); ++i) {
        IntSpriteRect sr = spriteRectFor(r.props[i].tex);
        float sy = r.props[i].y * TILE;
        if (r.props[i].tex == SP_FIREPLACE || r.props[i].tex == SP_BOOKSHELF_TALL)
            sy -= 6.0f; // flush against north wall behind characters
        else if (sr.tabletop)
            sy += 9.0f; // tabletop goods always draw atop the table surface
        items.push_back({ sy, 0, i });
    }
    items.push_back({ (r.npcY + 0.35f) * TILE, 1, 0 });
    items.push_back({ (g.roomPy + 0.35f) * TILE, 2, 0 });
    std::stable_sort(items.begin(), items.end(),
                     [](const SortItem& a, const SortItem& b) { return a.fy < b.fy; });

    for (const auto& it : items) {
        if (it.type == 0) {
            const RoomProp& p = r.props[it.idx];
            float cx = ox + p.x * TILE;
            float fy = oy + (p.y + 0.45f) * TILE;
            if (p.tex == SP_ANVIL_ASSET && g.assets.forgeAnvil.id) {
                Texture2D& t = g.assets.forgeAnvil;
                DrawEllipse((int)cx, (int)fy - 1, t.width * 0.36f, 2.5f, Fade(BLACK, 0.28f));
                DrawTexturePro(t, { 0, 0, (float)t.width, (float)t.height },
                               { floorf(cx - t.width * 0.5f), floorf(fy - t.height), (float)t.width, (float)t.height },
                               { 0, 0 }, 0.0f, WHITE);
                continue;
            }
            IntSpriteRect sr = spriteRectFor(p.tex);
            float sw = sr.cw * 16.0f, sh = sr.ch * 16.0f;
            float dx = floorf(cx - sw * 0.5f);
            float dy = floorf(fy - sh + (float)sr.padBot);
            if (p.tex == SP_FIREPLACE) dy += 4.0f; // align chimney top cleanly under ceiling rim
            if (sr.isShadowed) {
                DrawRectangle((int)dx + 2, (int)fy - 2, (int)sw - 4, 3, Fade(BLACK, 0.24f));
            }
            DrawTexturePro(sheet, { sr.col * 16.0f, sr.row * 16.0f, sw, sh },
                           { dx, dy, sw, sh }, { 0, 0 }, 0.0f, WHITE);
            if (p.tex == SP_FIREPLACE) {
                // Animated flickering hearth fire straight from Interior.png (col 4, rows 4..7)!
                DrawTexturePro(sheet, { 4 * 16.0f, (4 + fireFrame) * 16.0f, 16.0f, 16.0f },
                               { dx + 16.0f, dy + 31.0f, 16.0f, 14.0f }, { 0, 0 }, 0.0f, WHITE);
            }
        } else if (it.type == 1) {
            Texture2D& s = g.assets.npc[std::max(0, std::min(NS_KIND_COUNT - 1, g.roomNpcSprite))];
            if (s.id == 0) continue;
            float cx = ox + r.npcX * TILE;
            float fy = oy + (r.npcY + 0.35f) * TILE;
            DrawEllipse((int)cx, (int)fy - 1, 5.5f, 2.5f, Fade(BLACK, 0.28f));
            DrawTexturePro(s, { 0, 0, 24, 32 },
                           { floorf(cx - 12.0f), floorf(fy - 32.0f), 24, 32 },
                           { 0, 0 }, 0.0f, WHITE);
        } else {
            int row = (g.roomFacing == 0) ? 0 : (g.roomFacing == 1 ? 1 : 2);
            int frame = g.roomMoving ? (1 + ((int)(g.roomAnimT * 7.0f) & 1)) : 0;
            float cx = ox + g.roomPx * TILE;
            float fy = oy + (g.roomPy + 0.35f) * TILE;
            DrawEllipse((int)cx, (int)fy - 1, 5.5f, 2.5f, Fade(BLACK, 0.30f));
            drawHeroWalkSprite(g.party[0], row, frame,
                               { floorf(cx - 12.0f), floorf(fy - 32.0f), 24.0f, 32.0f },
                               g.roomFacing == 2 && g.roomSideFlip, WHITE);
        }
    }

    if (g.mode == MODE_ROOM) drawToast();
}
