//
// On-screen virtual gamepad state for Android.
//
// The controls themselves are drawn and handled by the engine (see
// src/renderer/TouchControlsRender.cpp); TouchControlsView.java only
// forwards the raw pointer events over JNI. The state below is filled in by
// the native control code and consumed once per frame by CaptureTouchPad()
// in skel/sdl2/sdl2.cpp.
//

#ifndef REVC_TOUCHCONTROLS_H
#define REVC_TOUCHCONTROLS_H

#if defined ANDROID

struct TouchPadState
{
	// Movement / camera sticks, normalized -1..1 (same convention SDL_GameController
	// axes are converted to before being applied to CControllerState).
	float leftX, leftY;
	float rightX, rightY;

	// Everything below mirrors a real SDL_GameController's digital buttons,
	// using the game's actual default PS2-style bindings (see
	// CControllerConfigManager::MapIdToButtonId() / InitDefaultControlConfigJoyPad()
	// in ControllerConfig.cpp -- this is not a guess):
	//   Circle (B)    = fire weapon
	//   Cross (A)     = accelerate (vehicle) / sprint (on foot)
	//   Square (X)    = brake (vehicle) / jump (on foot)
	//   Triangle (Y)  = enter / exit vehicle
	//   L1            = answer phone / change radio station
	//   R1            = handbrake / lock target (aim)
	//   L2            = cycle weapon left / look left
	//   R2            = cycle weapon right / look right
	//   Select (Back) = change camera view
	//   L3            = horn / duck
	//   R3            = look behind / toggle submissions
	//   Start         = pause
	//   D-Pad         = frontend/menu navigation (GO_FORWARD/BACK/LEFT/RIGHT)
	bool circle, cross, square, triangle;
	bool leftShoulder1, rightShoulder1; // L1, R1
	bool leftShoulder2, rightShoulder2; // L2, R2
	bool select, start;
	bool leftStickClick, rightStickClick; // L3, R3
	bool dpadUp, dpadDown, dpadLeft, dpadRight;

	// Frontend menus support real mouse hover/click (CMenuManager::CheckHover(),
	// see cursorCB() in skel/sdl2/sdl2.cpp for the desktop equivalent this
	// mirrors) -- letting a tap on a menu item work directly, instead of only
	// through the D-Pad. Screen-pixel coordinates, same space as a real
	// SDL_MOUSEMOTION event. Only applied while a menu is active.
	float menuMouseX, menuMouseY;
	bool menuMouseDown;
};

extern TouchPadState g_TouchState;

// True while the on-screen touch controls drive the player.
//
// It changes two things in the engine:
//   - the movement stick steers the ped (like GTA SA mobile) instead of the
//     ped being glued to the camera direction (PC mouse-camera behaviour);
//   - the camera no longer forces the ped's heading, so dragging the camera
//     only turns the view.
extern bool g_touchControlsActive;

#endif

#endif //REVC_TOUCHCONTROLS_H
