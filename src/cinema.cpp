// cinema.cpp — staged arrivals, camera glides and area plates
//
// The complaint this answers is a real one: the game used to *cut*. You left a
// shop, a dungeon, a battle or the title card and the next frame was a field
// with the camera already parked — a hard jump into a map with no shot, no
// name and no beat. Nothing here changes what the world is; it changes how the
// world is *presented*, which is most of what makes a 16-bit game read as one.
#include "cinema.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>

namespace {

// ---- the shot -------------------------------------------------------------
// One shot at a time, in four beats:
//   ESTABLISH  the camera is pulled back along the axis the party came from
//              and glides in; input is held, the palette comes up in steps.
//   PLATE_IN   the area's name slides up into a plate.
//   PLATE_HOLD the plate sits; the player may walk again.
//   PLATE_OUT  the plate lifts away.
enum ShotStage : int { SHOT_NONE = 0, SHOT_ESTABLISH, SHOT_PLATE_IN, SHOT_PLATE_HOLD, SHOT_PLATE_OUT };

constexpr float ESTABLISH_TIME = 1.30f;   // seconds of glide
constexpr float PLATE_IN_TIME   = 0.22f;
constexpr float PLATE_HOLD_TIME = 1.85f;
constexpr float PLATE_OUT_TIME  = 0.30f;
constexpr float SKIP_AFTER     = 0.45f;   // the pan can be skipped once it has read

struct Shot {
    int stage = SHOT_NONE;
    float t = 0.0f;
    float panX = 0.0f, panY = 0.0f;       // pixels the camera starts away from the party
    bool hasPlate = false;
    float plateA = 0.0f;                  // 0..1 plate visibility
    float plateRise = 0.0f;               // pixels, 6 -> 0 as the plate settles
    std::string title, sub;
};

Shot gShot;
uint64_t gNamedVillage = ~0ull;

// A pure ease-out. The camera decelerates into the party instead of stopping
// dead, which is the difference between a shot and a scroll.
float easeOut(float u) {
    u = std::max(0.0f, std::min(1.0f, u));
    float inv = 1.0f - u;
    return 1.0f - inv * inv * inv;
}

void beginShot(const std::string& title, const std::string& sub,
               float panTilesX, float panTilesY, bool withPlate) {
    gShot.t = 0.0f;
    gShot.panX = panTilesX * (float)TILE;
    gShot.panY = panTilesY * (float)TILE;
    gShot.hasPlate = withPlate;
    gShot.plateA = 0.0f;
    gShot.plateRise = 6.0f;
    gShot.title = title;
    gShot.sub = sub;
    bool pans = (std::fabs(gShot.panX) > 0.5f || std::fabs(gShot.panY) > 0.5f);
    gShot.stage = pans ? SHOT_ESTABLISH : (withPlate ? SHOT_PLATE_IN : SHOT_NONE);
}

} // namespace

void cinemaClear() {
    gShot = Shot{};
    gNamedVillage = ~0ull;
}

void cinemaArrive(const std::string& title, const std::string& sub,
                  float panTilesX, float panTilesY) {
    if (title.empty()) return;
    beginShot(title, sub, panTilesX, panTilesY, true);
}

void cinemaAnnounce(const std::string& title, const std::string& sub) {
    if (title.empty()) return;
    // Never talk over a shot that is already naming something newer.
    if (gShot.stage == SHOT_ESTABLISH) return;
    beginShot(title, sub, 0.0f, 0.0f, true);
}

void cinemaVillageTick() {
    if (!g.villageLoaded) return;
    if (g.villageKey == gNamedVillage) return;
    gNamedVillage = g.villageKey;
    if (g.village.startVillage) return;      // the opening shot already said it
    cinemaAnnounce(g.village.name, "pit lane on the mountain highway");
}

void cinemaUpdate(float dt) {
    if (gShot.stage == SHOT_NONE) return;
    gShot.t += dt;

    // The shot owns the camera while it establishes, so setting camX/camY here
    // is authoritative; overworldUpdate skips its own smoothing in that window.
    // Only the open world follows g.camX/camY — towns, dungeons and rooms own
    // their cameras — so elsewhere the shot plays out without steering one.
    if (gShot.stage == SHOT_ESTABLISH) {
        float u = easeOut(gShot.t / ESTABLISH_TIME);
        float targetX = g.px * TILE - (float)g.vw * 0.5f;
        float targetY = g.py * TILE - (float)g.vh * 0.5f;
        if (g.mode == MODE_OVERWORLD) {
            g.camX = targetX + gShot.panX * (1.0f - u);
            g.camY = targetY + gShot.panY * (1.0f - u);
        }
        bool skip = gShot.t > SKIP_AFTER &&
                    (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE) ||
                     IsMouseButtonPressed(MOUSE_LEFT_BUTTON) || IsMouseButtonPressed(MOUSE_RIGHT_BUTTON));
        if (skip) gShot.t = ESTABLISH_TIME;
        if (gShot.t >= ESTABLISH_TIME) {
            if (g.mode == MODE_OVERWORLD) {
                g.camX = targetX;
                g.camY = targetY;
            }
            gShot.t = 0.0f;
            gShot.stage = gShot.hasPlate ? SHOT_PLATE_IN : SHOT_NONE;
        }
        return;
    }

    // Plate beats. Input is released as soon as the plate has begun to settle,
    // so a name card never costs the player a second of walking.
    if (gShot.stage == SHOT_PLATE_IN) {
        float u = std::min(1.0f, gShot.t / PLATE_IN_TIME);
        gShot.plateA = u;
        gShot.plateRise = 6.0f * (1.0f - easeOut(u));
        if (gShot.t >= PLATE_IN_TIME) { gShot.t = 0.0f; gShot.stage = SHOT_PLATE_HOLD; }
        return;
    }
    if (gShot.stage == SHOT_PLATE_HOLD) {
        gShot.plateA = 1.0f;
        gShot.plateRise = 0.0f;
        if (gShot.t >= PLATE_HOLD_TIME) { gShot.t = 0.0f; gShot.stage = SHOT_PLATE_OUT; }
        return;
    }
    if (gShot.stage == SHOT_PLATE_OUT) {
        float u = std::min(1.0f, gShot.t / PLATE_OUT_TIME);
        gShot.plateA = 1.0f - u;
        gShot.plateRise = -4.0f * u;
        if (gShot.t >= PLATE_OUT_TIME) {
            gShot = Shot{};
        }
    }
}

