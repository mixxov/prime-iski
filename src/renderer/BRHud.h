// Black Russia style HUD overlay: heart/shield arc scales, stars, currency.
// All artwork is read at runtime from the mounted BR .btx archives.
#pragma once

class CPlayerPed;

namespace brhud {

void DrawOverlay(CPlayerPed *player, bool visible);

} // namespace brhud
