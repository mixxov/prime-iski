#include "TouchControlsRender.h"

#if defined ANDROID

#include <cmath>
#include <cstring>
#include <mutex>

#include "common.h"
#include "Sprite2d.h"
#include "br_texture.h"
#include "Font.h"
#include "General.h"
#include "Frontend.h"
#include "CutsceneMgr.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "Timer.h"
#include "skeleton.h"
// The bridge to the engine's virtual gamepad (src/skel/android).
#include "TouchControlsBridge.h"

namespace {

// --- BR grid metrics (see the CTouchInterface notes) --------------------
const float BR_ROW_STEPS = 11.0f;    // a row is H/11 tall
const float BR_COL_STEPS = 5.0f;     // a column is W/5 wide

// Button ids -- must match TouchControls.cpp's enum.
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
	BTN_PASSENGER,
	BTN_FLY,
	BTN_CHAT,
	BTN_COUNT
};

struct Control {
	int id;
	const char *label;
	const char *icon;      // BR artwork name, null = plain plate
	bool visible;
	bool pressed;
	int pointer;           // pointer id owning it, -1 = free
	float cx, cy, radius;  // in render pixels, like the rest of the HUD
};

// The artwork, resolved lazily: the .btx archives are only mounted once the
// engine has booted, so every lookup is retried until it succeeds.
//
// The BR artwork does not have one common shape: the round buttons are
// 256x256, the wide plates (btn_up, btn_action, the chat button, ...) are
// 512x256 and the menu button is 128x128. Stretching them into a square
// would squash them, so the native size is kept here and the draw rect is
// built from it.
struct TexSlot {
	const char *name;
	RwTexture *tex;
	int width, height;   // native size, 0 until the texture is loaded
};

TexSlot g_textures[] = {
	{ "hud2_sprint",          nil, 0, 0 },
	{ "hud2_punch",           nil, 0, 0 },
	{ "hud2_WidgetGetIn",     nil, 0, 0 },
	{ "hud2_shoot",           nil, 0, 0 },
	{ "hud2_lockon",          nil, 0, 0 },
	{ "hud2_cam_toggle",      nil, 0, 0 },
	{ "hud2_accelerate",      nil, 0, 0 },
	{ "hud2_brake",           nil, 0, 0 },
	{ "hud2_handbrake",       nil, 0, 0 },
	{ "hud2_radio_widget",    nil, 0, 0 },
	{ "hud2_horn",            nil, 0, 0 },
	{ "hud2_nitro",           nil, 0, 0 },
	{ "hud2_car",             nil, 0, 0 },
	{ "hud2_off_micro",       nil, 0, 0 },
	{ "hud2_micro_active",    nil, 0, 0 },
	{ "btn_menu",             nil, 0, 0 },
	{ "btn_nrp_chat",         nil, 0, 0 },
	{ "btn_gray",             nil, 0, 0 },
	{ "btn_up",               nil, 0, 0 },
	{ "btn_down",             nil, 0, 0 },
	{ "btn_red",              nil, 0, 0 },
	{ "btn_action",           nil, 0, 0 },
	{ "hud2_arrow_left",      nil, 0, 0 },
	{ "hud2_arrow_right",     nil, 0, 0 },
	{ "ArcadeJoystick_Base",  nil, 0, 0 },
	{ "ArcadeJoystick_Knob",  nil, 0, 0 },
	{ "ArcadeJoystick_Knob_white", nil, 0, 0 },
	{ "hud2_move_bg",         nil, 0, 0 },
	{ "hud2_move_stick",      nil, 0, 0 },
	{ "hud2_move_pointer",    nil, 0, 0 },
};

RwTexture *Tex(const char *name)
{
	for (unsigned i = 0; i < sizeof(g_textures) / sizeof(g_textures[0]); i++) {
		if (strcmp(g_textures[i].name, name) != 0)
			continue;
		// The .btx archives are mounted by the engine once it has booted,
		// so a lookup that fails early must be retried later -- otherwise
		// the button would stay blank for the whole session.
		if (!g_textures[i].tex)
			g_textures[i].tex = br::LoadBtxAsTexture(name);
		return g_textures[i].tex;
	}
	return nil;
}

