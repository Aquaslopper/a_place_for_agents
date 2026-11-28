// raylib_shim.cpp — a software implementation of the raylib 5.5 API surface
// this game uses, so the REAL game code can run headlessly (no GPU, no X11)
// and be driven frame-by-frame with scripted input and PNG capture.
//
// It is a test harness, not a renderer replacement: the game's own main() and
// every src/*.cpp compile unchanged against the real raylib.h; only the
// library behind the header is swapped. Textures are CPU pixel buffers,
// glyphs are rasterised with stb_truetype (same library raylib uses), and
// drawing is a nearest-neighbour software rasteriser with alpha/additive
// blending. Render textures are stored top-down and flagged so the negative
// source-height flip the game uses reproduces raylib's GL behaviour.
//
// See tools/headless/harness.cpp for the input/capture API.
#include "raylib.h"
#include "shim.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <string>
#include <vector>
#include <unordered_map>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

// ------------------------------------------------------------------ pixels
struct Pix { unsigned char r, g, b, a; };

struct Framebuffer {
    int w = 0, h = 0;
    std::vector<Pix> px;
    void resize(int W, int H) { w = W; h = H; px.assign((size_t)W * H, Pix{ 0, 0, 0, 255 }); }
    inline void set(int x, int y, Pix c) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        px[(size_t)y * w + x] = c;
    }
};

struct Tex {
    int w = 0, h = 0;
    bool isRT = false;
    std::vector<Pix> px;
    Framebuffer* fb = nullptr;   // render textures draw into their framebuffer
};

static std::vector<Tex*> gTextures;      // id = index + 1
static Framebuffer gScreen;
static Framebuffer* gTarget = &gScreen;
static int gBlendMode = BLEND_ALPHA;
static int gWinW = 1280, gWinH = 720;
static bool gBorderless = false;
static bool gShouldClose = false;
static float gFrameTime = 1.0f / 60.0f;
static unsigned long gFrame = 0;
static unsigned gRngState = 0x1337u;

// input state
static bool gKeyDown[512] = {};
static bool gKeyPressed[512] = {};
static bool gKeyDesired[512] = {};
static bool gKeyTap[512] = {};
static bool gMouseDown[8] = {};
static bool gMousePressed[8] = {};
static bool gMouseDesired[8] = {};
static bool gMouseTap[8] = {};
static float gMouseX = 0, gMouseY = 0;
static float gWheel = 0, gWheelNext = 0;

// fonts
struct ShimFont {
    stbtt_fontinfo info;
    std::vector<unsigned char> ttf;
    std::vector<Rectangle> recs;
    std::vector<GlyphInfo> glyphs;
    Tex* atlas = nullptr;
    int baseSize = 0;
};
static std::vector<ShimFont*> gFonts;
static std::unordered_map<int, Tex*> gTexById;

// hooks
void (*shim_on_frame_end)(void) = nullptr;

// ------------------------------------------------------------------ helpers
static inline unsigned char clamp8(int v) { return (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v); }

static inline void blendPix(Framebuffer& fb, int x, int y, Pix c) {
    if (x < 0 || y < 0 || x >= fb.w || y >= fb.h) return;
    Pix& d = fb.px[(size_t)y * fb.w + x];
    if (gBlendMode == BLEND_ADDITIVE) {
        int a = c.a;
        d.r = clamp8(d.r + (c.r * a) / 255);
        d.g = clamp8(d.g + (c.g * a) / 255);
        d.b = clamp8(d.b + (c.b * a) / 255);
        d.a = 255;
        return;
    }
    if (c.a == 255) { d = c; return; }
    if (c.a == 0) return;
    int a = c.a, ia = 255 - a;
    d.r = (unsigned char)((c.r * a + d.r * ia) / 255);
    d.g = (unsigned char)((c.g * a + d.g * ia) / 255);
    d.b = (unsigned char)((c.b * a + d.b * ia) / 255);
    d.a = 255;
}

