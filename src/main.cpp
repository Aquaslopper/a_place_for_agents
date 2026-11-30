// main.cpp — fixed 480p 4:3 render target, CRT presentation, main loop,
// audio streams & transitions
#include "game.hpp"
#include "world.hpp"
#include "regions.hpp"
#include "battle.hpp"
#include "cinema.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

// The Windows build is a GUI-subsystem exe (WIN32 in CMake, so no console
// window), but the game still uses the plain main() entry point. MSVC's
// windows subsystem expects WinMain by default; point the linker at the
// console-style startup so main() is used. (MinGW's -mwindows already
// provides a WinMain that calls main(), so no pragma is needed there.)
#if defined(_MSC_VER)
#pragma comment(linker, "/SUBSYSTEM:windows /ENTRY:mainCRTStartup")
#endif

static void syncVirtualCanvas() {
    if (g.rt.id != 0 && g.vw == RENDER_VW && g.vh == RENDER_VH && g.uiRt.id != 0) return;
    if (g.rt.id != 0) UnloadRenderTexture(g.rt);
    if (g.uiRt.id != 0) UnloadRenderTexture(g.uiRt);
    g.vw = RENDER_VW;
    g.vh = RENDER_VH;
    g.rt = LoadRenderTexture(g.vw, g.vh);
    g.uiRt = LoadRenderTexture(g.vw, g.vh);
    SetTextureFilter(g.rt.texture, TEXTURE_FILTER_POINT);
    SetTextureFilter(g.uiRt.texture, TEXTURE_FILTER_POINT);
    SetTextureWrap(g.rt.texture, TEXTURE_WRAP_CLAMP);
    SetTextureWrap(g.uiRt.texture, TEXTURE_WRAP_CLAMP);
}

void toggleFullscreenClean() {
    ToggleBorderlessWindowed();
    g.borderlessFs = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) || IsWindowFullscreen();
    syncVirtualCanvas();
}

static void titleUpdate(float dt) {
    g.titleT += dt;
    updateClouds(dt);
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        g.titleIndex = (g.titleIndex + 2) % 3;
        playSoundIf(g.assets.cursor);
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        g.titleIndex = (g.titleIndex + 1) % 3;
        playSoundIf(g.assets.cursor);
    }

    auto trigger = [&](int idx) {
        if (idx == 0) {
            playSoundIf(g.assets.confirm);
            startNewAdventure();
        } else if (idx == 1) {
            if (g.saveExists && loadGame()) {
                g.fade = 1.0f; g.fadeDir = -1;
                if (g.mode == MODE_OVERWORLD) overworldSnapCamera();
                playSoundIf(g.assets.confirm);
            } else {
                playSoundIf(g.assets.cancel);
                pushToast("No save file found.");
            }
        } else if (idx == 2) {
            g.quitRequested = true;
        }
    };

    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) {
        trigger(g.titleIndex);
        return;
    }
    Vector2 m = getVirtualMouse();
    float menuTop = std::floor(g.vh * 0.5f - 28.0f);
    for (int i = 0; i < 3; i++) {
        Rectangle box{ std::floor(g.vw * 0.5f - 88.0f), menuTop + i * 24.0f, 176.0f, 20.0f };
        if (CheckCollisionPointRec(m, box)) {
            g.titleIndex = i;
            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                trigger(i);
                return;
            }
        }
    }
}

static void introUpdate(float dt) {
    g.introT += dt;
    if ((g.introT > 0.9f && (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) ||
                             IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_LEFT_BUTTON)))
        || g.introT > 16.0f) {
        // Begin the adventure inside the bounded, walled town of Elmswick!
        // Stepping out any town gate opens onto the Lufia II miniature World Map.
        townEnterAtCoords(0, 0, 2);
        cinemaArrive("ELMSWICK", "walk out any gate to reach the World Map", 0.0f, -4.0f);
        playSoundIf(g.assets.confirm);
    }
}

static void gameOverUpdate() {
    if (IsKeyPressed(KEY_ESCAPE)) {
        returnToTitle();
        return;
    }
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) ||
        IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        // A wipeout should cost the player something, not erase an unsaved run.
        // Elmswick is the guaranteed safe checkpoint and the recovery fee scales
        // with the purse without ever making a fresh party pay more than 10 gil.
        const int purse = std::max(0, g.gil);
        const int recoveryFee = std::min(purse, std::max(10, purse / 10));
        g.gil = purse - recoveryFee;
        for (Hero& hero : g.party) {
            hero.ko = false;
            hero.poisoned = false;
            hero.hp = hero.maxHp;
            hero.mp = hero.maxMp;
        }
        g.onShip = false;
        g.sailing = false;
        g.travelMap = false;
        g.stepDist = 0.0f;
        g.encounterGrace = 4.0f;
        clearWalkTargets();
        townEnterAtCoords(0, 0, 2);
        pushToast("Rescued to Elmswick. Recovery cost: " + std::to_string(recoveryFee) + " gil.");
    }
}

