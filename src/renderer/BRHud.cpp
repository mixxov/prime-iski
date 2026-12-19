#include "BRHud.h"

#include <cstring>

#include "common.h"
#include "PlayerPed.h"
#include "Wanted.h"
#include "Sprite2d.h"
#include "br_texture.h"

namespace brhud {

namespace {

struct TexSlot {
	const char *name;
	RwTexture *tex;
	bool tried;
};

TexSlot g_slots[] = {
	{ "hud2_scale_bg",      nil, false },
	{ "hud2_health_scale",  nil, false },
	{ "hud2_armor_scale",   nil, false },
	{ "hud2_health",        nil, false },
	{ "hud2_armor",         nil, false },
	{ "hud2_star",          nil, false },
	{ "hud2_star_bg",       nil, false },
	{ "hud_ruble",          nil, false },
};

RwTexture *Tex(const char *name)
{
	for (unsigned i = 0; i < sizeof(g_slots) / sizeof(g_slots[0]); i++) {
		if (!strcmp(g_slots[i].name, name)) {
			if (!g_slots[i].tried) {
				g_slots[i].tried = true;
				g_slots[i].tex = br::LoadBtxAsTexture(name);
			}
			return g_slots[i].tex;
		}
	}
	return nil;
}

// v0/v1 let us show only the filled part of the vertical arc scales.
void DrawTex(RwTexture *tex, float x1, float y1, float x2, float y2,
             const CRGBA &col, float v0 = 0.0f, float v1 = 1.0f)
{
	if (!tex) return;
	static CSprite2d sprite;
	sprite.m_pTexture = tex;
	sprite.Draw(CRect(x1, y1, x2, y2), col,
	            0.015f, v0, 1.0f, v0,
	            0.015f, v1, 1.0f, v1);
	sprite.m_pTexture = nil;
}

} // namespace

void DrawOverlay(CPlayerPed *player, bool visible)
{
	if (!visible || !player)
		return;

	// BR btx artwork is RGBA; the HUD font path leaves alpha blending off.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);

	const CRGBA white(255, 255, 255, 255);
	const float barW = SCREEN_SCALE_X(38.0f);
	const float barH = SCREEN_SCALE_Y(104.0f);
	const float barY = SCREEN_SCALE_Y(34.0f);
	const float barX = SCREEN_SCALE_FROM_RIGHT(48.0f);
	const float gap = SCREEN_SCALE_X(8.0f);

	// Only the filled arcs are drawn: hud2_scale_bg has an opaque white plate
	// in this renderer, so painting it would cover the game behind the HUD.
	float hp = player->m_fHealth / 100.0f;
	if (hp < 0.0f) hp = 0.0f;
	if (hp > 1.0f) hp = 1.0f;
	DrawTex(Tex("hud2_health_scale"), barX, barY, barX + barW, barY + barH, white,
	        1.0f - hp, 1.0f);

	const float armorX = barX - barW - gap;
	DrawTex(Tex("hud2_scale_bg"), armorX, barY, armorX + barW, barY + barH, white);
	float ap = player->m_fArmour / 100.0f;
	if (ap < 0.0f) ap = 0.0f;
	if (ap > 1.0f) ap = 1.0f;
	DrawTex(Tex("hud2_armor_scale"), armorX, barY, armorX + barW, barY + barH, white,
	        1.0f - ap, 1.0f);

	// Icons under the corresponding arcs.
	const float icon = SCREEN_SCALE_X(26.0f);
	const float iconY = barY + barH + SCREEN_SCALE_Y(4.0f);
	DrawTex(Tex("hud2_health"), barX + (barW - icon) / 2.0f, iconY,
	        barX + (barW + icon) / 2.0f, iconY + icon, white);
	DrawTex(Tex("hud2_armor"), armorX + (barW - icon) / 2.0f, iconY,
	        armorX + (barW + icon) / 2.0f, iconY + icon, white);

	// Wanted level: BR pink stars (dark star for the unlit slots).
	const int wanted = player->m_pWanted ? player->m_pWanted->GetWantedLevel() : 0;
	const float starSize = SCREEN_SCALE_X(22.0f);
	const float starY = SCREEN_SCALE_Y(84.0f) - starSize / 2.0f;
	for (int i = 0; i < 6; i++) {
		const float sx = SCREEN_SCALE_FROM_RIGHT(110.0f + 23.0f * (float)i) - starSize / 2.0f;
		DrawTex(Tex(i < wanted ? "hud2_star" : "hud2_star_bg"),
		        sx, starY, sx + starSize, starY + starSize, white);
	}

	// Ruble sign next to the money counter.
	const float ruble = SCREEN_SCALE_X(18.0f);
	DrawTex(Tex("hud_ruble"), SCREEN_SCALE_FROM_RIGHT(196.0f),
	        SCREEN_SCALE_Y(40.0f), SCREEN_SCALE_FROM_RIGHT(196.0f) + ruble,
	        SCREEN_SCALE_Y(40.0f) + ruble, white);
}

} // namespace brhud