static Tex* texById(unsigned id) {
    if (id == 0 || id > gTextures.size()) return nullptr;
    return gTextures[id - 1];
}

static unsigned newTexId(Tex* t) {
    gTextures.push_back(t);
    return (unsigned)gTextures.size();
}

// ------------------------------------------------------------------ window
void InitWindow(int width, int height, const char* title) {
    gWinW = width; gWinH = height;
    gScreen.resize(width, height);
    gTarget = &gScreen;
    (void)title;
}
void CloseWindow(void) {}
bool WindowShouldClose(void) { return gShouldClose; }
void SetConfigFlags(unsigned int flags) { (void)flags; }
void SetWindowMinSize(int w, int h) { (void)w; (void)h; }
void SetWindowSize(int w, int h) { gWinW = w; gWinH = h; gScreen.resize(w, h); }
void SetWindowPosition(int x, int y) { (void)x; (void)y; }
void SetTargetFPS(int fps) { (void)fps; }
void SetExitKey(int key) { (void)key; }
int GetScreenWidth(void) { return gWinW; }
int GetScreenHeight(void) { return gWinH; }
int GetCurrentMonitor(void) { return 0; }
int GetMonitorWidth(int monitor) { (void)monitor; return 1920; }
int GetMonitorHeight(int monitor) { (void)monitor; return 1080; }
void ToggleBorderlessWindowed(void) { gBorderless = !gBorderless; }
bool IsWindowFullscreen(void) { return false; }
bool IsWindowState(unsigned int flag) {
    if (flag == FLAG_BORDERLESS_WINDOWED_MODE) return gBorderless;
    return false;
}
float GetFrameTime(void) { return gFrameTime; }
const char* GetApplicationDirectory(void) { return "./"; }

void BeginDrawing(void) { gTarget = &gScreen; }
void EndDrawing(void) {
    ++gFrame;
    if (shim_on_frame_end) shim_on_frame_end();
    // latch input edges for the next frame (raylib polls events in EndDrawing)
    for (int i = 0; i < 512; i++) {
        bool nd = gKeyDesired[i] || gKeyTap[i];
        gKeyPressed[i] = nd && !gKeyDown[i];
        gKeyDown[i] = nd;
        gKeyTap[i] = false;
    }
    for (int i = 0; i < 8; i++) {
        bool nd = gMouseDesired[i] || gMouseTap[i];
        gMousePressed[i] = nd && !gMouseDown[i];
        gMouseDown[i] = nd;
        gMouseTap[i] = false;
    }
    gWheel = gWheelNext;
    gWheelNext = 0;
}

// ------------------------------------------------------------------ input
bool IsKeyDown(int key) { return key >= 0 && key < 512 && gKeyDown[key]; }
bool IsKeyPressed(int key) { return key >= 0 && key < 512 && gKeyPressed[key]; }
bool IsMouseButtonPressed(int button) { return button >= 0 && button < 8 && gMousePressed[button]; }
Vector2 GetMousePosition(void) { return { gMouseX, gMouseY }; }
float GetMouseWheelMove(void) { return gWheel; }
void SetMouseCursor(int cursor) { (void)cursor; }

void shimSetKey(int key, bool down) { if (key >= 0 && key < 512) gKeyDesired[key] = down; }
void shimTapKey(int key) { if (key >= 0 && key < 512) gKeyTap[key] = true; }
void shimReleaseAllKeys(void) { for (int i = 0; i < 512; i++) gKeyDesired[i] = false; }
void shimSetMouse(float x, float y) { gMouseX = x; gMouseY = y; }
void shimSetMouseButton(int b, bool down) { if (b >= 0 && b < 8) gMouseDesired[b] = down; }
void shimTapMouseButton(int b) { if (b >= 0 && b < 8) gMouseTap[b] = true; }
void shimSetWheel(float v) { gWheelNext += v; }
void shimQuit(void) { gShouldClose = true; }
unsigned long shimFrame(void) { return gFrame; }
void shimSetFrameTime(float dt) { gFrameTime = dt; }

