#include "common.h"

#include "GraphicsSettings.h"

#include "Frontend.h"
#include "Renderer.h"
#include "Coronas.h"
#include "Shadows.h"
#include "main.h"

#ifdef EXTENDED_PIPELINES
#include "custompipes.h"
#endif
#ifdef EXTENDED_COLOURFILTER
#include "postfx.h"
#endif

int8 CGraphicsSettings::m_nGraphicsMode = CGraphicsSettings::GRAPHICS_MODE_SIMPLE;
int8 CGraphicsSettings::m_aOptions[CGraphicsSettings::GRAPHICS_NUM_OPTIONS] = { 0 };
float CGraphicsSettings::m_aFloatOptions[CGraphicsSettings::GRAPHICS_NUM_OPTIONS] = { 0.0f };

// The presets of the two modes.
//
// The simple mode is the classic look of the game: everything is drawn with
// the plain pipeline, the world is not shiny, the draw distance is short and
// there are no extra effects.
//
// The advanced mode is the custom, more realistic look: the Neo pipeline is
// used, the cars and the roads are shiny, the world reflects the sun, the
// draw distance is long and the post processing adds motion blur and a
// colour filter.

// The options that are not numbers.
static const int8 ms_aSimpleOptions[CGraphicsSettings::GRAPHICS_NUM_OPTIONS] = {
	// ANTIALIASING, DRAW_DISTANCE, SHADOWS, CORONAS, REFLECTIONS,
	// MOTION_BLUR, COLOUR_FILTER, RIM_LIGHT, LIGHTMAPS, ROAD_GLOSS,
	// VEHICLE_PIPELINE, VEHICLE_SHININESS, VEHICLE_SPECULARITY,
	// RIM_LIGHT_MULT, LIGHTMAP_MULT, GLOSS_MULT, FRAME_LIMIT
	0,	// no antialiasing
	0,	// short draw distance
	1,	// shadows on, they are cheap
	0,	// no coronas
	0,	// no reflections
	0,	// no motion blur
	0,	// no colour filter
	0,	// no rim light
	0,	// no lightmaps
	0,	// no road gloss
	0,	// the classic vehicle pipeline
	0,	// vehicle shininess
	0,	// vehicle specularity
	0,	// rim light multiplier
	0,	// lightmap multiplier
	0,	// gloss multiplier
	1,	// the frame limiter is on
};

static const int8 ms_aAdvancedOptions[CGraphicsSettings::GRAPHICS_NUM_OPTIONS] = {
	0,	// no antialiasing, it is not supported on the phone
	2,	// long draw distance
	1,	// shadows on
	1,	// coronas on
	1,	// reflections on
	1,	// motion blur on
	1,	// colour filter on
	1,	// rim light on
	1,	// lightmaps on
	1,	// road gloss on
	1,	// the Neo vehicle pipeline
	0,	// vehicle shininess
	0,	// vehicle specularity
	0,	// rim light multiplier
	0,	// lightmap multiplier
	0,	// gloss multiplier
	0,	// no frame limiter, the advanced mode wants the fps
};

// The numbers of the advanced mode.
//
// The indices of the array are the ones of eGraphicsOption:
//	ANTIALIASING, DRAW_DISTANCE, SHADOWS, CORONAS, REFLECTIONS, MOTION_BLUR,
//	COLOUR_FILTER, RIM_LIGHT, LIGHTMAPS, ROAD_GLOSS, VEHICLE_PIPELINE,
//	VEHICLE_SHININESS, VEHICLE_SPECULARITY, RIM_LIGHT_MULT, LIGHTMAP_MULT,
//	GLOSS_MULT, FRAME_LIMIT
static const float ms_aAdvancedFloats[CGraphicsSettings::GRAPHICS_NUM_OPTIONS] = {
	0.0f,	// antialiasing
	0.0f,	// draw distance
	0.0f,	// shadows
	0.0f,	// coronas
	0.0f,	// reflections
	0.0f,	// motion blur
	0.0f,	// colour filter
	0.0f,	// rim light
	0.0f,	// lightmaps
	0.0f,	// road gloss
	0.0f,	// vehicle pipeline
	0.75f,	// vehicle shininess
	0.5f,	// vehicle specularity
	1.0f,	// rim light multiplier
	1.0f,	// lightmap multiplier
	1.0f,	// gloss multiplier
	0.0f,	// frame limit
};

