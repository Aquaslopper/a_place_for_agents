// floortilt.hpp — a slight 3/4 tilt for the floor texture only.
//
// The floor shrinks gently from 100% at the row the hero stands on to 80% at
// the top edge of the view (a 20% taper).  There is no horizon: rows above the
// hero just tighten up a little, nothing is drawn to a vanishing point.
// Everything that stands on the floor is left alone, so sprites, walls, props
// and labels keep standing straight up.
#pragma once

#include "raylib.h"
#include "rlgl.h"
#include <cmath>

struct FloorTilt {
    float vw = 256.0f;
    float vh = 224.0f;
    float taper = 0.20f;     // 20% smaller at the top edge
    float anchor = 120.0f;   // row the hero stands on: no tilt at or below it

    // Horizontal scale of the floor at screen row y.
    float scale(float y) const {
        if (y >= anchor) return 1.0f;
        return 1.0f - taper * (anchor - y) / anchor;
    }

    // Row y after the vertical tighten (top rows move down a little).
    float row(float y) const {
        if (y >= anchor) return y;
        const float k = taper / anchor;               // scale = 1 - k*(anchor-y)
        auto raw = [&](float v) {
            const float t = anchor - v;
            return anchor - (t - 0.5f * k * t * t);
        };
        const float r0 = raw(0.0f);
        return (raw(y) - r0) * (anchor / (anchor - r0));
    }

    Vector2 at(float x, float y) const {
        const float s = scale(y);
        return { vw * 0.5f + (x - vw * 0.5f) * s, row(y) };
    }
};

// Draw one 16 px floor tile as a tapered quad.
inline void drawTiltFloorTile(const FloorTilt& ft, Texture2D tex, Rectangle src,
                              float x, float y, float size, Color tint) {
    static unsigned int bound = 0;
    if (tex.id != bound) {
        rlSetTexture(tex.id);
        bound = tex.id;
    }
    const Vector2 p0 = ft.at(x, y);
    const Vector2 p1 = ft.at(x + size, y);
    const Vector2 p2 = ft.at(x + size, y + size);
    const Vector2 p3 = ft.at(x, y + size);
    const float u0 = src.x / tex.width, u1 = (src.x + src.width) / tex.width;
    const float v0 = src.y / tex.height, v1 = (src.y + src.height) / tex.height;
    rlBegin(RL_QUADS);
    rlColor4ub(tint.r, tint.g, tint.b, tint.a);
    rlTexCoord2f(u0, v0); rlVertex2f(p0.x, p0.y);
    rlTexCoord2f(u1, v0); rlVertex2f(p1.x, p1.y);
    rlTexCoord2f(u1, v1); rlVertex2f(p2.x, p2.y);
    rlTexCoord2f(u0, v1); rlVertex2f(p3.x, p3.y);
    rlEnd();
}

// Drop the bound texture so the next frame starts clean.
inline void resetFloorTilt() { rlSetTexture(0); }
