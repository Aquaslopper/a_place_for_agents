#include "game.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

enum BuilderTab {
    BTAB_CLASS = 0,
    BTAB_FACE  = 1,
    BTAB_WALK  = 2,
    BTAB_NAME  = 3,
    BTAB_COUNT
};

// Display order in the 2x3 class build grid (top 4 match classic Warrior/Mage/Rogue/Paladin).
static const int kClassGrid[KLASS_COUNT] = {
    KLASS_KNIGHT, KLASS_MAGE,
    KLASS_ROGUE,  KLASS_PALADIN,
    KLASS_CLERIC, KLASS_RANGER
};

static const char* const kRandomNames[] = {
    "Aldric", "Iris", "Pip", "Vex", "Freya", "Rowan",
    "Bram", "Lyra", "Cael", "Dorn", "Sera", "Kael",
    "Nyx", "Tamsin", "Orin", "Mirel", "Garrick", "Sylvie",
    "Corvin", "Elara", "Thane", "Astrid", "Fenn", "Isolde",
    "Cedric", "Mira", "Torin", "Wren", "Gideon", "Yuki"
};
static constexpr int kRandomNameCount = (int)(sizeof(kRandomNames) / sizeof(kRandomNames[0]));

static const char* const kClassPresets[KLASS_COUNT][4] = {
    { "Aldric", "Garrick", "Thane",  "Bram"   }, // Warrior
    { "Iris",   "Elara",   "Corvin", "Mirel"  }, // Mage
    { "Pip",    "Sera",    "Cedric", "Isolde" }, // Cleric
    { "Vex",    "Nyx",     "Fenn",   "Kael"   }, // Rogue
    { "Freya",  "Astrid",  "Dorn",   "Gideon" }, // Paladin
    { "Rowan",  "Lyra",    "Wren",   "Torin"  }, // Ranger
};

struct PartyBuilderState {
    Hero draft[3]{};
    int slot = 0;            // 0..2 active party member
    int tab = BTAB_CLASS;    // BTAB_*
    int facePage = 0;        // 0..1 (16 portraits per page, 32 total)
    int walkPage = 0;        // 0..1 (16 walk sprites per page, 32 total)
    int walkDir = 0;         // 0=down, 1=right, 2=up, 3=left for WALK grid
    int hoverKlass = -1;     // live stat-diff preview on CLASS tab
    int keyCursor = 0;       // 0..27 cursor on NAME letter grid
    bool upperCase = true;   // letter grid case toggle (auto-lowers after first letter)
    bool editingName = false;// direct typing active via left-column name box
    float animT = 0.0f;
    int randCursor = 0;
};

static PartyBuilderState S;

// ---- exact 1:1 native 256x224 geometry ----
static constexpr Rectangle kOuterWin   { 0, 0, 256, 224 };
static constexpr float     kTopDivY    = 24.0f;
static constexpr float     kBotDivY    = 199.0f;

static Rectangle heroTabRect(int i) {
    return { 7.0f + i * 81.0f, 7.0f, 79.0f, 15.0f };
}
static constexpr Rectangle kNameBox    { 7, 27, 92, 16 };
static constexpr Rectangle kLookBox    { 7, 45, 92, 56 };
static constexpr Rectangle kFacePrev   { 11, 49, 48, 48 };
static constexpr Rectangle kWalkStage  { 63, 49, 32, 40 };
static constexpr Rectangle kVitalBox   { 7, 103, 92, 44 };
static constexpr Rectangle kStatBox    { 7, 149, 92, 47 };

static Rectangle modeTabRect(int t) {
    static const float xs[BTAB_COUNT] = { 102, 143, 178, 214 };
    static const float ws[BTAB_COUNT] = { 40,  34,  35,  34  };
    return { xs[t], 27.0f, ws[t], 15.0f };
}
static Rectangle classCardRect(int gridIdx) {
    int col = gridIdx % 2;
    int row = gridIdx / 2;
    return { 102.0f + col * 75.0f, 45.0f + row * 47.0f, 71.0f, 44.0f };
}
static constexpr Rectangle kClassInfo  { 102, 185, 146, 11 };

static Rectangle faceCellRect(int localIdx) {
    int col = localIdx % 4;
    int row = localIdx / 4;
    return { 104.0f + col * 36.0f, 46.0f + row * 34.0f, 32.0f, 32.0f };
}
static constexpr Rectangle kFacePrevPg { 102, 183, 14, 13 };
static constexpr Rectangle kFaceNextPg { 144, 183, 14, 13 };
static constexpr Rectangle kFaceSync   { 163, 183, 85, 13 };

static Rectangle walkCellRect(int localIdx) {
    int col = localIdx % 4;
    int row = localIdx / 4;
    return { 102.0f + col * 37.0f, 46.0f + row * 34.0f, 35.0f, 33.0f };
}
static constexpr Rectangle kWalkPrevPg { 102, 183, 14, 13 };
static constexpr Rectangle kWalkNextPg { 141, 183, 14, 13 };
static constexpr Rectangle kWalkTurn   { 159, 183, 36, 13 };
static constexpr Rectangle kWalkSync   { 198, 183, 50, 13 };

static Rectangle keyCellRect(int idx) {
    int col = idx % 7;
    int row = idx / 7;
    return { 102.0f + col * 21.0f, 60.0f + row * 19.0f, 20.0f, 18.0f };
}
static constexpr Rectangle kKeyCase    { 102, 138, 28, 15 };
static constexpr Rectangle kKeySpace   { 132, 138, 27, 15 };
static constexpr Rectangle kKeyDel     { 161, 138, 27, 15 };
static constexpr Rectangle kKeyClr     { 190, 138, 27, 15 };
static constexpr Rectangle kKeyRnd     { 219, 138, 29, 15 };
static Rectangle presetRect(int i) {
    int col = i % 2;
    int row = i / 2;
    return { 102.0f + col * 75.0f, 157.0f + row * 20.0f, 71.0f, 18.0f };
}

