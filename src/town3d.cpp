// town3d.cpp — PSX-style 3D town prototype renderer (MODE_TOWN, F3 toggle).
//
// Presentation-only: the town simulation (movement, collision, NPC AI, doors,
// gates, chests) is untouched. This file re-renders the current TownDef in
// low-poly 3D using the SAME textures and character sprites as the 2D
// renderer:
//
//   * Ground: one textured quad per tile (same 16x16 tile textures the 2D
//     autotiler falls back to), batched per texture into cached meshes.
//   * Stonework (ledges, castle ramparts, bastion walls): extruded boxes.
//   * Buildings: extruded boxes — the upper part of the building sprite is
//     mapped onto the roof face, the lower part onto the four wall faces,
//     with baked per-face shading (top bright, north dark) like PSX games.
//   * Props, chests, NPCs and the hero: camera-facing billboards using the
//     original sprite sheets and frames.
//   * Cars: flat ground quads (their sprites are top-down).
//   * Camera: perspective, slightly tilted top-down follow cam.
//   * PSX shader: clip-space vertex snapping (the classic wobble) and
//     alpha-test cutout for sprites. The game already renders into a
//     256x224 point-filtered target, which sells the low-res look.
//
// Click-to-move is disabled while 3D is active (mouse picking is not mapped
// yet); keyboard movement works exactly as in 2D.
#include "town3d.hpp"
#include "game.hpp"
#include "town.hpp"
#include "town_gen.hpp"
#include "overworld_gen.hpp"
#include "raymath.h"
#include "rlgl.h"   // rlDisableDepthMask / rlEnableDepthMask for sprite passes

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>

namespace {

// ================================================================ PSX shader
// Vertex snap wobble + alpha cutout. Vertices are baked in
// world space, so only the standard `mvp` uniform is needed.
const char* kPsnxVert = R"GLSL(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
out vec2 fragTexCoord;
out vec4 fragColor;
uniform mat4 mvp;
void main() {
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    vec4 pos = mvp * vec4(vertexPosition, 1.0);
    // PSX vertex snap: quantize clip-space XY to a coarse grid so triangles
    // wobble/jitter exactly like the original hardware. Guard w: vertices at
    // or behind the eye plane have w<=0 and would produce NaN positions.
    if (pos.w > 0.0001) {
        pos.xy /= pos.w;
        pos.xy = floor(pos.xy * vec2(160.0, 140.0)) / vec2(160.0, 140.0);
        pos.xy *= pos.w;
    }
    gl_Position = pos;
}
)GLSL";

const char* kPsnxFrag = R"GLSL(
#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
void main() {
    vec4 texel = texture(texture0, fragTexCoord);
    if (texel.a < 0.5) discard;
    finalColor = texel * colDiffuse * fragColor;
}
)GLSL";

Shader sPsnxShader{};
bool sPsnxTried = false;

void ensureShader() {
    if (sPsnxTried) return;
    sPsnxTried = true;
    sPsnxShader = LoadShaderFromMemory(kPsnxVert, kPsnxFrag);
}

// 1x1 dark texture for baked ambient-occlusion quads under buildings/props.
Texture2D sDarkTex{};
void ensureDarkTex() {
    if (sDarkTex.id != 0) return;
    // Alpha ~0.34 matches the 2D renderer's AO (Fade(Color{14,24,34}, 0.34f)).
    // Fully opaque dark quads read as solid black rectangles, not shadows.
    Image img = GenImageColor(1, 1, Color{ 14, 24, 34, 87 });
    sDarkTex = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(sDarkTex, TEXTURE_FILTER_POINT);
}

// ================================================================ mesh builder
struct MeshBuilder {
    std::vector<float> verts, uvs;
    std::vector<unsigned char> cols; // raylib Mesh.colors is RGBA bytes, 4 per vertex
    std::vector<unsigned short> idx;
    bool empty() const { return verts.empty(); }

    // Quad a-b-c-d (counter-clockwise seen from the front) with per-corner UVs/colors.
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d,
              Vector2 ta, Vector2 tb, Vector2 tc, Vector2 td,
              Color ca, Color cb, Color cc, Color cd) {
        unsigned base = (unsigned)(verts.size() / 3);
        verts.insert(verts.end(), { a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z, d.x, d.y, d.z });
        uvs.insert(uvs.end(), { ta.x, ta.y, tb.x, tb.y, tc.x, tc.y, td.x, td.y });
        cols.insert(cols.end(), { ca.r, ca.g, ca.b, ca.a,
                                  cb.r, cb.g, cb.b, cb.a,
                                  cc.r, cc.g, cc.b, cc.a,
                                  cd.r, cd.g, cd.b, cd.a });
        idx.insert(idx.end(), { (unsigned short)base, (unsigned short)(base + 2), (unsigned short)(base + 1),
                                (unsigned short)base, (unsigned short)(base + 3), (unsigned short)(base + 2) });
    }
};

