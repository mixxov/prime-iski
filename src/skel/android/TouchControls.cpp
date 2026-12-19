//
// JNI bridge for the on-screen touch controls.
//
// The controls are drawn and handled natively (see
// src/renderer/TouchControlsRender.cpp): the Java side is only a thin
// forwarder that hands raw pointer events over. The virtual pad state
// below is filled in by the native control code and read once per frame by
// CaptureTouchPad() in skel/sdl2/sdl2.cpp.
//

#if defined ANDROID

#include <jni.h>
#include "AndroidMain.h"
#include "TouchControls.h"
#include "TouchControlsRender.h"
#include "Frontend.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "CutsceneMgr.h"
#include "General.h"
#include "Pools.h"
#include "Vehicle.h"

TouchPadState g_TouchState = {};

// See TouchControls.h -- when the on-screen controls drive the player, the
// stick steers the ped and the camera no longer dictates its heading.
bool g_touchControlsActive = false;

// Keep in sync with TouchControlsRender's button ids.
enum {
	BTN_CIRCLE = 0,
	BTN_CROSS,
	BTN_SQUARE,
	BTN_TRIANGLE,
	BTN_L1,
	BTN_R1,
	BTN_L2,
	BTN_R2,
	BTN_SELECT,
	BTN_START,
	BTN_L3,
	BTN_R3,
	BTN_DPAD_UP,
	BTN_DPAD_DOWN,
	BTN_DPAD_LEFT,
	BTN_DPAD_RIGHT,
};

// --- the bridge the native renderer uses to drive the virtual pad --------

// These are called by TouchControlsRender.cpp (the native control code).
void TouchControlsEnterPassenger();
void TouchControlsToggleFlyMode();
bool TouchControlsGetFlyMode();
bool TouchControlsHasVehicleNearby();
void TouchControlsSkipCutscene();

void TouchControlsSetAxes(float lx, float ly, float rx, float ry)
{
	g_TouchState.leftX = lx;
	g_TouchState.leftY = ly;
	g_TouchState.rightX = rx;
	g_TouchState.rightY = ry;
}

void TouchControlsSetButton(int button, bool pressed)
{
	switch (button) {
		case BTN_CIRCLE:      g_TouchState.circle = pressed; break;
		case BTN_CROSS:       g_TouchState.cross = pressed; break;
		case BTN_SQUARE:      g_TouchState.square = pressed; break;
		case BTN_TRIANGLE:    g_TouchState.triangle = pressed; break;
		case BTN_L1:          g_TouchState.leftShoulder1 = pressed; break;
		case BTN_R1:          g_TouchState.rightShoulder1 = pressed; break;
		case BTN_L2:          g_TouchState.leftShoulder2 = pressed; break;
		case BTN_R2:          g_TouchState.rightShoulder2 = pressed; break;
		case BTN_SELECT:      g_TouchState.select = pressed; break;
		case BTN_START:       g_TouchState.start = pressed; break;
		case BTN_L3:          g_TouchState.leftStickClick = pressed; break;
		case BTN_R3:          g_TouchState.rightStickClick = pressed; break;
		case BTN_DPAD_UP:     g_TouchState.dpadUp = pressed; break;
		case BTN_DPAD_DOWN:   g_TouchState.dpadDown = pressed; break;
		case BTN_DPAD_LEFT:   g_TouchState.dpadLeft = pressed; break;
		case BTN_DPAD_RIGHT:  g_TouchState.dpadRight = pressed; break;
		default: break;
	}
}

void TouchControlsSetMenuMouse(float x, float y, bool down)
{
	g_TouchState.menuMouseX = x;
	g_TouchState.menuMouseY = y;
	g_TouchState.menuMouseDown = down;
}

// --- JNI entry points ----------------------------------------------------

// One pointer event. kind: 0 = down, 1 = move, 2 = up.
extern "C" JNIEXPORT void JNICALL
Java_com_revc_game_TouchControlsView_nativeOnPointer(JNIEnv *env, jobject obj,
        jint id, jfloat x, jfloat y, jint kind)
{
	TouchControlsRender::Pointer p;
	p.id = (int)id;
	p.x = (float)x;
	p.y = (float)y;
	p.down = (kind == 0);
	p.moved = (kind == 1);
	TouchControlsRender::OnPointer(p);
}