// The native size of an artwork. The wide BR plates are twice as wide as
// they are tall, so the layout has to know the proportions before it can
// place them without overlapping.
//
// The size is read from the .btx header rather than from the texture, so
// it is known even before the artwork has been uploaded to the GPU.
void TexSize(const char *name, int &width, int &height)
{
	width = height = 1;
	for (unsigned i = 0; i < sizeof(g_textures) / sizeof(g_textures[0]); i++) {
		if (strcmp(g_textures[i].name, name) != 0)
			continue;
		if (g_textures[i].width <= 0 || g_textures[i].height <= 0) {
			int w = 0, h = 0;
			if (br::GetBtxSize(name, w, h) && w > 0 && h > 0) {
				g_textures[i].width = w;
				g_textures[i].height = h;
			}
		}
		if (g_textures[i].width > 0 && g_textures[i].height > 0) {
			width = g_textures[i].width;
			height = g_textures[i].height;
		}
		return;
	}
}

// --- state --------------------------------------------------------------

std::mutex g_lock;

Control g_controls[BTN_COUNT] = {
	{ BTN_CIRCLE,   "", "hud2_punch",        false, false, -1, 0, 0, 0 },
	{ BTN_CROSS,    "", "hud2_sprint",       false, false, -1, 0, 0, 0 },
	{ BTN_SQUARE,   "", "hud2_shoot",        false, false, -1, 0, 0, 0 },
	{ BTN_TRIANGLE, "", "hud2_WidgetGetIn",  false, false, -1, 0, 0, 0 },
	{ BTN_L1,       "", "hud2_radio_widget", false, false, -1, 0, 0, 0 },
	{ BTN_R1,       "", "hud2_lockon",       false, false, -1, 0, 0, 0 },
	{ BTN_L2,       "", "btn_up",            false, false, -1, 0, 0, 0 },
	{ BTN_R2,       "", "btn_down",          false, false, -1, 0, 0, 0 },
	{ BTN_SELECT,   "", "hud2_cam_toggle",   false, false, -1, 0, 0, 0 },
	{ BTN_START,    "", "btn_menu",          false, false, -1, 0, 0, 0 },
	{ BTN_L3,       "", "btn_gray",          false, false, -1, 0, 0, 0 },
	{ BTN_R3,       "", "hud2_arrow_right",  false, false, -1, 0, 0, 0 },
	{ BTN_DPAD_UP,     "", "btn_up",       false, false, -1, 0, 0, 0 },
	{ BTN_DPAD_DOWN,   "", "btn_down",     false, false, -1, 0, 0, 0 },
	{ BTN_DPAD_LEFT,   "", "hud2_arrow_left",  false, false, -1, 0, 0, 0 },
	{ BTN_DPAD_RIGHT,  "", "hud2_arrow_right", false, false, -1, 0, 0, 0 },
	{ BTN_PASSENGER, "", "hud2_car",         false, false, -1, 0, 0, 0 },
	{ BTN_FLY,       "", "btn_action",       false, false, -1, 0, 0, 0 },
	{ BTN_CHAT,      "", "btn_nrp_chat",     false, false, -1, 0, 0, 0 },
};

// The movement joystick (floating) and the camera pad.
struct Pad {
	int pointer;
	bool spawned;
	float spawnX, spawnY;
	float knobX, knobY;
	float axisX, axisY;
};

Pad g_movePad = { -1, false, 0, 0, 0, 0, 0, 0 };
Pad g_lookPad = { -1, false, 0, 0, 0, 0, 0, 0 };

// The menu cursor (the frontend accepts a real mouse).
int g_menuPointer = -1;
float g_menuX, g_menuY;
bool g_menuDown = false;

bool g_chatRequested = false;
bool g_vehicleNearby = false;
bool g_enabled = true;

// The context the current layout belongs to.
int g_context = TouchControlsRender::CTX_ON_FOOT;

// Screen geometry. The layout lives in *render* pixels -- the same space
// the rest of the HUD is drawn in (SCREEN_WIDTH == RsGlobal.width) -- while
// the pointer events arrive in Android *view* pixels. On Android the two
// match unless a render scale is in effect, so the conversion happens once,
// at the boundary.
int g_viewWidth = 0, g_viewHeight = 0;
int g_safeLeft = 0, g_safeTop = 0, g_safeRight = 0, g_safeBottom = 0;
float g_areaLeft = 0, g_areaTop = 0, g_areaRight = 0, g_areaBottom = 0;
float g_rowStep = 0, g_colStep = 0, g_buttonRadius = 0;

// View pixels -> render pixels.
float g_scaleX = 1.0f, g_scaleY = 1.0f;

void RecomputeScale()
{
	const int rw = RsGlobal.width;
	const int rh = RsGlobal.height;
	g_scaleX = (g_viewWidth > 0 && rw > 0) ? (float)rw / (float)g_viewWidth : 1.0f;
	g_scaleY = (g_viewHeight > 0 && rh > 0) ? (float)rh / (float)g_viewHeight : 1.0f;
}

// Double-tap detection for the crouch gesture.
int64_t g_lastStickDown = 0;
bool g_crouchActive = false;

