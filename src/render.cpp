// render.cpp — world presentation, HUD, toasts, dialog box, title/intro/gameover screens
#include "game.hpp"
#include "world.hpp"
#include "overworld_gen.hpp"
#include "town.hpp"
#include "battle.hpp"
#include "cinema.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

static void drawBackdropCover(Texture2D& tex) {
    if (tex.id == 0) return;
    float scale = std::max((float)g.vw / (float)tex.width, (float)g.vh / (float)tex.height);
    float dw = roundf((float)tex.width * scale);
    float dh = roundf((float)tex.height * scale);
    float dx = floorf(((float)g.vw - dw) * 0.5f);
    float dy = floorf(((float)g.vh - dh) * 0.5f);
    DrawTexturePro(tex, { 0, 0, (float)tex.width, (float)tex.height },
                   { dx, dy, dw, dh }, { 0, 0 }, 0.0f, WHITE);
}

// ================================================================ clouds
void updateClouds(float dt) {
    for (int i = 0; i < 6; i++) {
        if (g.cloudScale[i] == 0) {
            g.cloudScale[i] = 0.6f + hashf(i, 3, 11u) * 0.7f;
            g.cloudX[i] = hashf(i, 5, 13u) * (g.vw + 200) - 100;
            g.cloudY[i] = hashf(i, 7, 17u) * 140 - 20;
        }
        g.cloudX[i] += dt * (5.0f + i * 1.7f) * g.cloudScale[i];
        if (g.cloudX[i] > g.vw + 140) g.cloudX[i] = -140;
    }
}

void drawClickFlash() {
    if (g.clickFlashT <= 0.0f) return;
    float a = g.clickFlashT / 0.4f;
    float cx = g.clickFlashX * TILE - g.camX;
    float cy = g.clickFlashY * TILE - g.camY;
    DrawRing({ cx, cy }, 4 + (1 - a) * 6, 6 + (1 - a) * 6, 0, 360, 20,
               Fade(Color{ 255, 240, 180, 255 }, a));
}

void drawBlockedPulse(float wx, float wy) {
    if (g.blockedFx <= 0.0f) return;
    if (wx < 0.0f) { wx = g.px; wy = g.py; }
    float cx = wx * TILE - g.camX;
    float cy = wy * TILE - g.camY;
    DrawRing({ cx, cy }, 10, 12, 0, 360, 16,
              Fade(Color{ 255, 120, 120, 255 }, g.blockedFx * 0.5f));
}

void drawWorld() {
    float shakeX = 0, shakeY = 0;
    if (g.shakeT > 0) {
        shakeX = sinf(g.totalTime * 60.0f) * g.shakeMag;
        shakeY = cosf(g.totalTime * 47.0f) * g.shakeMag;
    }
    float saveCamX = g.camX, saveCamY = g.camY;
    g.camX = roundf(g.camX - shakeX);
    g.camY = roundf(g.camY - shakeY);

    worldDrawOverworld();

    g.camX = saveCamX;
    g.camY = saveCamY;
}

// ================================================================ HUD
void drawHUD() {
    drawToast();
}

// Toasts carry instructions the player may need to read twice ("walk onto a
// coastline to sail"); at 8px a single line holds only about 26 characters, so
// wrap up to three lines instead of clipping the tail behind an ellipsis.
static std::vector<std::string> wrapToast(const std::string& text, float maxW, int maxLines) {
    std::vector<std::string> lines;
    std::string line, word;
    auto flushWord = [&]() {
        if (word.empty()) return;
        std::string trial = line.empty() ? word : line + " " + word;
        if (measureText(trial.c_str(), 8).x <= maxW) line = trial;
        else if (line.empty()) { lines.push_back(fitText(word, maxW)); line.clear(); }
        else { lines.push_back(line); line = word; }
        word.clear();
    };
    for (char c : text) {
        if (c == ' ') flushWord();
        else word.push_back(c);
        if ((int)lines.size() >= maxLines) break;
    }
    flushWord();
    if (!line.empty()) lines.push_back(line);
    if ((int)lines.size() > maxLines) {
        lines.resize(maxLines);
        lines.back() = fitText(lines.back() + " ...", maxW);
    }
    if (lines.empty()) lines.push_back("");
    return lines;
}

