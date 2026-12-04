// dialog.cpp — conversation box, pause menu (Party/Items/Equip/Quests/Options), Shop & Inn
#include "game.hpp"
#include "atlas.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include "battle.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

static inline float uiOx() { return floorf((g.vw - BASE_VW) * 0.5f); }
static inline float uiOy() { return floorf((g.vh - BASE_VH) * 0.5f); }

// ---- 256x224 UI layout (SNES frame) --------------------------------------
// Every clickable rectangle lives here so drawing and hit-testing cannot drift.
constexpr int   MENU_TAB_COUNT = 6;
constexpr int   kMenuTabPages[MENU_TAB_COUNT] = { 0, 8, 1, 2, 3, 4 };
constexpr float MENU_TAB_X = 9.0f,  MENU_TAB_Y = 26.0f, MENU_TAB_W = 54.0f, MENU_TAB_H = 18.0f;
constexpr float MENU_RETURN_X = 9.0f, MENU_RETURN_Y = 194.0f, MENU_RETURN_W = 54.0f, MENU_RETURN_H = 16.0f;
constexpr float MENU_BODY_X = 66.0f, MENU_BODY_W = 186.0f;
constexpr float MENU_IN_X = 72.0f,   MENU_IN_W = 174.0f;
constexpr float MENU_FOOT_Y = 204.0f;

static inline int menuTabSlotForPage(int page) {
    for (int i = 0; i < MENU_TAB_COUNT; ++i)
        if (kMenuTabPages[i] == page) return i;
    return 0;
}
static inline Rectangle menuTabRect(int i) { return { MENU_TAB_X, MENU_TAB_Y + i * 20.0f, MENU_TAB_W, MENU_TAB_H }; }
static inline Rectangle menuReturnRect() { return { MENU_RETURN_X, MENU_RETURN_Y, MENU_RETURN_W, MENU_RETURN_H }; }
static inline Rectangle partyCardRect(int i) { return { MENU_IN_X, 12.0f + i * 62.0f, MENU_IN_W, 58.0f }; }
static inline Rectangle itemRowRect(int row) { return { MENU_IN_X, 24.0f + row * 16.0f, MENU_IN_W, 15.0f }; }
static inline Rectangle itemDetailRect() { return { MENU_IN_X, 170.0f, MENU_IN_W, 32.0f }; }
static inline Rectangle heroPickerRow(int i) { return { 50.0f, 68.0f + i * 26.0f, 156.0f, 22.0f }; }
static inline Rectangle equipHeroRect(int i) { return { MENU_IN_X + i * 58.0f, 10.0f, 58.0f, 16.0f }; }
static inline Rectangle equipSlotRect(int s) { return { MENU_IN_X, 42.0f + s * 30.0f, MENU_IN_W, 28.0f }; }
static inline Rectangle equipCandRect(int i) { return { 34.0f, 66.0f + i * 17.0f, 188.0f, 16.0f }; }
static inline Rectangle questTabRect2(int i) { return { MENU_IN_X + i * 87.0f, 10.0f, 87.0f, 16.0f }; }
static inline Rectangle questRowRect(int row) { return { MENU_IN_X, 30.0f + row * 14.0f, MENU_IN_W, 13.0f }; }
static inline Rectangle questDetailRect() { return { MENU_IN_X, 104.0f, MENU_IN_W, 102.0f }; }
static inline Rectangle optionRowRect(int i) { return { MENU_IN_X, 24.0f + i * 19.0f, MENU_IN_W, 18.0f }; }
static inline Rectangle soundTrackRect(int i) { return { 10.0f + (i / 7) * 120.0f, 38.0f + (i % 7) * 16.0f, 114.0f, 15.0f }; }
static inline Rectangle soundBackRect() { return { 164.0f, 192.0f, 80.0f, 16.0f }; }
static inline Rectangle shopTabRect(int i) {
    if (i == 0) return { 12.0f, 24.0f, 52.0f, 16.0f };
    if (i == 1) return { 68.0f, 24.0f, 52.0f, 16.0f };
    return { 194.0f, 24.0f, 52.0f, 16.0f };
}
static inline Rectangle shopRowRect(int row) { return { 10.0f, 44.0f + row * 16.0f, 236.0f, 15.0f }; }
static inline Rectangle shopActionBtnRect(int row) { return { 208.0f, 45.0f + row * 16.0f, 36.0f, 13.0f }; }
static inline Rectangle innBtnStay()  { return { 54.0f, 170.0f, 68.0f, 18.0f }; }
static inline Rectangle innBtnLeave() { return { 134.0f, 170.0f, 68.0f, 18.0f }; }
static inline Rectangle innCardRect(int i) { return { 44.0f, 92.0f + i * 24.0f, 168.0f, 22.0f }; }

// ================================================================ dialog
// The 256px box holds five 8px lines (~100 characters). Split longer beats at
// word boundaries so every page fits instead of spilling out of the window.
static std::vector<DialogLine> paginateDialog(const std::vector<DialogLine>& in) {
    const size_t LIMIT = 92;
    std::vector<DialogLine> out;
    for (const DialogLine& l : in) {
        std::string rest = l.text;
        while (!rest.empty()) {
            if (rest.size() <= LIMIT) {
                out.push_back({ l.face, l.speaker, rest });
                break;
            }
            size_t cut = rest.rfind(' ', LIMIT);
            if (cut == std::string::npos || cut < LIMIT / 2) cut = LIMIT;
            std::string chunk = rest.substr(0, cut);
            while (!chunk.empty() && chunk.back() == ' ') chunk.pop_back();
            out.push_back({ l.face, l.speaker, chunk });
            rest = rest.substr(cut);
            while (!rest.empty() && rest.front() == ' ') rest.erase(rest.begin());
        }
        if (l.text.empty()) out.push_back(l);
    }
    return out;
}

void startDialog(const std::vector<DialogLine>& lines, DialogAction action) {
    if (lines.empty()) return;
    g.dialog = paginateDialog(lines);
    g.dialogIndex = 0;
    g.dialogReveal = 0;
    g.dialogLastBlip = -1;
    g.dialogAction = action;
    g.dialogReturn = (g.mode == MODE_DIALOG) ? g.dialogReturn : g.mode;
    g.mode = MODE_DIALOG;
}

void resolveDialogAction(DialogAction a) {
    switch (a) {
        case DLG_SHOP:
            g.menuReturn = g.dialogReturn;
            g.mode = MODE_MENU;
            g.menuPage = 5;
            g.shopTab = 0;
            g.shopIndex = 0;
            g.shopScroll = 0;
            if (g.shopTitle.empty()) g.shopTitle = "Paddock Pit Supply";
            break;
        case DLG_INN:
            g.menuReturn = g.dialogReturn;
            g.mode = MODE_MENU;
            g.menuPage = 6;
            g.innChoice = 0;
            if (g.innTitle.empty()) g.innTitle = "Apex Rest Lounge";
            break;
        case DLG_TEMPLE:
        case DLG_HEAL:
            for (auto& h : g.party) {
                h.hp = h.maxHp; h.mp = h.maxMp;
                h.ko = false; h.poisoned = false;
            }
            playSoundIf(g.assets.heal);
            pushToast("The crew is restored to full strength.");
            break;
        case DLG_START_QUEST_SLIMES:
            questSetState(QUEST_SLIMES, QS_ACTIVE);
            g.quests[QUEST_SLIMES].progress = std::min(6, g.slimesSlain);
            playSoundIf(g.assets.confirm);
            pushToast(std::string("Quest started: ") + questTitle(QUEST_SLIMES));
            break;
        case DLG_FINISH_QUEST_SLIMES:
            questSetState(QUEST_SLIMES, QS_DONE);
            g.quests[QUEST_SLIMES].progress = 6;
            g.gil += 60;
            addItem(IT_POTION, 2, true);
            playSoundIf(g.assets.levelup);
            pushToast("Quest complete! +60 gil, 2x Potion.");
            break;
        case DLG_START_QUEST_LOCKET:
            questSetState(QUEST_LOCKET, QS_ACTIVE);
            g.quests[QUEST_LOCKET].progress = g.locketFound ? 1 : 0;
            playSoundIf(g.assets.confirm);
            pushToast(std::string("Quest started: ") + questTitle(QUEST_LOCKET));
            break;
        case DLG_FINISH_QUEST_LOCKET:
            questSetState(QUEST_LOCKET, QS_DONE);
            g.quests[QUEST_LOCKET].progress = 1;
            takeItem(IT_LOCKET, 1);
            g.gil += 120;
            addItem(IT_AMULET_MANA, 1, true);
            playSoundIf(g.assets.levelup);
            pushToast("Quest complete! +120 gil, Mana Amulet.");
            break;
        case DLG_START_QUEST_CROWN:
            questSetState(QUEST_CROWN, QS_ACTIVE);
            g.quests[QUEST_CROWN].progress = g.bossDefeated ? 1 : 0;
            playSoundIf(g.assets.confirm);
            pushToast(std::string("Quest started: ") + questTitle(QUEST_CROWN));
            break;
        case DLG_BOSS_SLIME_KING: {
            int zl = std::max(4, apfa::owDangerTier((int)floorf(g.px), (int)floorf(g.py)) * 2);
            std::vector<EnemyKind> group = { EN_SLIME_KING, EN_SLIME, EN_SLIME };
            battleStart(group, zl, 0, true);
            break;
        }
        case DLG_CROWN_REWARD:
            questSetState(QUEST_CROWN, QS_DONE);
            g.quests[QUEST_CROWN].progress = 1;
            g.gil += 500;
            addItem(IT_ARMOR_DRAGON, 1, true);
            playSoundIf(g.assets.levelup);
            pushToast("Elmswick saved! +500 gil, Dragon Scale!");
            break;
        case DLG_SAVE_TIP:
            pushToast("Open Menu (ESC) -> Options to save anytime.");
            break;
        case DLG_START_QUEST_DEEP:
            questSetState(QUEST_DEEP, QS_ACTIVE);
            g.quests[QUEST_DEEP].progress = itemCount(IT_STAR_METAL) > 0 ? 1 : 0;
            playSoundIf(g.assets.confirm);
            pushToast(std::string("Quest started: ") + questTitle(QUEST_DEEP));
            break;
        case DLG_RECRUIT_PIP:
            if (!heroJoined(2)) {
                recruitHero(2);
                addItem(IT_POTION, 2, true);
                playSoundIf(g.assets.levelup);
                pushToast(partyCount() == 3
                    ? "Pip joined! (+2 Potion) Full crew assembled!"
                    : "Pip (Cleric) joined the crew! +2 Potion.");
            }
            break;
        case DLG_RECRUIT_IRIS:
            if (!heroJoined(1)) {
                recruitHero(1);
                addItem(IT_ETHER, 2, true);
                playSoundIf(g.assets.levelup);
                pushToast(partyCount() == 3
                    ? "Iris joined! (+2 Ether) Full crew assembled!"
                    : "Iris (Mage) joined the crew! +2 Ether.");
            }
            break;
        case DLG_BUY_BOAT: {
            const int BOAT_PRICE = 40;
            if (g.gil < BOAT_PRICE) {
                pushToast("You cannot afford the boat yet (40 gil).");
                break;
            }
            g.gil -= BOAT_PRICE;
            g.hasBoat = true;
            if (g.quests[QUEST_TIDE].state != QS_DONE) {
                g.quests[QUEST_TIDE].state = QS_ACTIVE;
                g.quests[QUEST_TIDE].progress = g.tideFound;
                g.quests[QUEST_TIDE].goal = TIDE_ISLANDS;
            }
            playSoundIf(g.assets.treasure);
            pushToast("Launch hired! Step onto any coastline on the World Map to sail.");
            uint32_t sd = g.worldSeed ? g.worldSeed : 1337u;
            int nextIsle = 0;
            for (int i = 0; i < TIDE_ISLANDS; ++i) {
                if (!(g.tideMask & (1 << i))) { nextIsle = i; break; }
            }
            auto ti = apfa::owTideIsland(sd, nextIsle);
            float ox = townActive() ? (float)g.currentTownOwTx : g.px;
            float oy = townActive() ? (float)g.currentTownOwTy : g.py;
            std::string dir = compassHint(ox, oy, (float)ti.tx, (float)ti.ty);
            std::vector<DialogLine> after;
            after.push_back({ -1, "", "Bel pockets the coins, tosses you the ignition lanyard, and points out toward the open water." });
            after.push_back({ -1, "", "\"She's yours! Step off any shore on the World Map to launch. First Tidewell (" + ti.name + ") lies " + dir + ".\"" });
            startDialog(after);
            break;
        }
        case DLG_SAIL_TIDE:
            if (g.quests[QUEST_TIDE].state != QS_DONE) {
                g.quests[QUEST_TIDE].state = QS_DONE;
                g.quests[QUEST_TIDE].progress = TIDE_ISLANDS;
                g.gil += 240;
                addItem(IT_SHIELD_KITE, 1, true);
                addItem(IT_HIPOTION, 2, true);
                playSoundIf(g.assets.levelup);
                pushToast("All three Tidewells run! +240 gil, a Kite Shield and 2x Hi-Potion.");
            }
            break;
        case DLG_FINISH_QUEST_DEEP:
            questSetState(QUEST_DEEP, QS_DONE);
            g.quests[QUEST_DEEP].progress = 1;
            takeItem(IT_STAR_METAL, 1);
            g.gil += 400;
            addItem(IT_RING_WAR, 1, true);
            playSoundIf(g.assets.levelup);
            pushToast("Quest complete! +400 gil, War Ring.");
            break;
        default: break;
    }
}