bool shimCapturePNG(const char* path) {
    std::vector<unsigned char> rgb((size_t)gScreen.w * gScreen.h * 3);
    for (size_t i = 0; i < rgb.size() / 3; i++) {
        rgb[i * 3 + 0] = gScreen.px[i].r;
        rgb[i * 3 + 1] = gScreen.px[i].g;
        rgb[i * 3 + 2] = gScreen.px[i].b;
    }
    return stbi_write_png(path, gScreen.w, gScreen.h, 3, rgb.data(), gScreen.w * 3) != 0;
}

bool shimCaptureTargetPNG(const char* path) {
    Framebuffer& fb = *gTarget;
    std::vector<unsigned char> rgb((size_t)fb.w * fb.h * 3);
    for (size_t i = 0; i < rgb.size() / 3; i++) {
        rgb[i * 3 + 0] = fb.px[i].r;
        rgb[i * 3 + 1] = fb.px[i].g;
        rgb[i * 3 + 2] = fb.px[i].b;
    }
    return stbi_write_png(path, fb.w, fb.h, 3, rgb.data(), fb.w * 3) != 0;
}

// ------------------------------------------------------------------ misc
void TraceLog(int logLevel, const char* text, ...) {
    va_list args;
    va_start(args, text);
    const char* tag = logLevel == LOG_ERROR ? "ERROR" : logLevel == LOG_WARNING ? "WARN" : "INFO";
    fprintf(stderr, "[raylib:%s] ", tag);
    vfprintf(stderr, text, args);
    fprintf(stderr, "\n");
    va_end(args);
}
int GetRandomValue(int min, int max) {
    if (min > max) { int t = min; min = max; max = t; }
    gRngState = gRngState * 1664525u + 1013904223u;
    unsigned r = (gRngState >> 8) & 0xFFFFFFu;
    return min + (int)(r % (unsigned)(max - min + 1));
}
Color Fade(Color color, float alpha) {
    if (alpha < 0) alpha = 0; else if (alpha > 1) alpha = 1;
    color.a = (unsigned char)(255.0f * alpha);
    return color;
}
bool CheckCollisionPointRec(Vector2 p, Rectangle r) {
    return p.x >= r.x && p.x < r.x + r.width && p.y >= r.y && p.y < r.y + r.height;
}
bool FileExists(const char* fileName) {
    FILE* f = fopen(fileName, "rb");
    if (f) { fclose(f); return true; }
    return false;
}
unsigned char* LoadFileData(const char* fileName, int* dataSize) {
    *dataSize = 0;
    FILE* f = fopen(fileName, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return nullptr; }
    unsigned char* data = (unsigned char*)malloc((size_t)n);
    if (fread(data, 1, (size_t)n, f) != (size_t)n) { free(data); fclose(f); return nullptr; }
    fclose(f);
    *dataSize = (int)n;
    return data;
}
void UnloadFileData(unsigned char* data) { free(data); }
bool SaveFileData(const char* fileName, void* data, int dataSize) {
    FILE* f = fopen(fileName, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, (size_t)dataSize, f) == (size_t)dataSize;
    fclose(f);
    return ok;
}

// ------------------------------------------------------------------ textures
Texture2D LoadTexture(const char* fileName) {
    Texture2D t{};
    int w, h, comp;
    unsigned char* data = stbi_load(fileName, &w, &h, &comp, 4);
    if (!data) return t;
    Tex* tex = new Tex();
    tex->w = w; tex->h = h;
    tex->px.resize((size_t)w * h);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        tex->px[i] = Pix{ data[i * 4], data[i * 4 + 1], data[i * 4 + 2], data[i * 4 + 3] };
    }
    stbi_image_free(data);
    t.id = newTexId(tex);
    t.width = w; t.height = h; t.mipmaps = 1; t.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    return t;
}
void SetTextureFilter(Texture2D texture, int filter) { (void)texture; (void)filter; }
void SetTextureWrap(Texture2D texture, int wrap) { (void)texture; (void)wrap; }