// The engine's virtual pad is declared at file scope above.

void Layout(int context);

// Which set of controls fits the situation the player is in. Detected
// natively so the Java side does not have to poll for it.
int DetectContext()
{
	if (FrontEndMenuManager.GetIsMenuActive())
		return TouchControlsRender::CTX_MENU;
	if (CCutsceneMgr::IsRunning())
		return TouchControlsRender::CTX_CUTSCENE;
	CPlayerPed *player = FindPlayerPed();
	if (player && player->InVehicle())
		return TouchControlsRender::CTX_VEHICLE;
	return TouchControlsRender::CTX_ON_FOOT;
}

float Dist2(float x1, float y1, float x2, float y2)
{
	float dx = x1 - x2, dy = y1 - y2;
	return dx * dx + dy * dy;
}

// The area a finger may land in for a control: the button plus a slop
// margin, so a slightly-off thumb still counts (BR's own polygon test
// behaves the same way).
float Slop()
{
	float m = (float)(RsGlobal.width < RsGlobal.height ? RsGlobal.width : RsGlobal.height);
	return m * 0.018f > 12.0f ? m * 0.018f : 12.0f;
}

Control *Ctrl(int id)
{
	for (int i = 0; i < BTN_COUNT; i++)
		if (g_controls[i].id == id)
			return &g_controls[i];
	return nullptr;
}

// Places a control on the BR grid: columns are counted from the right edge
// inwards, rows from the bottom up.
//
// BR's own numbers (see the CTouchInterface notes): the button size is the
// full height of a row (H/11) and a column is a fifth of the screen wide
// (W/5). The radius is half of that, and the icon sits inside the plate.
void PlaceGrid(int id, int columnFromRight, int rowFromBottom, float radiusScale)
{
	Control *c = Ctrl(id);
	if (!c) return;
	c->radius = g_buttonRadius * radiusScale;
	c->cx = g_areaRight - g_colStep * (0.55f + (float)columnFromRight * 0.92f);
	c->cy = g_areaBottom - g_rowStep * (0.62f + (float)rowFromBottom * 0.98f);
	c->visible = true;
}

// The half-width a control's artwork actually occupies: the wide BR plates
// are twice as wide as they are tall.
float HalfWidth(Control *c)
{
	int tw = 1, th = 1;
	if (c->icon)
		TexSize(c->icon, tw, th);
	return c->radius * (tw > th ? (float)tw / (float)th : 1.0f);
}

// Lays out the top strip from the right edge inwards, so the wide plates
// and the square buttons do not overlap each other.
void LayoutTopStrip(const int *ids, int count)
{
	float right = g_areaRight;
	for (int i = 0; i < count; i++) {
		Control *c = Ctrl(ids[i]);
		if (!c) continue;
		float half = HalfWidth(c);
		c->cx = right - half;
		c->cy = g_areaTop + g_rowStep * 0.62f;
		c->visible = true;
		right -= half * 2.0f + g_rowStep * 0.18f;
	}
}

void PlaceCircle(int id, float cx, float cy, float radius)
{
	Control *c = Ctrl(id);
	if (!c) return;
	c->cx = cx;
	c->cy = cy;
	c->radius = radius;
	c->visible = true;
}

// Sets the BR artwork for a control (null = plain plate).
void SetIcon(int id, const char *icon)
{
	Control *c = Ctrl(id);
	if (c) c->icon = icon;
}

void LayoutMenu()
{
	float cx = (g_areaLeft + g_areaRight) * 0.5f;
	float cy = (g_areaTop + g_areaBottom) * 0.5f;
	float spread = g_rowStep * 1.15f;

	// The wide BR arrow plates for the D-pad, the "Действие" plate for
	// the action button and the round menu button in the middle.
	PlaceCircle(BTN_DPAD_UP, cx, cy - spread, g_buttonRadius * 0.85f);
	PlaceCircle(BTN_DPAD_DOWN, cx, cy + spread, g_buttonRadius * 0.85f);
	PlaceCircle(BTN_DPAD_LEFT, cx - spread, cy, g_buttonRadius * 0.85f);
	PlaceCircle(BTN_DPAD_RIGHT, cx + spread, cy, g_buttonRadius * 0.85f);
	PlaceCircle(BTN_CROSS, cx, cy + g_rowStep * 2.6f, g_buttonRadius * 0.95f);
	PlaceCircle(BTN_TRIANGLE, cx, cy - g_rowStep * 2.6f, g_buttonRadius * 0.95f);
	PlaceCircle(BTN_START, cx + g_rowStep * 2.9f, cy, g_buttonRadius * 0.7f);

	SetIcon(BTN_DPAD_UP, "btn_up");
	SetIcon(BTN_DPAD_DOWN, "btn_down");
	SetIcon(BTN_DPAD_LEFT, "hud2_arrow_left");
	SetIcon(BTN_DPAD_RIGHT, "hud2_arrow_right");
	SetIcon(BTN_CROSS, "btn_action");
	SetIcon(BTN_TRIANGLE, "btn_action");
	SetIcon(BTN_START, "btn_menu");
}

