// main.cpp — native 256x224 SNES render target shown at 4:3, CRT presentation,
// main loop, audio streams & transitions
#include "game.hpp"
#include "world.hpp"
#include "battle.hpp"
#include "cinema.hpp"
#include "overworld_gen.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

// The Windows build is a GUI-subsystem exe (WIN32 in CMake, so no console
// window), but the game still uses the plain main() entry point. MSVC's
// windows subsystem expects WinMain by default; point the linker at the
// console-style startup so main() is used. (MinGW's -mwindows already
// provides a WinMain that calls main(), so no pragma is needed there.)
#if defined(_MSC_VER)
#pragma comment(linker, "/SUBSYSTEM:windows /ENTRY:mainCRTStartup")
#endif

static void syncVirtualCanvas() {
    if (g.rt.id != 0 && g.vw == RENDER_VW && g.vh == RENDER_VH) return;
    if (g.rt.id != 0) UnloadRenderTexture(g.rt);
    g.vw = RENDER_VW;
    g.vh = RENDER_VH;
    g.rt = LoadRenderTexture(g.vw, g.vh);
    SetTextureFilter(g.rt.texture, TEXTURE_FILTER_POINT);
    SetTextureWrap(g.rt.texture, TEXTURE_WRAP_CLAMP);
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
            openPartyBuilder();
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
    const float menuTop = 88.0f;
    for (int i = 0; i < 3; i++) {
        Rectangle box{ std::floor(g.vw * 0.5f - 72.0f), menuTop + i * 19.0f, 144.0f, 17.0f };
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
        cinemaArrive("ELMSWICK", "Route 765 - paddock gate", 0.0f, -4.0f);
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
        g.travelMap = false;
        g.stepDist = 0.0f;
        g.encounterGrace = 4.0f;
        dungeonResetRuntime();
        clearWalkTargets();
        townEnterAtCoords(0, 0, 2);
        pushToast("Rescued to Elmswick. Recovery cost: " + std::to_string(recoveryFee) + " gil.");
    }
}

Rectangle getPresentationRect() {
    int sw = std::max(1, GetScreenWidth());
    int sh = std::max(1, GetScreenHeight());
    // The SNES framebuffer is 256x224 with non-square pixels; the hardware
    // showed it on a 4:3 screen by stretching horizontally. Present the whole
    // image at 4:3 (letterboxing only when the window is taller than 4:3).
    const float kAspect = 4.0f / 3.0f;
    float w = (float)sw;
    float h = w / kAspect;
    if (h > (float)sh) {
        h = (float)sh;
        w = h * kAspect;
    }
    w = std::round(w);
    h = std::round(h);
    return { std::floor(((float)sw - w) * 0.5f), std::floor(((float)sh - h) * 0.5f), w, h };
}

// One frame of the game: update, render to the 256x224 framebuffer, present.
// Native builds call this from the while() loop below; the web build hands it
// to requestAnimationFrame through emscripten_set_main_loop.
static void gameFrame(void);

static void shutdownGame() {
    if (g.assets.crtShader.id != 0) UnloadShader(g.assets.crtShader);
    UnloadRenderTexture(g.rt);
    unloadScore();
    CloseAudioDevice();
    CloseWindow();
}

int main() {
#if defined(PLATFORM_WEB)
    // Arm the page's watchdog here, not on load: the 18 MB asset bundle is
    // downloaded before main() is entered.
    MAIN_THREAD_EM_ASM({ if (window.apfaArmWatchdog) window.apfaArmWatchdog(); });
#endif
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(960, 720, "A Place for Agents — an endless field assignment");
#if defined(PLATFORM_WEB)
    // raylib's web backend logs "Failed to initialize Window" and returns with
    // no GL context, so the first texture load dereferences nothing and the
    // page dies with a TypeError. Stop cleanly and let the shell say why.
    if (!IsWindowReady()) {
        TraceLog(LOG_ERROR, "no WebGL context: the page could not create one");
        MAIN_THREAD_EM_ASM({
            if (window.apfaFatal) window.apfaFatal('No WebGL 2 context could be created in this browser.');
        });
        return 1;
    }
#endif
#if !defined(PLATFORM_WEB)
    // A browser canvas is sized by the page and the monitor queries below are
    // meaningless there; web/shell.html owns the presentation.
    SetWindowMinSize(640, 480);
    int mon = GetCurrentMonitor();
    int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
    if (mw > 0 && mh > 0) {
        int initW = (mw >= 960 && mh >= 720) ? 960 : 640;
        int initH = initW * 3 / 4;
        SetWindowSize(initW, initH);
        SetWindowPosition((mw - initW) / 2, (mh - initH) / 2);
    }
#endif
    SetExitKey(0); // ESC opens pause menu / backs out instead of abruptly quitting
    // The web build is paced by requestAnimationFrame (see gameFrame); a
    // target-FPS busy wait only starves the audio callback in a browser.
#if !defined(PLATFORM_WEB)
    SetTargetFPS(60);
#endif

    InitAudioDevice();
    loadAllAssets();
    syncVirtualCanvas();
    g.mode = MODE_TITLE;
    refreshSaveExists();

#if !defined(PLATFORM_WEB)
    while (!WindowShouldClose() && !g.quitRequested) gameFrame();
    shutdownGame();
#endif
    return 0;
}