RenderTexture2D LoadRenderTexture(int width, int height) {
    RenderTexture2D rt{};
    Tex* tex = new Tex();
    tex->w = width; tex->h = height; tex->isRT = true;
    tex->fb = new Framebuffer();
    tex->fb->resize(width, height);
    rt.id = newTexId(tex);           // nonzero: the game tests rt.id != 0
    rt.texture.id = rt.id;
    rt.texture.width = width; rt.texture.height = height;
    rt.texture.mipmaps = 1; rt.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    return rt;
}
void UnloadRenderTexture(RenderTexture2D target) {
    Tex* t = texById(target.id);
    if (t && t->isRT) {
        delete t->fb;
        t->fb = nullptr;
        t->w = t->h = 0;             // keep the slot so ids stay stable
    }
}
void BeginTextureMode(RenderTexture2D target) {
    Tex* t = texById(target.id);
    gTarget = (t && t->fb) ? t->fb : &gScreen;
}
void EndTextureMode(void) { gTarget = &gScreen; }
void BeginBlendMode(int mode) { gBlendMode = mode; }
void EndBlendMode(void) { gBlendMode = BLEND_ALPHA; }

void ClearBackground(Color color) {
    Pix c{ color.r, color.g, color.b, color.a };
    for (auto& p : gTarget->px) p = c;
}