void LayoutOnFoot()
{
	// Right-hand cluster, BR style: sprint at the bottom, the action
	// column climbing up from there, the vehicle buttons above it.
	PlaceGrid(BTN_CROSS, 0, 0, 1.0f);        // sprint
	PlaceGrid(BTN_CIRCLE, 0, 1, 0.82f);      // punch
	PlaceGrid(BTN_TRIANGLE, 0, 2, 0.82f);    // enter vehicle
	PlaceGrid(BTN_PASSENGER, 0, 3, 0.78f);   // enter as passenger
	PlaceGrid(BTN_SQUARE, 0, 4, 0.78f);      // jump / shoot

	PlaceGrid(BTN_L3, 1, 0, 0.82f);          // crouch
	PlaceGrid(BTN_L2, 1, 1, 0.78f);          // weapon left
	PlaceGrid(BTN_R2, 1, 2, 0.78f);          // weapon right
	PlaceGrid(BTN_R1, 1, 3, 0.78f);          // aim
	PlaceGrid(BTN_L1, 1, 4, 0.74f);          // radio / mic

	SetIcon(BTN_CROSS, "hud2_sprint");
	SetIcon(BTN_CIRCLE, "hud2_punch");
	SetIcon(BTN_TRIANGLE, "hud2_WidgetGetIn");
	SetIcon(BTN_PASSENGER, "hud2_car");
	SetIcon(BTN_SQUARE, "hud2_shoot");
	SetIcon(BTN_L3, "btn_gray");
	SetIcon(BTN_L2, "hud2_lockon");
	SetIcon(BTN_R2, "hud2_cam_toggle");
	SetIcon(BTN_R1, "hud2_lockon");
	SetIcon(BTN_L1, "hud2_off_micro");
	SetIcon(BTN_CHAT, "btn_nrp_chat");
	SetIcon(BTN_START, "btn_menu");
	SetIcon(BTN_SELECT, "hud2_cam_toggle");
	SetIcon(BTN_FLY, "btn_red");

	// The top strip: chat, menu, camera and the fly toggle. The artwork
	// decides how wide each plate is, so the strip is laid out by width.
	{
		const int strip[] = { BTN_CHAT, BTN_START, BTN_SELECT, BTN_FLY };
		Ctrl(BTN_CHAT)->radius = g_buttonRadius * 0.78f;
		Ctrl(BTN_START)->radius = g_buttonRadius * 0.78f;
		Ctrl(BTN_SELECT)->radius = g_buttonRadius * 0.78f;
		Ctrl(BTN_FLY)->radius = g_buttonRadius * 0.7f;
		LayoutTopStrip(strip, 4);
	}

	Ctrl(BTN_PASSENGER)->visible = g_vehicleNearby;
}

void LayoutVehicle()
{
	PlaceGrid(BTN_CROSS, 0, 0, 1.05f);       // accelerate
	PlaceGrid(BTN_SQUARE, 0, 1, 0.88f);      // brake
	PlaceGrid(BTN_R1, 0, 2, 0.78f);          // handbrake
	PlaceGrid(BTN_L3, 0, 3, 0.74f);          // horn
	PlaceGrid(BTN_L2, 0, 4, 0.74f);          // nitro

	PlaceGrid(BTN_R2, 1, 0, 0.8f);           // look right
	PlaceGrid(BTN_TRIANGLE, 1, 1, 0.85f);    // exit vehicle
	PlaceGrid(BTN_L1, 1, 2, 0.78f);          // radio
	PlaceGrid(BTN_CIRCLE, 1, 3, 0.78f);      // shoot
	PlaceGrid(BTN_R3, 1, 4, 0.74f);          // look behind

	SetIcon(BTN_CROSS, "hud2_accelerate");
	SetIcon(BTN_SQUARE, "hud2_brake");
	SetIcon(BTN_R1, "hud2_handbrake");
	SetIcon(BTN_L3, "hud2_horn");
	SetIcon(BTN_L2, "hud2_nitro");
	SetIcon(BTN_R2, "hud2_arrow_right");
	SetIcon(BTN_TRIANGLE, "hud2_WidgetGetIn");
	SetIcon(BTN_L1, "hud2_radio_widget");
	SetIcon(BTN_CIRCLE, "hud2_shoot");
	SetIcon(BTN_R3, "hud2_cam_toggle");
	SetIcon(BTN_CHAT, "btn_nrp_chat");
	SetIcon(BTN_START, "btn_menu");
	SetIcon(BTN_SELECT, "hud2_cam_toggle");
	SetIcon(BTN_FLY, "btn_red");

	// The top strip: chat, menu, camera and the fly toggle.
	{
		const int strip[] = { BTN_CHAT, BTN_START, BTN_SELECT, BTN_FLY };
		Ctrl(BTN_CHAT)->radius = g_buttonRadius * 0.78f;
		Ctrl(BTN_START)->radius = g_buttonRadius * 0.78f;
		Ctrl(BTN_SELECT)->radius = g_buttonRadius * 0.78f;
		Ctrl(BTN_FLY)->radius = g_buttonRadius * 0.7f;
		LayoutTopStrip(strip, 4);
	}
}