Rectangle getPresentationRect() {
    int sw = std::max(1, GetScreenWidth());
    int sh = std::max(1, GetScreenHeight());
    int vw = std::max(1, g.vw);
    int vh = std::max(1, g.vh);
    float scale = std::min((float)sw / (float)vw, (float)sh / (float)vh);
    float w = std::round((float)vw * scale);
    float h = std::round((float)vh * scale);
    return { std::floor((sw - w) * 0.5f), std::floor((sh - h) * 0.5f), w, h };
}

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(960, 720, "A Place for Agents — an endless field assignment");
    SetWindowMinSize(640, 480);
    int mon = GetCurrentMonitor();
    int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
    if (mw > 0 && mh > 0) {
        int initW = (mw >= 960 && mh >= 720) ? 960 : 640;
        int initH = initW * 3 / 4;
        SetWindowSize(initW, initH);
        SetWindowPosition((mw - initW) / 2, (mh - initH) / 2);
    }
    SetExitKey(0); // ESC opens pause menu / backs out instead of abruptly quitting
    SetTargetFPS(60);

    InitAudioDevice();
    loadAllAssets();
    syncVirtualCanvas();
    newGameState(1337u);
    g.mode = MODE_TITLE;
    refreshSaveExists();

    while (!WindowShouldClose() && !g.quitRequested) {
        syncVirtualCanvas();
        float dt = std::min(0.05f, GetFrameTime());

        if (IsKeyPressed(KEY_F11) || (IsKeyDown(KEY_LEFT_ALT) && IsKeyPressed(KEY_ENTER))) {
            toggleFullscreenClean();
        }

        // Fade transitions run smoothly in every mode
        if (g.fadeDir != 0) {
            g.fade += g.fadeDir * dt * 2.6f;
            if (g.fade <= 0.0f) { g.fade = 0.0f; g.fadeDir = 0; }
            if (g.fade >= 1.0f) { g.fade = 1.0f; g.fadeDir = 0; }
        }

        // Keep monotonic animation clock, region banner, and toasts alive in every mode
        gAnimTime += dt;
        if (g.toastT > 0) g.toastT = std::max(0.0f, g.toastT - dt);
        if (g.regionBannerT > 0) g.regionBannerT = std::max(0.0f, g.regionBannerT - dt);
        bool selfTicks = (g.mode == MODE_OVERWORLD || g.mode == MODE_TOWN ||
                          g.mode == MODE_ROOM || g.mode == MODE_DUNGEON ||
                          g.mode == MODE_BATTLE || g.mode == MODE_SAIL);
        if (!selfTicks) {
            g.totalTime += dt;
        }

        switch (g.mode) {
            case MODE_TITLE:     titleUpdate(dt); break;
            case MODE_INTRO:     introUpdate(dt); break;
            case MODE_OVERWORLD: overworldUpdate(dt); break;
            case MODE_TOWN:      townUpdate(dt); break;
            case MODE_ROOM:      roomUpdate(dt); break;
            case MODE_DUNGEON:   dungeonUpdate(dt); break;
            case MODE_SAIL:      sailUpdate(dt); break;
            case MODE_DIALOG:    dialogUpdate(dt); break;
            case MODE_MENU:      menuUpdate(dt); break;
            case MODE_BATTLE:    battleUpdate(dt); break;
            case MODE_GAMEOVER:  gameOverUpdate(); break;
        }

        updateScore(dt);

        // Pointing-hand cursor whenever a drawButton is hovered (layout runs a
        // frame ahead of this read, which is fine for a cursor hint).
        if (g.hotButtons > 0) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        else SetMouseCursor(MOUSE_CURSOR_DEFAULT);
        g.hotButtons = 0; // fresh hover set for the draw below
        // Two layers: the WORLD (drawn at 512x288, presented as a zoomed
        // 256x192 center crop = 16x12 tiles) and the UI (full frame, crisp,
        // drawn over it). Full-frame scenes (title/battle/interiors) skip the
        // crop entirely.
        Mode bgMode = g.mode;
        if (g.mode == MODE_DIALOG) bgMode = g.dialogReturn;
        else if (g.mode == MODE_MENU) bgMode = g.menuReturn;
        bool zoomed = (bgMode == MODE_OVERWORLD || bgMode == MODE_TOWN || bgMode == MODE_SAIL);
        bool fullFrame = !zoomed;

        auto drawBackground = [&]() {
            switch (bgMode) {
                case MODE_OVERWORLD: drawWorld(); break;
                case MODE_TOWN:      townDraw();  break;
                case MODE_ROOM:      roomDraw();  break;
                case MODE_DUNGEON:   dungeonDraw(); break;
                case MODE_SAIL:      sailDraw();  break;
                default: break;
            }
        };

        // ---- world pass (only the zoomed scenes)
        BeginTextureMode(g.rt);
        ClearBackground(Color{ 10, 14, 26, 255 });
        if (zoomed) drawBackground();
        EndTextureMode();

        // ---- UI pass
        BeginTextureMode(g.uiRt);
        ClearBackground(BLANK);
        if (!zoomed && g.mode != MODE_TITLE && g.mode != MODE_INTRO &&
            g.mode != MODE_GAMEOVER && g.mode != MODE_BATTLE) {
            // full-frame scene behind a dialog/menu (interior, dungeon)
            if (g.mode == MODE_DIALOG || g.mode == MODE_MENU) drawBackground();
            else drawBackground();
        }
        switch (g.mode) {
            case MODE_TITLE:
                drawTitleScreen();
                break;
            case MODE_INTRO:
                drawIntroScreen();
                break;
            case MODE_OVERWORLD:
                drawHUD();
                drawRegionBanner();
                if (g.travelMap) worldDrawOverviewMap();
                drawCinemaOverlay();
                break;
            case MODE_TOWN:
                drawHUD();
                drawCinemaOverlay();
                break;
            case MODE_ROOM:
                drawCinemaOverlay();
                break;
            case MODE_DUNGEON:
                drawCinemaOverlay();
                break;
            case MODE_SAIL:
                drawHUD();
                sailHud();
                drawRegionBanner();
                if (g.travelMap) worldDrawOverviewMap();
                drawCinemaOverlay();
                break;
            case MODE_DIALOG:
                if (g.dialogReturn == MODE_SAIL || g.dialogReturn == MODE_TOWN ||
                    g.dialogReturn == MODE_OVERWORLD) {
                    drawHUD();
                    if (g.travelMap) worldDrawOverviewMap();
                }
                drawDialogBox();
                break;
            case MODE_MENU:
                if (g.menuReturn == MODE_SAIL || g.menuReturn == MODE_TOWN ||
                    g.menuReturn == MODE_OVERWORLD) {
                    // the map may stay up behind the pause menu
                    if (g.travelMap) worldDrawOverviewMap();
                }
                drawMenuScreen();
                break;
            case MODE_BATTLE:
                battleDraw();
                break;
            case MODE_GAMEOVER:
                drawGameOverScreen();
                break;
        }
        drawTransitionFx();
        EndTextureMode();

        // ---- present: world zoomed (center crop), UI pixel-perfect on top
        Rectangle dst = getPresentationRect();
        // The 512x288 frame shows a 256x192 center crop: exactly 16x12 tiles.
        Rectangle src{ (g.vw - 256.0f) * 0.5f, (g.vh - 192.0f) * 0.5f, 256.0f, -192.0f };
        Rectangle srcFull{ 0.0f, 0.0f, (float)g.vw, -(float)g.vh };

        BeginDrawing();
        ClearBackground(BLACK);
        auto setCrt = [&](float sw, float sh) {
            Vector2 sourceSize{ sw, sh };
            Vector2 outputSize{ dst.width, dst.height };
            float strength = 1.0f;
            if (g.assets.crtSourceSizeLoc >= 0)
                SetShaderValue(g.assets.crtShader, g.assets.crtSourceSizeLoc,
                               &sourceSize, SHADER_UNIFORM_VEC2);
            if (g.assets.crtOutputSizeLoc >= 0)
                SetShaderValue(g.assets.crtShader, g.assets.crtOutputSizeLoc,
                               &outputSize, SHADER_UNIFORM_VEC2);
            if (g.assets.crtStrengthLoc >= 0)
                SetShaderValue(g.assets.crtShader, g.assets.crtStrengthLoc,
                               &strength, SHADER_UNIFORM_FLOAT);
        };
        if (g.crtOn && g.assets.crtShader.id != 0) {
            if (!fullFrame) {
                setCrt(256.0f, 192.0f);
                BeginShaderMode(g.assets.crtShader);
                DrawTexturePro(g.rt.texture, src, dst, { 0, 0 }, 0.0f, WHITE);
                EndShaderMode();
            }
            setCrt((float)g.vw, (float)g.vh);
            BeginShaderMode(g.assets.crtShader);
            DrawTexturePro(g.uiRt.texture, srcFull, dst, { 0, 0 }, 0.0f, WHITE);
            EndShaderMode();
        } else {
            if (!fullFrame) DrawTexturePro(g.rt.texture, src, dst, { 0, 0 }, 0.0f, WHITE);
            DrawTexturePro(g.uiRt.texture, srcFull, dst, { 0, 0 }, 0.0f, WHITE);
        }
        EndDrawing();
    }

    if (g.assets.crtShader.id != 0) UnloadShader(g.assets.crtShader);
    UnloadRenderTexture(g.rt);
    UnloadRenderTexture(g.uiRt);
    unloadScore();
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