void drawToast() {
    if (g.toastT <= 0 || g.toast.empty()) return;
    float a = std::min(1.0f, g.toastT / 0.4f);
    std::vector<std::string> lines = wrapToast(g.toast, (float)g.vw - 24.0f, 3);
    float tw = 0.0f;
    for (const std::string& l : lines) tw = std::max(tw, measureText(l.c_str(), 8).x);
    float w = std::min((float)(g.vw - 12), tw + 18.0f);
    float h = 9.0f + 10.0f * lines.size();
    float x = floorf(g.vw * 0.5f - w * 0.5f);
    // Sit below the top HUD furniture (zone window y5-25, MAP/MENU chips and the
    // centred region banner around y26-44) so a toast never overlaps them.
    float y = g.mode == MODE_DUNGEON ? 116.0f : 84.0f;
    DrawRectangle((int)x + 2, (int)y + 2, (int)w, (int)h, Fade(UiCol::GUTTER, 0.55f * a));
    DrawRectangle((int)x, (int)y, (int)w, (int)h, Fade(UiCol::CARD, 0.96f * a));
    DrawRectangleLines((int)x, (int)y, (int)w, (int)h, Fade(UiCol::GUTTER, a));
    DrawRectangleLines((int)x + 1, (int)y + 1, (int)w - 2, (int)h - 2, Fade(UiCol::GILD, 0.92f * a));
    Color st = Fade(UiCol::GILD_LT, a);
    DrawPixel((int)x + 1, (int)y + 1, st);
    DrawPixel((int)(x + w) - 2, (int)y + 1, st);
    DrawPixel((int)x + 1, (int)(y + h) - 2, st);
    DrawPixel((int)(x + w) - 2, (int)(y + h) - 2, st);
    for (size_t i = 0; i < lines.size(); ++i)
        drawTextCentered(lines[i].c_str(), g.vw * 0.5f, y + 6.0f + 10.0f * i, Fade(WHITE, a), 8);
}

// ================================================================ dialog box
void drawDialogBox() {
    if (g.dialog.empty()) return;
    const DialogLine& line = g.dialog[std::min<int>(g.dialogIndex, (int)g.dialog.size() - 1)];
    const float w = (float)g.vw - 6.0f;
    const float h = 72.0f;
    const float bx = 3.0f;
    const float y = (float)g.vh - h - 3.0f;
    DrawRectangle((int)bx + 2, (int)y + 2, (int)w, (int)h, Fade(UiCol::GUTTER, 0.48f));
    drawWindowLaced({ bx, y, w, h }, false);

    bool isHeroFace = (line.face >= FACE_HERO_BASE && line.face < FACE_HERO_BASE + 3);
    bool hasFace = isHeroFace || (line.face >= 0 && line.face < FACE_COUNT && g.assets.face[line.face].id);
    if (isHeroFace) {
        drawHeroPortrait({ bx + 10.0f, y + 12.0f, 32.0f, 32.0f }, g.party[line.face - FACE_HERO_BASE]);
    } else if (hasFace) {
        drawPortraitFrame({ bx + 10.0f, y + 12.0f, 32.0f, 32.0f }, g.assets.face[line.face]);
    }
    float tx = bx + (hasFace ? 49.0f : 11.0f);
    float maxW = (bx + w) - tx - 11.0f;
    if (!line.speaker.empty()) {
        Vector2 nsz = measureText(line.speaker.c_str(), 8);
        drawWindowBlue({ tx - 4.0f, y - 9.0f, nsz.x + 14.0f, 17.0f });
        drawText(line.speaker.c_str(), tx + 3.0f, y - 4.0f, Color{ 255, 232, 150, 255 }, 8);
    }

    size_t nchars = (size_t)std::max(0.0f, std::min((float)line.text.size(), g.dialogReveal));
    std::string shown = line.text.substr(0, nchars);
    drawTextWrapped(shown.c_str(), tx, y + 10.0f, maxW, 10.0f, WHITE, 8);

    if (g.dialogReveal >= (float)line.text.size()) {
        if (fmodf(g.totalTime * 2.0f, 1.0f) < 0.7f) {
            float ax = bx + w - 16.0f, ay = y + h - 13.0f;
            DrawTriangle({ ax, ay + 1.0f }, { ax + 8.0f, ay + 1.0f }, { ax + 4.0f, ay + 6.0f }, UiCol::GUTTER);
            DrawTriangle({ ax, ay }, { ax + 8.0f, ay }, { ax + 4.0f, ay + 5.0f }, UiCol::GILD_LT);
        }
    }
}