extern "C" JNIEXPORT void JNICALL
Java_com_revc_game_TouchControlsView_nativeOnLayout(JNIEnv *env, jobject obj,
        jint width, jint height, jint safeLeft, jint safeTop, jint safeRight, jint safeBottom)
{
	TouchControlsRender::OnLayoutChanged((int)width, (int)height,
	                                      (int)safeLeft, (int)safeTop,
	                                      (int)safeRight, (int)safeBottom);
}

// The on-screen controls are hidden while a real gamepad is connected.
extern "C" JNIEXPORT void JNICALL
Java_com_revc_game_TouchControlsView_nativeSetEnabled(JNIEnv *env, jobject obj, jboolean enabled)
{
	TouchControlsRender::SetEnabled(enabled == JNI_TRUE);
}

// The player tapped the chat button: the chat box lives in Java (it needs
// an editable text field), everything else is native. Java polls this.
extern "C" JNIEXPORT jboolean JNICALL
Java_com_revc_game_TouchControlsView_nativeTakeChatRequest(JNIEnv *env, jobject obj)
{
	return TouchControlsRender::TakeChatRequest() ? JNI_TRUE : JNI_FALSE;
}

// --- the actions the on-screen buttons perform ---------------------------

// Fly mod state, read by CPhysical::ApplyGravity / CPlayerPed control code
// (both declare it as "extern bool g_flyMode").
bool g_flyMode = false;

static CVehicle *NearestEnterableVehicle()
{
	CPlayerPed *player = FindPlayerPed();
	if (!player || player->InVehicle())
		return nullptr;
	CVehiclePool *pool = CPools::GetVehiclePool();
	if (!pool)
		return nullptr;

	const CVector &pos = player->GetPosition();
	CVehicle *best = nullptr;
	float bestDist2 = 36.0f; // ~6 units

	for (int i = 0; i < pool->GetSize(); i++) {
		CVehicle *veh = pool->GetAt(i);
		if (!veh || !veh->CanPedEnterCar() || veh == player->m_pMyVehicle)
			continue;
		const CVector &vpos = veh->GetPosition();
		float dx = vpos.x - pos.x, dy = vpos.y - pos.y;
		float d2 = dx * dx + dy * dy;
		if (d2 < bestDist2) {
			bestDist2 = d2;
			best = veh;
		}
	}
	return best;
}

// BR mobile "passenger" button: reVC has no separate pad binding, so pick the
// closest enterable vehicle and set the same objective the game uses in
// CPlayerInfo::Process when entering as a passenger.
void TouchControlsEnterPassenger()
{
	if (CVehicle *best = NearestEnterableVehicle()) {
		if (CPlayerPed *player = FindPlayerPed())
			player->SetObjective(OBJECTIVE_ENTER_CAR_AS_PASSENGER, best);
	}
}

// True when a car is close enough for the "enter as passenger" button to
// make sense. The on-screen button is hidden while this is false.
bool TouchControlsHasVehicleNearby()
{
	return NearestEnterableVehicle() != nullptr;
}

void TouchControlsToggleFlyMode()
{
	g_flyMode = !g_flyMode;
}

// The single source of truth for the fly toggle, so the on-screen button
// and the engine never disagree about whether the fly mode is on.
bool TouchControlsGetFlyMode()
{
	return g_flyMode;
}

// The skip button calls this directly instead of simulating a Cross press.
// CCutsceneMgr::Update()'s own skip check additionally requires
// TheCamera.Cams[...].Mode == CCam::MODE_FLYBY and ms_cutsceneLoadStatus ==
// CUTSCENE_LOADING_0 to even look at input that frame, on top of routing
// through CPad's OldState/NewState edge detection -- too many ways for a
// synthetic press to land on the wrong frame and be missed. Call the actual
// skip function ourselves; the only thing worth preserving from that check
// is not skipping the finale, which is deliberately not skippable.
void TouchControlsSkipCutscene()
{
	if (!CCutsceneMgr::IsRunning())
		return;
	// CGeneral::faststricmp returns true when the strings *differ*, so the
	// finale (which is deliberately not skippable) is the case where it
	// returns false.
	if (!CGeneral::faststricmp(CCutsceneMgr::GetCutsceneName(), "finale"))
		return;
	CCutsceneMgr::FinishCutscene();
}

#endif
