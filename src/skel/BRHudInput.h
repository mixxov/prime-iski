// HUD + touch input system (readable reconstruction).
// Based on decompiled functions in ../HUD_INPUT/*.c
// Addresses are virtual addresses in libblackrussia-client.so (arm64).
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace br::hud {

// ---------------------------------------------------------------------------
// CPad — sampled input state. Binary: src/core/Pad.cpp
// 0xc1eb34 Cannot sample pad input during fixed update
// 0xc20620 CPad::EndFixedUpdate was not called
// 0xc206ac gameplay pad state must advance on a physics step
// ---------------------------------------------------------------------------
struct Vec2 {
    float x;
    float y;
    Vec2() : x(0.0f), y(0.0f) {}
    Vec2(float x_, float y_) : x(x_), y(y_) {}
};

enum class TouchButton : std::uint8_t {
    Move,
    Look,
    Aim,
    Melee,
    Jump,
    Fire,
    EnterExit,
    Sprint,
};

struct PadState {
    Vec2 move;        // left joystick
    Vec2 look;        // right joystick
    bool jump{false};
    bool aim{false};
    bool melee{false};
    bool fire{false};
    std::uint32_t timestamp{};
};

class CPad {
public:
    void beginFixedUpdate();
    void endFixedUpdate();
    void sample(const PadState& state);
    const PadState& gameplayState() const { return m_gameplay; }

private:
    PadState m_pending;
    PadState m_gameplay;
    bool m_inFixedUpdate{false};
};

// ---------------------------------------------------------------------------
// AimAndMeleeButton / progressMode. Binary strings:
// 0x476131 Used unsupported progressMode for AimAndMeleeButtonDefinition in HudButtonVM.cpp
// 0x47e0d2 Found incorrect name for param progressMode in aimOrMeleeButton definition
// 0x45902d Definition for AimMeleeButton with id [...] already exists
// ---------------------------------------------------------------------------
enum class EAimAndMeleeButtonProgressMode : std::uint8_t {
    NONE = 0,
    RADIAL = 1,
    TIMED = 2,
    HOLD = 3,
};

struct AimAndMeleeButtonDefinition {
    std::string id;
    EAimAndMeleeButtonProgressMode progressMode{EAimAndMeleeButtonProgressMode::NONE};
    float radius{0.0f};
    float holdTime{0.0f};
};

struct AimAndMeleeButtonState {
    bool pressed{false};
    float progress{0.0f};
    TouchButton resolved{TouchButton::Aim};
};

// ---------------------------------------------------------------------------
// CTouchInterface — joystick / buttons. Binary: src/touchinterface/core/TouchInterface.cpp
// xrefs: 0x197f988..0x198f528, large methods 0x198683c, 0x198cc58,
//        0x198e3a8, 0x198ed28, 0x198f158
// JoystickStates comes from heatSystem.json (0x47dfe5 / 0x47dff4).
// ---------------------------------------------------------------------------
struct JoystickState {
    Vec2 position;
    bool active{false};
    float deadzone{0.15f};
};

class CTouchInterface {
public:
    void update(float dt);

    void onTouchDown(std::uint32_t pointerId, Vec2 screenPos);
    void onTouchMove(std::uint32_t pointerId, Vec2 screenPos);
    void onTouchUp(std::uint32_t pointerId);

    const JoystickState& moveJoystick() const { return m_move; }
    const JoystickState& lookJoystick() const { return m_look; }
    const AimAndMeleeButtonState& aimButton() const { return m_aim; }
    bool jumpPressed() const { return m_jumpLatch; }

    void registerButton(const AimAndMeleeButtonDefinition& def);

private:
    void resolveAimAndMelee(float dt);
    void applyDeadzone(JoystickState& j);

    JoystickState m_move;
    JoystickState m_look;
    AimAndMeleeButtonState m_aim;
    std::unordered_map<std::string, AimAndMeleeButtonDefinition> m_buttonDefs;
    std::unordered_map<std::uint32_t, TouchButton> m_pointers;
    bool m_jumpLatch{false};
    float m_holdTimer{0.0f};
};

// ---------------------------------------------------------------------------
// HUD view-model layer. Binary: src/gui/screens/Hud/*, RTTI:
// Gui::HudLayerVM, HudLayerButtonVM, HudLayerIconButtonVM,
// RaceModeHudLayerVM, HudVisibility (src/gui/screens/Hud/HudVisibility.cpp).
// ---------------------------------------------------------------------------
enum class HudElementId : std::uint32_t {
    Health = 1,
    Armour = 2,
    Ammo = 3,
    Money = 4,
    Wanted = 5,
    Speedometer = 6,
    Minimap = 7,
    Crosshair = 8,
    AimButton = 9,
    JumpButton = 10,
};

struct HudLayerButton {
    HudElementId id;
    std::string icon;
    float opacity;
    bool visible;
    HudLayerButton() : id(HudElementId::Health), opacity(1.0f), visible(true) {}
    HudLayerButton(HudElementId id_, const std::string& icon_, float opacity_, bool visible_)
        : id(id_), icon(icon_), opacity(opacity_), visible(visible_) {}
};

class HudModel {
public:
    void addAimButton(const AimAndMeleeButtonDefinition& def);
    void setElementVisible(HudElementId id, bool visible);
    bool isElementVisible(HudElementId id) const;

    const std::vector<HudLayerButton>& buttons() const { return m_buttons; }

private:
    std::unordered_map<HudElementId, bool> m_visibility;
    std::vector<HudLayerButton> m_buttons;
};

class HudVisibility {
public:
    void setHidden(std::uint64_t handle, bool hidden);
    bool hidden(std::uint64_t handle) const;

private:
    std::unordered_map<std::uint64_t, bool> m_hidden;
};

class HudViewModel {
public:
    explicit HudViewModel(HudModel& model, CPad& pad, CTouchInterface& touch)
        : m_model(model), m_pad(pad), m_touch(touch) {}

    void onScreenOpened();
    void update(float dt);
    void onAimButtonProgress(float progress);

private:
    HudModel& m_model;
    CPad& m_pad;
    CTouchInterface& m_touch;
    HudVisibility m_visibility;
    bool m_screenOpened{false};
};

// Jump action glue: touch jump -> PadState.jump -> CGame input -> ped TaskJump.
bool consumeJump(CPad& pad);

} // namespace br::hud
