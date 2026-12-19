//
// JNI bridge for the on-screen virtual gamepad (TouchControlsView.java).
// Just stores whatever the UI thread last reported; CaptureTouchPad() in
// skel/sdl2/sdl2.cpp reads it once per frame on the game thread.
//

#if defined ANDROID

#include <jni.h>
#include "AndroidMain.h"
#include "TouchControls.h"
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

// Keep in sync with TouchControlsView.BTN_* constants.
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

JAVA_WRAPPER Java_com_revc_game_TouchControlsView_nativeSetStick(JNIEnv *env, jobject obj, jint stick, jfloat x, jfloat y)
{
	if (stick == 0) {
		g_TouchState.leftX = x;
		g_TouchState.leftY = y;
	} else {
		g_TouchState.rightX = x;
		g_TouchState.rightY = y;
	}
}

JAVA_WRAPPER Java_com_revc_game_TouchControlsView_nativeSetMenuMouse(JNIEnv *env, jobject obj, jfloat x, jfloat y, jboolean down)
{
	g_TouchState.menuMouseX = x;
	g_TouchState.menuMouseY = y;
	g_TouchState.menuMouseDown = down;
}

JAVA_WRAPPER Java_com_revc_game_TouchControlsView_nativeSetButton(JNIEnv *env, jobject obj, jint button, jboolean pressed)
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

// The SALTAR button calls this directly instead of simulating a Cross press.
// CCutsceneMgr::Update()'s own skip check additionally requires
// TheCamera.Cams[...].Mode == CCam::MODE_FLYBY and ms_cutsceneLoadStatus ==
// CUTSCENE_LOADING_0 to even look at input that frame, on top of routing
// through CPad's OldState/NewState edge detection -- too many ways for a
// synthetic press to land on the wrong frame and be missed. Call the actual
// skip function ourselves; the only thing worth preserving from that check
// is not skipping the finale, which is deliberately not skippable.
extern "C" JNIEXPORT void JNICALL
Java_com_revc_game_TouchControlsView_nativeSkipCutscene(JNIEnv *env, jobject obj)
{
	if (!CCutsceneMgr::IsRunning())
		return;
	if (!CGeneral::faststricmp(CCutsceneMgr::GetCutsceneName(), "finale"))
		return; // faststricmp returns false when the strings match

	CCutsceneMgr::FinishCutscene();
}

// Fly mod state, read by CPhysical::ApplyGravity / CPlayerPed control code.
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
JAVA_WRAPPER Java_com_revc_game_TouchControlsView_nativeEnterPassenger(JNIEnv *env, jobject obj)
{
	if (CVehicle *best = NearestEnterableVehicle()) {
		if (CPlayerPed *player = FindPlayerPed())
			player->SetObjective(OBJECTIVE_ENTER_CAR_AS_PASSENGER, best);
	}
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_revc_game_TouchControlsView_nativeHasVehicleNearby(JNIEnv *env, jobject obj)
{
	return NearestEnterableVehicle() != nullptr ? JNI_TRUE : JNI_FALSE;
}

JAVA_WRAPPER Java_com_revc_game_TouchControlsView_nativeToggleFlyMode(JNIEnv *env, jobject obj)
{
	g_flyMode = !g_flyMode;
}

// 0 = frontend/menu, 1 = on foot, 2 = in a vehicle, 3 = cutscene playing.
// Polled from Java on a timer to decide which touch layout to show.
extern "C" JNIEXPORT jint JNICALL
Java_com_revc_game_TouchControlsView_nativeGetGameContext(JNIEnv *env, jobject obj)
{
	if (FrontEndMenuManager.GetIsMenuActive())
		return 0;

	// Cutscenes take control away from the player entirely; showing movement/
	// action buttons during one is just confusing. CCutsceneMgr::Update()
	// already skips on CPad::GetPad(0)->GetCrossJustDown() (or Start during
	// the intro) -- we just need a big, obvious button wired to the same
	// Cross press.
	if (CCutsceneMgr::IsRunning())
		return 3;

	CPlayerPed *player = FindPlayerPed();
	if (player != nullptr && player->InVehicle())
		return 2;

	return 1;
}

#endif
