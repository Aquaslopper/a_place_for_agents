// town3d.hpp — PSX-style 3D town prototype renderer (MODE_TOWN, toggled with F3).
//
// Renders the current procedural town in low-poly 3D using the exact same
// textures and character sprites as the 2D renderer: textured ground quads,
// extruded building boxes (roof texture on top, wall texture on the sides),
// billboarded props/NPCs/hero, a slightly tilted follow camera, and a custom
// shader with PSX vertex-snap wobble + distance fog. All game logic, movement
// and collision stay untouched — this is presentation only.
#pragma once

// Flip the 3D town view on/off (F3). Shows a toast describing the mode.
void town3dToggle();

// True while the 3D town view is active.
bool town3dActive();

// Draw the current town in 3D into the active render target.
// Called from main.cpp instead of townDraw() while town3dActive().
void town3dDraw();
