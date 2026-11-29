// shim.h — control surface of the headless raylib shim, used by the harness.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Called at the end of every EndDrawing(), after the frame is presented.
// The harness installs this to inspect game state, script the next frame's
// input, capture PNGs and request quit.
extern void (*shim_on_frame_end)(void);

void shimSetKey(int key, bool down);     // held state for the next frame
void shimTapKey(int key);                // one-frame press for the next frame
void shimReleaseAllKeys(void);
void shimSetMouse(float x, float y);     // screen (window) coordinates
void shimSetMouseButton(int button, bool down);
void shimTapMouseButton(int button);
void shimSetWheel(float v);
void shimQuit(void);
unsigned long shimFrame(void);
void shimSetFrameTime(float dt);
bool shimCapturePNG(const char* path);        // the presented window image
bool shimCaptureTargetPNG(const char* path);  // the current draw target

#ifdef __cplusplus
}
#endif