void Layout(int context)
{
	g_context = context;

	for (int i = 0; i < BTN_COUNT; i++) {
		g_controls[i].visible = false;
		// The pointer ownership and the pressed state are *not* reset here:
		// a layout change must not make the engine forget a button the
		// player is still holding down.
	}

	switch (context) {
	case TouchControlsRender::CTX_MENU:
		LayoutMenu();
		break;
	case TouchControlsRender::CTX_VEHICLE:
		LayoutVehicle();
		break;
	case TouchControlsRender::CTX_CUTSCENE:
		PlaceCircle(BTN_CROSS, (g_areaLeft + g_areaRight) * 0.5f,
		            g_areaBottom - g_rowStep * 1.2f, g_buttonRadius * 1.1f);
		SetIcon(BTN_CROSS, "btn_action");
		break;
	case TouchControlsRender::CTX_ON_FOOT:
	default:
		LayoutOnFoot();
		break;
	}
}

// --- input --------------------------------------------------------------

void UpdatePad(Pad &pad, float x, float y, float baseRadius)
{
	float dx = x - pad.spawnX;
	float dy = y - pad.spawnY;
	float len = (float)sqrt(dx * dx + dy * dy);
	if (len > baseRadius) {
		dx = dx / len * baseRadius;
		dy = dy / len * baseRadius;
	}
	pad.knobX = pad.spawnX + dx;
	pad.knobY = pad.spawnY + dy;
	pad.axisX = dx / baseRadius;
	pad.axisY = dy / baseRadius;
}

// Two controls keep their lit state after the finger is gone: the fly
// toggle and the crouch (which the player toggles with a double tap on
// the movement stick).
//
// The crouch only exists on foot -- in a vehicle the same button is the
// horn, which is momentary.
bool StickyPressed(int id)
{
	if (id == BTN_FLY)
		return TouchControlsGetFlyMode();
	if (id == BTN_L3 && g_context == TouchControlsRender::CTX_ON_FOOT)
		return g_crouchActive;
	return false;
}

// Lets go of everything that is currently held down.
void ReleaseAll()
{
	for (int i = 0; i < BTN_COUNT; i++) {
		Control *c = &g_controls[i];
		if (c->pointer != -1 || c->pressed) {
			c->pointer = -1;
			c->pressed = StickyPressed(c->id);
			TouchControlsSetButton(c->id, false);
		}
	}
	if (g_movePad.pointer != -1) {
		g_movePad.pointer = -1;
		g_movePad.spawned = false;
		g_movePad.axisX = 0.0f;
		g_movePad.axisY = 0.0f;
	}
	if (g_lookPad.pointer != -1) {
		g_lookPad.pointer = -1;
		g_lookPad.spawned = false;
		g_lookPad.axisX = 0.0f;
		g_lookPad.axisY = 0.0f;
	}
	TouchControlsSetAxes(0.0f, 0.0f, 0.0f, 0.0f);
	if (g_menuPointer != -1) {
		g_menuPointer = -1;
		g_menuDown = false;
		TouchControlsSetMenuMouse(0.0f, 0.0f, false);
	}
}

} // namespace

// ---------------------------------------------------------------------------