// ================================================================ title
void drawTitleScreen() {
    ClearBackground(Color{ 4, 6, 14, 255 });
    if (g.assets.night.id) drawBackdropCover(g.assets.night);

    // Three planes on the title frame:
    // Far field: night sky gradient to black + silhouetted mountain ridge
    DrawRectangleGradientV(0, 0, g.vw, g.vh / 2, Color{ 4, 6, 14, 235 }, BLANK);
    if (g.assets.ridgeSky.id) {
        DrawTexturePro(g.assets.ridgeSky, { 0, 24, 512, 104 },
                       { 0.0f, (float)g.vh - 112.0f, (float)g.vw, 86.0f }, { 0, 0 }, 0.0f, WHITE);
    }

    // Sodium horizon glow & twinkling stars above the mountain peaks
    DrawCircleGradient(g.vw / 2, g.vh - 30, 110.0f, Fade(Color{ 255, 162, 54, 255 }, 0.16f), BLANK);
    for (int i = 0; i < 18; i++) {
        float sx = hashf(i, 3, 0x77aaU) * g.vw;
        float sy = hashf(i, 7, 0x99bbU) * (g.vh * 0.46f);
        float tw = 0.5f + 0.5f * sinf(g.titleT * 2.2f + (float)i * 1.9f);
        if (tw > 0.50f) DrawRectangle((int)sx, (int)sy, 1, 1, Fade(Color{ 230, 238, 255, 255 }, tw * 0.85f));
    }

    // The wordmark is stacked so it stays inside the 256px SNES frame.
    float bob = sinf(g.titleT * 1.6f) * 1.0f;
    float logoY = floorf(18.0f + bob);
    const char* l1 = "A PLACE FOR";
    const char* l2 = "AGENTS";
    drawTextCentered(l1, g.vw * 0.5f + 2, logoY + 2, Color{ 8, 10, 20, 255 }, 16);
    drawTextCentered(l1, g.vw * 0.5f + 1, logoY + 1, Color{ 195, 62, 48, 255 }, 16);
    drawTextCentered(l1, g.vw * 0.5f,     logoY,     Color{ 255, 232, 156, 255 }, 16);
    drawTextCentered(l2, g.vw * 0.5f + 2, logoY + 20, Color{ 8, 10, 20, 255 }, 16);
    drawTextCentered(l2, g.vw * 0.5f + 1, logoY + 19, Color{ 195, 62, 48, 255 }, 16);
    drawTextCentered(l2, g.vw * 0.5f,     logoY + 18, Color{ 255, 232, 156, 255 }, 16);
    drawTextCentered("MIDNIGHT ROUTE 765", g.vw * 0.5f, logoY + 41,
                     Color{ 214, 228, 255, 248 }, 8);
    drawTextCentered("the last corner", g.vw * 0.5f, logoY + 51,
                     Color{ 255, 198, 128, 230 }, 8);

    float menuTop = floorf(88.0f);
    const char* opts[3] = { "START RUN", "CONTINUE LAP", "QUIT" };
    Vector2 vm = getVirtualMouse();
    for (int i = 0; i < 3; i++) {
        bool sel = (g.titleIndex == i);
        bool disabled = (i == 1 && !g.saveExists);
        float w = 144.0f;
        Rectangle box{ floorf(g.vw * 0.5f - w * 0.5f), menuTop + i * 19.0f, w, 17.0f };
        bool hov = !disabled && CheckCollisionPointRec(vm, box);
        if (hov) g.hotButtons++;
        drawLeatherButton(box, sel && !disabled, hov);
        Color c = disabled ? UiCol::DISABLED
                           : ((sel || hov) ? UiCol::GILD_LT : UiCol::CREAM);
        drawTextCentered(opts[i], g.vw * 0.5f, box.y + 5.0f, c, 8);
        if (sel && !disabled) drawCursor(box.x + 8.0f, box.y + 4.5f);
    }
    if (fmodf(g.titleT * 1.4f, 1.0f) < 0.65f)
        drawTextCentered("PRESS START", g.vw * 0.5f, menuTop + 62.0f, UiCol::GILD_LT, 8);

    // Mid & Near field: Ridge Racer midnight mountain highway with native 1:1 CC0
    // Kenney Pixel Vehicle overhead gantry, sodium lamps, red/white barriers & side-view racers!
    float roadY = (float)g.vh - 34.0f;
    // Sodium streetlamps & highway gantry anchored cleanly along the far shoulder
    for (int lx = 26; lx < g.vw; lx += 68) {
        DrawCircleGradient(lx + 3, (int)roadY - 22, 24.0f, Fade(Color{ 255, 186, 80, 255 }, 0.24f), BLANK);
        if (g.assets.titleLamp.id)
            DrawTexturePro(g.assets.titleLamp,
                           { 0, 0, (float)g.assets.titleLamp.width, (float)g.assets.titleLamp.height },
                           { (float)lx, roadY - 27.0f, (float)g.assets.titleLamp.width, 27.0f },
                           { 0, 0 }, 0.0f, Color{ 216, 224, 244, 255 });
    }
    if (g.assets.titleGantry.id) {
        DrawTexturePro(g.assets.titleGantry,
                       { 0, 0, (float)g.assets.titleGantry.width, (float)g.assets.titleGantry.height },
                       { 204.0f, roadY - 30.0f, 32.0f, 31.0f },
                       { 0, 0 }, 0.0f, Color{ 222, 232, 248, 255 });
    }
    // Crisp pixel-art red/white highway guardrails across the horizon shoulder
    if (g.assets.titleBarrier.id) {
        for (int bx = 0; bx < g.vw; bx += 26)
            DrawTexturePro(g.assets.titleBarrier,
                           { 0, 0, (float)g.assets.titleBarrier.width, (float)g.assets.titleBarrier.height },
                           { (float)bx, roadY - 6.0f, 25.0f, 7.0f },
                           { 0, 0 }, 0.0f, Color{ 218, 224, 238, 255 });
    }

    // Wet slate-blue multi-lane midnight asphalt straight with scrolling dashed lane stripes
    DrawRectangle(0, (int)roadY, g.vw, 22, Color{ 26, 30, 44, 255 });
    DrawRectangle(0, (int)roadY + 1, g.vw, 2, Color{ 44, 52, 74, 255 });
    int dashShift = ((int)(g.titleT * 64.0f)) & 31;
    for (int x = -32; x < g.vw + 32; x += 32)
        DrawRectangle(x - dashShift, (int)roadY + 10, 14, 1, Color{ 246, 198, 92, 215 });
    for (int x = 0; x < g.vw; x += 8) {
        bool alt = ((x / 8) & 1) != 0;
        DrawRectangle(x, (int)roadY + 20, 8, 2, alt ? Color{ 236, 234, 226, 255 } : Color{ 208, 46, 42, 255 });
    }
    for (int lx = 29; lx < g.vw; lx += 68)
        DrawCircleGradient(lx, (int)roadY + 10, 26.0f, Fade(Color{ 255, 178, 72, 255 }, 0.20f), BLANK);

    // Native 1:1 CC0 side-view pixel-art Ridge Racer sports cars streaking across both lanes!
    {
        const float speeds[3]  = { 48.0f, 62.0f, 54.0f };
        const float offsets[3] = { 34.0f, 128.0f, 206.0f };
        const float laneY[3]   = { roadY + 1.0f, roadY + 8.0f, roadY + 6.0f };
        const int   idx[3]     = { 1, 0, 2 }; // yellow sports, red sports, winged GT racer
        for (int i = 0; i < 3; i++) {
            Texture2D& ct = g.assets.titleCar[idx[i]];
            if (ct.id == 0) continue;
            float span = (float)(g.vw + 80);
            float cx = floorf(fmodf(g.titleT * speeds[i] + offsets[i], span) - 40.0f);
            float cy = floorf(laneY[i]);
            float cw = (float)ct.width;
            float ch = (float)ct.height;
            // Subtle warm headlight beam & twin crimson taillight streaks
            DrawCircleGradient((int)(cx + cw + 12.0f), (int)(cy + ch - 4.0f),
                               16.0f, Fade(Color{ 255, 240, 180, 255 }, 0.26f), BLANK);
            DrawRectangle((int)(cx - 12.0f), (int)(cy + ch - 6.0f), 12, 2,
                          Fade(Color{ 255, 48, 38, 255 }, 0.52f));
            DrawEllipse((int)(cx + cw * 0.5f), (int)(cy + ch), cw * 0.46f, 2.0f,
                        Fade(BLACK, 0.52f));
            DrawTexturePro(ct, { 0, 0, cw, ch }, { cx, cy, cw, ch }, { 0, 0 }, 0.0f, WHITE);
        }
    }

    DrawRectangle(0, g.vh - 12, g.vw, 12, Color{ 20, 13, 10, 230 });
    drawTextCentered("(C) 2026 A PLACE FOR AGENTS", g.vw * 0.5f, (float)g.vh - 9.0f,
                     Fade(UiCol::MUTED, 0.88f), 8);
    drawToast();
}

