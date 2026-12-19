//
// The bridge between the on-screen touch controls and the engine's virtual
// gamepad.
//
// The controls live in src/renderer/TouchControlsRender.cpp (they are drawn
// and handled there, in the engine's own render pass). This header declares
// the handful of functions they need from the game side -- the virtual pad
// state that CaptureTouchPad() in skel/sdl2/sdl2.cpp reads, and the actions
// the on-screen buttons perform.
//

#ifndef REVC_TOUCHCONTROLSBRIDGE_H
#define REVC_TOUCHCONTROLSBRIDGE_H

#if defined ANDROID

// The virtual pad state, filled in by the on-screen controls.
void TouchControlsSetAxes(float lx, float ly, float rx, float ry);
void TouchControlsSetButton(int button, bool pressed);
void TouchControlsSetMenuMouse(float x, float y, bool down);

// The actions the on-screen buttons perform.
void TouchControlsEnterPassenger();
void TouchControlsToggleFlyMode();
bool TouchControlsGetFlyMode();
bool TouchControlsHasVehicleNearby();
void TouchControlsSkipCutscene();

#endif

#endif //REVC_TOUCHCONTROLSBRIDGE_H