bool cinemaOwnsCamera() {
    return gShot.stage == SHOT_ESTABLISH;
}

bool cinemaBlocksInput() {
    if (gShot.stage == SHOT_ESTABLISH) return true;
    if (gShot.stage == SHOT_PLATE_IN) return true;
    return false;
}

bool cinemaPlateVisible() {
    return gShot.hasPlate && gShot.plateA > 0.01f &&
           (gShot.stage == SHOT_PLATE_IN || gShot.stage == SHOT_PLATE_HOLD ||
            gShot.stage == SHOT_PLATE_OUT);
}

void drawAreaPlate() {
    if (!cinemaPlateVisible()) return;

    const float a = std::max(0.0f, std::min(1.0f, gShot.plateA));
    unsigned char alpha = (unsigned char)(a * 255.0f);

    const char* title = gShot.title.c_str();
    const char* sub = gShot.sub.c_str();
    int titleSize = 16;
    Vector2 tsz = measureText(title, titleSize);
    if (tsz.x > (float)g.vw - 48.0f) { titleSize = 8; tsz = measureText(title, titleSize); }
    Vector2 ssz = (sub && sub[0]) ? measureText(fitText(sub, (float)g.vw - 24.0f).c_str(), 8) : Vector2{ 0.0f, 0.0f };

    int contentW = (int)std::max(tsz.x, ssz.x);
    int plateW = std::max(168, contentW + 28);
    plateW = std::min(plateW, g.vw - 12);
    int plateH = (ssz.x > 0.0f) ? 44 : 32;
    int plateX = (g.vw - plateW) / 2;
    int plateY = 74 + (int)std::lround(gShot.plateRise);

    // Deep espresso-leather arrival band with antique-gold and mahogany hairlines + corner studs.
    DrawRectangle(plateX - 1, plateY - 1, plateW + 2, plateH + 2,
                  Color{ 20, 13, 10, (unsigned char)(alpha * 0.85f) });
    DrawRectangle(plateX, plateY, plateW, plateH, Color{ 38, 24, 18, (unsigned char)(alpha * 0.94f) });
    DrawRectangle(plateX, plateY + 1, plateW, 1, Color{ 76, 46, 29, alpha });
    DrawRectangle(plateX, plateY + plateH - 2, plateW, 1, Color{ 76, 46, 29, alpha });
    DrawRectangle(plateX, plateY + 2, plateW, 1, Color{ 222, 176, 98, (unsigned char)(alpha * 0.92f) });
    DrawRectangle(plateX, plateY + plateH - 3, plateW, 1, Color{ 222, 176, 98, (unsigned char)(alpha * 0.92f) });
    DrawRectangle(plateX, plateY + 3, plateW, 1, Color{ 118, 76, 42, (unsigned char)(alpha * 0.78f) });
    DrawRectangle(plateX, plateY + plateH - 4, plateW, 1, Color{ 118, 76, 42, (unsigned char)(alpha * 0.78f) });
    DrawRectangle(plateX + 2, plateY + 2, 2, plateH - 4, Color{ 124, 84, 38, (unsigned char)(alpha * 0.75f) });
    DrawRectangle(plateX + plateW - 4, plateY + 2, 2, plateH - 4, Color{ 124, 84, 38, (unsigned char)(alpha * 0.75f) });
    Color studCol{ 246, 222, 160, alpha };
    DrawRectangle(plateX + 2, plateY + 2, 2, 2, studCol);
    DrawRectangle(plateX + plateW - 4, plateY + 2, 2, 2, studCol);
    DrawRectangle(plateX + 2, plateY + plateH - 4, 2, 2, studCol);
    DrawRectangle(plateX + plateW - 4, plateY + plateH - 4, 2, 2, studCol);

    float ty = (float)(plateY + (plateH - (int)tsz.y) / 2 - (ssz.x > 0.0f ? 5 : 0));
    drawTextCentered(title, (float)(plateX + plateW / 2), std::floor(ty),
                     Color{ 246, 222, 160, alpha }, titleSize);
    if (ssz.x > 0.0f) {
        drawTextCentered(fitText(sub, (float)plateW - 14.0f).c_str(), (float)(plateX + plateW / 2),
                         std::floor((float)(plateY + plateH) - 14.0f),
                         Color{ 235, 210, 172, alpha }, 8);
    }
}

void drawSteppedFade() {
    if (g.fade <= 0.001f) return;
    // SNES fades dropped the palette in fixed steps rather than ramping alpha.
    // Eight steps is what the hardware's brightness control actually did, and
    // the stops are what make a cut feel like a machine did it on purpose.
    int steps = (int)std::ceil(g.fade * 8.0f - 0.001f);
    steps = std::max(1, std::min(8, steps));
    float a = (float)steps / 8.0f;
    DrawRectangle(0, 0, g.vw, g.vh, Fade(BLACK, a));
}

void drawCinemaOverlay() {
    drawAreaPlate();
}