void dialogUpdate(float dt) {
    if (g.dialog.empty()) { g.mode = g.dialogReturn; return; }
    const DialogLine& line = g.dialog[std::min<int>(g.dialogIndex, (int)g.dialog.size() - 1)];
    g.dialogReveal += dt * 44.0f;
    int chars = (int)g.dialogReveal;
    if (chars < (int)line.text.size() && (chars / 3) != g.dialogLastBlip) {
        g.dialogLastBlip = chars / 3;
        playSoundIf(g.assets.cursor);
    }

    bool advance = IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_E)
                || IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    bool skip = IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON);

    if (skip) {
        g.mode = g.dialogReturn;
        DialogAction act = g.dialogAction;
        g.dialogAction = DLG_NONE;
        g.dialog.clear();
        resolveDialogAction(act);
        return;
    }
    if (advance) {
        if (g.dialogReveal < (float)line.text.size()) {
            g.dialogReveal = (float)line.text.size();
        } else {
            g.dialogIndex++;
            g.dialogReveal = 0;
            g.dialogLastBlip = -1;
            if (g.dialogIndex >= (int)g.dialog.size()) {
                g.mode = g.dialogReturn;
                DialogAction act = g.dialogAction;
                g.dialogAction = DLG_NONE;
                g.dialog.clear();
                resolveDialogAction(act);
            }
        }
    }
}

// ================================================================ inventory/shop helpers
static std::vector<int> ownedItems() {
    std::vector<int> out;
    for (int i = 0; i < IT_COUNT; i++)
        if (g.inventory[i] > 0) out.push_back(i);
    return out;
}

static std::vector<int> shopStock() {
    std::vector<int> stock;
    auto pushUnique = [&](int id) {
        if (std::find(stock.begin(), stock.end(), id) == stock.end()) stock.push_back(id);
    };
    int tier = townActive() ? townDangerTier() : std::max(1, (zoneLevelAt(g.px, g.py) + 1) / 2);
    int zl = townActive() ? (tier * 2 - 1) : zoneLevelAt(g.px, g.py);
    int clim = townActive() ? townClimate() : 0; // 0=temperate, 1=sand, 2=snow (matches OwClimate)
    bool isSand = (clim == (int)apfa::OWC_SAND);
    bool isSnow = (clim == (int)apfa::OWC_SNOW);

    if (g.shopForge) {
        // ---- Forge / Smithy: weapons, shields, and armour scaled by danger tier + regional craft
        for (int id : {
            IT_SWORD_BRONZE, IT_DAGGER, IT_SWORD_IRON, IT_THIEF_DAGGER,
            IT_BATTLE_AXE, IT_STAFF_OAK, IT_MACE_BRASS,
            IT_ARMOR_LEATHER, IT_HIDE_COAT, IT_ARMOR_CHAIN,
            IT_SHIELD_WOOD, IT_SHIELD_BUCKLER, IT_SHIELD_IRON,
            IT_ROBE_SILK
        }) pushUnique(id);

        if (zl >= 3 || g.bossDefeated) {
            for (int id : {
                IT_SWORD_STEEL, IT_HUNTER_BOW, IT_GREAT_SPEAR,
                IT_ROD_IRON, IT_SILVER_MACE,
                IT_SCALE_MAIL, IT_ARMOR_PLATE, IT_CLERIC_VESTMENT,
                IT_SHIELD_SILVER, IT_SHIELD_KITE
            }) pushUnique(id);
        }
        if (zl >= 5 || g.bossDefeated) {
            for (int id : {
                IT_SWORD_MYTHRIL, IT_WAR_AXE, IT_ELVEN_BOW,
                IT_CRYSTAL_ROD, IT_STAFF_SAGE, IT_MACE_HOLY,
                IT_ARMOR_MYTHRIL, IT_KNIGHT_CUIRASS, IT_ROBE_ARCHMAGE,
                IT_SHIELD_MYTHRIL
            }) pushUnique(id);
        }
        if (zl >= 8 || g.bossDefeated) {
            for (int id : { IT_HALBERD, IT_RUNE_BLADE }) pushUnique(id);
        }
        // Regional climate specialties!
        if (isSand) {
            pushUnique(IT_HUNTER_BOW);
            pushUnique(IT_ELVEN_BOW);
            pushUnique(IT_FLAME_BLADE);
            pushUnique(IT_ROBE_SILK);
        } else if (isSnow) {
            pushUnique(IT_HIDE_COAT);
            pushUnique(IT_SHIELD_SILVER);
            pushUnique(IT_CRYSTAL_ROD);
            pushUnique(IT_FROST_BRAND);
        } else if (zl >= 5) {
            pushUnique(IT_FLAME_BLADE);
        }
        if (g.quests[QUEST_DEEP].state == QS_DONE) {
            pushUnique(IT_RING_WAR);
            pushUnique(IT_RING_SAGE);
            pushUnique(IT_RUNE_BLADE);
        }
        return stock;
    }

    // ---- General Town Shop: provisions, basics, regional accessories & tiered gear
    for (int id : {
        IT_POTION, IT_HERB_TEA, IT_HIPOTION, IT_ETHER, IT_ANTIDOTE, IT_PHOENIX, IT_SMOKE_BOMB,
        IT_SWORD_BRONZE, IT_DAGGER, IT_SWORD_IRON,
        IT_ARMOR_LEATHER, IT_HIDE_COAT, IT_ARMOR_CHAIN,
        IT_SHIELD_WOOD, IT_SHIELD_BUCKLER,
        IT_FEATHER_CHARM, IT_RUBY_PENDANT, IT_RING_POWER, IT_AMULET_MANA
    }) pushUnique(id);

    if (zl >= 3 || g.bossDefeated) {
        for (int id : {
            IT_MAGIC_DROP, IT_REMEDY, IT_HIETHER, IT_TURBO_TONIC,
            IT_THIEF_DAGGER, IT_BATTLE_AXE, IT_ROD_IRON, IT_SILVER_MACE,
            IT_SCALE_MAIL, IT_ROBE_SILK, IT_SHIELD_IRON, IT_SHIELD_SILVER,
            IT_AMULET_GUARD
        }) pushUnique(id);
    }
    if (zl >= 5 || g.bossDefeated) {
        for (int id : {
            IT_MEGAPOTION, IT_ELIXIR, IT_STAR_ELIXIR,
            IT_SWORD_STEEL, IT_SWORD_MYTHRIL, IT_HUNTER_BOW, IT_GREAT_SPEAR,
            IT_ARMOR_PLATE, IT_ARMOR_MYTHRIL, IT_CLERIC_VESTMENT,
            IT_SHIELD_KITE, IT_SAPPHIRE_BROOCH, IT_BOOTS_SWIFT
        }) pushUnique(id);
    }
    if (zl >= 8 || g.bossDefeated) {
        for (int id : {
            IT_WAR_AXE, IT_HALBERD, IT_ELVEN_BOW, IT_CRYSTAL_ROD,
            IT_KNIGHT_CUIRASS, IT_ROBE_ARCHMAGE, IT_SHIELD_MYTHRIL,
            IT_RING_WAR, IT_RING_SAGE
        }) pushUnique(id);
    }
    // Regional flavor items even in modest frontier towns
    if (isSand) {
        pushUnique(IT_RUBY_PENDANT);
        pushUnique(IT_FLAME_BLADE);
        pushUnique(IT_ROBE_SILK);
    } else if (isSnow) {
        pushUnique(IT_HERB_TEA);
        pushUnique(IT_SAPPHIRE_BROOCH);
        pushUnique(IT_FROST_BRAND);
    }
    return stock;
}

static std::vector<int> equippableForSlot(int slot) {
    ItemKind want = (slot == 0) ? IK_WEAPON
                  : (slot == 1) ? IK_SHIELD
                  : (slot == 2) ? IK_ARMOR : IK_ACCESSORY;
    int klass = g.party[std::max(0, std::min(2, g.equipHero))].klass;
    std::vector<int> out;
    for (int i = 0; i < IT_COUNT; i++) {
        if (g.inventory[i] <= 0 || itemDef(i).kind != want) continue;
        uint8_t mask = itemDef(i).klassMask;
        if (mask && (mask & (1 << klass)) == 0) continue;
        out.push_back(i);
    }
    return out;
}

static const int SHOP_VISIBLE = 8;
static const float SHOP_ROW_Y0 = 44.0f;
static const float SHOP_ROW_H  = 16.0f;

static void clampShopScroll(int count) {
    if (count <= 0) { g.shopIndex = 0; g.shopScroll = 0; return; }
    if (g.shopIndex < 0) g.shopIndex = count - 1;
    if (g.shopIndex >= count) g.shopIndex = 0;
    if (g.shopIndex < g.shopScroll) g.shopScroll = g.shopIndex;
    if (g.shopIndex >= g.shopScroll + SHOP_VISIBLE) g.shopScroll = g.shopIndex - SHOP_VISIBLE + 1;
    int maxScroll = std::max(0, count - SHOP_VISIBLE);
    g.shopScroll = std::max(0, std::min(maxScroll, g.shopScroll));
}

static void buyShopItem(int id) {
    const ItemDef& d = itemDef(id);
    if (g.gil >= d.price) {
        g.gil -= d.price;
        addItem(id, 1, true);
        playSoundIf(g.assets.coin);
        pushToast(std::string("Bought ") + d.name + "!");
    } else {
        playSoundIf(g.assets.cancel);
        pushToast("Not enough gil!");
    }
}

static void sellOwnedItem(int id) {
    const ItemDef& d = itemDef(id);
    if (!d.sells || d.kind == IK_KEY || d.price <= 0) {
        playSoundIf(g.assets.cancel);
        pushToast("Can't sell that item.");
        return;
    }
    int sell = std::max(1, d.price / 2);
    if (takeItem(id, 1)) {
        g.gil += sell;
        playSoundIf(g.assets.coin);
        char buf[80];
        snprintf(buf, sizeof(buf), "Sold %s for %d gil.", d.name, sell);
        pushToast(buf);
    }
}

static void innRest() {
    if (g.gil >= g.innCost) {
        g.gil -= g.innCost;
        for (auto& h : g.party) {
            h.hp = h.maxHp; h.mp = h.maxMp;
            h.ko = false; h.poisoned = false;
        }
        g.fade = 1.0f; g.fadeDir = -1;
        playSoundIf(g.assets.levelup);
        pushToast("Rested soundly. Full HP & MP restored!");
        g.mode = g.menuReturn;
        g.menuPage = 0;
    } else {
        playSoundIf(g.assets.cancel);
        pushToast("Not enough gil for a room.");
    }
}