// ------------------------------------------------------------------ shapes
void DrawRectangle(int x, int y, int w, int h, Color color) {
    Pix c{ color.r, color.g, color.b, color.a };
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            blendPix(*gTarget, xx, yy, c);
}
void DrawRectangleRec(Rectangle rec, Color color) {
    DrawRectangle((int)floorf(rec.x), (int)floorf(rec.y), (int)roundf(rec.width), (int)roundf(rec.height), color);
}
void DrawRectangleLines(int x, int y, int w, int h, Color color) {
    DrawRectangleLinesEx({ (float)x, (float)y, (float)w, (float)h }, 1.0f, color);
}
void DrawRectangleLinesEx(Rectangle rec, float lineThick, Color color) {
    int t = (int)roundf(lineThick);
    if (t < 1) t = 1;
    int x = (int)floorf(rec.x), y = (int)floorf(rec.y);
    int w = (int)roundf(rec.width), h = (int)roundf(rec.height);
    DrawRectangle(x, y, w, t, color);
    DrawRectangle(x, y + h - t, w, t, color);
    DrawRectangle(x, y + t, t, h - 2 * t, color);
    DrawRectangle(x + w - t, y + t, t, h - 2 * t, color);
}
void DrawRectangleGradientV(int x, int y, int w, int h, Color top, Color bottom) {
    for (int yy = 0; yy < h; yy++) {
        float t = h > 1 ? (float)yy / (h - 1) : 0;
        Color c{
            (unsigned char)(top.r + (bottom.r - top.r) * t),
            (unsigned char)(top.g + (bottom.g - top.g) * t),
            (unsigned char)(top.b + (bottom.b - top.b) * t),
            (unsigned char)(top.a + (bottom.a - top.a) * t)
        };
        DrawRectangle(x, y + yy, w, 1, c);
    }
}
void DrawRectangleGradientH(int x, int y, int w, int h, Color left, Color right) {
    for (int xx = 0; xx < w; xx++) {
        float t = w > 1 ? (float)xx / (w - 1) : 0;
        Color c{
            (unsigned char)(left.r + (right.r - left.r) * t),
            (unsigned char)(left.g + (right.g - left.g) * t),
            (unsigned char)(left.b + (right.b - left.b) * t),
            (unsigned char)(left.a + (right.a - left.a) * t)
        };
        DrawRectangle(x + xx, y, 1, h, c);
    }
}
void DrawCircle(int cx, int cy, float radius, Color color) {
    DrawEllipse(cx, cy, radius, radius, color);
}
void DrawCircleLines(int cx, int cy, float radius, Color color) {
    int r = (int)roundf(radius);
    for (int a = 0; a < 360; a += 2) {
        float rad = a * 0.0174532925f;
        blendPix(*gTarget, cx + (int)roundf(cosf(rad) * r), cy + (int)roundf(sinf(rad) * r),
                 Pix{ color.r, color.g, color.b, color.a });
    }
}
void DrawCircleGradient(int cx, int cy, float radius, Color inner, Color outer) {
    int r = (int)ceilf(radius);
    for (int yy = -r; yy <= r; yy++) {
        for (int xx = -r; xx <= r; xx++) {
            float d = sqrtf((float)(xx * xx + yy * yy));
            if (d > radius) continue;
            float t = radius > 0 ? d / radius : 0;
            Color c{
                (unsigned char)(inner.r + (outer.r - inner.r) * t),
                (unsigned char)(inner.g + (outer.g - inner.g) * t),
                (unsigned char)(inner.b + (outer.b - inner.b) * t),
                (unsigned char)(inner.a + (outer.a - inner.a) * t)
            };
            blendPix(*gTarget, cx + xx, cy + yy, Pix{ c.r, c.g, c.b, c.a });
        }
    }
}
void DrawEllipse(int cx, int cy, float radiusH, float radiusV, Color color) {
    int rh = (int)ceilf(radiusH), rv = (int)ceilf(radiusV);
    for (int yy = -rv; yy <= rv; yy++) {
        for (int xx = -rh; xx <= rh; xx++) {
            float nx = radiusH > 0 ? xx / radiusH : 0;
            float ny = radiusV > 0 ? yy / radiusV : 0;
            if (nx * nx + ny * ny <= 1.0f)
                blendPix(*gTarget, cx + xx, cy + yy, Pix{ color.r, color.g, color.b, color.a });
        }
    }
}
void DrawRing(Vector2 center, float innerRadius, float outerRadius, float startAngle, float endAngle, int segments, Color color) {
    (void)segments;
    int r = (int)ceilf(outerRadius);
    float a0 = startAngle * 0.0174532925f, a1 = endAngle * 0.0174532925f;
    if (a1 < a0) a1 += 6.283185307f;
    for (int yy = -r; yy <= r; yy++) {
        for (int xx = -r; xx <= r; xx++) {
            float d = sqrtf((float)(xx * xx + yy * yy));
            if (d < innerRadius || d > outerRadius) continue;
            float ang = atan2f((float)yy, (float)xx);
            if (ang < a0) ang += 6.283185307f;
            if (ang >= a0 && ang <= a1)
                blendPix(*gTarget, (int)center.x + xx, (int)center.y + yy, Pix{ color.r, color.g, color.b, color.a });
        }
    }
}
void DrawLine(int x1, int y1, int x2, int y2, Color color) {
    DrawLineEx({ (float)x1, (float)y1 }, { (float)x2, (float)y2 }, 1.0f, color);
}
void DrawLineEx(Vector2 a, Vector2 b, float thick, Color color) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float len = sqrtf(dx * dx + dy * dy);
    int steps = (int)ceilf(len * 2.0f);
    if (steps < 1) steps = 1;
    float t = thick * 0.5f;
    for (int i = 0; i <= steps; i++) {
        float u = (float)i / steps;
        float x = a.x + dx * u, y = a.y + dy * u;
        int x0 = (int)floorf(x - t), x1 = (int)ceilf(x + t);
        int y0 = (int)floorf(y - t), y1 = (int)ceilf(y + t);
        for (int yy = y0; yy <= y1; yy++)
            for (int xx = x0; xx <= x1; xx++)
                blendPix(*gTarget, xx, yy, Pix{ color.r, color.g, color.b, color.a });
    }
}
static float edgeFn(float ax, float ay, float bx, float by, float px, float py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}
void DrawTriangle(Vector2 v1, Vector2 v2, Vector2 v3, Color color) {
    float minX = floorf(fminf(v1.x, fminf(v2.x, v3.x)));
    float maxX = ceilf(fmaxf(v1.x, fmaxf(v2.x, v3.x)));
    float minY = floorf(fminf(v1.y, fminf(v2.y, v3.y)));
    float maxY = ceilf(fmaxf(v1.y, fmaxf(v2.y, v3.y)));
    float area = edgeFn(v1.x, v1.y, v2.x, v2.y, v3.x, v3.y);
    if (fabsf(area) < 1e-6f) return;
    for (int y = (int)minY; y <= (int)maxY; y++) {
        for (int x = (int)minX; x <= (int)maxX; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = edgeFn(v2.x, v2.y, v3.x, v3.y, px, py);
            float w1 = edgeFn(v3.x, v3.y, v1.x, v1.y, px, py);
            float w2 = edgeFn(v1.x, v1.y, v2.x, v2.y, px, py);
            bool inside = (area > 0) ? (w0 >= 0 && w1 >= 0 && w2 >= 0) : (w0 <= 0 && w1 <= 0 && w2 <= 0);
            if (inside) blendPix(*gTarget, x, y, Pix{ color.r, color.g, color.b, color.a });
        }
    }
}

