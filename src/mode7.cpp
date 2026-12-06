#include "mode7.hpp"
#include "raymath.h"
#include "rlgl.h"

Mode7GroundPass::Mode7GroundPass(const Mode7View& view) {
    rlDrawRenderBatchActive();
    savedProjection_ = rlGetMatrixProjection();
    // raymath's multiplication order applies the left matrix first.
    rlSetMatrixProjection(MatrixMultiply(view.groundMatrix(), savedProjection_));
}

Mode7GroundPass::~Mode7GroundPass() {
    // Flush BEFORE restoring: otherwise queued floor tiles use the UI matrix.
    rlDrawRenderBatchActive();
    rlSetMatrixProjection(savedProjection_);
}

Mode7Billboard::Mode7Billboard(const Mode7View& view, float footX, float footY) {
    const Vector2 at = view.project({ footX, footY });
    const float s = view.scaleAt(footY);
    rlPushMatrix();
    rlTranslatef(at.x, at.y, 0.0f);
    rlScalef(s, s, 1.0f);
    rlTranslatef(-footX, -footY, 0.0f);
}

Mode7Billboard::~Mode7Billboard() {
    rlPopMatrix();
}