// ================================================================ shop & inn updates
static void shopUpdateInternal() {
    auto stock = shopStock();
    auto owned = ownedItems();
    int count = (g.shopTab == 0) ? (int)stock.size() : (int)owned.size();
    clampShopScroll(count);

    if (IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
        g.mode = g.menuReturn; g.menuPage = 0;
        playSoundIf(g.assets.cancel);
        return;
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_TAB)) {
        g.shopTab = 1 - g.shopTab;
        g.shopIndex = 0; g.shopScroll = 0;
        playSoundIf(g.assets.cursor);
        return;
    }
    if (count > 0) {
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
            g.shopIndex = (g.shopIndex + count - 1) % count;
            clampShopScroll(count);
            playSoundIf(g.assets.cursor);
        }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
            g.shopIndex = (g.shopIndex + 1) % count;
            clampShopScroll(count);
            playSoundIf(g.assets.cursor);
        }
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f && count > SHOP_VISIBLE) {
            g.shopScroll = std::max(0, std::min(count - SHOP_VISIBLE, g.shopScroll - (int)wheel));
        }
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
            if (g.shopTab == 0) buyShopItem(stock[g.shopIndex]);
            else {
                sellOwnedItem(owned[g.shopIndex]);
                clampShopScroll((int)ownedItems().size());
            }
        }
    }

    Vector2 m = getVirtualMouse();
    for (int t = 0; t < 3; t++)
        if (CheckCollisionPointRec(m, shopTabRect(t))) g.hotButtons++;
    for (int row = 0; row < SHOP_VISIBLE; row++) {
        int idx = g.shopScroll + row;
        if (idx >= count) break;
        if (idx == g.shopIndex && CheckCollisionPointRec(m, shopActionBtnRect(row))) {
            int id = (g.shopTab == 0) ? stock[idx] : owned[idx];
            const ItemDef& d = itemDef(id);
            if (g.shopTab == 0 || (d.sells && d.kind != IK_KEY && d.price > 0))
                g.hotButtons++;
        }
    }
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        if (CheckCollisionPointRec(m, shopTabRect(0))) {
            g.shopTab = 0; g.shopIndex = 0; g.shopScroll = 0; playSoundIf(g.assets.cursor);
        } else if (CheckCollisionPointRec(m, shopTabRect(1))) {
            g.shopTab = 1; g.shopIndex = 0; g.shopScroll = 0; playSoundIf(g.assets.cursor);
        } else if (CheckCollisionPointRec(m, shopTabRect(2))) {
            g.mode = g.menuReturn; g.menuPage = 0; playSoundIf(g.assets.cancel);
        } else {
            for (int row = 0; row < SHOP_VISIBLE; row++) {
                int idx = g.shopScroll + row;
                if (idx >= count) break;
                if (CheckCollisionPointRec(m, shopRowRect(row))) {
                    if (idx == g.shopIndex && CheckCollisionPointRec(m, shopActionBtnRect(row))) {
                        if (g.shopTab == 0) buyShopItem(stock[idx]);
                        else {
                            sellOwnedItem(owned[idx]);
                            clampShopScroll((int)ownedItems().size());
                        }
                    } else if (idx != g.shopIndex) {
                        g.shopIndex = idx;
                        playSoundIf(g.assets.cursor);
                    }
                    break;
                }
            }
        }
    }
}

static void innUpdateInternal() {
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_A) || IsKeyPressed(KEY_D)) {
        g.innChoice = 1 - g.innChoice;
        playSoundIf(g.assets.cursor);
    }
    if (IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
        g.mode = g.menuReturn; g.menuPage = 0;
        playSoundIf(g.assets.cancel);
        return;
    }
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
        if (g.innChoice == 0) innRest();
        else { g.mode = g.menuReturn; g.menuPage = 0; playSoundIf(g.assets.cancel); }
        return;
    }
    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        Vector2 m = getVirtualMouse();
        if (CheckCollisionPointRec(m, innBtnStay())) { g.innChoice = 0; innRest(); }
        else if (CheckCollisionPointRec(m, innBtnLeave())) { g.mode = g.menuReturn; g.menuPage = 0; playSoundIf(g.assets.cancel); }
    }
}

// ================================================================ pause menu update
static bool gShowControlsModal = false;

static void soundRoomUpdate() {
    Vector2 m = getVirtualMouse();
    bool click = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)
        || (click && CheckCollisionPointRec(m, soundBackRect()))) {
        g.menuPage = 4; playSoundIf(g.assets.cancel); return;
    }
    int sel = g.audition;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) sel = (sel + MUS_COUNT - 1) % MUS_COUNT;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) sel = (sel + 1) % MUS_COUNT;
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_A) || IsKeyPressed(KEY_D))
        sel = sel >= 7 ? sel - 7 : std::min(sel + 7, (int)MUS_COUNT - 1);
    if (click) for (int i = 0; i < MUS_COUNT; ++i) if (CheckCollisionPointRec(m, soundTrackRect(i))) sel = i;
    if (sel != g.audition) { g.audition = (MusicCue)sel; playSoundIf(g.assets.cursor); }
}

static void drawSoundRoom() {
    DrawRectangle(0, 0, g.vw, g.vh, Fade(BLACK, 0.76f));
    drawWindow({ 4, 10, 248, 204 });
    drawText("SOUND ROOM", 12, 18, Color{ 255, 231, 166, 255 }, 16);
    drawText("13 cues", 184, 22, Color{ 190, 205, 229, 255 }, 8);
    for (int i = 0; i < MUS_COUNT; ++i) {
        Rectangle r = soundTrackRect(i);
        bool sel = g.audition == i;
        char n[4]; snprintf(n, sizeof(n), "%02d", i + 1);
        DrawRectangleRec(r, sel ? Color{ 64, 80, 122, 255 } : Color{ 26, 37, 74, 230 });
        if (sel) DrawRectangle((int)r.x, (int)r.y, 2, (int)r.height, Color{ 245, 210, 136, 255 });
        drawText(n, r.x + 4, r.y + 4, Color{ 205, 186, 142, 255 }, 8);
        drawText(fitText(cueTitle((MusicCue)i), r.width - 23.0f).c_str(), r.x + 21, r.y + 4,
                 sel ? WHITE : Color{ 195, 208, 232, 255 }, 8);
    }
    static const char* const cueStyles[MUS_COUNT] = {
        "92 BPM - F Lydian - RPG",
        "112 BPM - Cmaj9 - Bossa",
        "126 BPM - G/Bb - Adventure",
        "80 BPM - D Dor - Lo-Fi",
        "74 BPM - Cm11 - Lo-Fi Dub",
        "106 BPM - 3/4 - Waltz",
        "116 BPM - G Phryg - Jazz",
        "72 BPM - Fmaj9 - Jazz Trio",
        "68 BPM - Eb/Cm - Organ",
        "138 BPM - Am - Jazz-Fusion",
        "150 BPM - Dm - Boss Metal",
        "128 BPM - Bbmaj9 - Fanfare",
        "64 BPM - Am9 - Rhodes"
    };
    Music m = g.assets.score[g.audition];
    bool valid = IsMusicValid(m) && m.stream.buffer;
    float time = valid ? GetMusicTimePlayed(m) : 0.f, len = valid ? GetMusicTimeLength(m) : 0.f;
    char info[96];
    if (valid && g.musicOn)
        snprintf(info, sizeof(info), "%s  %d:%02d / %d:%02d", cueTitle(g.audition),
                 (int)time / 60, (int)time % 60, (int)len / 60, (int)len % 60);
    else if (!g.musicOn)
        snprintf(info, sizeof(info), "%s (Music off)", cueTitle(g.audition));
    else
        snprintf(info, sizeof(info), "%s", cueTitle(g.audition));
    drawText(fitText(info, 232.0f).c_str(), 12, 149, Color{ 255, 236, 176, 255 }, 8);
    drawBar(12, 161, 232, 4, len > 0 ? time / len : 0, Color{ 223, 189, 123, 255 }, Color{ 38, 51, 84, 255 });
    const char* styleTxt = (g.audition >= 0 && g.audition < MUS_COUNT) ? cueStyles[g.audition] : "";
    drawText(fitText(styleTxt, 172.0f).c_str(), 12, 174, Color{ 164, 206, 242, 255 }, 8);
    drawButton("Back", soundBackRect(), 8, false);
}