// ------------------------------------------------------------------ texture drawing
static void drawTexPro(Tex* tex, Rectangle src, Rectangle dst, Vector2 origin, float rotation, Color tint) {
    if (!tex || tex->w == 0 || tex->h == 0) return;
    const std::vector<Pix>& sp = tex->fb ? tex->fb->px : tex->px;
    float sw = src.width, sh = src.height;
    if (sw == 0 || sh == 0) return;
    // render textures are stored top-down; raylib's GL ones are bottom-up, so
    // the flip the caller asks for must be inverted for them.
    if (tex->isRT) sh = -sh;
    float rot = rotation * 0.0174532925f;
    float cs = cosf(rot), sn = sinf(rot);
    float left = dst.x - origin.x, top = dst.y - origin.y;
    // inverse-map dest pixels -> source pixels
    float minX = floorf(left - fabsf(dst.width * sn) - 2);
    float maxX = ceilf(left + dst.width + fabsf(dst.width * sn) + 2);
    float minY = floorf(top - fabsf(dst.width * sn) - 2);
    float maxY = ceilf(top + dst.height + fabsf(dst.width * sn) + 2);
    float invW = 1.0f / dst.width, invH = 1.0f / dst.height;
    float tintR = tint.r / 255.0f, tintG = tint.g / 255.0f, tintB = tint.b / 255.0f, tintA = tint.a / 255.0f;
    for (int y = (int)minY; y <= (int)maxY; y++) {
        for (int x = (int)minX; x <= (int)maxX; x++) {
            float px = x + 0.5f - dst.x, py = y + 0.5f - dst.y;
            // undo rotation around dst origin (dst.x, dst.y)
            float lx = px * cs + py * sn + origin.x;
            float ly = -px * sn + py * cs + origin.y;
            float u = lx * invW, v = ly * invH;
            if (u < 0 || u >= 1 || v < 0 || v >= 1) continue;
            float sx = src.x + u * sw;
            float sy = src.y + v * sh;
            int ix = (int)floorf(sx), iy = (int)floorf(sy);
            if (ix < 0) ix = 0; if (ix >= tex->w) ix = tex->w - 1;
            if (iy < 0) iy = 0; if (iy >= tex->h) iy = tex->h - 1;
            const Pix& s = sp[(size_t)iy * tex->w + ix];
            float a = (s.a / 255.0f) * tintA;
            if (a <= 0) continue;
            Pix c{
                (unsigned char)(s.r * tintR), (unsigned char)(s.g * tintG),
                (unsigned char)(s.b * tintB), (unsigned char)(a * 255)
            };
            blendPix(*gTarget, x, y, c);
        }
    }
}
void DrawTexturePro(Texture2D texture, Rectangle source, Rectangle dest, Vector2 origin, float rotation, Color tint) {
    drawTexPro(texById(texture.id), source, dest, origin, rotation, tint);
}
void DrawTexture(Texture2D texture, int posX, int posY, Color tint) {
    Tex* t = texById(texture.id);
    if (!t) return;
    drawTexPro(t, { 0, 0, (float)t->w, (float)t->h },
               { (float)posX, (float)posY, (float)t->w, (float)t->h }, { 0, 0 }, 0, tint);
}