static void gameFrame() {
#if defined(PLATFORM_WEB)
    // "Quit" cannot close a tab. Show the title screen instead of running a
    // frozen frame loop behind a dead menu choice.
    if (g.quitRequested) {
        g.quitRequested = false;
        returnToTitle();
    }
#endif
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
    for (auto& toast : g.toasts) toast.time -= dt;
    g.toasts.erase(std::remove_if(g.toasts.begin(), g.toasts.end(),
        [](const Game::Toast& t) { return t.time <= 0.0f; }), g.toasts.end());
    if (g.regionBannerT > 0) g.regionBannerT = std::max(0.0f, g.regionBannerT - dt);
    bool selfTicks = (g.mode == MODE_OVERWORLD || g.mode == MODE_TOWN ||
                      g.mode == MODE_ROOM || g.mode == MODE_DUNGEON ||
                      g.mode == MODE_BATTLE);
    if (!selfTicks) {
        g.totalTime += dt;
    }

    switch (g.mode) {
        case MODE_TITLE:        titleUpdate(dt); break;
        case MODE_PARTY_CREATE: partyBuilderUpdate(dt); break;
        case MODE_INTRO:        introUpdate(dt); break;
        case MODE_OVERWORLD: overworldUpdate(dt); break;
        case MODE_TOWN:      townUpdate(dt); break;
        case MODE_ROOM:      roomUpdate(dt); break;
        case MODE_DUNGEON:   dungeonUpdate(dt); break;
        case MODE_DIALOG:    dialogUpdate(dt); break;
        case MODE_MENU:      menuUpdate(dt); break;
        case MODE_BATTLE:    battleUpdate(dt); break;
        case MODE_GAMEOVER:  gameOverUpdate(); break;
    }

    // Arrival plates & establishing shots advance in every mode (a no-op
    // while no shot is running). Without this tick the cinema state machine
    // never leaves its first beat and plates never appear.
    cinemaUpdate(dt);

    // The browser has no prefetch worker: build at most one continent's worth
    // of queued neighbours here, inside this frame's remaining budget.
    apfa::owPumpPrefetch(4);

    updateScore(dt);

    // Pointing-hand cursor whenever a drawButton is hovered (layout runs a
    // frame ahead of this read, which is fine for a cursor hint).
    if (g.hotButtons > 0) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    else SetMouseCursor(MOUSE_CURSOR_DEFAULT);
    g.hotButtons = 0; // fresh hover set for the draw below
    // ---- render to crisp virtual framebuffer
    BeginTextureMode(g.rt);
    ClearBackground(Color{ 20, 13, 10, 255 });
    switch (g.mode) {
        case MODE_TITLE:
            drawTitleScreen();
            break;
        case MODE_PARTY_CREATE:
            drawPartyBuilderScreen();
            break;
        case MODE_INTRO:
            drawIntroScreen();
            break;
        case MODE_OVERWORLD:
            drawWorld();
            drawHUD();
            drawCinemaOverlay();
            break;
        case MODE_TOWN:
            townDraw();
            drawHUD();
            drawCinemaOverlay();
            break;
        case MODE_ROOM:
            roomDraw();
            drawCinemaOverlay();
            break;
        case MODE_DUNGEON:
            dungeonDraw();
            drawCinemaOverlay();
            break;
        case MODE_DIALOG:
            if (g.dialogReturn == MODE_ROOM) roomDraw();
            else if (g.dialogReturn == MODE_DUNGEON) dungeonDraw();
            else if (g.dialogReturn == MODE_TOWN) { townDraw(); drawHUD(); }
            else { drawWorld(); drawHUD(); }
            drawDialogBox();
            break;
        case MODE_MENU:
            if (g.menuReturn == MODE_ROOM) roomDraw();
            else if (g.menuReturn == MODE_DUNGEON) dungeonDraw();
            else if (g.menuReturn == MODE_TOWN) { townDraw(); }
            else { drawWorld(); }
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

    // ---- present the fixed 4:3 image directly; no extra bilinear upscale
    Rectangle dst = getPresentationRect();
    Rectangle src{ 0.0f, 0.0f, (float)g.vw, -(float)g.vh };

    BeginDrawing();
    ClearBackground(BLACK);
    if (g.crtOn && g.assets.crtShader.id != 0) {
        Vector2 sourceSize{ (float)g.vw, (float)g.vh };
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
        BeginShaderMode(g.assets.crtShader);
        DrawTexturePro(g.rt.texture, src, dst, { 0, 0 }, 0.0f, WHITE);
        EndShaderMode();
    } else {
        DrawTexturePro(g.rt.texture, src, dst, { 0, 0 }, 0.0f, WHITE);
    }
    EndDrawing();

#if defined(PLATFORM_WEB)
    // One call per presented frame: clears the boot watchdog on the first one
    // and leaves the page able to tell "drawing" from "drew once then died".
    MAIN_THREAD_EM_ASM({ if (window.apfaFrameTick) window.apfaFrameTick(); });
#endif
}