void menuUpdate(float dt) {
    (void)dt;
    if (g.menuPage == 7) { soundRoomUpdate(); return; }
    if (g.menuPage == 5) { shopUpdateInternal(); return; }
    if (g.menuPage == 6) { innUpdateInternal(); return; }

    if (gShowControlsModal) {
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)
            || IsMouseButtonPressed(MOUSE_LEFT_BUTTON) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
            gShowControlsModal = false;
            playSoundIf(g.assets.cancel);
        }
        return;
    }

    bool backPressed = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB) ||
                       IsMouseButtonPressed(MOUSE_RIGHT_BUTTON);
    if (backPressed) {
        if (g.menuPage == 1 && g.menuItem >= 0) {
            g.menuItem = -1;
            playSoundIf(g.assets.cancel);
        } else if (g.menuPage == 2 && g.equipIndex >= 0) {
            g.equipIndex = -1;
            playSoundIf(g.assets.cancel);
        } else {
            g.mode = g.menuReturn;
            playSoundIf(g.assets.cancel);
        }
        return;
    }

    bool inSub = (g.menuPage == 1 && g.menuItem >= 0) || (g.menuPage == 2 && g.equipIndex >= 0);
    if (!inSub) {
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_Q)) {
            int prevPage = g.menuPage;
            int slot = (menuTabSlotForPage(g.menuPage) + MENU_TAB_COUNT - 1) % MENU_TAB_COUNT;
            g.menuPage = kMenuTabPages[slot];
            if (g.menuPage == 8 && prevPage == 0) g.equipHero = std::max(0, std::min(2, g.menuIndex));
            g.menuIndex = 0; g.menuItem = -1; g.equipIndex = -1;
            playSoundIf(g.assets.cursor);
            return;
        }
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_E)) {
            int prevPage = g.menuPage;
            int slot = (menuTabSlotForPage(g.menuPage) + 1) % MENU_TAB_COUNT;
            g.menuPage = kMenuTabPages[slot];
            if (g.menuPage == 8 && prevPage == 0) g.equipHero = std::max(0, std::min(2, g.menuIndex));
            g.menuIndex = 0; g.menuItem = -1; g.equipIndex = -1;
            playSoundIf(g.assets.cursor);
            return;
        }
    }

    Vector2 m = getVirtualMouse();
    bool clicked = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);

    if (clicked) {
        // The sidebar's Return button leaves the menu with the mouse.
        if (CheckCollisionPointRec(m, menuReturnRect())) {
            if (g.menuPage == 1 && g.menuItem >= 0) { g.menuItem = -1; playSoundIf(g.assets.cancel); }
            else if (g.menuPage == 2 && g.equipIndex >= 0) { g.equipIndex = -1; playSoundIf(g.assets.cancel); }
            else { g.mode = g.menuReturn; playSoundIf(g.assets.cancel); }
            return;
        }
        for (int i = 0; i < MENU_TAB_COUNT; i++) {
            if (CheckCollisionPointRec(m, menuTabRect(i))) {
                int prevPage = g.menuPage;
                g.menuPage = kMenuTabPages[i];
                if (g.menuPage == 8 && prevPage == 0) g.equipHero = std::max(0, std::min(2, g.menuIndex));
                g.menuIndex = 0; g.menuItem = -1; g.equipIndex = -1;
                playSoundIf(g.assets.cursor);
                return;
            }
        }
    }

    // ---- Page 8: Character Status & Level / XP sheet
    if (g.menuPage == 8) {
        if (!heroJoined(g.equipHero)) g.equipHero = 0;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
            g.equipHero = nextJoinedHero(g.equipHero, -1);
            playSoundIf(g.assets.cursor);
        }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) ||
            IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
            g.equipHero = nextJoinedHero(g.equipHero, 1);
            playSoundIf(g.assets.cursor);
        }
        if (clicked) {
            for (int i = 0; i < 3; i++) {
                if (heroJoined(i) && CheckCollisionPointRec(m, equipHeroRect(i))) {
                    g.equipHero = i;
                    playSoundIf(g.assets.cursor);
                    break;
                }
            }
        }
        return;
    }

    // ---- Page 0: Party
    if (g.menuPage == 0) {
        if (!heroJoined(g.menuIndex)) g.menuIndex = 0;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { g.menuIndex = nextJoinedHero(g.menuIndex, -1); playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { g.menuIndex = nextJoinedHero(g.menuIndex, 1); playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
            if (heroJoined(g.menuIndex)) {
                g.party[g.menuIndex].row = 1 - g.party[g.menuIndex].row;
                playSoundIf(g.assets.confirm);
            }
        }
        if (clicked) {
            for (int i = 0; i < 3; i++) {
                if (heroJoined(i) && CheckCollisionPointRec(m, partyCardRect(i))) {
                    g.menuIndex = i;
                    g.party[i].row = 1 - g.party[i].row;
                    playSoundIf(g.assets.confirm);
                    break;
                }
            }
        }
        return;
    }

    // ---- Page 1: Items
    if (g.menuPage == 1) {
        auto items = ownedItems();
        int n = (int)items.size();
        if (n == 0) { g.menuIndex = 0; g.menuItem = -1; return; }
        if (g.menuIndex >= n) g.menuIndex = n - 1;

        if (g.menuItem < 0) {
            if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { g.menuIndex = (g.menuIndex + n - 1) % n; playSoundIf(g.assets.cursor); }
            if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { g.menuIndex = (g.menuIndex + 1) % n; playSoundIf(g.assets.cursor); }
            if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
                int id = items[g.menuIndex];
                const ItemDef& d = itemDef(id);
                if (d.kind == IK_CONSUMABLE) { g.menuItem = id; g.menuUseHero = 0; playSoundIf(g.assets.confirm); }
                else if (d.kind == IK_KEY) pushToast(d.desc);
                else pushToast("Equip gear in the Equip tab.");
            }
            if (clicked) {
                int scroll = std::max(0, g.menuIndex - 8);
                for (int row = 0; row < 9 && scroll + row < n; row++) {
                    if (CheckCollisionPointRec(m, itemRowRect(row))) {
                        g.menuIndex = scroll + row;
                        int id = items[g.menuIndex];
                        const ItemDef& d = itemDef(id);
                        if (d.kind == IK_CONSUMABLE) { g.menuItem = id; g.menuUseHero = 0; playSoundIf(g.assets.confirm); }
                        else pushToast(d.kind == IK_KEY ? d.desc : "Equip gear in the Equip tab.");
                        break;
                    }
                }
            }
        } else {
            if (!heroJoined(g.menuUseHero)) g.menuUseHero = 0;
            if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_LEFT)) {
                g.menuUseHero = nextJoinedHero(g.menuUseHero, -1); playSoundIf(g.assets.cursor);
            }
            if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) || IsKeyPressed(KEY_RIGHT)) {
                g.menuUseHero = nextJoinedHero(g.menuUseHero, 1); playSoundIf(g.assets.cursor);
            }
            if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
                if (applyConsumable(g.menuItem, g.menuUseHero)) {
                    playSoundIf(g.assets.heal);
                    if (itemCount(g.menuItem) <= 0) g.menuItem = -1;
                } else {
                    playSoundIf(g.assets.cancel);
                    pushToast("No effect on that hero.");
                }
            }
            if (clicked) {
                int row = 0;
                for (int i = 0; i < 3; i++) {
                    if (!heroJoined(i)) continue;
                    if (CheckCollisionPointRec(m, heroPickerRow(row++))) {
                        g.menuUseHero = i;
                        if (applyConsumable(g.menuItem, i)) {
                            playSoundIf(g.assets.heal);
                            if (itemCount(g.menuItem) <= 0) g.menuItem = -1;
                        } else {
                            playSoundIf(g.assets.cancel);
                            pushToast("No effect on that hero.");
                        }
                        return;
                    }
                }
                g.menuItem = -1;
            }
        }
        return;
    }

    // ---- Page 2: Equip (4 slots: Weapon, Shield, Armor, Accessory)
    if (g.menuPage == 2) {
        if (!heroJoined(g.equipHero)) g.equipHero = 0;
        g.equipSlot = std::max(0, std::min(3, g.equipSlot));

        if (g.equipIndex < 0) {
            if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { g.equipSlot = (g.equipSlot + 3) % 4; playSoundIf(g.assets.cursor); }
            if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { g.equipSlot = (g.equipSlot + 1) % 4; playSoundIf(g.assets.cursor); }
            if (IsKeyPressed(KEY_A)) { g.equipHero = nextJoinedHero(g.equipHero, -1); playSoundIf(g.assets.cursor); }
            if (IsKeyPressed(KEY_D)) { g.equipHero = nextJoinedHero(g.equipHero, 1); playSoundIf(g.assets.cursor); }
            if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
                g.equipIndex = 0;
                playSoundIf(g.assets.confirm);
            }
            if (clicked) {
                for (int i = 0; i < 3; i++) {
                    if (heroJoined(i) && CheckCollisionPointRec(m, equipHeroRect(i))) {
                        g.equipHero = i; playSoundIf(g.assets.cursor); return;
                    }
                }
                for (int s = 0; s < 4; s++) {
                    if (CheckCollisionPointRec(m, equipSlotRect(s))) {
                        g.equipSlot = s; g.equipIndex = 0; playSoundIf(g.assets.confirm); return;
                    }
                }
            }
        } else {
            auto cands = equippableForSlot(g.equipSlot);
            int total = (int)cands.size() + 1;
            if (g.equipIndex >= total) g.equipIndex = 0;
            int scroll = std::max(0, std::min(std::max(0, total - 8), g.equipIndex - 3));
            if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { g.equipIndex = (g.equipIndex + total - 1) % total; playSoundIf(g.assets.cursor); }
            if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { g.equipIndex = (g.equipIndex + 1) % total; playSoundIf(g.assets.cursor); }
            if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
                if (g.equipIndex < (int)cands.size()) {
                    equipHeroItem(g.equipHero, g.equipSlot, cands[g.equipIndex]);
                    playSoundIf(g.assets.confirm);
                } else {
                    unequipHeroSlot(g.equipHero, g.equipSlot);
                    playSoundIf(g.assets.cancel);
                }
                g.equipIndex = -1;
            }
            if (clicked) {
                for (int row = 0; row < 8 && scroll + row < total; row++) {
                    int idx = scroll + row;
                    if (CheckCollisionPointRec(m, equipCandRect(row))) {
                        if (idx < (int)cands.size()) {
                            equipHeroItem(g.equipHero, g.equipSlot, cands[idx]);
                            playSoundIf(g.assets.confirm);
                        } else {
                            unequipHeroSlot(g.equipHero, g.equipSlot);
                            playSoundIf(g.assets.cancel);
                        }
                        g.equipIndex = -1;
                        return;
                    }
                }
                g.equipIndex = -1;
            }
        }
        return;
    }

    // ---- Page 3: Quests + the Survey (LEFT/RIGHT switch top-level menu tabs; A/D flips subtab)
    if (g.menuPage == 3) {
        if (IsKeyPressed(KEY_A) || IsKeyPressed(KEY_D)) {
            g.journalTab = 1 - g.journalTab;
            playSoundIf(g.assets.cursor);
        }
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            Vector2 m = getVirtualMouse();
            for (int i = 0; i < 2; i++) {
                if (CheckCollisionPointRec(m, questTabRect2(i))) {
                    g.journalTab = i;
                    playSoundIf(g.assets.cursor);
                    return;
                }
            }
            for (int row = 0; row < QUEST_COUNT; row++) {
                if (CheckCollisionPointRec(m, questRowRect(row))) {
                    g.menuIndex = row;
                    playSoundIf(g.assets.cursor);
                    return;
                }
            }
        }
        if (g.journalTab == 1) return;   // the Survey page is a drawing, not a list
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { g.menuIndex = (g.menuIndex + QUEST_COUNT - 1) % QUEST_COUNT; playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { g.menuIndex = (g.menuIndex + 1) % QUEST_COUNT; playSoundIf(g.assets.cursor); }
        return;
    }

    // ---- Page 4: Options & Save/Load
    if (g.menuPage == 4) {
        const int NOPT = 9;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { g.optionsIndex = (g.optionsIndex + NOPT - 1) % NOPT; playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { g.optionsIndex = (g.optionsIndex + 1) % NOPT; playSoundIf(g.assets.cursor); }
        auto act = [&](int idx) {
            if (idx == 0) {
                if (saveGame()) { playSoundIf(g.assets.levelup); pushToast("Progress saved!"); }
                else { playSoundIf(g.assets.cancel); pushToast("Could not write save file."); }
            } else if (idx == 1) {
                if (loadGame()) {
                    playSoundIf(g.assets.confirm);
                    g.menuPage = 0;
                    pushToast("Loaded saved adventure!");
                } else {
                    playSoundIf(g.assets.cancel);
                    pushToast("No valid save file found.");
                }
            } else if (idx == 2) {
                g.musicOn = !g.musicOn;
                playSoundIf(g.assets.confirm);
            } else if (idx == 3) {
                g.waitBattle = !g.waitBattle;
                playSoundIf(g.assets.confirm);
            } else if (idx == 4) {
                toggleFullscreenClean();
                playSoundIf(g.assets.confirm);
            } else if (idx == 5) {
                g.crtOn = !g.crtOn;
                playSoundIf(g.assets.confirm);
            } else if (idx == 6) {
                gShowControlsModal = true;
                playSoundIf(g.assets.confirm);
            } else if (idx == 7) {
                g.audition = playingCue() == MUS_NONE ? MUS_VILLAGE : playingCue();
                g.menuPage = 7; playSoundIf(g.assets.confirm);
            } else if (idx == 8) {
                returnToTitle();
            }
        };
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) act(g.optionsIndex);
        if (clicked) {
            for (int i = 0; i < NOPT; i++) {
                if (CheckCollisionPointRec(m, optionRowRect(i))) {
                    g.optionsIndex = i; act(i); break;
                }
            }
        }
    }
}

