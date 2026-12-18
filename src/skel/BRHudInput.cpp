#include "BRHudInput.h"

#include <algorithm>
#include <cmath>

namespace br::hud {

// --- CPad ------------------------------------------------------------------
void CPad::beginFixedUpdate() {
    m_inFixedUpdate = true;
}

void CPad::sample(const PadState& state) {
    // In the original this is forbidden during the fixed-update window.
    if (m_inFixedUpdate) return;
    m_pending = state;
    ++m_pending.timestamp;
}

void CPad::endFixedUpdate() {
    m_inFixedUpdate = false;
    m_gameplay = m_pending; // gameplay pad state advances on a physics step
}

// --- TouchInterface --------------------------------------------------------
void CTouchInterface::applyDeadzone(JoystickState& j) {
    const float mag = std::sqrt(j.position.x * j.position.x + j.position.y * j.position.y);
    if (mag <= j.deadzone) {
        j.position = {0.0f, 0.0f};
        j.active = false;
        return;
    }
    j.active = true;
    const float scale = (mag - j.deadzone) / (1.0f - j.deadzone) / mag;
    j.position.x *= scale;
    j.position.y *= scale;
}

void CTouchInterface::onTouchDown(std::uint32_t id, Vec2 p) {
    // Simplified hit-test: left half = move, right half = look,
    // upper-right small zone = jump, lower-right = aim/melee.
    if (p.x < 0.5f) {
        m_pointers[id] = TouchButton::Move;
        m_move.position = {p.x * 2.0f - 1.0f, p.y * 2.0f - 1.0f};
        m_move.active = true;
    } else if (p.y > 0.75f) {
        m_pointers[id] = TouchButton::Jump;
        m_jumpLatch = true;
    } else {
        m_pointers[id] = TouchButton::Aim;
        m_aim.pressed = true;
        m_holdTimer = 0.0f;
    }
}

void CTouchInterface::onTouchMove(std::uint32_t id, Vec2 p) {
    auto it = m_pointers.find(id);
    if (it == m_pointers.end()) return;
    if (it->second == TouchButton::Move) {
        m_move.position = {p.x * 2.0f - 1.0f, p.y * 2.0f - 1.0f};
    } else if (it->second == TouchButton::Look) {
        m_look.position = {p.x * 2.0f - 1.0f, p.y * 2.0f - 1.0f};
    }
}

void CTouchInterface::onTouchUp(std::uint32_t id) {
    auto it = m_pointers.find(id);
    if (it == m_pointers.end()) return;
    if (it->second == TouchButton::Move) {
        m_move.position = {0.0f, 0.0f};
        m_move.active = false;
    } else if (it->second == TouchButton::Aim) {
        m_aim.pressed = false;
        m_aim.progress = 0.0f;
    }
    m_pointers.erase(it);
}

void CTouchInterface::registerButton(const AimAndMeleeButtonDefinition& def) {
    if (m_buttonDefs.count(def.id))
        return; // "Definition for AimMeleeButton with id [...] already exists"
    m_buttonDefs[def.id] = def;
}

void CTouchInterface::resolveAimAndMelee(float dt) {
    if (!m_aim.pressed) return;
    m_holdTimer += dt;
    const auto& defs = m_buttonDefs;
    if (defs.empty()) {
        m_aim.resolved = TouchButton::Aim;
        m_aim.progress = std::min(1.0f, m_holdTimer);
        return;
    }
    const auto& def = defs.begin()->second;
    switch (def.progressMode) {
        case EAimAndMeleeButtonProgressMode::NONE:
            m_aim.progress = 0.0f;
            break;
        case EAimAndMeleeButtonProgressMode::RADIAL:
            m_aim.progress = std::min(1.0f, std::sqrt(
                m_move.position.x * m_move.position.x +
                m_move.position.y * m_move.position.y));
            break;
        case EAimAndMeleeButtonProgressMode::TIMED:
        case EAimAndMeleeButtonProgressMode::HOLD:
            m_aim.progress = def.holdTime > 0.0f
                ? std::min(1.0f, m_holdTimer / def.holdTime) : 1.0f;
            break;
    }
    m_aim.resolved = m_aim.progress >= 0.5f ? TouchButton::Melee : TouchButton::Aim;
}

void CTouchInterface::update(float dt) {
    applyDeadzone(m_move);
    applyDeadzone(m_look);
    resolveAimAndMelee(dt);
}

// --- HUD -------------------------------------------------------------------
void HudModel::addAimButton(const AimAndMeleeButtonDefinition& def) {
    m_buttons.push_back({HudElementId::AimButton, def.id, 1.0f, true});
}

void HudModel::setElementVisible(HudElementId id, bool visible) {
    m_visibility[id] = visible;
}

bool HudModel::isElementVisible(HudElementId id) const {
    auto it = m_visibility.find(id);
    return it == m_visibility.end() ? true : it->second;
}

void HudVisibility::setHidden(std::uint64_t handle, bool hidden) {
    m_hidden[handle] = hidden;
}

bool HudVisibility::hidden(std::uint64_t handle) const {
    auto it = m_hidden.find(handle);
    return it != m_hidden.end() && it->second;
}

void HudViewModel::onScreenOpened() {
    m_screenOpened = true;
}

void HudViewModel::update(float dt) {
    if (!m_screenOpened) return; // "call this method only when screen is opened"
    m_touch.update(dt);

    PadState state;
    state.move = m_touch.moveJoystick().position;
    state.look = m_touch.lookJoystick().position;
    state.aim = m_touch.aimButton().pressed;
    state.melee = m_touch.aimButton().resolved == TouchButton::Melee;
    state.jump = m_touch.jumpPressed();
    m_pad.sample(state);

    onAimButtonProgress(m_touch.aimButton().progress);
}

void HudViewModel::onAimButtonProgress(float progress) {
    // Noesis binds this to the radial progress brush of AimAndMeleeButton.
    m_model.setElementVisible(HudElementId::AimButton, progress > 0.0f);
}

bool consumeJump(CPad& pad) {
    bool jump = pad.gameplayState().jump;
    // consume edge: caller resets latch after starting TaskJump
    return jump;
}

} // namespace br::hud