static constexpr Rectangle kBtnBack    { 7,   201, 44, 15 };
static constexpr Rectangle kBtnRandom  { 54,  201, 56, 15 };
static constexpr Rectangle kBtnNext    { 113, 201, 60, 15 };
static constexpr Rectangle kBtnEmbark  { 176, 201, 72, 15 };

static void applyClassKeepingLook(Hero& h, int newKlass) {
    char savedName[16]{};
    memcpy(savedName, h.name, sizeof(savedName));
    int savedPortrait = h.portrait;
    int savedSprite   = h.sprite;
    h = makeStarterHero(newKlass, savedName[0] ? savedName : heroName(newKlass),
                        savedPortrait, savedSprite);
}

static void syncPagesToHero(const Hero& h) {
    S.facePage = (h.portrait >= 16) ? 1 : 0;
    S.walkPage = (h.sprite   >= 16) ? 1 : 0;
}

static void appendNameChar(Hero& h, char ch) {
    int len = (int)strlen(h.name);
    if (len >= HERO_NAME_MAX) {
        playSoundIf(g.assets.cancel);
        return;
    }
    if (len == 0 && ch == ' ') return;
    h.name[len] = ch;
    h.name[len + 1] = '\0';
    if (len == 0 && std::isalpha((unsigned char)ch)) S.upperCase = false;
    playSoundIf(g.assets.cursor);
}

static void backspaceName(Hero& h) {
    int len = (int)strlen(h.name);
    if (len <= 0) return;
    h.name[len - 1] = '\0';
    if (len - 1 == 0) S.upperCase = true;
    playSoundIf(g.assets.cancel);
}

static const char* pickUnusedRandomName(int slotIdx) {
    for (int tries = 0; tries < kRandomNameCount; ++tries) {
        int idx = (GetRandomValue(0, kRandomNameCount - 1) + S.randCursor++) % kRandomNameCount;
        const char* cand = kRandomNames[idx];
        bool taken = false;
        for (int i = 0; i < 3; ++i) {
            if (i != slotIdx && strcmp(S.draft[i].name, cand) == 0) { taken = true; break; }
        }
        if (!taken) return cand;
    }
    return kRandomNames[slotIdx % kRandomNameCount];
}

static void randomizeSlot(int slotIdx) {
    int k = GetRandomValue(0, KLASS_COUNT - 1);
    int app = GetRandomValue(0, HERO_PORTRAIT_COUNT - 1);
    // Avoid duplicate portrait across slots when possible
    for (int tries = 0; tries < 12; ++tries) {
        bool used = false;
        for (int i = 0; i < 3; ++i) {
            if (i != slotIdx && S.draft[i].portrait == app) { used = true; break; }
        }
        if (!used) break;
        app = (app + 1) % HERO_PORTRAIT_COUNT;
    }
    const char* nm = pickUnusedRandomName(slotIdx);
    S.draft[slotIdx] = makeStarterHero(k, nm, app, app);
    if (slotIdx == S.slot) {
        syncPagesToHero(S.draft[slotIdx]);
        S.upperCase = false;
    }
}

static void ensureAllNamesNonEmpty() {
    for (int i = 0; i < 3; ++i) {
        // Trim trailing spaces
        int len = (int)strlen(S.draft[i].name);
        while (len > 0 && S.draft[i].name[len - 1] == ' ') S.draft[i].name[--len] = '\0';
        if (len == 0) setHeroName(S.draft[i], heroName(S.draft[i].klass));
    }
}

static int classGridPos(int klass) {
    for (int i = 0; i < KLASS_COUNT; ++i) {
        if (kClassGrid[i] == klass) return i;
    }
    return 0;
}

static char letterKeyChar(int idx, bool upper) {
    if (idx >= 0 && idx < 26) return (char)((upper ? 'A' : 'a') + idx);
    if (idx == 26) return '-';
    return '\'';
}

static void mapDir4(int d4, int& outFacing, bool& outFlip) {
    switch (d4 & 3) {
        case 0: outFacing = 0; outFlip = false; break; // down
        case 1: outFacing = 2; outFlip = false; break; // right
        case 2: outFacing = 1; outFlip = false; break; // up
        default: outFacing = 2; outFlip = true; break; // left
    }
}

static void drawStatRow(float y, const char* label, int totalVal, int gearBonus,
                        bool diffMode, int diffVal) {
    drawText(label, 12.0f, y, UiCol::MUTED, 8);
    char num[16];
    snprintf(num, sizeof(num), "%2d", totalVal);
    drawText(num, 39.0f, y, UiCol::CREAM_HI, 8);
    if (diffMode) {
        if (diffVal != 0) {
            char db[16];
            snprintf(db, sizeof(db), "%+d", diffVal);
            drawText(db, 57.0f, y, diffVal > 0 ? UiCol::POSITIVE : UiCol::DANGER, 8);
        }
    } else if (gearBonus > 0) {
        char gb[16];
        snprintf(gb, sizeof(gb), "+%d", gearBonus);
        drawText(gb, 57.0f, y, UiCol::POSITIVE, 8);
    }
}

static void drawGoldRim(Rectangle r, Color col) {
    int x = (int)floorf(r.x), y = (int)floorf(r.y);
    int w = (int)roundf(r.width), h = (int)roundf(r.height);
    DrawRectangleLines(x - 1, y - 1, w + 2, h + 2, col);
}

} // namespace