// ================================================================ shop / inn / pause menu render
static void drawShopPage() {
    auto stock = shopStock();
    auto owned = ownedItems();
    int count = (g.shopTab == 0) ? (int)stock.size() : (int)owned.size();
    clampShopScroll(count);

    DrawRectangle(0, 0, g.vw, g.vh, Fade(Color{ 8, 12, 26, 255 }, 0.85f));
    drawWindow({ 4, 4, 248, 216 });

    const char* title = g.shopTitle.empty() ? "Mira's Sundries" : g.shopTitle.c_str();
    drawText(fitText(title, 160.0f).c_str(), 12, 10, Color{ 255, 232, 150, 255 }, 8);
    char gbuf[48]; snprintf(gbuf, sizeof(gbuf), "%d g", g.gil);
    Vector2 gsz = measureText(gbuf, 8);
    drawText(gbuf, 244.0f - gsz.x, 10, Color{ 255, 232, 150, 255 }, 8);

    auto drawTab = [&](Rectangle r, const char* label, bool active) {
        drawPixelPanel(r, active ? Color{ 62, 92, 170, 255 } : Color{ 26, 36, 78, 255 },
                          active ? Color{ 255, 232, 150, 255 } : Color{ 90, 110, 160, 255 });
        drawTextCentered(label, r.x + r.width * 0.5f, r.y + 4,
                         active ? Color{ 255, 240, 180, 255 } : Color{ 185, 200, 235, 255 }, 8);
    };
    drawTab(shopTabRect(0), "BUY",  g.shopTab == 0);
    drawTab(shopTabRect(1), "SELL", g.shopTab == 1);
    drawTab(shopTabRect(2), "EXIT", false);

    if (count == 0) {
        drawText("Your bag is empty.", 16, 60, Color{ 180, 190, 220, 255 }, 8);
    } else {
        for (int row = 0; row < SHOP_VISIBLE; row++) {
            int idx = g.shopScroll + row;
            if (idx >= count) break;
            float y = SHOP_ROW_Y0 + row * SHOP_ROW_H;
            bool sel = (idx == g.shopIndex);
            Rectangle rr = shopRowRect(row);
            if (sel) {
                DrawRectangle((int)rr.x, (int)rr.y, (int)rr.width, (int)rr.height, Color{ 52, 76, 152, 230 });
                DrawRectangleLines((int)rr.x, (int)rr.y, (int)rr.width, (int)rr.height, Color{ 255, 232, 150, 200 });
            }
            int id = (g.shopTab == 0) ? stock[idx] : owned[idx];
            const ItemDef& d = itemDef(id);
            if (sel) drawCursor(rr.x + 3, y + 3);
            drawItemIcon(id, rr.x + 12, y + 1, 12);
            drawText(fitText(d.name, sel ? 96.0f : 100.0f).c_str(), rr.x + 28, y + 4, WHITE, 8);

            Vector2 vm = getVirtualMouse();
            Rectangle btn = shopActionBtnRect(row);
            if (g.shopTab == 0) {
                int own = itemCount(id);
                char pbuf[24]; snprintf(pbuf, sizeof(pbuf), "%d g", d.price);
                bool canAfford = (g.gil >= d.price);
                Color pc = canAfford ? Color{ 255, 232, 150, 255 } : Color{ 220, 110, 110, 255 };
                Vector2 psz = measureText(pbuf, 8);
                if (sel) {
                    float priceX = btn.x - 4.0f - psz.x;
                    if (own > 0) {
                        char obuf[16]; snprintf(obuf, sizeof(obuf), "x%d", own);
                        if (136.0f + measureText(obuf, 8).x + 4.0f <= priceX)
                            drawText(obuf, 136, y + 4, Color{ 165, 210, 255, 255 }, 8);
                    }
                    drawText(pbuf, priceX, y + 4, pc, 8);
                    bool hov = CheckCollisionPointRec(vm, btn);
                    Color bg = canAfford
                        ? (hov ? Color{ 56, 138, 86, 255 } : Color{ 38, 104, 68, 255 })
                        : Color{ 68, 36, 46, 235 };
                    Color bd = canAfford
                        ? (hov ? Color{ 255, 246, 178, 255 } : Color{ 152, 240, 176, 255 })
                        : Color{ 170, 96, 106, 220 };
                    Color tc = canAfford ? Color{ 246, 255, 232, 255 } : Color{ 206, 146, 152, 255 };
                    drawPixelPanel(btn, bg, bd);
                    drawTextCentered("BUY", btn.x + btn.width * 0.5f, btn.y + 3, tc, 8);
                } else {
                    if (own > 0) {
                        char obuf[24]; snprintf(obuf, sizeof(obuf), "Own:%d", own);
                        drawText(obuf, 144, y + 4, Color{ 165, 210, 255, 255 }, 8);
                    }
                    drawText(pbuf, 244.0f - psz.x, y + 4, pc, 8);
                }
            } else {
                bool canSell = (d.sells && d.kind != IK_KEY && d.price > 0);
                char qbuf[24]; snprintf(qbuf, sizeof(qbuf), "x%d", itemCount(id));
                if (!canSell) {
                    drawText(qbuf, 144, y + 4, Color{ 180, 200, 240, 255 }, 8);
                    Vector2 ksz = measureText("Key", 8);
                    drawText("Key", 244.0f - ksz.x, y + 4, Color{ 160, 170, 200, 255 }, 8);
                } else {
                    char sbuf[24]; snprintf(sbuf, sizeof(sbuf), "+%d g", std::max(1, d.price / 2));
                    Vector2 ssz = measureText(sbuf, 8);
                    if (sel) {
                        float priceX = btn.x - 4.0f - ssz.x;
                        if (136.0f + measureText(qbuf, 8).x + 4.0f <= priceX)
                            drawText(qbuf, 136, y + 4, Color{ 180, 200, 240, 255 }, 8);
                        drawText(sbuf, priceX, y + 4, Color{ 150, 240, 170, 255 }, 8);
                        bool hov = CheckCollisionPointRec(vm, btn);
                        drawPixelPanel(btn,
                            hov ? Color{ 146, 108, 42, 255 } : Color{ 112, 82, 34, 255 },
                            hov ? Color{ 255, 244, 172, 255 } : Color{ 246, 208, 120, 255 });
                        drawTextCentered("SELL", btn.x + btn.width * 0.5f, btn.y + 3,
                                         Color{ 255, 248, 224, 255 }, 8);
                    } else {
                        drawText(qbuf, 144, y + 4, Color{ 180, 200, 240, 255 }, 8);
                        drawText(sbuf, 244.0f - ssz.x, y + 4, Color{ 150, 240, 170, 255 }, 8);
                    }
                }
            }
        }
        if (count > SHOP_VISIBLE) {
            char sc[48];
            snprintf(sc, sizeof(sc), "%d-%d / %d", g.shopScroll + 1,
                     std::min(count, g.shopScroll + SHOP_VISIBLE), count);
            Vector2 ssz = measureText(sc, 8);
            drawText(sc, 244.0f - ssz.x, 174, Color{ 170, 185, 225, 255 }, 8);
        }
    }

    DrawLine(12, 178, 244, 178, Color{ 90, 110, 160, 180 });
    if (count > 0 && g.shopIndex >= 0 && g.shopIndex < count) {
        int id = (g.shopTab == 0) ? stock[g.shopIndex] : owned[g.shopIndex];
        drawTextWrapped(itemDef(id).desc, 12, 182, 232, 9, Color{ 225, 235, 255, 255 }, 8);
    }
    drawToast();
}

static void drawInnPage() {
    DrawRectangle(0, 0, g.vw, g.vh, Fade(Color{ 8, 12, 26, 255 }, 0.82f));
    drawWindow({ 36, 36, 184, 164 });
    const char* title = g.innTitle.empty() ? "The Sleeping Stag" : g.innTitle.c_str();
    drawTextCentered(fitText(title, 168.0f).c_str(), 128, 46, Color{ 255, 232, 150, 255 }, 8);

    char buf[96];
    snprintf(buf, sizeof(buf), "Room: %d gil", g.innCost);
    drawTextCentered(buf, 128, 60, WHITE, 8);
    snprintf(buf, sizeof(buf), "You carry %d gil.", g.gil);
    drawTextCentered(buf, 128, 70, Color{ 200, 214, 240, 255 }, 8);
    drawTextCentered("HP and MP restored.", 128, 82, Color{ 185, 205, 240, 255 }, 8);

    // Compact hero cards for joined crew members: name / HP / MP
    int innRow = 0;
    for (int i = 0; i < 3; i++) {
        if (!heroJoined(i)) continue;
        const Hero& h = g.party[i];
        Rectangle card = innCardRect(innRow++);
        drawPixelPanel(card, Color{ 20, 30, 68, 225 }, Color{ 84, 104, 162, 200 });
        drawText(heroName(h.klass), card.x + 4, card.y + 3,
                 h.ko ? Color{ 240, 130, 130, 255 } : Color{ 255, 236, 176, 255 }, 8);
        char hp[32], mp[32];
        snprintf(hp, sizeof(hp), "HP %d/%d", h.hp, h.maxHp);
        snprintf(mp, sizeof(mp), "MP %d/%d", h.mp, h.maxMp);
        drawText(hp, card.x + 4, card.y + 12,
                 h.ko ? Color{ 240, 120, 120, 255 } : Color{ 155, 235, 175, 255 }, 8);
        drawText(fitText(mp, 68.0f).c_str(), card.x + 96, card.y + 12, Color{ 165, 205, 255, 255 }, 8);
    }

    auto drawBtn = [&](Rectangle r, const char* label, bool sel, bool dis) {
        drawPixelPanel(r, sel ? Color{ 56, 86, 164, 255 } : Color{ 26, 36, 78, 255 },
                          sel ? Color{ 255, 232, 150, 255 } : Color{ 95, 115, 165, 255 });
        Color c = dis ? Color{ 160, 120, 120, 255 }
                      : (sel ? Color{ 255, 236, 176, 255 } : WHITE);
        drawTextCentered(label, r.x + r.width * 0.5f, r.y + 5, c, 8);
    };
    drawBtn(innBtnStay(),  "STAY",  g.innChoice == 0, g.gil < g.innCost);
    drawBtn(innBtnLeave(), "LEAVE", g.innChoice == 1, false);
    drawToast();
}

static void drawHeroPicker(const char* title, int sel) {
    DrawRectangle(0, 0, g.vw, g.vh, Fade(BLACK, 0.52f));
    drawWindow({ 44, 46, 168, 132 });
    drawTextCentered(fitText(title, 152.0f).c_str(), 128, 54, Color{ 255, 232, 150, 255 }, 8);
    int pickRow = 0;
    for (int i = 0; i < 3; i++) {
        if (!heroJoined(i)) continue;
        const Hero& h = g.party[i];
        Rectangle r = heroPickerRow(pickRow++);
        bool s = (i == sel);
        drawPixelPanel(r, s ? Color{ 56, 86, 164, 255 } : Color{ 24, 34, 72, 255 },
                          s ? Color{ 255, 232, 150, 255 } : Color{ 90, 110, 160, 255 });
        if (s) drawCursor(r.x + 3, r.y + 7);
        drawText(heroName(h.klass), r.x + 13, r.y + 3,
                 h.ko ? Color{ 240, 120, 120, 255 } : WHITE, 8);
        char hbuf[32], mbuf[24];
        snprintf(hbuf, sizeof(hbuf), "HP %d/%d", h.hp, h.maxHp);
        snprintf(mbuf, sizeof(mbuf), "MP %d", h.mp);
        drawText(hbuf, r.x + 13, r.y + 12,
                 h.ko ? Color{ 240, 120, 120, 255 } : Color{ 175, 220, 190, 255 }, 8);
        drawText(fitText(mbuf, 48.0f).c_str(), r.x + 106, r.y + 12, Color{ 165, 205, 255, 255 }, 8);
    }
}

// ---- Minimalist White PSP Ridge Racer x Iconic 16-bit Lufia II Menu ------
static void drawRrWhiteBackdrop() {
    // Crisp pearl-white canvas with very subtle cool-silver diagonal lines
    DrawRectangle(0, 0, g.vw, g.vh, Color{ 244, 247, 252, 250 });
    float shift = fmodf(g.totalTime * 6.0f, 32.0f);
    for (int x = -g.vh; x < g.vw + g.vh; x += 32) {
        DrawLine((int)(x + shift), g.vh, (int)(x + shift + g.vh), 0, Color{ 230, 236, 246, 255 });
    }
    // Top Ridge Racer PSP cobalt + racing-orange geometric accent bar
    DrawRectangle(0, 0, g.vw, 2, Color{ 222, 230, 242, 255 });
    DrawRectangle(4, 0, 56, 2, Color{ 22, 108, 218, 255 });
    DrawRectangle(62, 0, 14, 2, Color{ 238, 92, 34, 255 });
    DrawRectangle(MENU_BODY_X, 0, 64, 2, Color{ 22, 108, 218, 255 });
    DrawRectangle(MENU_BODY_X + 66, 0, 22, 2, Color{ 238, 92, 34, 255 });
}

static void drawWhiteRrPanel(Rectangle r, bool active = false) {
    // Soft cool-grey shadow
    DrawRectangle((int)r.x + 1, (int)r.y + 1, (int)r.width, (int)r.height, Color{ 208, 218, 234, 255 });
    // Pure white interior
    DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, WHITE);
    // Crisp 1px cool-silver or cobalt border
    Color bord = active ? Color{ 46, 146, 238, 255 } : Color{ 176, 190, 214, 255 };
    DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height, bord);
    // Bottom Ridge Racer PSP cobalt + orange trim bar
    DrawRectangle((int)r.x + 1, (int)(r.y + r.height - 2), (int)(r.width * 0.42f), 2, Color{ 22, 108, 218, 255 });
    DrawRectangle((int)(r.x + r.width * 0.42f + 2), (int)(r.y + r.height - 2), 14, 2, Color{ 238, 92, 34, 255 });
}

static void drawWhiteCard(Rectangle r, bool sel = false) {
    DrawRectangle((int)r.x + 1, (int)r.y + 1, (int)r.width, (int)r.height, Color{ 218, 226, 240, 255 });
    Color fill = sel ? Color{ 226, 242, 255, 255 } : Color{ 252, 253, 255, 255 };
    Color bord = sel ? Color{ 42, 138, 232, 255 } : Color{ 186, 198, 220, 255 };
    DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, fill);
    DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height, bord);
    if (sel) {
        // Signature Ridge Racer PSP thin racing-orange left accent bar
        DrawRectangle((int)r.x + 1, (int)r.y + 1, 2, (int)r.height - 2, Color{ 238, 92, 34, 255 });
    }
}

static void drawCleanGauge(float x, float y, float w, float h, float frac,
                           Color fill, Color hi) {
    frac = std::max(0.0f, std::min(1.0f, frac));
    DrawRectangle((int)x, (int)y, (int)w, (int)h, Color{ 44, 54, 78, 255 });
    int fw = (int)roundf((w - 2.0f) * frac);
    if (fw > 0) {
        DrawRectangle((int)x + 1, (int)y + 1, fw, (int)h - 2, fill);
        if (h >= 4.0f)
            DrawRectangle((int)x + 1, (int)y + 1, fw, 1, hi);
    }
}

static void drawRrChevronCursor(float x, float y) {
    float bob = sinf(g.totalTime * 8.0f) * 1.0f;
    float cx = floorf(x + bob);
    DrawTriangle({ cx, y + 1 }, { cx, y + 7 }, { cx + 4, y + 4 }, Color{ 238, 92, 34, 255 });
}