void TouchControlsRender::OnPointer(const Pointer &inp)
{
	std::lock_guard<std::mutex> guard(g_lock);

	// The event arrives in Android view pixels; everything below works in
	// render pixels, like the rest of the HUD.
	Pointer p = inp;
	p.x *= g_scaleX;
	p.y *= g_scaleY;

	// The controls are off (a real gamepad took over): ignore the touch.
	if (!g_enabled)
		return;

	if (p.moved) {
		// A finger that slid off a button releases it.
		for (int i = 0; i < BTN_COUNT; i++) {
			Control *c = &g_controls[i];
			if (c->pointer != p.id || !c->visible)
				continue;
			// The finger has to leave the plate (and its slop margin) for
			// the button to be let go.
			float halfW = HalfWidth(c) * 1.6f;
			float halfH = c->radius * 1.6f;
			float dx = (p.x - c->cx) / halfW;
			float dy = (p.y - c->cy) / halfH;
			if (dx * dx + dy * dy > 1.0f) {
				c->pressed = StickyPressed(c->id);
				c->pointer = -1;
				TouchControlsSetButton(c->id, false);
			}
		}
		if (g_movePad.pointer == p.id) {
			UpdatePad(g_movePad, p.x, p.y, g_rowStep * 1.35f);
			TouchControlsSetAxes(g_movePad.axisX, g_movePad.axisY,
			                     g_lookPad.axisX, g_lookPad.axisY);
		} else if (g_lookPad.pointer == p.id) {
			UpdatePad(g_lookPad, p.x, p.y, g_rowStep * 1.6f);
			TouchControlsSetAxes(g_movePad.axisX, g_movePad.axisY,
			                     g_lookPad.axisX, g_lookPad.axisY);
		} else if (g_menuPointer == p.id) {
			g_menuX = p.x;
			g_menuY = p.y;
			TouchControlsSetMenuMouse(p.x, p.y, true);
		}
		return;
	}

	if (p.down) {
		// Touch arbitration, the way BR does it (FUN_0198ed28): every
		// visible widget whose shape the touch lands on is a candidate,
		// and the *nearest* one wins. Picking the first hit in array
		// order would hand a touch to whichever button happens to be
		// listed first, which is not what the player aimed at.
		Control *best = nullptr;
		float bestDist = 0.0f;
		for (int i = 0; i < BTN_COUNT; i++) {
			Control *c = &g_controls[i];
			if (!c->visible || c->pointer != -1)
				continue;
			// The wide BR plates are twice as wide as they are tall, so
			// their touch area is an ellipse, not a circle.
			float halfW = HalfWidth(c) + Slop();
			float halfH = c->radius + Slop();
			float dx = (p.x - c->cx) / halfW;
			float dy = (p.y - c->cy) / halfH;
			float d2 = dx * dx + dy * dy;
			if (d2 > 1.0f)
				continue;
			// The nearest control wins, like BR's own arbitration.
			float dist = Dist2(p.x, p.y, c->cx, c->cy);
			if (!best || dist < bestDist) {
				best = c;
				bestDist = dist;
			}
		}
		if (best) {
			Control *c = best;
			c->pointer = p.id;
			c->pressed = true;
			TouchControlsSetButton(c->id, true);

			switch (c->id) {
			case BTN_CHAT:
				g_chatRequested = true;
				break;
			case BTN_FLY:
				TouchControlsToggleFlyMode();
				// The button stays lit while the fly mode is on.
				c->pressed = TouchControlsGetFlyMode();
				break;
			case BTN_PASSENGER:
				TouchControlsEnterPassenger();
				break;
			case BTN_L3:
				// The crouch is a toggle: it stays on until it is switched
				// off again, either with the button or with a second
				// double tap on the movement stick.
				g_crouchActive = !g_crouchActive;
				TouchControlsSetButton(BTN_L3, g_crouchActive);
				c->pressed = g_crouchActive;
				break;
			case BTN_CROSS:
				// In a cutscene this button is the skip button.
				TouchControlsSkipCutscene();
				break;
			default:
				break;
			}
			return;
		}

		// The movement stick owns the left part of the screen.
		if (g_movePad.pointer == -1 && p.x < g_areaLeft + g_colStep * 2.2f) {
			g_movePad.pointer = p.id;
			g_movePad.spawned = true;
			g_movePad.spawnX = p.x;
			g_movePad.spawnY = p.y;
			g_movePad.knobX = p.x;
			g_movePad.knobY = p.y;
			g_movePad.axisX = 0.0f;
			g_movePad.axisY = 0.0f;

			// Double tap = duck (GTA SA mobile style).
			int64_t now = (int64_t)CTimer::GetTimeInMilliseconds();
			if (now - g_lastStickDown < 350) {
				g_lastStickDown = 0;
				g_crouchActive = !g_crouchActive;
				TouchControlsSetButton(BTN_L3, g_crouchActive);
				// The crouch button lights up to show that it is on.
				if (Control *crouch = Ctrl(BTN_L3))
					crouch->pressed = g_crouchActive;
			} else {
				g_lastStickDown = now;
			}
			return;
		}

		// Everything else is the camera pad.
		if (g_lookPad.pointer == -1) {
			g_lookPad.pointer = p.id;
			g_lookPad.spawned = true;
			g_lookPad.spawnX = p.x;
			g_lookPad.spawnY = p.y;
			g_lookPad.knobX = p.x;
			g_lookPad.knobY = p.y;
			g_lookPad.axisX = 0.0f;
			g_lookPad.axisY = 0.0f;
			return;
		}

		// Nothing claimed it -- in menus it drives the cursor.
		if (g_menuPointer == -1) {
			g_menuPointer = p.id;
			g_menuX = p.x;
			g_menuY = p.y;
			g_menuDown = true;
			TouchControlsSetMenuMouse(p.x, p.y, true);
		}
		return;
	}

	// Release.
	for (int i = 0; i < BTN_COUNT; i++) {
		Control *c = &g_controls[i];
		if (c->pointer != p.id)
			continue;
		c->pointer = -1;
		// The fly and crouch buttons stay lit while they are toggled on.
		c->pressed = StickyPressed(c->id);
		TouchControlsSetButton(c->id, false);
	}
	if (g_movePad.pointer == p.id) {
		g_movePad.pointer = -1;
		g_movePad.spawned = false;
		g_movePad.axisX = 0.0f;
		g_movePad.axisY = 0.0f;
		TouchControlsSetAxes(0.0f, 0.0f, g_lookPad.axisX, g_lookPad.axisY);
	}
	if (g_lookPad.pointer == p.id) {
		g_lookPad.pointer = -1;
		g_lookPad.spawned = false;
		g_lookPad.axisX = 0.0f;
		g_lookPad.axisY = 0.0f;
		TouchControlsSetAxes(g_movePad.axisX, g_movePad.axisY, 0.0f, 0.0f);
	}
	if (g_menuPointer == p.id) {
		g_menuPointer = -1;
		g_menuDown = false;
		TouchControlsSetMenuMouse(0.0f, 0.0f, false);
	}
}

