// mode7.hpp — a perspective floor, NOT a post-process on the finished scene.
#pragma once

#include "raylib.h"
#include <algorithm>
#include <cmath>

// Coordinates are the existing camera-relative pixels. Simulation, collision,
// save data and north-up controls stay in the original tile space.
struct Mode7View {
    float width, height;
    float centerX, centerY;
    float distance = 420.0f;
    float tilt = 0.62f;

    explicit Mode7View(float w = 256.0f, float h = 224.0f)
        : width(w), height(h), centerX(w * 0.5f), centerY(h * 0.5f) {}

    float scaleAt(float y) const {
        const float depth = 1.0f + (centerY - y) / distance;
        return depth > 0.05f ? 1.0f / depth : 0.0f;
    }

    Vector2 project(Vector2 p) const {
        const float s = scaleAt(p.y);
        return { centerX + (p.x - centerX) * s,
                 centerY + (p.y - centerY) * tilt * s };
    }

    Vector2 unproject(Vector2 screen) const {
        const float dy = screen.y - centerY;
        const float s = 1.0f + dy / (tilt * distance);
        return { centerX + (screen.x - centerX) / s,
                 centerY + dy / (tilt * s) };
    }

    // Only the foot position is projected. Every pixel above it remains in an
    // upright, aspect-preserving rectangle (including roofs and wall faces).
    Vector2 billboardPoint(Vector2 p, Vector2 foot) const {
        const Vector2 at = project(foot);
        const float s = scaleAt(foot.y);
        return { at.x + (p.x - foot.x) * s, at.y + (p.y - foot.y) * s };
    }

    Rectangle billboardRect(Rectangle rect, Vector2 foot) const {
        const Vector2 at = billboardPoint({ rect.x, rect.y }, foot);
        const float s = scaleAt(foot.y);
        return { at.x, at.y, rect.width * s, rect.height * s };
    }

    // The top of a tilted plane sees MORE tiles than the old orthographic
    // viewport. Invert its corners instead of reusing the old tile culling.
    Rectangle groundBounds() const {
        const Vector2 tl = unproject({ 0, 0 });
        const Vector2 tr = unproject({ width, 0 });
        const Vector2 bl = unproject({ 0, height });
        const Vector2 br = unproject({ width, height });
        const float left = std::min(tl.x, bl.x);
        const float right = std::max(tr.x, br.x);
        return { left, tl.y, right - left, bl.y - tl.y };
    }

    // Homogeneous floor projection; GPU perspective-correct interpolation is
    // affine along each screen scanline, like the SNES Mode 7 floor effect.
    // It works with the existing POINT-filtered tiles, autotiles and shapes.
    Matrix groundMatrix() const {
        Matrix m{};
        m.m0 = 1.0f;
        m.m4 = -centerX / distance;
        m.m12 = centerX * centerY / distance;
        m.m5 = tilt - centerY / distance;
        m.m13 = centerY * (1.0f + centerY / distance - tilt);
        m.m10 = 1.0f;
        m.m7 = -1.0f / distance;
        m.m15 = 1.0f + centerY / distance;
        return m;
    }
};

// Explicit, scoped layers. Never wrap a whole scene, HUD, or render target in
// GroundPass. The saved projection is restored even on an early return.
class Mode7GroundPass {
public:
    explicit Mode7GroundPass(const Mode7View& view);
    ~Mode7GroundPass();
    Mode7GroundPass(const Mode7GroundPass&) = delete;
    Mode7GroundPass& operator=(const Mode7GroundPass&) = delete;
private:
    Matrix savedProjection_{};
};

class Mode7Billboard {
public:
    Mode7Billboard(const Mode7View& view, float footX, float footY);
    ~Mode7Billboard();
    Mode7Billboard(const Mode7Billboard&) = delete;
    Mode7Billboard& operator=(const Mode7Billboard&) = delete;
};
