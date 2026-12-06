#include "mode7.hpp"
#include "raymath.h"
#include "rlgl.h"

Mode7GroundPass::Mode7GroundPass(const Mode7View& view) {
    rlDrawRenderBatchActive();
    savedProjection_ = rlGetMatrixProjection();
    // raymath's multiplication order applies the left matrix first.
    Matrix projection = MatrixMultiply(view.groundMatrix(), savedProjection_);
    // Raylib gives 2D batches a synthetic Z near -1. Perspective changes W,
    // not that Z: below the centre W < 1, so the old matrix put the floor
    // beyond the far clip plane (Z > W), even with depth testing disabled.
    // This is a painter-ordered 2D floor, not a depth-buffered 3D scene. Keep
    // clip-space Z at zero for ALL vertices, including after a batch flush.
    projection.m2 = projection.m6 = projection.m10 = projection.m14 = 0.0f;
    rlSetMatrixProjection(projection);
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
