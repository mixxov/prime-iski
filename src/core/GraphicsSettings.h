#ifndef __GTA_GRAPHICSSETTINGS_H__
#define __GTA_GRAPHICSSETTINGS_H__

// The graphics settings of the game.
//
// There are two modes:
//  * "Simple"  - the classic look of the game. Everything is drawn with the
//                 plain pipeline, the draw distance is short and no extra
//                 effects are calculated. This is the mode that runs on
//                 weaker devices.
//  * "Advanced" - the custom, more realistic look. The Neo pipeline is
//                 used, the vehicles and the roads are shiny, the world
//                 has reflections, the draw distance is long and the post
//                 processing adds motion blur and a colour filter.
//
// Switching the mode resets every individual option to the value of that
// mode, so the advanced settings are only used when they are really
// wanted.

class CGraphicsSettings
{
public:
	enum eGraphicsMode
	{
		GRAPHICS_MODE_SIMPLE = 0,
		GRAPHICS_MODE_ADVANCED = 1,
	};

	// The individual options. They are only shown in the advanced mode, in
	// the simple mode the values of the mode are used.
	enum eGraphicsOption
	{
		GRAPHICS_OPT_ANTIALIASING = 0,	// off, 2x, 4x
		GRAPHICS_OPT_DRAW_DISTANCE,		// low, medium, high
		GRAPHICS_OPT_SHADOWS,			// off, on
		GRAPHICS_OPT_CORONAS,			// off, on
		GRAPHICS_OPT_REFLECTIONS,		// off, on
		GRAPHICS_OPT_MOTION_BLUR,		// off, on
		GRAPHICS_OPT_COLOUR_FILTER,		// off, on
		GRAPHICS_OPT_RIM_LIGHT,			// off, on
		GRAPHICS_OPT_LIGHTMAPS,			// off, on
		GRAPHICS_OPT_ROAD_GLOSS,		// off, on
		GRAPHICS_OPT_VEHICLE_PIPELINE,	// classic, neo
		GRAPHICS_OPT_VEHICLE_SHININESS,	// 0..1
		GRAPHICS_OPT_VEHICLE_SPECULARITY,// 0..1
		GRAPHICS_OPT_RIM_LIGHT_MULT,	// 0..1
		GRAPHICS_OPT_LIGHTMAP_MULT,		// 0..1
		GRAPHICS_OPT_GLOSS_MULT,		// 0..1
		GRAPHICS_OPT_FRAME_LIMIT,		// off, 30, 60

		// The performance options. They do not change the look of the game
		// much, but they change how much work the phone has to do.
		GRAPHICS_OPT_PED_DENSITY,		// low, medium, high
		GRAPHICS_OPT_CAR_DENSITY,		// low, medium, high
		GRAPHICS_OPT_FAR_CLIP,			// low, medium, high
		GRAPHICS_NUM_OPTIONS
	};

	// The mode the game runs in.
	static int8 m_nGraphicsMode;

	// The individual options. They are kept as int8/float in one array so
	// they can be saved and restored in a single go.
	static int8 m_aOptions[GRAPHICS_NUM_OPTIONS];
	static float m_aFloatOptions[GRAPHICS_NUM_OPTIONS];

	// Applies the settings of the current mode. Has to be called after the
	// settings were read from the ini file and whenever a setting changed.
	static void Apply(void);

	// Applies the presets of the given mode to every option and then
	// applies them.
	static void SetMode(int8 mode);

	// Applies a single option. Called by the menu when an option changed.
	static void ApplyOption(int option);

	// Puts the options of the current mode back to their defaults.
	static void RestoreDefaults(void);

	// True when the individual options should be shown in the menu.
	static bool IsAdvancedMode(void);
};

#endif // __GTA_GRAPHICSSETTINGS_H__