void TouchControlsRender::SetEnabled(bool enabled)
{
	std::lock_guard<std::mutex> guard(g_lock);
	if (g_enabled == enabled)
		return;
	g_enabled = enabled;
	if (!enabled)
		ReleaseAll();
}

void TouchControlsRender::RequestChat()
{
	std::lock_guard<std::mutex> guard(g_lock);
	g_chatRequested = true;
}

bool TouchControlsRender::TakeChatRequest()
{
	std::lock_guard<std::mutex> guard(g_lock);
	if (!g_chatRequested)
		return false;
	g_chatRequested = false;
	return true;
}

void TouchControlsRender::OnLayoutChanged(int width, int height, int safeLeft, int safeTop,
        int safeRight, int safeBottom)
{
	std::lock_guard<std::mutex> guard(g_lock);
	g_viewWidth = width;
	g_viewHeight = height;
	g_safeLeft = safeLeft;
	g_safeTop = safeTop;
	g_safeRight = safeRight;
	g_safeBottom = safeBottom;

	RecomputeScale();

	// The layout lives in render pixels, like the rest of the HUD.
	g_areaLeft = (float)safeLeft * g_scaleX;
	g_areaTop = (float)safeTop * g_scaleY;
	g_areaRight = ((float)width - (float)safeRight) * g_scaleX;
	g_areaBottom = ((float)height - (float)safeBottom) * g_scaleY;

	g_rowStep = (g_areaBottom - g_areaTop) / BR_ROW_STEPS;
	g_colStep = (g_areaRight - g_areaLeft) / BR_COL_STEPS;
	g_buttonRadius = g_rowStep * 0.5f;
}

bool TouchControlsRender::IsActive()
{
	return g_viewWidth > 0 && g_viewHeight > 0;
}