void openPartyBuilder() {
    S = PartyBuilderState{};
    S.draft[0] = makeStarterHero(KLASS_KNIGHT, "Aldric",
                                 defaultHeroAppearance(KLASS_KNIGHT),
                                 defaultHeroAppearance(KLASS_KNIGHT));
    S.draft[1] = makeStarterHero(KLASS_MAGE, "Iris",
                                 defaultHeroAppearance(KLASS_MAGE),
                                 defaultHeroAppearance(KLASS_MAGE));
    S.draft[2] = makeStarterHero(KLASS_CLERIC, "Pip",
                                 defaultHeroAppearance(KLASS_CLERIC),
                                 defaultHeroAppearance(KLASS_CLERIC));
    S.slot = 0;
    S.tab = BTAB_CLASS;
    syncPagesToHero(S.draft[0]);
    S.upperCase = false;
    S.editingName = false;
    // Drain any buffered key characters from the title screen confirm keypress.
    while (GetCharPressed() != 0) {}
    g.mode = MODE_PARTY_CREATE;
    g.fade = 1.0f;
    g.fadeDir = -1;
}

void partyBuilderUpdate(float dt) {
    S.animT += dt;
    S.hoverKlass = -1;
    Hero& h = S.draft[S.slot];
    Vector2 m = getVirtualMouse();
    bool click = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    bool typing = S.editingName || (S.tab == BTAB_NAME);

    // ---- mouse hits (always responsive across tabs, slots, and footer) ----
    for (int i = 0; i < 3; ++i) {
        if (CheckCollisionPointRec(m, heroTabRect(i)) && click) {
            if (S.slot != i) {
                ensureAllNamesNonEmpty();
                S.slot = i;
                S.editingName = false;
                syncPagesToHero(S.draft[S.slot]);
                S.upperCase = (S.draft[S.slot].name[0] == '\0');
                playSoundIf(g.assets.cursor);
            }
            return;
        }
    }

    if (CheckCollisionPointRec(m, kNameBox) && click) {
        S.editingName = true;
        S.tab = BTAB_NAME;
        S.upperCase = (h.name[0] == '\0');
        while (GetCharPressed() != 0) {}
        playSoundIf(g.assets.cursor);
        return;
    }
    if (CheckCollisionPointRec(m, kFacePrev) && click) {
        S.editingName = false;
        S.tab = BTAB_FACE;
        syncPagesToHero(h);
        playSoundIf(g.assets.cursor);
        return;
    }
    if (CheckCollisionPointRec(m, kWalkStage) && click) {
        S.editingName = false;
        if (S.tab == BTAB_WALK) S.walkDir = (S.walkDir + 1) & 3;
        else { S.tab = BTAB_WALK; syncPagesToHero(h); }
        playSoundIf(g.assets.cursor);
        return;
    }

    for (int t = 0; t < BTAB_COUNT; ++t) {
        if (CheckCollisionPointRec(m, modeTabRect(t)) && click) {
            S.tab = t;
            S.editingName = (t == BTAB_NAME);
            if (t == BTAB_FACE || t == BTAB_WALK) syncPagesToHero(h);
            if (t == BTAB_NAME) {
                S.upperCase = (h.name[0] == '\0');
                while (GetCharPressed() != 0) {}
            }
            playSoundIf(g.assets.cursor);
            return;
        }
    }

    // Footer buttons
    if (CheckCollisionPointRec(m, kBtnBack) && click) {
        playSoundIf(g.assets.cancel);
        g.mode = MODE_TITLE;
        g.fade = 1.0f;
        g.fadeDir = -1;
        return;
    }
    if (CheckCollisionPointRec(m, kBtnRandom) && click) {
        randomizeSlot(S.slot);
        playSoundIf(g.assets.confirm);
        return;
    }
    if (CheckCollisionPointRec(m, kBtnNext) && click) {
        ensureAllNamesNonEmpty();
        S.slot = (S.slot + 1) % 3;
        S.editingName = false;
        syncPagesToHero(S.draft[S.slot]);
        S.upperCase = (S.draft[S.slot].name[0] == '\0');
        playSoundIf(g.assets.cursor);
        return;
    }
    if (CheckCollisionPointRec(m, kBtnEmbark) && click) {
        ensureAllNamesNonEmpty();
        playSoundIf(g.assets.confirm);
        startNewAdventureWithParty(S.draft);
        return;
    }

    // ---- active right-panel mouse interaction ----
    if (S.tab == BTAB_CLASS) {
        for (int i = 0; i < KLASS_COUNT; ++i) {
            if (CheckCollisionPointRec(m, classCardRect(i))) {
                S.hoverKlass = kClassGrid[i];
                if (click) {
                    applyClassKeepingLook(h, kClassGrid[i]);
                    playSoundIf(g.assets.confirm);
                }
            }
        }
    } else if (S.tab == BTAB_FACE) {
        for (int i = 0; i < 16; ++i) {
            if (CheckCollisionPointRec(m, faceCellRect(i)) && click) {
                h.portrait = S.facePage * 16 + i;
                playSoundIf(g.assets.confirm);
            }
        }
        if (CheckCollisionPointRec(m, kFacePrevPg) && click) {
            S.facePage = (S.facePage + 1) & 1;
            playSoundIf(g.assets.cursor);
        } else if (CheckCollisionPointRec(m, kFaceNextPg) && click) {
            S.facePage = (S.facePage + 1) & 1;
            playSoundIf(g.assets.cursor);
        } else if (CheckCollisionPointRec(m, kFaceSync) && click) {
            h.sprite = h.portrait;
            S.walkPage = (h.sprite >= 16) ? 1 : 0;
            playSoundIf(g.assets.confirm);
        }
    } else if (S.tab == BTAB_WALK) {
        for (int i = 0; i < 16; ++i) {
            if (CheckCollisionPointRec(m, walkCellRect(i)) && click) {
                h.sprite = S.walkPage * 16 + i;
                playSoundIf(g.assets.confirm);
            }
        }
        if (CheckCollisionPointRec(m, kWalkPrevPg) && click) {
            S.walkPage = (S.walkPage + 1) & 1;
            playSoundIf(g.assets.cursor);
        } else if (CheckCollisionPointRec(m, kWalkNextPg) && click) {
            S.walkPage = (S.walkPage + 1) & 1;
            playSoundIf(g.assets.cursor);
        } else if (CheckCollisionPointRec(m, kWalkTurn) && click) {
            S.walkDir = (S.walkDir + 1) & 3;
            playSoundIf(g.assets.cursor);
        } else if (CheckCollisionPointRec(m, kWalkSync) && click) {
            h.portrait = h.sprite;
            S.facePage = (h.portrait >= 16) ? 1 : 0;
            playSoundIf(g.assets.confirm);
        }
    } else if (S.tab == BTAB_NAME) {
        for (int i = 0; i < 28; ++i) {
            if (CheckCollisionPointRec(m, keyCellRect(i))) {
                S.keyCursor = i;
                if (click) appendNameChar(h, letterKeyChar(i, S.upperCase));
            }
        }
        if (CheckCollisionPointRec(m, kKeyCase) && click) {
            S.upperCase = !S.upperCase;
            playSoundIf(g.assets.cursor);
        } else if (CheckCollisionPointRec(m, kKeySpace) && click) {
            appendNameChar(h, ' ');
        } else if (CheckCollisionPointRec(m, kKeyDel) && click) {
            backspaceName(h);
        } else if (CheckCollisionPointRec(m, kKeyClr) && click) {
            h.name[0] = '\0';
            S.upperCase = true;
            playSoundIf(g.assets.cancel);
        } else if (CheckCollisionPointRec(m, kKeyRnd) && click) {
            setHeroName(h, pickUnusedRandomName(S.slot));
            S.upperCase = false;
            playSoundIf(g.assets.confirm);
        }
        for (int i = 0; i < 4; ++i) {
            if (CheckCollisionPointRec(m, presetRect(i)) && click) {
                setHeroName(h, kClassPresets[h.klass][i]);
                S.upperCase = false;
                playSoundIf(g.assets.confirm);
            }
        }
    }

    // ---- physical keyboard controls ----
    if (IsKeyPressed(KEY_TAB)) {
        ensureAllNamesNonEmpty();
        bool rev = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        S.slot = (S.slot + (rev ? 2 : 1)) % 3;
        S.editingName = false;
        syncPagesToHero(S.draft[S.slot]);
        S.upperCase = (S.draft[S.slot].name[0] == '\0');
        playSoundIf(g.assets.cursor);
        return;
    }

    if (typing) {
        // Direct character entry (A-Z, a-z, 0-9, space, hyphen, apostrophe)
        int cp = 0;
        while ((cp = GetCharPressed()) != 0) {
            if (cp >= 32 && cp <= 126) {
                appendNameChar(h, (char)cp);
            }
        }
        if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
            backspaceName(h);
        }
        // Arrow-key navigation on the on-screen letter pad
        if (IsKeyPressed(KEY_LEFT))  { S.keyCursor = (S.keyCursor + 27) % 28; playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_RIGHT)) { S.keyCursor = (S.keyCursor + 1) % 28;  playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_UP))    { S.keyCursor = (S.keyCursor + 21) % 28; playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_DOWN))  { S.keyCursor = (S.keyCursor + 7) % 28;  playSoundIf(g.assets.cursor); }
        if (IsKeyPressed(KEY_ENTER)) {
            ensureAllNamesNonEmpty();
            S.editingName = false;
            S.tab = BTAB_CLASS;
            playSoundIf(g.assets.confirm);
        } else if (IsKeyPressed(KEY_ESCAPE)) {
            ensureAllNamesNonEmpty();
            S.editingName = false;
            S.tab = BTAB_CLASS;
            playSoundIf(g.assets.cancel);
        }
        return;
    }

    // Discard buffered typed chars while outside NAME mode
    while (GetCharPressed() != 0) {}

    if (IsKeyPressed(KEY_ESCAPE)) {
        playSoundIf(g.assets.cancel);
        g.mode = MODE_TITLE;
        g.fade = 1.0f;
        g.fadeDir = -1;
        return;
    }
    if (IsKeyPressed(KEY_Q)) {
        ensureAllNamesNonEmpty();
        S.slot = (S.slot + 2) % 3;
        syncPagesToHero(S.draft[S.slot]);
        playSoundIf(g.assets.cursor);
        return;
    }
    if (IsKeyPressed(KEY_E)) {
        ensureAllNamesNonEmpty();
        S.slot = (S.slot + 1) % 3;
        syncPagesToHero(S.draft[S.slot]);
        playSoundIf(g.assets.cursor);
        return;
    }
    if (IsKeyPressed(KEY_LEFT_BRACKET) || IsKeyPressed(KEY_PAGE_UP)) {
        S.tab = (S.tab + BTAB_COUNT - 1) % BTAB_COUNT;
        if (S.tab == BTAB_FACE || S.tab == BTAB_WALK) syncPagesToHero(h);
        playSoundIf(g.assets.cursor);
        return;
    }
    if (IsKeyPressed(KEY_RIGHT_BRACKET) || IsKeyPressed(KEY_PAGE_DOWN)) {
        S.tab = (S.tab + 1) % BTAB_COUNT;
        if (S.tab == BTAB_FACE || S.tab == BTAB_WALK) syncPagesToHero(h);
        playSoundIf(g.assets.cursor);
        return;
    }
    if (IsKeyPressed(KEY_R)) {
        randomizeSlot(S.slot);
        playSoundIf(g.assets.confirm);
        return;
    }

    // Directional navigation inside CLASS / FACE / WALK grids
    int dx = (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) ? 1
           : ((IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) ? -1 : 0);
    int dy = (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) ? 1
           : ((IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) ? -1 : 0);
    if (dx != 0 || dy != 0) {
        if (S.tab == BTAB_CLASS) {
            int pos = classGridPos(h.klass);
            int col = (pos % 2 + dx + 2) % 2;
            int row = (pos / 2 + dy + 3) % 3;
            applyClassKeepingLook(h, kClassGrid[row * 2 + col]);
            playSoundIf(g.assets.cursor);
        } else if (S.tab == BTAB_FACE) {
            int p = h.portrait;
            int next = (p + dx + dy * 4 + HERO_PORTRAIT_COUNT) % HERO_PORTRAIT_COUNT;
            h.portrait = next;
            S.facePage = (next >= 16) ? 1 : 0;
            playSoundIf(g.assets.cursor);
        } else if (S.tab == BTAB_WALK) {
            int p = h.sprite;
            int next = (p + dx + dy * 4 + HERO_SPRITE_COUNT) % HERO_SPRITE_COUNT;
            h.sprite = next;
            S.walkPage = (next >= 16) ? 1 : 0;
            playSoundIf(g.assets.cursor);
        }
    }

    if (IsKeyPressed(KEY_ENTER)) {
        ensureAllNamesNonEmpty();
        playSoundIf(g.assets.confirm);
        startNewAdventureWithParty(S.draft);
    }
}