bool
CGraphicsSettings::IsAdvancedMode(void)
{
	return m_nGraphicsMode == GRAPHICS_MODE_ADVANCED;
}

void
CGraphicsSettings::SetMode(int8 mode)
{
	if(mode != GRAPHICS_MODE_SIMPLE && mode != GRAPHICS_MODE_ADVANCED)
		mode = GRAPHICS_MODE_SIMPLE;

	m_nGraphicsMode = mode;

	const int8 *options = mode == GRAPHICS_MODE_ADVANCED ? ms_aAdvancedOptions : ms_aSimpleOptions;
	for(int i = 0; i < GRAPHICS_NUM_OPTIONS; i++) {
		m_aOptions[i] = options[i];
		m_aFloatOptions[i] = 0.0f;
	}

	if(mode == GRAPHICS_MODE_ADVANCED) {
		for(int i = 0; i < GRAPHICS_NUM_OPTIONS; i++)
			m_aFloatOptions[i] = ms_aAdvancedFloats[i];
	}

	Apply();
}

void
CGraphicsSettings::RestoreDefaults(void)
{
	SetMode(m_nGraphicsMode);
}

void
CGraphicsSettings::Apply(void)
{
	// Draw distance.
	float lod;
	switch(m_aOptions[GRAPHICS_OPT_DRAW_DISTANCE]) {
	case 0: lod = 0.8f; break;
	case 1: lod = 1.2f; break;
	default: lod = 1.8f; break;
	}
	FrontEndMenuManager.m_PrefsLOD = lod;
	CRenderer::ms_lodDistScale = lod;

	// Shadows.
	gbDrawShadows = m_aOptions[GRAPHICS_OPT_SHADOWS] != 0;

	// The frame limiter.
	FrontEndMenuManager.m_PrefsFrameLimiter = m_aOptions[GRAPHICS_OPT_FRAME_LIMIT] != 0;

#ifdef EXTENDED_PIPELINES
	// The vehicle pipeline: the classic one or the Neo one, which is the
	// shiny, more realistic one.
	CustomPipes::VehiclePipeSwitch = m_aOptions[GRAPHICS_OPT_VEHICLE_PIPELINE] != 0 ?
		CustomPipes::VEHICLEPIPE_NEO : CustomPipes::VEHICLEPIPE_MATFX;

	CustomPipes::RimlightEnable = m_aOptions[GRAPHICS_OPT_RIM_LIGHT] != 0;
	CustomPipes::LightmapEnable = m_aOptions[GRAPHICS_OPT_LIGHTMAPS] != 0;
	CustomPipes::GlossEnable = m_aOptions[GRAPHICS_OPT_ROAD_GLOSS] != 0;

	CustomPipes::VehicleShininess = m_aFloatOptions[GRAPHICS_OPT_VEHICLE_SHININESS];
	CustomPipes::VehicleSpecularity = m_aFloatOptions[GRAPHICS_OPT_VEHICLE_SPECULARITY];
	CustomPipes::RimlightMult = m_aFloatOptions[GRAPHICS_OPT_RIM_LIGHT_MULT];
	CustomPipes::LightmapMult = m_aFloatOptions[GRAPHICS_OPT_LIGHTMAP_MULT];
	CustomPipes::GlossMult = m_aFloatOptions[GRAPHICS_OPT_GLOSS_MULT];
#endif

#ifdef EXTENDED_COLOURFILTER
	// The colour filter and the motion blur are part of the post
	// processing. The simple mode turns both of them off.
	if(m_aOptions[GRAPHICS_OPT_COLOUR_FILTER] != 0)
		CPostFX::EffectSwitch = CPostFX::POSTFX_NORMAL;
	else
		CPostFX::EffectSwitch = CPostFX::POSTFX_OFF;

	CPostFX::MotionBlurOn = m_aOptions[GRAPHICS_OPT_MOTION_BLUR] != 0;
#endif

	// The coronas and the reflections of the sun.
	gbRenderCoronas = m_aOptions[GRAPHICS_OPT_CORONAS] != 0;
	gbRenderReflections = m_aOptions[GRAPHICS_OPT_REFLECTIONS] != 0;
}

void
CGraphicsSettings::ApplyOption(int option)
{
	if(option < 0 || option >= GRAPHICS_NUM_OPTIONS)
		return;

	Apply();
}