void TouchControlsRender::Draw(int context)
{
	if (!IsActive())
		return;

	std::lock_guard<std::mutex> guard(g_lock);

	// A real gamepad took over: the on-screen controls are hidden.
	if (!g_enabled)
		return;

	// The context is detected natively; the argument is only a hint for
	// callers that already know it (kept so the render pass can force one).
	if (context < 0)
		context = DetectContext();

	// Re-lay-out when the context changed.
	static int s_lastContext = -1;
	if (context != s_lastContext) {
		s_lastContext = context;
		// The set of controls just changed under the player's finger, so
		// let go of everything that was held down.
		ReleaseAll();
		// The crouch only makes sense on foot.
		if (context != TouchControlsRender::CTX_ON_FOOT && g_crouchActive) {
			g_crouchActive = false;
			TouchControlsSetButton(BTN_L3, false);
		}
		Layout(context);
	}

	// The "enter as passenger" button only makes sense next to a car, so
	// its visibility follows the player's surroundings.
	if (context == TouchControlsRender::CTX_ON_FOOT) {
		const bool nearby = TouchControlsHasVehicleNearby();
		if (nearby != g_vehicleNearby) {
			g_vehicleNearby = nearby;
			Control *passenger = Ctrl(BTN_PASSENGER);
			if (passenger)
				passenger->visible = nearby;
		}
	}

	// The render size may have changed (rotation, resolution change), so
	// refresh the view -> render conversion. The layout is only rebuilt
	// when the resulting geometry actually differs -- rebuilding it every
	// frame would be wasted work.
	RecomputeScale();
	if (RsGlobal.width > 0 && RsGlobal.height > 0) {
		const float areaLeft = (float)g_safeLeft * g_scaleX;
		const float areaTop = (float)g_safeTop * g_scaleY;
		const float areaRight = ((float)g_viewWidth - (float)g_safeRight) * g_scaleX;
		const float areaBottom = ((float)g_viewHeight - (float)g_safeBottom) * g_scaleY;
		if (areaLeft != g_areaLeft || areaTop != g_areaTop ||
		    areaRight != g_areaRight || areaBottom != g_areaBottom) {
			g_areaLeft = areaLeft;
			g_areaTop = areaTop;
			g_areaRight = areaRight;
			g_areaBottom = areaBottom;
			g_rowStep = (g_areaBottom - g_areaTop) / BR_ROW_STEPS;
			g_colStep = (g_areaRight - g_areaLeft) / BR_COL_STEPS;
			g_buttonRadius = g_rowStep * 0.5f;
			Layout(context);
		}
	}

	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);

	static CSprite2d sprite;

	for (int i = 0; i < BTN_COUNT; i++) {
		Control *c = &g_controls[i];
		if (!c->visible)
			continue;

		float cx = c->cx;
		float cy = c->cy;
		float r = c->radius;

		RwTexture *tex = c->icon ? Tex(c->icon) : nil;
		if (tex) {
			// Keep the artwork's own proportions: the wide BR plates
			// (btn_up, btn_action, the chat button, ...) are twice as
			// wide as they are tall, and squashing them into a square
			// would make them look wrong.
			int tw = 1, th = 1;
			TexSize(c->icon, tw, th);
			float halfW = r, halfH = r;
			if (tw > th) {
				halfW = r * ((float)tw / (float)th);
			} else if (th > tw) {
				halfH = r * ((float)th / (float)tw);
			}
			CRGBA col(255, 255, 255, c->pressed ? 255 : 210);
			sprite.m_pTexture = tex;
			sprite.Draw(CRect(cx - halfW, cy - halfH, cx + halfW, cy + halfH), col);
			sprite.m_pTexture = nil;
		} else {
			// Plain plate (the fly toggle and the menu d-pad).
			CRGBA col(255, 255, 255, c->pressed ? 120 : 50);
			sprite.Draw(CRect(cx - r, cy - r, cx + r, cy + r), col);
		}
	}

	// The movement joystick: BR's Arcade disc + thumb.
	float moveBase = g_rowStep * 1.35f;
	if (g_movePad.pointer != -1 || g_movePad.spawned) {
		float cx = g_movePad.spawnX;
		float cy = g_movePad.spawnY;
		RwTexture *base = Tex("ArcadeJoystick_Base");
		if (!base) base = Tex("hud2_move_bg");
		if (base) {
			sprite.m_pTexture = base;
			sprite.Draw(CRect(cx - moveBase, cy - moveBase, cx + moveBase, cy + moveBase),
			            CRGBA(255, 255, 255, 150));
			sprite.m_pTexture = nil;
		}
		RwTexture *knob = Tex("ArcadeJoystick_Knob");
		if (!knob) knob = Tex("hud2_move_stick");
		if (knob) {
			float kr = moveBase * 0.36f;
			float kx = g_movePad.knobX;
			float ky = g_movePad.knobY;
			sprite.m_pTexture = knob;
			sprite.Draw(CRect(kx - kr, ky - kr, kx + kr, ky + kr), CRGBA(255, 255, 255, 220));
			sprite.m_pTexture = nil;
		}
	}

	// The camera pad only shows its ring while a finger is on it.
	if (g_lookPad.pointer != -1) {
		float lookBase = g_rowStep * 1.6f;
		float cx = g_lookPad.spawnX;
		float cy = g_lookPad.spawnY;
		sprite.Draw(CRect(cx - lookBase, cy - lookBase, cx + lookBase, cy + lookBase),
		            CRGBA(255, 255, 255, 26));
	}
}

#endif // ANDROID