void drawPartyBuilderScreen() {
    ClearBackground(UiCol::GUTTER);
    drawWindow(kOuterWin, false);

    // Subtle dark espresso backdrop inside outer braided-gold frame
    DrawRectangle(5, 5, 246, 214, UiCol::ESPRESSO);
    drawWindowDividerStuds(kOuterWin, kTopDivY);
    drawWindowDividerStuds(kOuterWin, kBotDivY);

    Vector2 vm = getVirtualMouse();
    const Hero& h = S.draft[S.slot];

    // ---- 1. Top 3 party slot tabs (Wizardry party roster strip) ----
    for (int i = 0; i < 3; ++i) {
        Rectangle r = heroTabRect(i);
        bool sel = (i == S.slot);
        bool hov = CheckCollisionPointRec(vm, r);
        if (hov) g.hotButtons++;
        drawLeatherButton(r, sel, hov);
        char lbl[32];
        const char* nm = (S.draft[i].name[0] != '\0') ? S.draft[i].name : heroName(S.draft[i].klass);
        snprintf(lbl, sizeof(lbl), "%d:%s", i + 1, nm);
        drawTextCentered(fitText(lbl, r.width - 10.0f).c_str(),
                         r.x + r.width * 0.5f, r.y + 4.0f,
                         (sel || hov) ? UiCol::CREAM_HI : UiCol::CREAM, 8);
    }

    // ---- 2. Left Column: Name + Portrait/Walk Sprite + Vitals + Stats ----
    // 2a. Custom Name field
    {
        bool active = S.editingName || (S.tab == BTAB_NAME);
        bool hov = CheckCollisionPointRec(vm, kNameBox);
        if (hov) g.hotButtons++;
        drawPixelPanel(kNameBox,
                       active ? UiCol::CARD_SEL : UiCol::CARD,
                       active ? UiCol::GILD_LT : (hov ? UiCol::GILD : UiCol::BRONZE));
        char nbuf[20];
        bool blink = active && (((int)(S.animT * 3.0f) & 1) == 0);
        if (blink && (int)strlen(h.name) < HERO_NAME_MAX)
            snprintf(nbuf, sizeof(nbuf), "%s_", h.name);
        else
            snprintf(nbuf, sizeof(nbuf), "%s", h.name);
        if (nbuf[0] == '\0') {
            drawTextCentered("Name...", kNameBox.x + kNameBox.width * 0.5f, kNameBox.y + 4.0f,
                             UiCol::DISABLED, 8);
        } else {
            drawTextCentered(fitText(nbuf, kNameBox.width - 8.0f).c_str(),
                             kNameBox.x + kNameBox.width * 0.5f, kNameBox.y + 4.0f,
                             UiCol::CREAM_HI, 8);
        }
    }

    // 2b. Portrait (48x48 crisp 1:1) + Live Animated Walk Sprite (24x32 crisp 1:1)
    {
        drawWindowCompartment(kLookBox, false);

        bool fHov = CheckCollisionPointRec(vm, kFacePrev);
        if (fHov) g.hotButtons++;
        drawHeroPortraitIdx(kFacePrev, h.portrait, WHITE);
        if (S.tab == BTAB_FACE) drawGoldRim(kFacePrev, UiCol::GILD_LT);
        else if (fHov)          drawGoldRim(kFacePrev, UiCol::GILD);

        bool wHov = CheckCollisionPointRec(vm, kWalkStage);
        if (wHov) g.hotButtons++;
        drawPixelPanel(kWalkStage, Color{ 28, 18, 14, 255 },
                       S.tab == BTAB_WALK ? UiCol::GILD_LT : (wHov ? UiCol::GILD : UiCol::BRONZE));
        int autoDir = (S.tab == BTAB_WALK) ? S.walkDir : (((int)(S.animT / 2.2f)) & 3);
        int facing = 0; bool flipX = false;
        mapDir4(autoDir, facing, flipX);
        int wframe = 1 + (((int)(S.animT * 5.0f)) & 1);
        DrawEllipse((int)(kWalkStage.x + 16), (int)(kWalkStage.y + 34), 6.0f, 2.5f, Fade(BLACK, 0.45f));
        drawHeroWalkIdx(h.sprite, facing, wframe,
                        { kWalkStage.x + 4.0f, kWalkStage.y + 4.0f, 24.0f, 32.0f },
                        flipX, WHITE);

        char tag[12];
        snprintf(tag, sizeof(tag), "#%02d", h.sprite + 1);
        drawTextCentered(tag, kWalkStage.x + kWalkStage.width * 0.5f,
                         kWalkStage.y + kWalkStage.height + 1.0f, UiCol::MUTED, 8);
    }

    // Preview hero: if hovering a DIFFERENT class card, show its live stats & green/red deltas!
    bool showDiff = (S.tab == BTAB_CLASS && S.hoverKlass >= 0 && S.hoverKlass != h.klass);
    Hero prev = showDiff ? makeStarterHero(S.hoverKlass, h.name, h.portrait, h.sprite) : h;

    // 2c. Lv.1 + Class + HP / MP Bars
    {
        drawWindowCompartment(kVitalBox, false);
        drawText("Lv.1", 12.0f, 107.0f, UiCol::CREAM_HI, 8);
        const char* cn = klassName(prev.klass);
        float cw = measureText(cn, 8).x;
        drawText(cn, 94.0f - cw, 107.0f, showDiff ? UiCol::POSITIVE : UiCol::GILD_LT, 8);

        char buf[32];
        snprintf(buf, sizeof(buf), "HP %d/%d", prev.maxHp, prev.maxHp);
        drawText(buf, 12.0f, 117.0f,
                 (showDiff && prev.maxHp != h.maxHp)
                     ? (prev.maxHp > h.maxHp ? UiCol::POSITIVE : UiCol::DANGER)
                     : UiCol::CREAM, 8);
        drawBar(12.0f, 126.0f, 82.0f, 3.0f, 1.0f, UiCol::HP_GREEN, UiCol::BAR_BACK);

        snprintf(buf, sizeof(buf), "MP %d/%d", prev.maxMp, prev.maxMp);
        drawText(buf, 12.0f, 131.0f,
                 (showDiff && prev.maxMp != h.maxMp)
                     ? (prev.maxMp > h.maxMp ? UiCol::POSITIVE : UiCol::DANGER)
                     : UiCol::CREAM, 8);
        drawBar(12.0f, 140.0f, 82.0f, 3.0f, 1.0f, UiCol::MP_BLUE, UiCol::BAR_BACK);
    }

    // 2d. Base + Starter Gear Stat Breakdown (e.g. "ATK 12 +5")
    {
        drawWindowCompartment(kStatBox, false);
        int curAtk = heroAtk(h), curDef = heroDef(h), curMag = heroMag(h), curSpd = heroSpd(h);
        int pAtk   = heroAtk(prev), pDef = heroDef(prev), pMag = heroMag(prev), pSpd = heroSpd(prev);
        drawStatRow(153.0f, "ATK", pAtk, pAtk - prev.atk, showDiff, pAtk - curAtk);
        drawStatRow(163.0f, "DEF", pDef, pDef - prev.def, showDiff, pDef - curDef);
        drawStatRow(173.0f, "MAG", pMag, pMag - prev.mag, showDiff, pMag - curMag);
        drawStatRow(183.0f, "SPD", pSpd, pSpd - prev.spd, showDiff, pSpd - curSpd);
    }

    // ---- 3. Right Column: 4 Mode Tabs (CLASS / FACE / WALK / NAME) ----
    static const char* const kTabLabels[BTAB_COUNT] = { "CLASS", "FACE", "WALK", "NAME" };
    for (int t = 0; t < BTAB_COUNT; ++t) {
        Rectangle r = modeTabRect(t);
        bool sel = (S.tab == t);
        bool hov = CheckCollisionPointRec(vm, r);
        if (hov) g.hotButtons++;
        drawPixelPanel(r,
                       sel ? UiCol::SADDLE : (hov ? UiCol::CARD_SEL : UiCol::CARD),
                       sel ? UiCol::GILD_LT : (hov ? UiCol::GILD : UiCol::BRONZE));
        drawTextCentered(kTabLabels[t], r.x + r.width * 0.5f, r.y + 4.0f,
                         (sel || hov) ? UiCol::CREAM_HI : UiCol::MUTED, 8);
    }

    // ---- 4. Right Column Body ----
    if (S.tab == BTAB_CLASS) {
        for (int i = 0; i < KLASS_COUNT; ++i) {
            int k = kClassGrid[i];
            const KlassSpec& sp = klassSpec(k);
            Rectangle card = classCardRect(i);
            bool sel = (h.klass == k);
            bool hov = CheckCollisionPointRec(vm, card);
            if (hov) g.hotButtons++;

            drawWindowCompartment(card, sel);
            if (!sel && hov) {
                int cx0 = (int)card.x, cy0 = (int)card.y;
                int cw0 = (int)card.width, ch0 = (int)card.height;
                Color hc{ 186, 138, 72, 255 };
                DrawRectangle(cx0 + 2, cy0 + 1, cw0 - 4, 1, hc);
                DrawRectangle(cx0 + 2, cy0 + ch0 - 2, cw0 - 4, 1, hc);
                DrawRectangle(cx0 + 1, cy0 + 2, 1, ch0 - 4, hc);
                DrawRectangle(cx0 + cw0 - 2, cy0 + 2, 1, ch0 - 4, hc);
            }

            // Recessed icon medallion + crisp 1:1 16x16 weapon/shield icon
            float cx = card.x + floorf(card.width * 0.5f);
            Rectangle sock{ cx - 9.0f, card.y + 3.0f, 18.0f, 18.0f };
            DrawRectangle((int)sock.x, (int)sock.y, 18, 18, Color{ 26, 17, 13, 255 });
            DrawRectangleLines((int)sock.x, (int)sock.y, 18, 18,
                               sel ? UiCol::GILD : UiCol::BRONZE);
            if (sp.icon >= 0 && sp.icon < ICON_COUNT && g.assets.icon[sp.icon].id) {
                Texture2D& ic = g.assets.icon[sp.icon];
                DrawTexturePro(ic, { 0, 0, (float)ic.width, (float)ic.height },
                               { sock.x + 1.0f, sock.y + 1.0f, 16.0f, 16.0f },
                               { 0, 0 }, 0.0f, WHITE);
            }

            drawTextCentered(sp.name, card.x + card.width * 0.5f, card.y + 23.0f,
                             (sel || hov) ? UiCol::CREAM_HI : UiCol::CREAM, 8);
            drawTextCentered(sp.roleTag, card.x + card.width * 0.5f, card.y + 33.0f,
                             UiCol::POSITIVE, 8);
        }

        // Info strip: starting skill + combat row for inspected class
        int shownK = (S.hoverKlass >= 0) ? S.hoverKlass : h.klass;
        SpellList sl = spellsFor(shownK, 1);
        const char* sk = (sl.count > 0 && sl.spells) ? sl.spells[0].name : "Attack";
        const char* rowTag = (klassSpec(shownK).row == 0) ? "FRONT" : "BACK";
        drawPixelPanel(kClassInfo, Color{ 32, 20, 14, 255 }, UiCol::BRONZE);
        drawText(fitText(sk, 96.0f).c_str(), kClassInfo.x + 5.0f, kClassInfo.y + 2.0f,
                 UiCol::CREAM_HI, 8);
        float rw = measureText(rowTag, 8).x;
        drawText(rowTag, kClassInfo.x + kClassInfo.width - rw - 4.0f, kClassInfo.y + 2.0f,
                 UiCol::GILD_LT, 8);
    } else if (S.tab == BTAB_FACE) {
        for (int i = 0; i < 16; ++i) {
            int pIdx = S.facePage * 16 + i;
            Rectangle cell = faceCellRect(i);
            bool sel = (h.portrait == pIdx);
            bool hov = CheckCollisionPointRec(vm, cell);
            if (hov) g.hotButtons++;
            drawHeroPortraitIdx(cell, pIdx, WHITE);
            if (sel)      drawGoldRim(cell, UiCol::GILD_LT);
            else if (hov) drawGoldRim(cell, UiCol::GILD);
        }

        bool hp = CheckCollisionPointRec(vm, kFacePrevPg);
        bool hn = CheckCollisionPointRec(vm, kFaceNextPg);
        bool hs = CheckCollisionPointRec(vm, kFaceSync);
        if (hp || hn || hs) g.hotButtons++;
        drawPixelPanel(kFacePrevPg, hp ? UiCol::SADDLE : UiCol::CARD, hp ? UiCol::GILD : UiCol::BRONZE);
        drawTextCentered("<", kFacePrevPg.x + kFacePrevPg.width * 0.5f, kFacePrevPg.y + 3.0f, UiCol::CREAM_HI, 8);
        char pg[16];
        snprintf(pg, sizeof(pg), "%d/2", S.facePage + 1);
        drawTextCentered(pg, 130.0f, kFacePrevPg.y + 3.0f, UiCol::GILD_LT, 8);
        drawPixelPanel(kFaceNextPg, hn ? UiCol::SADDLE : UiCol::CARD, hn ? UiCol::GILD : UiCol::BRONZE);
        drawTextCentered(">", kFaceNextPg.x + kFaceNextPg.width * 0.5f, kFaceNextPg.y + 3.0f, UiCol::CREAM_HI, 8);
        drawPixelPanel(kFaceSync, hs ? UiCol::SADDLE : UiCol::CARD, hs ? UiCol::GILD_LT : UiCol::BRONZE);
        drawTextCentered("MATCH WALK", kFaceSync.x + kFaceSync.width * 0.5f, kFaceSync.y + 3.0f,
                         hs ? UiCol::CREAM_HI : UiCol::CREAM, 8);
    } else if (S.tab == BTAB_WALK) {
        int facing = 0; bool flipX = false;
        mapDir4(S.walkDir, facing, flipX);
        int walkFrame = 1 + (((int)(S.animT * 6.0f)) & 1);
        for (int i = 0; i < 16; ++i) {
            int sIdx = S.walkPage * 16 + i;
            Rectangle cell = walkCellRect(i);
            bool sel = (h.sprite == sIdx);
            bool hov = CheckCollisionPointRec(vm, cell);
            if (hov) g.hotButtons++;
            drawPixelPanel(cell,
                           sel ? UiCol::CARD_SEL : (hov ? Color{ 48, 30, 20, 255 } : Color{ 30, 19, 14, 255 }),
                           sel ? UiCol::GILD_LT : (hov ? UiCol::GILD : UiCol::BRONZE));
            float sx = cell.x + floorf((cell.width - 24.0f) * 0.5f);
            float sy = cell.y + 1.0f;
            DrawEllipse((int)(sx + 12), (int)(sy + 30), 5.0f, 2.0f, Fade(BLACK, 0.42f));
            drawHeroWalkIdx(sIdx, facing, (sel || hov) ? walkFrame : 0,
                            { sx, sy, 24.0f, 32.0f }, flipX, WHITE);
        }

        bool hp = CheckCollisionPointRec(vm, kWalkPrevPg);
        bool hn = CheckCollisionPointRec(vm, kWalkNextPg);
        bool ht = CheckCollisionPointRec(vm, kWalkTurn);
        bool hs = CheckCollisionPointRec(vm, kWalkSync);
        if (hp || hn || ht || hs) g.hotButtons++;
        drawPixelPanel(kWalkPrevPg, hp ? UiCol::SADDLE : UiCol::CARD, hp ? UiCol::GILD : UiCol::BRONZE);
        drawTextCentered("<", kWalkPrevPg.x + kWalkPrevPg.width * 0.5f, kWalkPrevPg.y + 3.0f, UiCol::CREAM_HI, 8);
        char pg[12];
        snprintf(pg, sizeof(pg), "%d/2", S.walkPage + 1);
        drawTextCentered(pg, 128.5f, kWalkPrevPg.y + 3.0f, UiCol::GILD_LT, 8);
        drawPixelPanel(kWalkNextPg, hn ? UiCol::SADDLE : UiCol::CARD, hn ? UiCol::GILD : UiCol::BRONZE);
        drawTextCentered(">", kWalkNextPg.x + kWalkNextPg.width * 0.5f, kWalkNextPg.y + 3.0f, UiCol::CREAM_HI, 8);
        drawPixelPanel(kWalkTurn, ht ? UiCol::SADDLE : UiCol::CARD, ht ? UiCol::GILD_LT : UiCol::BRONZE);
        drawTextCentered("TURN", kWalkTurn.x + kWalkTurn.width * 0.5f, kWalkTurn.y + 3.0f, UiCol::CREAM, 8);
        drawPixelPanel(kWalkSync, hs ? UiCol::SADDLE : UiCol::CARD, hs ? UiCol::GILD_LT : UiCol::BRONZE);
        drawTextCentered("MATCH", kWalkSync.x + kWalkSync.width * 0.5f, kWalkSync.y + 3.0f,
                         hs ? UiCol::CREAM_HI : UiCol::CREAM, 8);
    } else if (S.tab == BTAB_NAME) {
        drawPixelPanel({ 102, 45, 146, 12 }, Color{ 32, 20, 14, 255 }, UiCol::BRONZE);
        drawTextCentered("TYPE OR PICK NAME", 175.0f, 47.0f, UiCol::GILD_LT, 8);

        for (int i = 0; i < 28; ++i) {
            Rectangle r = keyCellRect(i);
            bool hov = CheckCollisionPointRec(vm, r);
            bool sel = (S.keyCursor == i);
            if (hov) g.hotButtons++;
            drawPixelPanel(r,
                           (sel || hov) ? UiCol::SADDLE : UiCol::CARD,
                           hov ? UiCol::GILD_LT : (sel ? UiCol::GILD : UiCol::BRONZE));
            char cs[2] = { letterKeyChar(i, S.upperCase), '\0' };
            drawTextCentered(cs, r.x + r.width * 0.5f, r.y + 5.0f,
                             (sel || hov) ? UiCol::CREAM_HI : UiCol::CREAM, 8);
        }

        auto drawKeyBtn = [&](Rectangle r, const char* lbl, bool active = false) {
            bool hov = CheckCollisionPointRec(vm, r);
            if (hov) g.hotButtons++;
            drawPixelPanel(r, (active || hov) ? UiCol::SADDLE : UiCol::CARD,
                           hov ? UiCol::GILD_LT : (active ? UiCol::GILD : UiCol::BRONZE));
            drawTextCentered(lbl, r.x + r.width * 0.5f, r.y + 4.0f,
                             (active || hov) ? UiCol::CREAM_HI : UiCol::CREAM, 8);
        };
        drawKeyBtn(kKeyCase,  S.upperCase ? "ABC" : "abc", S.upperCase);
        drawKeyBtn(kKeySpace, "SPC");
        drawKeyBtn(kKeyDel,   "DEL");
        drawKeyBtn(kKeyClr,   "CLR");
        drawKeyBtn(kKeyRnd,   "RND");

        // 2x2 class-themed Wizardry preset name chips
        for (int i = 0; i < 4; ++i) {
            Rectangle r = presetRect(i);
            const char* pn = kClassPresets[h.klass][i];
            bool active = (strcmp(h.name, pn) == 0);
            bool hov = CheckCollisionPointRec(vm, r);
            if (hov) g.hotButtons++;
            drawLeatherButton(r, active, hov);
            drawTextCentered(pn, r.x + r.width * 0.5f, r.y + 5.0f,
                             (active || hov) ? UiCol::CREAM_HI : UiCol::CREAM, 8);
        }
    }

    // ---- 5. Bottom Footer Actions ----
    auto drawFooterBtn = [&](Rectangle r, const char* lbl, bool active) {
        bool hov = CheckCollisionPointRec(vm, r);
        if (hov) g.hotButtons++;
        drawLeatherButton(r, active, hov);
        drawTextCentered(lbl, r.x + r.width * 0.5f, r.y + 4.0f,
                         (active || hov) ? UiCol::CREAM_HI : UiCol::CREAM, 8);
    };
    char nextLbl[16];
    snprintf(nextLbl, sizeof(nextLbl), "HERO %d>", ((S.slot + 1) % 3) + 1);
    drawFooterBtn(kBtnBack,   "BACK",    false);
    drawFooterBtn(kBtnRandom, "RANDOM",  false);
    drawFooterBtn(kBtnNext,   nextLbl,   false);
    drawFooterBtn(kBtnEmbark, "EMBARK>", true);
}