// ------------------------------------------------------------------ fonts
Font LoadFontEx(const char* fileName, int fontSize, int* codepoints, int codepointCount) {
    Font f{};
    int n = 0;
    unsigned char* data = LoadFileData(fileName, &n);
    if (!data || n == 0) return f;
    ShimFont* sf = new ShimFont();
    sf->ttf.assign(data, data + n);
    UnloadFileData(data);
    if (!stbtt_InitFont(&sf->info, sf->ttf.data(), 0)) { delete sf; return f; }
    sf->baseSize = fontSize;
    float scale = stbtt_ScaleForPixelHeight(&sf->info, (float)fontSize);
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&sf->info, &ascent, &descent, &lineGap);
    (void)descent; (void)lineGap;

    int first = 32, count = 95;
    if (codepoints && codepointCount > 0) { first = codepoints[0]; count = codepointCount; }
    // pack glyphs in rows of 64
    int cols = 64;
    int cellW = fontSize + 2, cellH = fontSize + 4;
    int rows = (count + cols - 1) / cols;
    int atlasW = cols * cellW, atlasH = rows * cellH;
    Tex* atlas = new Tex();
    atlas->w = atlasW; atlas->h = atlasH;
    atlas->px.assign((size_t)atlasW * atlasH, Pix{ 255, 255, 255, 0 });
    sf->atlas = atlas;
    sf->recs.resize(count);
    sf->glyphs.resize(count);
    for (int i = 0; i < count; i++) {
        int cp = first + i;
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBox(&sf->info, cp, scale, scale, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        if (gw < 0) gw = 0; if (gh < 0) gh = 0;
        int ax, lsb;
        stbtt_GetCodepointHMetrics(&sf->info, cp, &ax, &lsb);
        GlyphInfo& gi = sf->glyphs[i];
        gi.value = cp;
        gi.offsetX = x0;
        gi.offsetY = y0 + (int)(ascent * scale);
        gi.advanceX = (int)(ax * scale);
        gi.image = Image{};
        int cx = (i % cols) * cellW + 1, cy = (i / cols) * cellH + 1;
        sf->recs[i] = Rectangle{ (float)cx, (float)cy, (float)gw, (float)gh };
        if (gw > 0 && gh > 0) {
            std::vector<unsigned char> bmp((size_t)gw * gh);
            stbtt_MakeCodepointBitmap(&sf->info, bmp.data(), gw, gh, gw, scale, scale, cp);
            for (int yy = 0; yy < gh; yy++)
                for (int xx = 0; xx < gw; xx++) {
                    unsigned char a = bmp[(size_t)yy * gw + xx];
                    atlas->px[(size_t)(cy + yy) * atlasW + (cx + xx)] = Pix{ 255, 255, 255, a };
                }
        }
    }
    f.baseSize = fontSize;
    f.glyphCount = count;
    f.glyphPadding = 0;
    f.texture.id = newTexId(atlas);
    f.texture.width = atlasW; f.texture.height = atlasH;
    f.texture.mipmaps = 1; f.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    f.recs = sf->recs.data();
    f.glyphs = sf->glyphs.data();
    gFonts.push_back(sf);
    return f;
}
Font GetFontDefault(void) {
    Font f{};
    return f;
}
static int glyphIndex(Font font, int cp) {
    if (font.glyphs == nullptr || font.glyphCount == 0) return -1;
    int first = font.glyphs[0].value;
    int idx = cp - first;
    if (idx < 0 || idx >= font.glyphCount) {
        idx = '?' - first;
        if (idx < 0 || idx >= font.glyphCount) return -1;
    }
    return idx;
}
void DrawTextEx(Font font, const char* text, Vector2 position, float fontSize, float spacing, Color tint) {
    if (font.texture.id == 0 || !text) return;
    float scaleFactor = fontSize / font.baseSize;
    float ox = 0, oy = 0;
    for (const char* p = text; *p; ++p) {
        int cp = (unsigned char)*p;
        if (cp == '\n') { oy += fontSize + 2; ox = 0; continue; }
        int idx = glyphIndex(font, cp);
        if (idx < 0) continue;
        Rectangle src = font.recs[idx];
        if (cp != ' ' && cp != '\t') {
            Rectangle dst{
                position.x + ox + font.glyphs[idx].offsetX * scaleFactor,
                position.y + oy + font.glyphs[idx].offsetY * scaleFactor,
                src.width * scaleFactor, src.height * scaleFactor
            };
            DrawTexturePro(font.texture, src, dst, { 0, 0 }, 0, tint);
        }
        if (font.glyphs[idx].advanceX == 0) ox += src.width * scaleFactor + spacing;
        else ox += font.glyphs[idx].advanceX * scaleFactor + spacing;
    }
}
Vector2 MeasureTextEx(Font font, const char* text, float fontSize, float spacing) {
    Vector2 v{ 0, fontSize };
    if (font.texture.id == 0 || !text) return v;
    float scaleFactor = fontSize / font.baseSize;
    float ox = 0, maxOx = 0;
    for (const char* p = text; *p; ++p) {
        int cp = (unsigned char)*p;
        if (cp == '\n') { maxOx = fmaxf(maxOx, ox); ox = 0; v.y += fontSize + 2; continue; }
        int idx = glyphIndex(font, cp);
        if (idx < 0) continue;
        if (font.glyphs[idx].advanceX == 0) ox += font.recs[idx].width * scaleFactor + spacing;
        else ox += font.glyphs[idx].advanceX * scaleFactor + spacing;
    }
    v.x = fmaxf(maxOx, ox > 0 ? ox - spacing : 0);
    return v;
}

// ------------------------------------------------------------------ audio (silent)
void InitAudioDevice(void) {}
void CloseAudioDevice(void) {}
bool IsAudioDeviceReady(void) { return false; }
Sound LoadSound(const char* fileName) { (void)fileName; return Sound{}; }
void PlaySound(Sound sound) { (void)sound; }
Music LoadMusicStream(const char* fileName) { (void)fileName; return Music{}; }
void UnloadMusicStream(Music music) { (void)music; }
void PlayMusicStream(Music music) { (void)music; }
void StopMusicStream(Music music) { (void)music; }
void PauseMusicStream(Music music) { (void)music; }
void ResumeMusicStream(Music music) { (void)music; }
void UpdateMusicStream(Music music) { (void)music; }
bool IsMusicStreamPlaying(Music music) { (void)music; return false; }
bool IsMusicValid(Music music) { return music.ctxData != nullptr; }
void SetMusicVolume(Music music, float volume) { (void)music; (void)volume; }
float GetMusicTimeLength(Music music) { (void)music; return 60.0f; }
float GetMusicTimePlayed(Music music) { (void)music; return 0.0f; }