// ================================================================ game over
void drawGameOverScreen() {
    if (g.assets.gameoverPlate.id) drawBackdropCover(g.assets.gameoverPlate);
    else ClearBackground(Color{ 20, 11, 10, 255 });
    DrawRectangle(0, 0, g.vw, g.vh, Fade(Color{ 20, 10, 8, 255 }, 0.56f));
    float cy = floorf(g.vh * 0.5f - 52.0f);
    drawWindowLaced({ floorf(g.vw * 0.5f - 108.0f), cy - 12.0f, 216.0f, 66.0f }, false);
    drawTextCentered("PARTY DEFEATED", g.vw * 0.5f + 2, cy + 2, Color{ 18, 9, 6, 255 }, 16);
    drawTextCentered("PARTY DEFEATED", g.vw * 0.5f,     cy,     UiCol::DANGER, 16);
    drawTextCentered("The crew brings you home.", g.vw * 0.5f, cy + 28,
                     UiCol::CREAM, 8);
    drawTextCentered("Recover at Elmswick (costs gil)", g.vw * 0.5f, (float)g.vh - 34.0f,
                     UiCol::GILD_LT, 8);
}

// ================================================================ intro
void drawIntroScreen() {
    ClearBackground(Color{ 4, 6, 14, 255 });
    if (g.assets.ridgeSky.id) {
        DrawTexturePro(g.assets.ridgeSky, { 0, 0, 512, 128 },
                       { 0.0f, 0.0f, (float)g.vw, (float)g.vh * 0.65f }, { 0, 0 }, 0.0f, WHITE);
    }
    DrawRectangle(0, 0, g.vw, g.vh, Fade(Color{ 4, 8, 20, 255 }, 0.62f));

    char partyLine[64];
    snprintf(partyLine, sizeof(partyLine), "%s, %s & %s",
             heroDisplayName(g.party[0]),
             heroDisplayName(g.party[1]),
             heroDisplayName(g.party[2]));
    std::string fittedParty = fitText(partyLine, (float)g.vw - 16.0f);
    const char* lines[] = {
        "Every highway turns back.",
        "The Crown of the Works is gone.",
        fittedParty.c_str(),
        "roll into Elmswick ready to ride.",
        "Meet Chief Rowan in the square,",
        "then chase the trophy down Route 765.",
        "Crew assembled. Take it flat!",
    };
    float drift = std::min(14.0f, g.introT * 4.0f);
    float startY = floorf(g.vh * 0.5f - 62.0f - drift);
    for (int i = 0; i < 7; i++) {
        const char* l = lines[i];
        float alpha = std::max(0.0f, std::min(1.0f, (g.introT - i * 0.35f) * 1.4f));
        if (alpha <= 0.01f) continue;
        bool isTag = (i == 6);
        Color col = isTag ? UiCol::GILD_LT : UiCol::CREAM;
        float y = startY + i * 12.0f + (isTag ? 5.0f : 0.0f);
        drawTextCentered(l, g.vw * 0.5f, y, Fade(col, alpha), 8);
    }
}

// ================================================================ transition fx
void drawTransitionFx() {
    // Every cut in the game uses the same eight-step palette fade (cinema.cpp).
    drawSteppedFade();
}