// Flat ground quad (normal +Y): x0/z0 is the north-west corner.
void addGroundQuad(MeshBuilder& mb, float x0, float z0, float x1, float z1, Color c, float y = 0.0f) {
    mb.quad({ x0, y, z0 }, { x1, y, z0 }, { x1, y, z1 }, { x0, y, z1 },
            { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, c, c, c, c);
}

// ====================================================== 2D autotiler, ported
// The 2D ground pass does NOT draw one plain tile per cell. `drawRm2kAuto()`
// in town.cpp slices a 48x64 RM2k autotile sheet into 2x2 quarter-tiles (8x8)
// and selects each quarter's UV from which of the 8 neighbours share the same
// tile group. That selection is what draws the curbs, borders and corner
// blending that make the 2D town read as laid stone.
//
// The 3D view originally ignored all of this: it mapped every tile kind to a
// single flat 16x16 texture ("autotile variants are flattened to their base
// floor texture in 3D"). Result: the 3D ground was a different picture from
// the 2D ground even though it pointed at the same asset files.
//
// These helpers reproduce drawRm2kAuto()'s UV table exactly, so the 3D ground
// is the 2D map. Keep the numbers in sync with src/town.cpp:1400.
struct AutoQuarter { float x, y; };   // UV origin inside the sheet, in pixels

AutoQuarter rm2kQuarterUV(bool hs, bool vs, bool ds, int qx, int qy) {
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
    return AutoQuarter{ ux, uy };
}

// One 8x8 quarter-tile, laid flat on the ground plane at tile (x,y).
// (qx,qy) is which quarter of the 16x16 tile cell it occupies; q is the UV
// origin of that quarter's 8x8 block inside the autotile sheet (in pixels).
// Quad order matches addGroundQuad() so the winding faces +Y.
void addGroundQuarterQuad(MeshBuilder& mb, int x, int y, Texture2D& tex,
                          AutoQuarter q, int qx, int qy, Color tint) {
    if (tex.id == 0) return;
    const float u0 = q.x / tex.width,  u1 = (q.x + 8.0f) / tex.width;
    const float v0 = q.y / tex.height, v1 = (q.y + 8.0f) / tex.height;
    const float x0 = (float)x + (float)qx * 0.5f, x1 = x0 + 0.5f;
    const float z0 = (float)y + (float)qy * 0.5f, z1 = z0 + 0.5f;
    mb.quad({ x0, 0.0f, z0 }, { x1, 0.0f, z0 }, { x1, 0.0f, z1 }, { x0, 0.0f, z1 },
            { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 },
            tint, tint, tint, tint);
}

// Axis-aligned box with a roof UV rect on top and a wall UV rect on the four
// sides, plus baked per-face shading (PSX flat shading).
// `southUV` is an optional separate UV rect for the camera-facing (+Z) wall;
// leaving its width at 0 makes it fall back to `sideUV`. The 2D art has the
// plinth/step at the bottom and the door in the middle, so only that one face
// should carry the sprite's full-height wall band.
void addBox(MeshBuilder& mb, float x0, float y0, float z0, float x1, float y1, float z1,
            Rectangle topUV, Rectangle sideUV,
            float shTop, float shSouth, float shNorth, float shEast, float shWest,
            Rectangle southUV = Rectangle{ -1.0f, 0.0f, 0.0f, 0.0f }) {
    auto C = [](float s) {
        unsigned char v = (unsigned char)(s * 255.0f);
        return Color{ v, v, v, 255 };
    };
    float tu0 = topUV.x, tv0 = topUV.y, tu1 = topUV.x + topUV.width, tv1 = topUV.y + topUV.height;
    float su0 = sideUV.x, svT = sideUV.y, su1 = sideUV.x + sideUV.width, svB = sideUV.y + sideUV.height;
    // Top (+Y)
    mb.quad({ x0, y1, z0 }, { x1, y1, z0 }, { x1, y1, z1 }, { x0, y1, z1 },
            { tu0, tv0 }, { tu1, tv0 }, { tu1, tv1 }, { tu0, tv1 },
            C(shTop), C(shTop), C(shTop), C(shTop));
    // Side faces: vertices run CW as seen from outside, so quad()'s emitted
    // triangles come out CCW (front-facing) — raylib culls back faces.
    // South (+Z, camera side): bottom edge samples the wall rect's bottom.
    const Rectangle& sUV = (southUV.width > 0.0f) ? southUV : sideUV;
    float sf0 = sUV.x, sf1 = sUV.x + sUV.width;
    float sfT = sUV.y, sfB = sUV.y + sUV.height;
    mb.quad({ x0, y0, z1 }, { x0, y1, z1 }, { x1, y1, z1 }, { x1, y0, z1 },
            { sf0, sfB }, { sf0, sfT }, { sf1, sfT }, { sf1, sfB },
            C(shSouth), C(shSouth), C(shSouth), C(shSouth));
    // North (-Z)
    mb.quad({ x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 }, { x0, y0, z0 },
            { su0, svB }, { su0, svT }, { su1, svT }, { su1, svB },
            C(shNorth), C(shNorth), C(shNorth), C(shNorth));
    // East (+X)
    mb.quad({ x1, y0, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, { x1, y0, z0 },
            { su0, svB }, { su0, svT }, { su1, svT }, { su1, svB },
            C(shEast), C(shEast), C(shEast), C(shEast));
    // West (-X)
    mb.quad({ x0, y0, z0 }, { x0, y1, z0 }, { x0, y1, z1 }, { x0, y0, z1 },
            { su0, svB }, { su0, svT }, { su1, svT }, { su1, svB },
            C(shWest), C(shWest), C(shWest), C(shWest));
}

// ================================================================ GPU cache
struct GpuMesh {
    Mesh mesh{};
    Material mat{};
    bool valid = false;
};

struct Town3DCache {
    uint32_t seed = 0;
    int w = 0, h = 0;
    bool built = false;
    std::map<Texture2D*, GpuMesh> byTex;
    GpuMesh dark;
};

Town3DCache sCache;

GpuMesh makeMesh(MeshBuilder& b, Texture2D& tex, bool useCutoutShader = true) {
    GpuMesh out{};
    if (b.empty() || tex.id == 0) return out;
    Mesh m{};
    m.vertexCount = (int)(b.verts.size() / 3);
    m.triangleCount = (int)(b.idx.size() / 3);
    m.vertices = (float*)MemAlloc(b.verts.size() * sizeof(float));
    m.texcoords = (float*)MemAlloc(b.uvs.size() * sizeof(float));
    m.colors = (unsigned char*)MemAlloc(b.cols.size() * sizeof(unsigned char));
    m.indices = (unsigned short*)MemAlloc(b.idx.size() * sizeof(unsigned short));
    memcpy(m.vertices, b.verts.data(), b.verts.size() * sizeof(float));
    memcpy(m.texcoords, b.uvs.data(), b.uvs.size() * sizeof(float));
    memcpy(m.colors, b.cols.data(), b.cols.size() * sizeof(unsigned char));
    memcpy(m.indices, b.idx.data(), b.idx.size() * sizeof(unsigned short));
    UploadMesh(&m, false);
    Material mat = LoadMaterialDefault();
    mat.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    if (useCutoutShader && sPsnxShader.id != 0) mat.shader = sPsnxShader;
    out.mesh = m;
    out.mat = mat;
    out.valid = true;
    return out;
}

void unloadCache() {
    // WARNING: do NOT UnloadMaterial() here. raylib's UnloadMaterial() calls
    // rlUnloadTexture() on every map texture (rmodels.c) and UnloadShader() on
    // custom shaders. These materials deliberately point at the *shared* game
    // textures (house[0..4], shop, cobble, grassTile, ...) loaded once by
    // core.cpp, and at one shared shader. Freeing them here deletes the 2D
    // renderer's own textures and frees sPsnxShader.locs once per material
    // (double free). Release only the per-mesh GPU objects; free the tiny
    // MaterialMap arrays with MemFree().
    for (auto& kv : sCache.byTex) {
        if (kv.second.valid) {
            UnloadMesh(kv.second.mesh);
            if (kv.second.mat.maps) MemFree(kv.second.mat.maps);
            kv.second.mat.maps = nullptr;
        }
    }
    sCache.byTex.clear();
    if (sCache.dark.valid) {
        UnloadMesh(sCache.dark.mesh);
        if (sCache.dark.mat.maps) MemFree(sCache.dark.mat.maps);
        sCache.dark.mat.maps = nullptr;
    }
    sCache.dark.valid = false;
    sCache.seed = 0;
    sCache.w = 0;
    sCache.h = 0;
    sCache.built = false;
}

// ======================================================== 2D tile-group rules
// Verbatim from townDraw() in src/town.cpp: a tile belongs to an autotile
// group if its kind matches, so a cobble plaza shares one autotile surface and
// gets curbs only where it meets grass/water. Keep in sync with town.cpp:1477.
bool isCobbleGroup(apfa::TownTileKind k) {
    return k == apfa::TT_COBBLE || k == apfa::TT_GATE_FLOOR;
}
bool isDirtGroup(apfa::TownTileKind k) {
    return k == apfa::TT_ROAD || k == apfa::TT_COBBLE || k == apfa::TT_COURT ||
           k == apfa::TT_GATE_FLOOR || k == apfa::TT_CASTLE_ARCH;
}
bool isCourtGroup(apfa::TownTileKind k) {
    return k == apfa::TT_COURT || k == apfa::TT_CASTLE_ARCH;
}
bool isTallGrass(apfa::TownTileKind k) {
    return k == apfa::TT_GRASS_DARK;
}

// Same building sprite the 2D renderer draws for each building kind.
Texture2D* buildingTextureFor(const apfa::TownDef& t, apfa::TownBuildingKind k) {
    switch (k) {
        case apfa::TB_SHOP: return &g.assets.shop;
        case apfa::TB_INN: return &g.assets.inn;
        case apfa::TB_TEMPLE: return &g.assets.temple;
        case apfa::TB_MANOR: return &g.assets.manor;
        case apfa::TB_CASTLE: {
            bool useRoyal = (g.assets.castleRoyal.id != 0) &&
                            (t.isStartTown || t.roofPalette == 0 || t.roofPalette == 4);
            return useRoyal ? &g.assets.castleRoyal : &g.assets.castle;
        }
        case apfa::TB_SMITHY: return &g.assets.smithy;
        default: return &g.assets.house[std::max(0, std::min(4, (int)k))];
    }
}

// Same prop sprite the 2D renderer draws for each prop kind.
Texture2D* propTextureFor(const apfa::TownDef& t, const apfa::TownProp& p) {
    switch (p.kind) {
        case apfa::TP_WELL:
            return (p.variant == 1 && g.assets.fountain.id != 0) ? &g.assets.fountain
                 : (p.variant == 2 && g.assets.tidewell.id != 0) ? &g.assets.tidewell : &g.assets.well;
        case apfa::TP_NOTICEBOARD: return &g.assets.noticeboard;
        case apfa::TP_SIGN_GOODS: return &g.assets.townSignGoods;
        case apfa::TP_SIGN_INN: return &g.assets.townSignInn;
        case apfa::TP_SIGN_WEAPON: return &g.assets.townSignWeapon;
        case apfa::TP_SIGN_ARMOR: return &g.assets.townSignWeapon; // no armor sign asset; reuse weapon sign
        case apfa::TP_SIGN_TANKARD: return &g.assets.townSignInn;
        case apfa::TP_BANNER_VERT: return &g.assets.townBannerVert;
        case apfa::TP_BANNER_SHORT: return &g.assets.townBannerShort;
        case apfa::TP_MARKET_FLOWERS_RED: return &g.assets.townMarketRed;
        case apfa::TP_MARKET_FLOWERS_ORANGE: return &g.assets.townMarketOrange;
        case apfa::TP_MARKET_SACKS: return &g.assets.townMarketSacks;
        case apfa::TP_BENCH: return &g.assets.bench;
        case apfa::TP_TORCH: return &g.assets.torch;
        case apfa::TP_FLOWERBED: return &g.assets.flowerbed;
        case apfa::TP_BARREL: return &g.assets.barrel;
        case apfa::TP_CRATE: return &g.assets.crate;
        case apfa::TP_TREE:
            return (t.climate == apfa::OWC_SNOW) ? &g.assets.treeSnow : &g.assets.tree[p.variant % 3];
        case apfa::TP_PINE: return &g.assets.pine[p.variant % 3];
        case apfa::TP_BUSH: return &g.assets.bush[p.variant & 1];
        case apfa::TP_ROCK: return &g.assets.rock[p.variant % 3];
        case apfa::TP_FENCE_H: return &g.assets.fence;
        case apfa::TP_FENCE_POST: return &g.assets.fencePost;
        case apfa::TP_TURRET:
            return (p.variant == 1 && g.assets.townSpireTurret.id != 0)
                       ? &g.assets.townSpireTurret : &g.assets.townRoundTurret;
        case apfa::TP_GATE_DOUBLE: return &g.assets.townGateDouble;
        case apfa::TP_WALL_IVY: return &g.assets.townWallIvy;
        case apfa::TP_STATUE: return &g.assets.statue;
        case apfa::TP_HEDGE: return &g.assets.hedge;
        case apfa::TP_HEDGE_FLOWER: return &g.assets.hedgeFlower;
        case apfa::TP_GATE_POST: return &g.assets.gatePost;
        case apfa::TP_CAMPFIRE: return &g.assets.campfire;
        case apfa::TP_CONE: return &g.assets.cone;
        case apfa::TP_BARRIER: return &g.assets.barrier;
        case apfa::TP_TIRES: return &g.assets.tires;
        case apfa::TP_PITBARREL:
            return (p.variant & 1) ? &g.assets.pitbarrelBlue : &g.assets.pitbarrelRed;
        default: return nullptr;
    }
}

// ================================================================ cache build
// Returns true when the cache was (re)built this frame (camera should snap).
bool ensureCache(const apfa::TownDef& t) {
    if (sCache.built && sCache.seed == t.townSeed && sCache.w == t.w && sCache.h == t.h)
        return false;
    unloadCache();

    std::map<Texture2D*, MeshBuilder> builders;
    MeshBuilder dark;
    auto B = [&](Texture2D* tex) -> MeshBuilder& { return builders[tex]; };

    // ---- GROUND: the 2D map, tile for tile -------------------------------
    // This is a port of the ground pass in townDraw() (src/town.cpp:1480+),
    // not a reimplementation. Same autotile sheets, same 47-mask neighbour
    // rules, same fallback table, same tints. If the 2D ground changes, this
    // must change with it.
    auto sampleAt = [&](int tx, int ty) -> apfa::TownTileKind {
        // Open cardinal exit roads (TT_GATE_FLOOR) flow off the map edge
        // without an artificial curb cap — same rule as town.cpp.
        if (tx < 0)    return (ty >= 0 && ty < t.h && apfa::townTileAt(t, 0, ty) == apfa::TT_GATE_FLOOR) ? apfa::TT_GATE_FLOOR : apfa::TT_GRASS;
        if (tx >= t.w) return (ty >= 0 && ty < t.h && apfa::townTileAt(t, t.w - 1, ty) == apfa::TT_GATE_FLOOR) ? apfa::TT_GATE_FLOOR : apfa::TT_GRASS;
        if (ty < 0)    return (tx >= 0 && tx < t.w && apfa::townTileAt(t, tx, 0) == apfa::TT_GATE_FLOOR) ? apfa::TT_GATE_FLOOR : apfa::TT_GRASS;
        if (ty >= t.h) return (tx >= 0 && tx < t.w && apfa::townTileAt(t, tx, t.h - 1) == apfa::TT_GATE_FLOOR) ? apfa::TT_GATE_FLOOR : apfa::TT_GRASS;
        return apfa::townTileAt(t, tx, ty);
    };

    const Color gndTint { 226, 232, 238, 255 };
    const Color edgeTint{ 204, 214, 212, 255 };

    // Lay one RM2k autotile cell: 2x2 quarter-tiles chosen by neighbour mask.
    auto autoTile = [&](Texture2D& sheet, int x, int y, auto group, Color tint) {
        if (sheet.id == 0) return false;
        bool hN = group(sampleAt(x, y - 1)), hE = group(sampleAt(x + 1, y));
        bool hS = group(sampleAt(x, y + 1)), hW = group(sampleAt(x - 1, y));
        bool hNW = group(sampleAt(x - 1, y - 1)), hNE = group(sampleAt(x + 1, y - 1));
        bool hSW = group(sampleAt(x - 1, y + 1)), hSE = group(sampleAt(x + 1, y + 1));
        MeshBuilder& mb = B(&sheet);
        for (int qy = 0; qy < 2; ++qy) {
            for (int qx = 0; qx < 2; ++qx) {
                bool hs = (qx == 0) ? hW : hE;
                bool vs = (qy == 0) ? hN : hS;
                bool ds = (qx == 0) ? ((qy == 0) ? hNW : hSW) : ((qy == 0) ? hNE : hSE);
                addGroundQuarterQuad(mb, x, y, sheet, rm2kQuarterUV(hs, vs, ds, qx, qy), qx, qy, tint);
            }
        }
        return true;
    };

    for (int y = 0; y < t.h; ++y) {
        for (int x = 0; x < t.w; ++x) {
            apfa::TownTileKind tk = apfa::townTileAt(t, x, y);
            uint32_t th = apfa::owHash2(x, y, t.townSeed ^ 0x5EED16u);

            bool isGreenClimate = (t.climate != apfa::OWC_SAND && t.climate != apfa::OWC_SNOW);
            bool drewAuto = false;
            if (isGreenClimate) {
                if (tk == apfa::TT_GRASS_DARK)      drewAuto = autoTile(g.assets.autoTallgrass, x, y, isTallGrass,  gndTint);
                else if (tk == apfa::TT_ROAD)       drewAuto = autoTile(g.assets.autoDirt,      x, y, isDirtGroup,  gndTint);
                else if (isCobbleGroup(tk))         drewAuto = autoTile(g.assets.autoCobble,    x, y, isCobbleGroup, gndTint);
                else if (tk == apfa::TT_COURT)      drewAuto = autoTile(g.assets.autoFlagstone, x, y, isCourtGroup,  gndTint);
            } else {
                if (isCobbleGroup(tk))
                    drewAuto = autoTile(g.assets.autoCobble, x, y, isCobbleGroup,
                                        t.climate == apfa::OWC_SNOW ? Color{ 226, 234, 248, 255 }
                                                                    : Color{ 238, 228, 206, 255 });
                else if (tk == apfa::TT_COURT)
                    drewAuto = autoTile(g.assets.autoFlagstone, x, y, isCourtGroup, gndTint);
            }

            if (!drewAuto) {
                // Plain 16x16 fallback — same texture table as town.cpp.
                Texture2D* tex = &g.assets.grassTile[0];
                Color tint = gndTint;
                switch (tk) {
                    case apfa::TT_GRASS:
                        if (t.climate == apfa::OWC_SAND) tex = &g.assets.sandFloor;
                        else if (t.climate == apfa::OWC_SNOW) tex = &g.assets.snowFloor;
                        else {
                            uint32_t r = th % 12u;
                            tex = (r == 0) ? &g.assets.grassTile[3]
                                : (r <= 2) ? &g.assets.grassTile[2]
                                : (r <= 4) ? &g.assets.grassTile[1]
                                           : &g.assets.grassTile[0];
                        }
                        break;
                    case apfa::TT_GRASS_DARK:
                        tex = (t.climate == apfa::OWC_SAND) ? &g.assets.sandFloor
                            : (t.climate == apfa::OWC_SNOW ? &g.assets.tundraFloor : &g.assets.grassDarkTile);
                        break;
                    case apfa::TT_ROAD:  tex = &g.assets.dirtFloor; break;
                    case apfa::TT_COBBLE:
                    case apfa::TT_GATE_FLOOR: tex = &g.assets.cobbleFloor; break;
                    case apfa::TT_COURT:      tex = &g.assets.flagstoneFloor; break;
                    case apfa::TT_SOIL:       tex = &g.assets.soilTile; break;
                    case apfa::TT_WATER:      tex = &g.assets.waterTile; tint = Color{ 210, 224, 248, 255 }; break;
                    case apfa::TT_BRIDGE:     tex = &g.assets.bridge;    tint = Color{ 230, 230, 236, 255 }; break;
                    case apfa::TT_WALL_TOP:
                    case apfa::TT_WALL_FACE:
                        if (t.climate == apfa::OWC_SAND) {
                            tex = &g.assets.sandFloor; tint = Color{ 218, 208, 184, 255 };
                        } else if (t.climate == apfa::OWC_SNOW) {
                            tex = (tk == apfa::TT_WALL_TOP) ? &g.assets.tundraFloor : &g.assets.snowFloor;
                            tint = Color{ 214, 226, 242, 255 };
                        } else {
                            tex = (t.borderStyle == 0 || t.borderStyle == 4 || tk == apfa::TT_WALL_TOP)
                                ? &g.assets.grassDarkTile : &g.assets.grassTile[th & 1u];
                            tint = (tk == apfa::TT_WALL_TOP) ? Color{ 182, 198, 186, 255 } : edgeTint;
                        }
                        break;
                    case apfa::TT_LEDGE:
                    case apfa::TT_STAIRS:
                    case apfa::TT_CASTLE_WALL:
                    case apfa::TT_CASTLE_ROOF:
                    case apfa::TT_WATERFALL:
                    case apfa::TT_CASTLE_ARCH: tex = &g.assets.cobbleFloor; break;
                }
                if (tex && tex->id != 0)
                    addGroundQuad(B(tex), (float)x, (float)y, (float)x + 1.0f, (float)y + 1.0f, tint, 0.0f);
            }

            // Extruded stonework stays: it is added *height*, not a different
            // texture, and sits on top of the 2D ground we just laid.
            float wallH = 0.0f;
            if (tk == apfa::TT_LEDGE) wallH = 0.55f;
            else if (tk == apfa::TT_CASTLE_WALL || tk == apfa::TT_CASTLE_ROOF) wallH = 0.85f;
            else if (t.borderStyle == 4 && (tk == apfa::TT_WALL_TOP || tk == apfa::TT_WALL_FACE)) wallH = 0.6f;
            if (wallH > 0.0f && g.assets.cobbleFloor.id != 0) {
                addBox(B(&g.assets.cobbleFloor), (float)x, 0.0f, (float)y,
                       (float)x + 1.0f, wallH, (float)y + 1.0f,
                       { 0, 0, 1, 1 }, { 0, 0, 1, 1 }, 1.0f, 0.82f, 0.62f, 0.74f, 0.74f);
            }
        }
    }

    // ---- buildings: extruded boxes, roof sprite-part on top, walls on sides
    for (const auto& b : t.buildings) {
        Texture2D* tex = buildingTextureFor(t, b.kind);
        if (!tex || tex->id == 0) continue;
        float bw = tex->width / 16.0f;
        float depth = std::max(2.0f, (float)b.h + 0.8f);
        float hf = (b.kind == apfa::TB_CASTLE) ? 0.68f
                 : (b.kind == apfa::TB_TEMPLE) ? 0.62f
                 : (b.kind == apfa::TB_MANOR || b.kind == apfa::TB_INN) ? 0.58f : 0.52f;
        float bh = tex->height / 16.0f * hf;
        float cx = b.tx + 0.5f;
        float front = b.ty + 1.0f; // south face sits on the building's bottom edge
        float x0 = cx - bw * 0.5f, x1 = cx + bw * 0.5f;
        float z1 = front, z0 = front - depth;
        // The sprite's bottom band is the plinth/shadow, not wall: start the
        // wall just above it so the door is not squashed into the ground.
        const float roofFrac = 0.42f;   // top 42% of the sprite is the roof
        const float plinthFrac = 0.10f; // bottom 10% is ground shadow/step
        const float wallY0 = roofFrac;
        const float wallH   = 1.0f - roofFrac - plinthFrac;
        addBox(B(tex), x0, 0.0f, z0, x1, bh, z1,
               { 0, 0, 1, roofFrac }, { 0, wallY0, 1, wallH },
               1.0f, 0.94f, 0.66f, 0.80f, 0.80f,
               { 0, wallY0, 1, wallH + plinthFrac }); // south face: full band incl. step
        addGroundQuad(dark, x0 - 0.35f, z0 - 0.35f, x1 + 0.35f, z1 + 0.35f, WHITE, 0.03f);
    }

    // ---- pit-lane cars lie flat (top-down sprites); solid props get AO quads
    for (const auto& p : t.props) {
        if (p.kind == apfa::TP_CAR) {
            int carIdx = std::max(0, std::min(5, (int)(p.variant / 2)));
            int rot = (int)(p.variant % 2); // 0 north-south, 1 east-west
            Texture2D& carTex = g.assets.car[carIdx];
            if (carTex.id == 0) continue;
            float w = (rot ? carTex.height : carTex.width) / 16.0f;
            float d = (rot ? carTex.width : carTex.height) / 16.0f;
            float x0 = p.tx + 0.5f - w * 0.5f, x1 = p.tx + 0.5f + w * 0.5f;
            float z0 = p.ty + 0.5f - d * 0.5f, z1 = p.ty + 0.5f + d * 0.5f;
            MeshBuilder& mb = B(&carTex);
            if (rot == 0) {
                mb.quad({ x0, 0.02f, z0 }, { x1, 0.02f, z0 }, { x1, 0.02f, z1 }, { x0, 0.02f, z1 },
                        { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, WHITE, WHITE, WHITE, WHITE);
            } else {
                mb.quad({ x0, 0.02f, z0 }, { x1, 0.02f, z0 }, { x1, 0.02f, z1 }, { x0, 0.02f, z1 },
                        { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 1 }, WHITE, WHITE, WHITE, WHITE);
            }
        } else if (p.solid) {
            addGroundQuad(dark, p.tx + 0.08f, p.ty + 0.08f, p.tx + 0.92f, p.ty + 0.92f, WHITE, 0.03f);
        }
    }

    for (auto& kv : builders) {
        if (kv.first && kv.first->id != 0 && !kv.second.empty())
            sCache.byTex[kv.first] = makeMesh(kv.second, *kv.first);
    }
    // AO quads are semi-transparent, so they must use a material that blends.
    // kPsnxFrag discards texels with alpha < 0.5, which would delete them.
    if (!dark.empty() && sDarkTex.id != 0)
        sCache.dark = makeMesh(dark, sDarkTex, /*useCutoutShader=*/false);

    sCache.seed = t.townSeed;
    sCache.w = t.w;
    sCache.h = t.h;
    sCache.built = true;
    return true;
}

// ================================================================ camera
Camera3D sCam{};
Vector3 sCamTarget{ 0, 0, 0 };
bool sCamInit = false;

void updateCamera(bool snap) {
    Vector3 want{ g.px, 0.0f, g.py };
    if (snap || !sCamInit) {
        sCamTarget = want;
        sCamInit = true;
    } else {
        float dt = GetFrameTime();
        float k = 1.0f - expf(-dt * 5.0f);
        sCamTarget.x += (want.x - sCamTarget.x) * k;
        sCamTarget.z += (want.z - sCamTarget.z) * k;
    }
    const float tilt = 35.0f * 0.017453292f; // from vertical: slightly tilted top-down
    const float dist = 15.0f;
    sCam.position = { sCamTarget.x, sCamTarget.y + dist * cosf(tilt), sCamTarget.z + dist * sinf(tilt) };
    sCam.target = sCamTarget;
    sCam.up = { 0.0f, 1.0f, 0.0f };
    sCam.fovy = 40.0f;
    sCam.projection = CAMERA_PERSPECTIVE;
}

// ================================================================ billboards
void drawPropsBillboards(const apfa::TownDef& t) {
    for (const auto& p : t.props) {
        if (p.kind == apfa::TP_CAR) continue; // flat quads, baked into the cache
        Texture2D* tex = propTextureFor(t, p);
        if (!tex || tex->id == 0) continue;
        float w = tex->width / 16.0f, h = tex->height / 16.0f;
        float x = p.tx + 0.5f, z = p.ty + 0.5f;
        if (p.kind == apfa::TP_GATE_DOUBLE || (p.kind == apfa::TP_WELL && p.variant == 1)) x += 0.5f;
        DrawBillboardRec(sCam, *tex, { 0, 0, (float)tex->width, (float)tex->height },
                         { x, h * 0.5f, z }, { w, h }, WHITE);
    }
}

void drawChestsBillboards(const apfa::TownDef& t) {
    for (const auto& c : t.chests) {
        bool opened = g.openedChests.count(c.id) > 0;
        Texture2D& tex = opened ? g.assets.chestOpen : g.assets.chestClosed;
        if (tex.id == 0) continue;
        float w = tex.width / 16.0f, h = tex.height / 16.0f;
        DrawBillboardRec(sCam, tex, { 0, 0, (float)tex.width, (float)tex.height },
                         { c.tx + 0.5f, h * 0.5f, c.ty + 0.5f }, { w, h }, WHITE);
    }
}

void drawNpcsBillboards() {
    static TownNpcSnapshot snaps[256];
    int n = townNpcSnapshots(snaps, 256);
    for (int i = 0; i < n; ++i) {
        const auto& s = snaps[i];
        Texture2D* sheet = nullptr;
        if (s.heroKlass >= 0 && s.heroKlass < 3) sheet = &g.assets.heroWalk[s.heroKlass];
        else sheet = &g.assets.npc[std::max(0, std::min(NS_KIND_COUNT - 1, s.sprite))];
        if (!sheet || sheet->id == 0) continue;
        int cols = sheet->width / 24, rows = sheet->height / 32;
        if (cols < 3 || rows < 1) continue;
        int row = std::max(0, std::min(rows - 1, s.facing));
        int frame = s.moving ? (1 + ((int)(s.animT * 6.0f) & 1)) : 0;
        Rectangle src{ (float)(frame * 24), (float)(row * 32), s.flip ? -24.0f : 24.0f, 32.0f };
        DrawBillboardRec(sCam, *sheet, src, { s.x, 1.0f, s.y }, { 1.5f, 2.0f }, WHITE);
    }
}

void drawHeroBillboard() {
    const Hero& h = g.party[0];
    int idx = ((h.sprite % HERO_SPRITE_COUNT) + HERO_SPRITE_COUNT) % HERO_SPRITE_COUNT;
    int row = (g.facing == 0) ? 0 : (g.facing == 1 ? 1 : 2);
    int frame = g.moving ? (1 + ((int)(g.walkAnimT * 7.0f) & 1)) : 0;
    bool flip = (g.facing == 2 && g.sideFlip);
    Texture2D* tex = nullptr;
    Rectangle src{};
    if (g.assets.partyWalks.id) {
        tex = &g.assets.partyWalks;
        int sc = idx % 8, sr = idx / 8;
        src = { (float)(sc * 72 + frame * 24), (float)(sr * 96 + row * 32), flip ? -24.0f : 24.0f, 32.0f };
    } else {
        int fb = (idx == 5) ? 1 : (idx == 0 ? 2 : 0);
        tex = &g.assets.heroWalk[fb];
        if (!tex || tex->id == 0) return;
        src = { (float)(frame * 24), (float)(row * 32), flip ? -24.0f : 24.0f, 32.0f };
    }
    DrawBillboardRec(sCam, *tex, src, { g.px, 1.0f, g.py }, { 1.5f, 2.0f }, WHITE);
}

bool sActive = false;

} // namespace

// ================================================================ public API
void town3dToggle() {
    sActive = !sActive;
    if (sActive) pushToast("PSX 3D town view ON — WASD to walk, F3 back to 2D.");
    else pushToast("2D town view.");
    playSoundIf(g.assets.cursor);
}

bool town3dActive() { return sActive; }

void town3dDraw() {
    const apfa::TownDef* tp = townCurrent();
    if (!tp) return;
    const apfa::TownDef& t = *tp;

    ensureShader();
    ensureDarkTex();
    bool rebuilt = ensureCache(t);
    updateCamera(rebuilt);

    ClearBackground(Color{ 96, 138, 188, 255 });
    BeginMode3D(sCam);
    Matrix ident = MatrixIdentity();
    for (auto& kv : sCache.byTex) {
        if (kv.second.valid) DrawMesh(kv.second.mesh, kv.second.mat, ident);
    }
    if (sCache.dark.valid) {
        // Semi-transparent shadows must not occlude what is behind them.
        rlDisableDepthMask();
        DrawMesh(sCache.dark.mesh, sCache.dark.mat, ident);
        rlEnableDepthMask();
    }
    // Billboard sprites use raylib's default 2D shader, which has NO alpha
    // discard (unlike kPsnxFrag above), so their transparent texels would write
    // depth if this were a mesh pass. It is not: DrawBillboardRec() goes
    // through rlgl's immediate-mode batch, which is only flushed by
    // EndMode3D() -> rlDrawRenderBatchActive(). Everything is drawn first and
    // tested against the depth buffer afterwards, so disabling the depth mask
    // here would have no effect. Prerequisite for a fix: force
    // rlDrawRenderBatchActive() *before* changing any state here.
    drawPropsBillboards(t);
    drawChestsBillboards(t);
    drawNpcsBillboards();
    drawHeroBillboard();
    EndMode3D();

    DrawRectangle(2, g.vh - 12, 64, 10, Fade(BLACK, 0.35f));
    drawText("F3: 2D view", 5, g.vh - 10, Color{ 235, 240, 255, 255 }, 8);
}