// Iconic Lufia II style 9x9 colorful pixel-art command icons
static void drawMenuTabIcon(int slot, float x, float y, bool sel) {
    int ix = (int)x, iy = (int)y;
    Color ink  = Color{ 42, 54, 82, 255 };
    Color blue = sel ? Color{ 22, 108, 218, 255 } : Color{ 68, 134, 212, 255 };
    Color org  = Color{ 238, 92, 34, 255 };
    Color gold = Color{ 244, 188, 44, 255 };
    Color grn  = Color{ 38, 192, 98, 255 };

    if (slot == 0) {
        // Party: 16-bit hero portrait badge
        DrawRectangle(ix + 2, iy + 1, 5, 2, gold);
        DrawRectangle(ix + 2, iy + 3, 5, 3, Color{ 252, 206, 166, 255 });
        DrawRectangle(ix + 1, iy + 6, 7, 2, blue);
        DrawRectangle(ix + 2, iy + 6, 5, 1, org);
    } else if (slot == 1) {
        // Stat: mini colorful bar chart
        DrawRectangle(ix + 1, iy + 7, 7, 1, ink);
        DrawRectangle(ix + 1, iy + 5, 2, 2, grn);
        DrawRectangle(ix + 4, iy + 3, 2, 4, blue);
        DrawRectangle(ix + 7, iy + 2, 1, 5, org);
    } else if (slot == 2) {
        // Items: Lufia red potion flask
        DrawRectangle(ix + 3, iy + 1, 3, 1, ink);
        DrawRectangle(ix + 4, iy + 2, 1, 1, ink);
        DrawRectangle(ix + 2, iy + 3, 5, 5, Color{ 226, 48, 56, 255 });
        DrawRectangle(ix + 3, iy + 4, 1, 2, WHITE);
        DrawRectangleLines(ix + 2, iy + 3, 5, 5, ink);
    } else if (slot == 3) {
        // Equip: sword & blue shield
        DrawRectangle(ix + 4, iy + 2, 4, 5, blue);
        DrawRectangleLines(ix + 4, iy + 2, 4, 5, ink);
        DrawLine(ix + 1, iy + 7, ix + 6, iy + 2, ink);
        DrawLine(ix + 1, iy + 6, ix + 5, iy + 2, Color{ 224, 232, 244, 255 });
        DrawRectangle(ix + 1, iy + 6, 2, 2, gold);
    } else if (slot == 4) {
        // Quest: Lufia parchment scroll with red seal
        DrawRectangle(ix + 2, iy + 1, 5, 7, Color{ 246, 224, 174, 255 });
        DrawRectangleLines(ix + 2, iy + 1, 5, 7, ink);
        DrawRectangle(ix + 3, iy + 3, 3, 1, Color{ 148, 122, 86, 255 });
        DrawRectangle(ix + 5, iy + 5, 2, 2, org);
    } else {
        // Opts: silver/blue gear cog
        DrawRectangle(ix + 2, iy + 2, 5, 5, Color{ 138, 156, 188, 255 });
        DrawRectangleLines(ix + 2, iy + 2, 5, 5, ink);
        DrawRectangle(ix + 4, iy + 1, 1, 7, ink);
        DrawRectangle(ix + 1, iy + 4, 7, 1, ink);
        DrawRectangle(ix + 3, iy + 3, 3, 3, blue);
    }
}

