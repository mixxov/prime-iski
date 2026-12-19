// Native rendering of the on-screen touch controls.
//
// The whole HUD (buttons, joystick, everything the player sees on top of
// the game) is drawn here, in the engine's own render pass, with the
// artwork taken straight from the mounted Black Russia .btx archives --
// exactly like the rest of the BR HUD (see BRHud.cpp).
//
// The Java side (TouchControlsView.java) is reduced to a thin event
// forwarder: it hands raw pointer events to the engine and nothing else.
//
// The layout follows Black Russia's own touch interface (class
// CTouchInterface in libblackrussia-client.so):
//   - the button cluster is a grid whose rows are H/11 tall and whose
//     columns are W/5 apart,
//   - the movement joystick is floating: invisible until a finger lands,
//     then it spawns under that finger,
//   - the camera is dragged anywhere that is not a button.
//
// See rebr/_work/BR_CONTROLS.md for the reverse-engineered notes.
#pragma once

#if defined ANDROID

class TouchControlsRender
{
public:
	// Context values, matching TouchControls.cpp's nativeGetGameContext().
	enum Context {
		CTX_MENU = 0,
		CTX_ON_FOOT = 1,
		CTX_VEHICLE = 2,
		CTX_CUTSCENE = 3,
	};

	// A pointer event, in Android view pixels. The renderer converts them
	// to render pixels (the space the HUD is drawn in) itself.
	struct Pointer
	{
		int id;
		float x, y;
		bool down;   // true = pressed, false = released
		bool moved;  // true = a move, not a press/release
	};

	// Feeds one pointer event into the control state. Safe to call from the
	// UI thread: the state is guarded by a mutex and the render pass only
	// reads it.
	static void OnPointer(const Pointer &p);

	// Turns the on-screen controls on or off. When they are off the
	// engine draws nothing and ignores the pointer events -- that is
	// what happens when a real gamepad takes over.
	static void SetEnabled(bool enabled);

	// The player asked for the chat box.
	static void RequestChat();

	// True (and cleared) when the player asked for the chat box. The chat
	// input itself is a Java text field, so Java polls this.
	static bool TakeChatRequest();

	// Recomputes the layout for the current screen size / context.
	static void OnLayoutChanged(int width, int height, int safeLeft, int safeTop,
	                            int safeRight, int safeBottom);

	// Draws the controls. Called from the HUD pass. Pass -1 to let the
	// engine detect the context itself (menu / on foot / vehicle /
	// cutscene).
	static void Draw(int context);

	// True when the touch controls have been told the screen size, so the
	// render pass knows it has something to draw.
	static bool IsActive();
};

#endif // ANDROID