void drawMenuScreen() {
    if (g.menuPage == 7) { drawSoundRoom(); return; }
    if (g.menuPage == 5) { drawShopPage(); return; }
    if (g.menuPage == 6) { drawInnPage(); return; }

    // Crisp slide-in on tab switch (0.11s)
    static int sLastMenuPage = -1;
    static float sSwitchTime = -10.0f;
    if (g.menuPage != sLastMenuPage) {
        sLastMenuPage = g.menuPage;
        sSwitchTime = g.totalTime;
    }
    float animFrac = std::max(0.0f, std::min(1.0f, (g.totalTime - sSwitchTime) / 0.11f));
    float easeOut = 1.0f - (1.0f - animFrac) * (1.0f - animFrac) * (1.0f - animFrac);
    float slideX = floorf((1.0f - easeOut) * 6.0f);

    const Color kInk       = Color{ 34, 44, 68, 255 };
    const Color kMuted     = Color{ 106, 122, 152, 255 };
    const Color kCobalt    = Color{ 22, 108, 218, 255 };
    const Color kAccentOrg = Color{ 238, 92, 34, 255 };
    const Color kEmerald   = Color{ 38, 198, 98, 255 };
    const Color kEmHi      = Color{ 118, 238, 160, 255 };
    const Color kSky       = Color{ 36, 166, 242, 255 };
    const Color kSkyHi     = Color{ 126, 214, 255, 255 };

    drawRrWhiteBackdrop();

    // ---- Left Sidebar: Minimalist White PSP Ridge Racer + Lufia Icon Rail
    drawWhiteRrPanel({ 4, 4, 60, 216 }, false);
    // Clean PAUSE header with blue/orange slash emblem
    DrawRectangle(8, 9, 3, 9, kCobalt);
    DrawRectangle(12, 9, 2, 9, kAccentOrg);
    drawText("PAUSE", 17, 10, kInk, 8);
    DrawLine(8, 22, 60, 22, Color{ 214, 224, 238, 255 });

    Vector2 mousePos = getVirtualMouse();
    const char* tabs[MENU_TAB_COUNT] = { "Party", "Stat", "Items", "Equip", "Quest", "Opts" };
    for (int i = 0; i < MENU_TAB_COUNT; i++) {
        bool sel = (kMenuTabPages[i] == g.menuPage);
        Rectangle r = menuTabRect(i);
        bool hov = CheckCollisionPointRec(mousePos, r);
        if (sel) {
            DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 212, 236, 255, 255 });
            DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 46, 146, 238, 255 });
            DrawRectangle((int)r.x + 1, (int)r.y + 1, 2, (int)r.height - 2, kAccentOrg);
        } else if (hov) {
            DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 238, 244, 252, 255 });
            DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 186, 200, 224, 255 });
        } else {
            DrawLine((int)r.x + 2, (int)(r.y + r.height), (int)(r.x + r.width - 2), (int)(r.y + r.height),
                     Color{ 230, 236, 246, 255 });
        }
        drawMenuTabIcon(i, r.x + 5, r.y + 4, sel);
        drawText(tabs[i], r.x + 16, r.y + 5, sel ? kCobalt : kInk, 8);
    }

    // Minimalist GIL & TIME readout
    DrawLine(8, 150, 60, 150, Color{ 214, 224, 238, 255 });
    char gbuf[32]; snprintf(gbuf, sizeof(gbuf), "%dG", g.gil);
    drawText("GIL", 9, 154, kMuted, 8);
    drawText(fitText(gbuf, 50.0f).c_str(), 9, 163, kInk, 8);
    int mins = (int)(g.runTime / 60.0f), secs = (int)g.runTime % 60;
    char tbuf[24]; snprintf(tbuf, sizeof(tbuf), "%02d:%02d", mins, secs);
    drawText("TIME", 9, 173, kMuted, 8);
    drawText(tbuf, 9, 182, kInk, 8);

    // Clean Back / Close pill button
    Rectangle retR = menuReturnRect();
    bool retHov = CheckCollisionPointRec(mousePos, retR);
    DrawRectangle((int)retR.x, (int)retR.y, (int)retR.width, (int)retR.height,
                  retHov ? kAccentOrg : Color{ 244, 247, 252, 255 });
    DrawRectangleLines((int)retR.x, (int)retR.y, (int)retR.width, (int)retR.height,
                       retHov ? kAccentOrg : Color{ 176, 190, 214, 255 });
    drawTextCentered("CLOSE", retR.x + retR.width * 0.5f, retR.y + 4,
                     retHov ? WHITE : kInk, 8);

    // ---- Right Main White Panel
    drawWhiteRrPanel({ MENU_BODY_X, 4, MENU_BODY_W, 216 }, false);

    // ---- Page 8: Character Stat Sheet (level, XP to next level, stats, gear, skills)
    if (g.menuPage == 8) {
        if (!heroJoined(g.equipHero)) g.equipHero = 0;
        for (int i = 0; i < 3; i++) {
            Rectangle r = equipHeroRect(i);
            bool joined = heroJoined(i);
            bool sel = joined && (i == g.equipHero);
            if (joined) {
                DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                              sel ? kCobalt : Color{ 244, 247, 252, 255 });
                DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                                   sel ? kCobalt : Color{ 186, 198, 220, 255 });
                if (sel) DrawRectangle((int)r.x + 1, (int)(r.y + r.height - 2), (int)r.width - 2, 2, kAccentOrg);
                drawTextCentered(heroName(g.party[i].klass), r.x + r.width * 0.5f, r.y + 4,
                                 sel ? WHITE : kInk, 8);
            } else {
                DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 246, 248, 252, 255 });
                DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 214, 222, 236, 255 });
                drawTextCentered("---", r.x + r.width * 0.5f, r.y + 4, Color{ 176, 188, 210, 255 }, 8);
            }
        }
        const Hero& h = g.party[g.equipHero];

        // 1. Portrait, class, level, status & HP/MP bars
        Rectangle hdr{ MENU_IN_X + slideX, 29, MENU_IN_W, 48 };
        drawWhiteCard(hdr, true);
        int faceIdx = (h.klass == KLASS_KNIGHT) ? FACE_KNIGHT
                    : (h.klass == KLASS_MAGE ? FACE_MAGE : FACE_CLERIC);
        Texture2D& f = g.assets.face[faceIdx];
        DrawRectangle((int)hdr.x + 5, (int)hdr.y + 7, 34, 34, WHITE);
        DrawRectangleLines((int)hdr.x + 5, (int)hdr.y + 7, 34, 34, Color{ 118, 140, 178, 255 });
        if (f.id) DrawTexturePro(f, { 0, 0, (float)f.width, (float)f.height },
                                 { hdr.x + 6, hdr.y + 8, 32, 32 }, { 0, 0 }, 0.0f,
                                 h.ko ? Color{ 160, 165, 180, 255 } : WHITE);
        // Iconic Lufia blue diamond jewel at portrait corner
        DrawRectangle((int)hdr.x + 4, (int)hdr.y + 38, 4, 4, kCobalt);
        DrawRectangle((int)hdr.x + 5, (int)hdr.y + 39, 2, 2, kSkyHi);

        char buf[96];
        snprintf(buf, sizeof(buf), "%s - %s", heroName(h.klass), klassName(h.klass));
        drawText(fitText(buf, 96.0f).c_str(), hdr.x + 42, hdr.y + 3, kInk, 8);
        const char* rowLbl = (h.row == 0) ? "FRONT" : "BACK";
        float rw = measureText(rowLbl, 8).x;
        drawText(rowLbl, hdr.x + hdr.width - rw - 4, hdr.y + 3,
                 h.row == 0 ? kCobalt : kMuted, 8);

        snprintf(buf, sizeof(buf), "Lv.%d", h.level);
        drawText(buf, hdr.x + 42, hdr.y + 13, kCobalt, 8);
        const char* stLbl = h.ko ? "K.O." : (h.poisoned ? "PSN" : "OK");
        Color stCol = h.ko ? Color{ 220, 48, 56, 255 }
                    : (h.poisoned ? Color{ 156, 76, 220, 255 } : Color{ 28, 168, 86, 255 });
        float sw = measureText(stLbl, 8).x;
        drawText(stLbl, hdr.x + hdr.width - sw - 4, hdr.y + 13, stCol, 8);

        snprintf(buf, sizeof(buf), "HP %d/%d", h.hp, h.maxHp);
        drawText(buf, hdr.x + 42, hdr.y + 22, kInk, 8);
        drawCleanGauge(hdr.x + 42, hdr.y + 31, hdr.width - 47, 4,
                       (float)h.hp / (float)std::max(1, h.maxHp), kEmerald, kEmHi);

        snprintf(buf, sizeof(buf), "MP %d/%d", h.mp, h.maxMp);
        drawText(buf, hdr.x + 42, hdr.y + 36, kMuted, 8);
        drawCleanGauge(hdr.x + 42, hdr.y + 43, hdr.width - 47, 4,
                       (float)h.mp / (float)std::max(1, h.maxMp), kSky, kSkyHi);

        // 2. Experience & Next Level bar
        int need = std::max(1, xpToNext(h));
        int rem  = std::max(0, need - h.xp);
        float xpPct = std::max(0.0f, std::min(1.0f, (float)h.xp / (float)need));
        Rectangle xpBox{ MENU_IN_X + slideX, 81, MENU_IN_W, 27 };
        drawWhiteCard(xpBox, false);
        snprintf(buf, sizeof(buf), "EXP %d/%d", h.xp, need);
        drawText(fitText(buf, 96.0f).c_str(), xpBox.x + 5, xpBox.y + 4, kInk, 8);
        snprintf(buf, sizeof(buf), "NEXT %d", rem);
        float nw = measureText(buf, 8).x;
        drawText(buf, xpBox.x + xpBox.width - nw - 5, xpBox.y + 4, kAccentOrg, 8);
        drawCleanGauge(xpBox.x + 5, xpBox.y + 15, xpBox.width - 10, 6, xpPct,
                       Color{ 242, 158, 42, 255 }, Color{ 255, 214, 122, 255 });

        // 3. Total combat stats + equipment bonuses
        Rectangle stBox{ MENU_IN_X + slideX, 112, MENU_IN_W, 33 };
        drawWhiteCard(stBox, false);
        int totA = heroAtk(h), totD = heroDef(h), totM = heroMag(h), totS = heroSpd(h);
        auto drawStatCell = [&](float cx, float cy, const char* lbl, int tot, int base) {
            int bonus = tot - base;
            drawText(lbl, cx, cy, kMuted, 8);
            char vb[24]; snprintf(vb, sizeof(vb), "%d", tot);
            drawText(vb, cx + 26, cy, kInk, 8);
            if (bonus > 0) {
                char bb[24]; snprintf(bb, sizeof(bb), "+%d", bonus);
                drawText(bb, cx + 26 + measureText(vb, 8).x + 3, cy, Color{ 28, 168, 86, 255 }, 8);
            }
        };
        drawStatCell(stBox.x + 6,  stBox.y + 6,  "ATK", totA, h.atk);
        drawStatCell(stBox.x + 92, stBox.y + 6,  "DEF", totD, h.def);
        drawStatCell(stBox.x + 6,  stBox.y + 19, "MAG", totM, h.mag);
        drawStatCell(stBox.x + 92, stBox.y + 19, "SPD", totS, h.spd);
        DrawLine((int)(stBox.x + 86), (int)(stBox.y + 4),
                 (int)(stBox.x + 86), (int)(stBox.y + stBox.height - 4),
                 Color{ 214, 224, 238, 255 });

        // 4. Compact 2x2 equipped gear summary
        Rectangle eqBox{ MENU_IN_X + slideX, 149, MENU_IN_W, 27 };
        drawWhiteCard(eqBox, false);
        const char* slotTag[4] = { "W:", "S:", "A:", "R:" };
        int eqIds[4] = { h.weapon, h.shield, h.armor, h.accessory };
        for (int s = 0; s < 4; s++) {
            float ex = eqBox.x + 5 + (s & 1) * 85.0f;
            float ey = eqBox.y + 4 + (s >> 1) * 11.0f;
            drawText(slotTag[s], ex, ey, kCobalt, 8);
            if (eqIds[s] >= 0) {
                drawText(fitText(itemDef(eqIds[s]).name, 69.0f).c_str(),
                         ex + 12, ey, kInk, 8);
            } else {
                drawText("--", ex + 12, ey, Color{ 170, 182, 206, 255 }, 8);
            }
        }

        // 5. Known skills + next unlock level
        Rectangle skBox{ MENU_IN_X + slideX, 180, MENU_IN_W, 21 };
        drawWhiteCard(skBox, false);
        SpellList known = spellsFor(h.klass, h.level);
        SpellList all   = spellsFor(h.klass, 99);
        std::string sline;
        for (int i = 0; i < known.count; i++) {
            if (i > 0) sline += ", ";
            sline += known.spells[i].name;
        }
        drawText("SKL", skBox.x + 5, skBox.y + 2, kAccentOrg, 8);
        drawText(fitText(sline.empty() ? "None" : sline.c_str(), skBox.width - 30.0f).c_str(),
                 skBox.x + 25, skBox.y + 2, kInk, 8);
        if (known.count < all.count && all.spells) {
            const SpellDef& nxt = all.spells[known.count];
            snprintf(buf, sizeof(buf), "Next: %s (Lv.%d)", nxt.name, nxt.level);
            drawText(fitText(buf, skBox.width - 10.0f).c_str(),
                     skBox.x + 5, skBox.y + 11, kMuted, 8);
        } else {
            drawText("All skills learned", skBox.x + 5, skBox.y + 11, Color{ 28, 168, 86, 255 }, 8);
        }

        drawText("UP/DN hero  L/R tab", MENU_IN_X, MENU_FOOT_Y, kMuted, 8);
    }

    // ---- Page 0: Party (Minimalist White Cards + Lufia Portraits & Row Pills)
    else if (g.menuPage == 0) {
        if (!heroJoined(g.menuIndex)) g.menuIndex = 0;
        for (int i = 0; i < 3; i++) {
            Rectangle card = partyCardRect(i);
            card.x += slideX;
            if (!heroJoined(i)) {
                DrawRectangle((int)card.x, (int)card.y, (int)card.width, (int)card.height, Color{ 246, 248, 252, 255 });
                DrawRectangleLines((int)card.x, (int)card.y, (int)card.width, (int)card.height, Color{ 208, 218, 234, 255 });
                const char* who = (i == 1) ? "Iris  (Mage)" : "Pip  (Cleric)";
                const char* where = (i == 1)
                    ? "Scouting Hollow Tunnel"
                    : "Waiting in Elmswick sq.";
                drawText(who, card.x + 10, card.y + 12, kMuted, 8);
                drawText("NOT YET IN CREW", card.x + 10, card.y + 24, kAccentOrg, 8);
                drawText(where, card.x + 10, card.y + 38, Color{ 142, 156, 184, 255 }, 8);
                continue;
            }
            const Hero& h = g.party[i];
            bool sel = (i == g.menuIndex);
            drawWhiteCard(card, sel);

            // Lufia-style crisp portrait frame with blue diamond corner jewel
            DrawRectangle((int)card.x + 6, (int)card.y + 10, 30, 30, WHITE);
            DrawRectangleLines((int)card.x + 6, (int)card.y + 10, 30, 30,
                               sel ? kCobalt : Color{ 132, 150, 184, 255 });
            Texture2D& f = g.assets.face[i == 0 ? FACE_KNIGHT : (i == 1 ? FACE_MAGE : FACE_CLERIC)];
            if (f.id) DrawTexturePro(f, { 0, 0, (float)f.width, (float)f.height },
                                     { card.x + 7, card.y + 11, 28, 28 }, { 0, 0 }, 0.0f,
                                     h.ko ? Color{ 160, 165, 180, 255 } : WHITE);
            DrawRectangle((int)card.x + 5, (int)card.y + 37, 4, 4, kCobalt);
            DrawRectangle((int)card.x + 6, (int)card.y + 38, 2, 2, kSkyHi);

            char line[96];
            snprintf(line, sizeof(line), "%s", heroName(h.klass));
            drawText(line, card.x + 40, card.y + 4, kInk, 8);

            // FRONT / BACK pill badge
            const char* rowLabel = (h.row == 0) ? "FRONT" : "BACK";
            float rw = measureText(rowLabel, 8).x;
            Rectangle pill{ card.x + card.width - rw - 10, card.y + 3, rw + 6, 11 };
            if (h.row == 0) {
                DrawRectangle((int)pill.x, (int)pill.y, (int)pill.width, (int)pill.height, kCobalt);
                drawText(rowLabel, pill.x + 3, pill.y + 2, WHITE, 8);
            } else {
                DrawRectangle((int)pill.x, (int)pill.y, (int)pill.width, (int)pill.height, WHITE);
                DrawRectangleLines((int)pill.x, (int)pill.y, (int)pill.width, (int)pill.height, Color{ 168, 182, 208, 255 });
                drawText(rowLabel, pill.x + 3, pill.y + 2, kInk, 8);
            }

            snprintf(line, sizeof(line), "Lv.%d", h.level);
            drawText(line, card.x + 40, card.y + 14, kCobalt, 8);
            if (h.ko) drawText("K.O.", card.x + card.width - 28, card.y + 15, Color{ 220, 48, 56, 255 }, 8);
            else if (h.poisoned) drawText("PSN", card.x + card.width - 28, card.y + 15, Color{ 156, 76, 220, 255 }, 8);

            snprintf(line, sizeof(line), "HP %d/%d", h.hp, h.maxHp);
            drawText(line, card.x + 40, card.y + 24, kInk, 8);
            drawCleanGauge(card.x + 40, card.y + 33, 128, 4, (float)h.hp / std::max(1, h.maxHp),
                           kEmerald, kEmHi);
            snprintf(line, sizeof(line), "MP %d/%d", h.mp, h.maxMp);
            drawText(line, card.x + 40, card.y + 40, kMuted, 8);
            drawCleanGauge(card.x + 40, card.y + 49, 128, 4, (float)h.mp / std::max(1, h.maxMp),
                           kSky, kSkyHi);
        }
        drawText("ENTER: toggle row", MENU_IN_X, MENU_FOOT_Y, kMuted, 8);
    }

    // ---- Page 1: Items
    else if (g.menuPage == 1) {
        drawText("ITEMS", MENU_IN_X, 8, kInk, 8);
        DrawRectangle((int)MENU_IN_X, 18, 36, 2, kCobalt);
        DrawRectangle((int)MENU_IN_X + 38, 18, 12, 2, kAccentOrg);
        DrawLine((int)MENU_IN_X + 52, 19, (int)(MENU_IN_X + MENU_IN_W), 19, Color{ 214, 224, 238, 255 });
        auto items = ownedItems();
        int n = (int)items.size();
        if (n == 0) {
            drawText("Your bag is empty.", MENU_IN_X + 4, 60, kMuted, 8);
        } else {
            int scroll = std::max(0, g.menuIndex - 8);
            for (int row = 0; row < 9 && scroll + row < n; row++) {
                int idx = scroll + row;
                int id = items[idx];
                Rectangle r = itemRowRect(row);
                r.x += slideX;
                bool sel = (idx == g.menuIndex);
                if (sel) {
                    DrawRectangle((int)r.x, (int)r.y, (int)r.width, 15, Color{ 212, 236, 255, 255 });
                    DrawRectangle((int)r.x + 1, (int)r.y + 1, 2, 13, kAccentOrg);
                    DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, 15, Color{ 46, 146, 238, 255 });
                    drawRrChevronCursor(r.x + 4, r.y + 3);
                }
                const ItemDef& d = itemDef(id);
                drawItemIcon(id, r.x + 12, r.y + 1, 12);
                drawText(fitText(d.name, 120.0f).c_str(), r.x + 28, r.y + 4, sel ? kCobalt : kInk, 8);
                char qbuf[16]; snprintf(qbuf, sizeof(qbuf), "x%d", itemCount(id));
                float qw = measureText(qbuf, 8).x;
                drawText(qbuf, r.x + r.width - qw - 2, r.y + 4, sel ? kAccentOrg : kMuted, 8);
            }
            Rectangle d = itemDetailRect();
            DrawLine((int)d.x, (int)d.y - 3, (int)(d.x + d.width), (int)d.y - 3,
                     Color{ 204, 216, 234, 255 });
            if (g.menuIndex >= 0 && g.menuIndex < n)
                drawTextWrapped(itemDef(items[g.menuIndex]).desc, d.x + 1, d.y + 2,
                                d.width - 2, 9, kInk, 8);
        }
        if (g.menuItem >= 0) {
            std::string t = std::string("Use ") + itemDef(g.menuItem).name + " on:";
            drawHeroPicker(t.c_str(), g.menuUseHero);
        }
    }

    // ---- Page 2: Equip (4 dedicated slots: Weapon, Shield, Armor, Accessory)
    else if (g.menuPage == 2) {
        if (!heroJoined(g.equipHero)) g.equipHero = 0;
        g.equipSlot = std::max(0, std::min(3, g.equipSlot));
        for (int i = 0; i < 3; i++) {
            Rectangle r = equipHeroRect(i);
            bool joined = heroJoined(i);
            bool sel = joined && (i == g.equipHero);
            if (joined) {
                DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                              sel ? kCobalt : Color{ 244, 247, 252, 255 });
                DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height,
                                   sel ? kCobalt : Color{ 186, 198, 220, 255 });
                if (sel) DrawRectangle((int)r.x + 1, (int)(r.y + r.height - 2), (int)r.width - 2, 2, kAccentOrg);
                drawTextCentered(heroName(g.party[i].klass), r.x + r.width * 0.5f, r.y + 4,
                                 sel ? WHITE : kInk, 8);
            } else {
                DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 246, 248, 252, 255 });
                DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 214, 222, 236, 255 });
                drawTextCentered("---", r.x + r.width * 0.5f, r.y + 4, Color{ 176, 188, 210, 255 }, 8);
            }
        }
        const Hero& h = g.party[g.equipHero];
        char stats[64];
        snprintf(stats, sizeof(stats), "A%d D%d M%d S%d",
                 heroAtk(h), heroDef(h), heroMag(h), heroSpd(h));
        drawText(stats, MENU_IN_X, 30, kCobalt, 8);

        const char* sname[4] = { "Weapon", "Shield", "Armor", "Accessory" };
        int cur[4] = { h.weapon, h.shield, h.armor, h.accessory };
        for (int s = 0; s < 4; s++) {
            Rectangle r = equipSlotRect(s);
            r.x += slideX;
            bool sel = (g.equipSlot == s);
            drawWhiteCard(r, sel);
            drawText(sname[s], r.x + 6, r.y + 3, sel ? kCobalt : kMuted, 8);
            if (cur[s] >= 0) {
                drawItemIcon(cur[s], r.x + 6, r.y + 12, 13);
                drawText(fitText(itemDef(cur[s]).name, 142.0f).c_str(), r.x + 22, r.y + 14, kInk, 8);
            } else {
                drawText("- None -", r.x + 8, r.y + 14, Color{ 162, 174, 198, 255 }, 8);
            }
        }
        if (cur[g.equipSlot] >= 0) {
            const ItemDef& sd = itemDef(cur[g.equipSlot]);
            char bonus[64] = "";
            int pos = 0;
            if (sd.atk) pos += snprintf(bonus + pos, sizeof(bonus) - (size_t)pos, "ATK+%d ", sd.atk);
            if (sd.def) pos += snprintf(bonus + pos, sizeof(bonus) - (size_t)pos, "DEF+%d ", sd.def);
            if (sd.mag) pos += snprintf(bonus + pos, sizeof(bonus) - (size_t)pos, "MAG+%d ", sd.mag);
            if (sd.spd) pos += snprintf(bonus + pos, sizeof(bonus) - (size_t)pos, "SPD+%d",  sd.spd);
            if (bonus[0]) {
                drawText(bonus, MENU_IN_X, 166, kAccentOrg, 8);
            }
            std::string note(sd.desc);
            size_t dot = note.find('.');
            if (dot != std::string::npos && dot > 4) note = note.substr(0, dot + 1);
            drawText(fitText(note.c_str(), MENU_IN_W).c_str(),
                     MENU_IN_X, 179, kMuted, 8);
        }

        if (g.equipIndex >= 0) {
            auto cands = equippableForSlot(g.equipSlot);
            int total = (int)cands.size() + 1;
            int scroll = std::max(0, std::min(std::max(0, total - 8), g.equipIndex - 3));
            DrawRectangle(24, 48, 208, 164, Fade(Color{ 20, 30, 56, 255 }, 0.35f));
            drawWhiteRrPanel({ 28, 48, 200, 160 }, true);
            char hdr[40];
            snprintf(hdr, sizeof(hdr), "CHOOSE %s", sname[g.equipSlot]);
            drawText(hdr, 34, 54, kCobalt, 8);
            for (int row = 0; row < 8 && scroll + row < total; row++) {
                int idx = scroll + row;
                Rectangle r = equipCandRect(row);
                bool sel = (idx == g.equipIndex);
                if (sel) {
                    DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 212, 236, 255, 255 });
                    DrawRectangle((int)r.x + 1, (int)r.y + 1, 2, (int)r.height - 2, kAccentOrg);
                    DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 46, 146, 238, 255 });
                }
                if (idx < (int)cands.size()) {
                    drawItemIcon(cands[idx], r.x + 4, r.y + 1, 14);
                    drawText(fitText(itemDef(cands[idx]).name, 152.0f).c_str(), r.x + 22, r.y + 4, kInk, 8);
                } else {
                    drawText("[Unequip]", r.x + 6, r.y + 4, Color{ 212, 64, 64, 255 }, 8);
                }
            }
        }
    }

    // ---- Page 3: Quests + the Survey
    else if (g.menuPage == 3) {
        const char* jt[2] = { "QUESTS", "SURVEY" };
        for (int i = 0; i < 2; i++) {
            Rectangle tr = questTabRect2(i);
            bool sel = (i == g.journalTab);
            DrawRectangle((int)tr.x, (int)tr.y, (int)tr.width, (int)tr.height,
                          sel ? kCobalt : Color{ 244, 247, 252, 255 });
            DrawRectangleLines((int)tr.x, (int)tr.y, (int)tr.width, (int)tr.height,
                               sel ? kCobalt : Color{ 186, 198, 220, 255 });
            if (sel) DrawRectangle((int)tr.x + 1, (int)(tr.y + tr.height - 2), (int)tr.width - 2, 2, kAccentOrg);
            drawTextCentered(jt[i], tr.x + tr.width * 0.5f, tr.y + 4,
                             sel ? WHITE : kInk, 8);
        }
        if (g.journalTab == 1) {
            atlasJournalDraw(uiOx(), uiOy());
            return;
        }
        for (int q = 0; q < QUEST_COUNT; q++) {
            Rectangle r = questRowRect(q);
            r.x += slideX;
            bool sel = (q == g.menuIndex);
            int st = g.quests[q].state;
            Color stateCol = (st == QS_DONE) ? Color{ 28, 178, 92, 255 }
                           : (st == QS_ACTIVE ? kAccentOrg : Color{ 164, 178, 204, 255 });
            if (sel) {
                DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 212, 236, 255, 255 });
                DrawRectangleLines((int)r.x, (int)r.y, (int)r.width, (int)r.height, Color{ 46, 146, 238, 255 });
                drawRrChevronCursor(r.x + 2, r.y + 3);
            }
            DrawRectangle((int)r.x + 10, (int)r.y + 5, 3, 3, stateCol);
            drawText(fitText(questTitle(q), 154.0f).c_str(), r.x + 17, r.y + 3,
                     sel ? kCobalt : kInk, 8);
        }

        int q = std::max(0, std::min(QUEST_COUNT - 1, g.menuIndex));
        Rectangle d = questDetailRect();
        d.x += slideX;
        drawWhiteCard(d, false);
        int st = g.quests[q].state;
        const char* badge = (st == QS_DONE) ? "COMPLETE"
                          : (st == QS_ACTIVE ? "ACTIVE" : "AVAILABLE");
        Color bc = (st == QS_DONE) ? Color{ 28, 178, 92, 255 }
                 : (st == QS_ACTIVE ? kAccentOrg : kMuted);
        drawText(badge, d.x + 4, d.y + 4, bc, 8);
        drawTextWrapped(questGoalText(q), d.x + 4, d.y + 16, d.width - 8, 9, kInk, 8);

        std::string prog;
        uint32_t seed = g.worldSeed ? g.worldSeed : 1337u;
        float owX = townActive() ? (float)g.currentTownOwTx
                  : (dungeonActive() ? g.owReturnX : g.px);
        float owY = townActive() ? (float)g.currentTownOwTy
                  : (dungeonActive() ? g.owReturnY : g.py);
        if (q == QUEST_SLIMES && st == QS_ACTIVE)
            prog = "Progress " + std::to_string(std::min(6, g.slimesSlain)) + "/6";
        else if (q == QUEST_LOCKET && st == QS_ACTIVE) {
            auto lk = apfa::owLocketSite(seed);
            prog = g.locketFound ? "Return to Maren in Elmswick"
                                 : "Token: " + compassHint(owX, owY, (float)lk.tx, (float)lk.ty);
        } else if (q == QUEST_CROWN && st == QS_ACTIVE) {
            auto bc2 = apfa::owBossCastle(seed);
            prog = (itemCount(IT_CROWN) > 0 || g.bossDefeated)
                 ? "Return to Chief Rowan"
                 : "Works Garage: " + compassHint(owX, owY, (float)bc2.tx, (float)bc2.ty);
        } else if (q == QUEST_DEEP && st == QS_ACTIVE) {
            auto sc = apfa::owStartCavern(seed);
            prog = (itemCount(IT_STAR_METAL) > 0 || g.quests[QUEST_DEEP].progress > 0)
                 ? "Return to Nell at the forge"
                 : "Hollow Tunnel: " + compassHint(owX, owY, (float)sc.tx, (float)sc.ty);
        } else if (q == QUEST_TIDE && st == QS_ACTIVE) {
            if (g.tideFound >= TIDE_ISLANDS) {
                prog = "All 3 lit - return to Skipper Bel";
            } else if (!g.hasBoat) {
                prog = "Tidewells " + std::to_string(g.tideFound) + "/" + std::to_string(TIDE_ISLANDS) + " - see Bel";
            } else {
                int nextIsle = 0;
                for (int i = 0; i < TIDE_ISLANDS; ++i) {
                    if (!(g.tideMask & (1 << i))) { nextIsle = i; break; }
                }
                auto ti = apfa::owTideIsland(seed, nextIsle);
                prog = "Tidewells " + std::to_string(g.tideFound) + "/" + std::to_string(TIDE_ISLANDS)
                     + " - Next: " + compassHint(owX, owY, (float)ti.tx, (float)ti.ty);
            }
        }
        if (!prog.empty())
            drawText(fitText(prog, d.width - 8).c_str(), d.x + 4, d.y + 74, kCobalt, 8);
        if (st == QS_DONE)
            drawText("Errand complete.", d.x + 4, d.y + 74, Color{ 28, 178, 92, 255 }, 8);

        // Act 1 crew recruitment progress note
        std::string crewNote;
        if (!heroJoined(2)) {
            crewNote = "Crew " + std::to_string(partyCount()) + "/3: Find Pip in Elmswick";
        } else if (!heroJoined(1)) {
            auto sc = apfa::owStartCavern(seed);
            crewNote = "Crew " + std::to_string(partyCount()) + "/3: Iris at Tunnel (" + compassHint(owX, owY, (float)sc.tx, (float)sc.ty) + ")";
        } else {
            crewNote = "Crew 3/3: Ready for Route 765!";
        }
        drawText(fitText(crewNote, d.width - 8).c_str(), d.x + 4, d.y + 86,
                 partyCount() == 3 ? Color{ 28, 178, 92, 255 } : kAccentOrg, 8);

        char stat[64];
        snprintf(stat, sizeof(stat), "Time %02d:%02d  Foes %d", mins, secs, g.defeatedCount);
        drawText(stat, MENU_IN_X, 208, kMuted, 8);
    }

    // ---- Page 4: Options & Save/Load
    else if (g.menuPage == 4) {
        drawText("OPTIONS", MENU_IN_X, 8, kInk, 8);
        DrawRectangle((int)MENU_IN_X, 18, 36, 2, kCobalt);
        DrawRectangle((int)MENU_IN_X + 38, 18, 12, 2, kAccentOrg);
        DrawLine((int)MENU_IN_X + 52, 19, (int)(MENU_IN_X + MENU_IN_W), 19, Color{ 214, 224, 238, 255 });
        const char* rows[9] = {
            "Save Adventure",
            g.saveExists ? "Load Adventure" : "Load Save (none)",
            g.musicOn ? "Music: ON" : "Music: OFF",
            g.waitBattle ? "ATB: WAIT" : "ATB: ACTIVE",
            "Fullscreen",
            g.crtOn ? "CRT: ON" : "CRT: OFF",
            "Controls & Tips",
            "Sound Room",
            "Return to Title",
        };
        for (int i = 0; i < 9; i++) {
            Rectangle r = optionRowRect(i);
            r.x += slideX;
            bool sel = (i == g.optionsIndex);
            drawWhiteCard(r, sel);
            Color c = (i == 8) ? Color{ 216, 54, 58, 255 }
                               : (sel ? kCobalt : kInk);
            drawText(rows[i], r.x + 13, r.y + 5, c, 8);
            if (sel) drawRrChevronCursor(r.x + 4, r.y + 5);
        }
        if (gShowControlsModal) {
            DrawRectangle(0, 0, g.vw, g.vh, Fade(Color{ 20, 30, 56, 255 }, 0.35f));
            drawWhiteRrPanel({ 4, 4, 248, 216 }, true);
            drawTextCentered("CONTROLS & TIPS", g.vw * 0.5f, 12, kCobalt, 8);
            const char* help[] = {
                "Left-click: walk or sail",
                "Right-click: menu / back",
                "WASD / Arrows: walk",
                "M: travel map",
                "ESC / TAB: pause menu",
                "In battle: click commands",
                "F11 / Alt+Enter: fullscreen",
                "Meet the crew in pit lane.",
                "North Highway leads to the",
                "Works Garage / Last Corner.",
            };
            for (int i = 0; i < 10; i++)
                drawText(help[i], 12, 28 + i * 14, kInk, 8);
        }
    }

    drawToast();
}
