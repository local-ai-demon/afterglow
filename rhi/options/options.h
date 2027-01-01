// The settings store: the user-facing switches of the DLL in one table (docs/port/CHANGES.md 3.13; dev notes options_menu.md).
//
// Every read of a name in the table goes through f4opt::Env, a drop-in for GetEnvironmentVariableA:
//   1. a value set through f4opt::Set this session, for LIVE options only (a change made in a menu shows at once);
//   2. the environment variable, exactly as before (tests and launchers depend on it);
//   3. the value loaded at start from f4rhi.ini beside the module (OUR file; never one of the game's);
//   4. the play configuration's value (kPlay below), once f4rhi.dll has called StartDefaults from its DllMain;
//   5. nothing: the caller's built-in default, as when the variable is not set.
// With no f4rhi.ini and before StartDefaults, Env returns what GetEnvironmentVariableA returns. F4RHI_INI=0 makes the
// file ignored (test runs that must not pick up the user's saved choices). Names outside the table go straight to the
// environment.
//
// Release defaults (docs/port/release_defaults.md). A game started with nothing set (the stock launcher, no batch file,
// no f4rhi.ini) runs the play configuration: StartDefaults gives every table option without an environment or file
// value its kPlay value (step 4), and puts the switches of kPlaySwitches, which are read all over the module straight
// from the environment, into the process environment where they are not set. Both lists are the only place the play
// configuration is written down. F4RHI_DEFAULTS=0, or F4RHI_MODE set to anything but native, leaves everything as it
// was before (unset = off): tests and comparison runs. A program that compiles these headers on its own (the offline
// suites) never calls StartDefaults and is not affected.
//
// Header-only (inline functions, one table for the whole module) because the native layer's headers, which several
// test programs compile on their own, read some of these switches too. Only kernel32 is used: safe from DllMain.
#pragma once
#include <initializer_list>
#include <windows.h>
#include "../where.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct F4RhiOptionInfo   // what F4RHI_OptionInfo fills; the caller sets `size` to sizeof(F4RhiOptionInfo) first
{
    unsigned size;
    int type;                  // 0 toggle ("0" / "1"), 1 choice (one of `choices`), 2 slider (a number, min..max in steps)
    int cls;                   // 0 live (applied at once), 1 after a restart
    int source;                // where the value in effect comes from: 0 built-in default, 1 f4rhi.ini, 2 environment, 3 set this session
    int pending;               // 1: changed this session and waiting for a restart
    int envSet;                // 1: the environment variable is set and will win over f4rhi.ini at the next start
    double min, max, step;     // sliders
    const char* name;          // the switch, e.g. "F4RHI_DLSS"; also the key in f4rhi.ini
    const char* label;         // for a menu row
    const char* group;         // for a menu heading
    const char* choices;       // choice values, '|' between them, as written to the file
    const char* choiceLabels;  // the same number of names for display
    const char* builtin;       // what the code does when nothing is set, as a value
    const char* description;
    const char* offered;       // null: a menu offers the option as it is. "": not offered in menus. Otherwise the values a menu offers, '|' between them
};

namespace f4opt {

enum { TOGGLE = 0, CHOICE = 1, SLIDER = 2 };
enum { LIVE = 0, RESTART = 1 };
enum { SRC_DEFAULT = 0, SRC_INI = 1, SRC_ENV = 2, SRC_SESSION = 3 };
enum { VALUE = 32 };

struct Option
{
    const char* name; const char* label; const char* group; int type, cls; double min, max, step;
    const char* choices; const char* choiceLabels; const char* builtin; const char* text;
    char boot[VALUE]; bool hasBoot;         // f4rhi.ini at start; never changed afterwards (start-up reads stay consistent)
    char saved[VALUE]; bool hasSaved;       // what the file holds or will hold
    char session[VALUE]; bool hasSession;   // set this session and applied live
    bool pending;                           // set this session, not applied before a restart
    const char* offer;                      // what menus offer (F4RhiOptionInfo::offered); the store and the environment take every valid value regardless
    const char* play;                       // the play configuration's value where it is not `builtin` (null: the same); in effect after StartDefaults
    const char* forced;                     // held at this value for the session, before everything else (community.h); null: not
};

// The play configuration, part 1: options of the table whose value in play differs from what the code does unasked.
// (F4RHI_DLSS: quality is the documented mode, check D3; a user's own choice, e.g. balanced, lives in f4rhi.ini.)
struct PlayValue { const char* name; const char* value; };
inline const PlayValue* PlayOptions(int* count)
{
    static const PlayValue k[] = {
        { "F4RHI_DLSS", "quality" }, { "F4RHI_DLSS_RR", "1" }, { "F4RHI_HDR", "1" },
        { "F4RHI_SHADOWS", "1" }, { "F4RHI_SOFTSHADOWS", "1" }, { "F4RHI_SUNCASCADES", "95" }, { "F4RHI_CASTERS", "1" }, { "F4RHI_PLAYERSHADOW", "1" }, { "F4RHI_LOWSUN", "12" }, { "F4RHI_CONTACTSHADOWS", "1" },   // (F4RHI_CASTER_RANGE stays at the code's 10000: a longer range is a choice for f4rhi.ini)
        { "F4RHI_GI", "1" }, { "F4RHI_GODRAYS", "1" }, { "F4RHI_GODRAYS_SCALE", "20" }, { "F4RHI_GGX", "1" },   // (F4RHI_RTREFLECT stays at the code's 0: reflections are a choice in the Display menu, Off / On / Lite)
        { "F4RHI_LIGHTSHADOWS", "1" }, { "F4RHI_LIGHTFILL", "2" }, { "F4RHI_LIGHTFILL_SCALE", "0.5" }, { "F4RHI_LIGHTSHADOWS_SHADE", "40" }, { "F4RHI_PLAYER_LIGHT", "0" },
        { "F4RHI_RTREFLECT_WATER", "1" },   // water mirrors the shore, the far land and the sky; nothing where no water is in view
        { "F4RHI_PIPBOYLIGHT_MODE", "1" },   // the player's own light casts shadows; the Display row offers Game's own / Shadows / Flashlight
        { "F4RHI_AIR", "1" }, { "F4RHI_LAMPAIR", "1" }, { "F4RHI_WETGROUND", "1" }, { "F4RHI_RAINBOW", "1" }, { "F4RHI_CLOUDS", "1" }, { "F4RHI_CLOUDSHADOWS", "0.6" }, { "F4RHI_SMOKE", "1" }, { "F4RHI_SKIN", "1" }, { "F4RHI_HAIR", "1" }, { "F4RHI_FIRE", "1" }, { "F4RHI_FIRE_LIGHT", "1" }, { "F4RHI_FG", "2" }, { "F4RHI_LOWLATENCY", "auto" }, { "F4RHI_WAVES", "1" }, { "F4RHI_FOAM", "1" }, { "F4RHI_WATER_COLOUR", "1" }, { "F4RHI_MIRROR_MOTION", "1" }, { "F4RHI_FOG_BRIGHT", "0.6" }, { "F4RHI_FOG_FAR", "0.12" },
        { "F4RHI_SMOOTH", "1" }, { "F4RHI_RELEASEMS", "1" }, { "F4RHI_PLACED", "2" }, { "F4RHI_LOADHOLD", "5" }, { "F4RHI_EXTCACHE", "1" }, { "F4RHI_DOORS", "1" },
        { "F4RHI_LOADSCALE", "1" }, { "F4RHI_PIPBOYSCALE", "1" }, { "F4RHI_POSTSCALE", "1" }, { "F4RHI_FLARESCALE", "1" },
    };
    *count = (int)(sizeof k / sizeof k[0]); return k;
}
// Part 2: switches outside the table (no menu row, no f4rhi.ini line), read with GetEnvironmentVariableA where they are
// used. What the development batch file set at the end of development, less F4RHI_ADAPTER (the adapter is now chosen by
// the module when the variable is not set: f4rhi.cpp, F4RHI_CreateDeviceAndSwapChain).
inline const PlayValue* PlaySwitches(int* count)
{
    static const PlayValue k[] = {
        { "F4RHI_INPUT_LATE", "2" }, { "F4RHI_SAO", "auto" }, { "F4RHI_SAVEPACK", "1" }, { "F4RHI_AUDIOSLEEP", "8" }, { "F4RHI_GAME_LOADPOLL", "5" },   // the game's own machinery (hitch/engine.inl, hitch/game_load.inl)
        { "F4RHI_MODE", "native" },            // the game's Direct3D 11 calls carried out in Direct3D 12 (rhi\native); everything else needs it
        { "F4RHI_DXIL", "1" },                 // the dxc-built shader package f4rhi_shaders.bin beside the executable, where it exists
        { "F4RHI_GODRAYS_PACK", "1" }, { "F4RHI_GODRAYS_WARM", "1" }, { "F4RHI_GODRAYS_DARK", "1" }, { "F4RHI_GODRAYS_STRIDE", "4" },   // sun shafts: packed trace, warm pipeline, no pass without light, one pixel in 16
        { "F4RHI_BLASPOOL", "1" }, { "F4RHI_BLASRATE", "64" }, { "F4RHI_READBATCH", "1" },   // hitches: pooled bottom-level structures, 64 new ones a frame, one read-back wait a frame
        { "F4RHI_FRAMETIME", "0x8bf" },        // bit 0: the game's timer from the performance counter; bits 1-5: cloth, slow motion, movement factors, input and streaming by time, not by frame; bit 7: jumps as high at any frame rate (JumpHook); bits 8-15: 8 ms of sleep after each loading-screen frame. Not a log.
        { "F4RHI_MOVEKEEP", "1" },             // moved rigid objects keep their place in the ray scene
        { "F4RHI_DLSS_RR_HEADROOM", "1" },     // Ray Reconstruction under HDR output keeps highlights up to the display's peak; does nothing without both

        { "F4RHI_DXIL_RT", "1" },              // the water shaders rebuilt with rhi\fwd (traced sun, and the four below): needs a package with them, else nothing changes
        { "F4RHI_WATER", "1" }, { "F4RHI_WATER_GLINT", "0" }, { "F4RHI_WATER_GUIDES", "0" },   // depth colour with the game's own highlight
        { "F4RHI_OPTIONS_INGAME", "1" },       // our rows in the game's Settings > Display
        { "F4RHI_LODCASTERS", "1" }, { "F4RHI_LODCASTERS_TREES", "1" },   // distant stand-in buildings and trees cast sun shadows
        { "F4RHI_SPRINTCAM", "1" }, { "F4RHI_DOORSTEP", "1" }, { "F4RHI_STUCKFIX", "1" },   // two faults of the game above 60 frames a second (camera\bumps.inl, gamefix\stuck.inl)
        { "F4RHI_MENUSCALE", "1" },            // the pause menu fills the screen under a render scale
        { "F4RHI_UMBRA_NOSHADOW", "1" }, { "F4RHI_UMBRA_JOBS", "6" },   // the game's visibility query: none for the shadow view, six tiles
        { "F4RHI_TEX_THREADS", "4" },          // streamed textures unpacked on four helper threads (rhi\hitch\tex_ahead.inl); needs the executable that asks for it
    };
    *count = (int)(sizeof k / sizeof k[0]); return k;
}

// The order of our rows in the game's Settings > Display: what a player notices most comes first, so that it is found quickly.
// Frame rate first (measured at 3840 x 2160; the figures are in docs/port/options_menu.md section 6), then how much the picture
// changes. `under`: the option this one belongs to or needs; such a row stands below it, with nothing between but its like.
// The table's own order (f4rhi.ini, the row ids, the F10 panel) does not depend on this. An offered option that is not named
// here still gets its row, at the end.
struct MenuPlace { const char* name; const char* under; };
inline const MenuPlace* MenuOrder(int* count)
{
    static const MenuPlace k[] = {
        { "F4RHI_DLSS", "" }, { "F4RHI_UPSCALER", "F4RHI_DLSS" }, { "F4RHI_FSR_VERSION", "F4RHI_DLSS" }, { "F4RHI_DLSS_RR", "F4RHI_DLSS" }, { "F4RHI_DLSS_RR_HUE", "F4RHI_DLSS_RR" }, { "F4RHI_DLSS_HDR", "F4RHI_DLSS" },
        { "F4RHI_FG", "" }, { "F4RHI_FGMAKER", "F4RHI_FG" }, { "F4RHI_LOWLATENCY", "" }, { "F4RHI_FPSCAP", "" }, { "F4RHI_SPEEDFIX", "" }, { "F4RHI_COUNTER", "" }, { "F4RHI_EXTCACHE", "" }, { "F4RHI_DOORS", "" }, { "F4RHI_OPTIONS_KEY", "" },
        { "F4RHI_SHADOWS", "" }, { "F4RHI_SOFTSHADOWS", "F4RHI_SHADOWS" }, { "F4RHI_CASTER_RANGE", "F4RHI_SHADOWS" }, { "F4RHI_PLAYERSHADOW", "F4RHI_SHADOWS" }, { "F4RHI_LOWSUN", "F4RHI_SHADOWS" },
        { "F4RHI_GI", "" }, { "F4RHI_GI_SUNSCALE", "F4RHI_GI" }, { "F4RHI_GI_SHADE", "F4RHI_GI" }, { "F4RHI_GI_SKY", "F4RHI_GI" }, { "F4RHI_GLASS_LIGHT", "F4RHI_GI" }, { "F4RHI_GI_INDOORS", "F4RHI_GI" }, { "F4RHI_GI_COLOUR", "F4RHI_GI" }, { "F4RHI_GI_HALF", "F4RHI_GI" },
        { "F4RHI_LIGHTSHADOWS", "" }, { "F4RHI_LIGHTFILL_SCALE", "F4RHI_LIGHTSHADOWS" }, { "F4RHI_PLAYER_LIGHT", "F4RHI_LIGHTSHADOWS" }, { "F4RHI_PIPBOYLIGHT_MODE", "F4RHI_LIGHTSHADOWS" }, { "F4RHI_LIGHTSHADOWS_SHADE", "F4RHI_LIGHTSHADOWS" },
        { "F4RHI_AO", "" },
        { "F4RHI_RAIN", "" }, { "F4RHI_RAIN_TEXTURE", "F4RHI_RAIN" }, { "F4RHI_RAIN_LIGHT", "F4RHI_RAIN" }, { "F4RHI_WETGROUND", "" }, { "F4RHI_RAINBOW", "" }, { "F4RHI_CLOUDS", "" }, { "F4RHI_CLOUDSHADOWS", "F4RHI_CLOUDS" }, { "F4RHI_SMOKE", "" }, { "F4RHI_FIRE", "" }, { "F4RHI_FIRE_LIGHT", "" }, { "F4RHI_GODRAYS", "" }, { "F4RHI_GODRAYS_SCALE", "F4RHI_GODRAYS" }, { "F4RHI_FOG_STYLE", "F4RHI_GODRAYS" }, { "F4RHI_AIR", "F4RHI_GODRAYS" }, { "F4RHI_AIR_WARM", "F4RHI_AIR" }, { "F4RHI_LAMPAIR", "" }, { "F4RHI_LAMPAIR_RAYS", "F4RHI_LAMPAIR" },
        { "F4RHI_FOV_FIRST", "" }, { "F4RHI_FOV_THIRD", "" }, { "F4RHI_FOV_HANDS", "" },
        { "F4RHI_SKIN", "" }, { "F4RHI_HAIR", "" }, { "F4RHI_CHARLIGHT", "" }, { "F4RHI_GGX", "" }, { "F4RHI_METAL", "" }, { "F4RHI_RTREFLECT", "" }, { "F4RHI_RTREFLECT_RAYS", "F4RHI_RTREFLECT" }, { "F4RHI_RTREFLECT_WATER", "" }, { "F4RHI_WAVES", "F4RHI_RTREFLECT_WATER" }, { "F4RHI_FOAM", "F4RHI_RTREFLECT_WATER" }, { "F4RHI_WATER_COLOUR", "F4RHI_RTREFLECT_WATER" }, { "F4RHI_MIRROR_MOTION", "" }, { "F4RHI_FOG_FAR", "" }, { "F4RHI_FOG_BRIGHT", "" }, { "F4RHI_GRASS_FAR", "" }, { "F4RHI_FARLAND", "" }, { "F4RHI_CONTACTSHADOWS", "" },
        { "F4RHI_PICTURE_BRIGHT", "" }, { "F4RHI_PICTURE_CONTRAST", "" }, { "F4RHI_PICTURE_COLOUR", "" }, { "F4RHI_FAR_COLOUR", "" }, { "F4RHI_HDR", "" }, { "F4RHI_HDR_PAPERWHITE", "F4RHI_HDR" }, { "F4RHI_HDR_PEAK", "F4RHI_HDR" }, { "F4RHI_HDR_COLOUR", "F4RHI_HDR" },
        { "F4RHI_PATHTRACE", "" }, { "F4RHI_PT_MATERIALS", "F4RHI_PATHTRACE" }, { "F4RHI_PT_GLOWAIM", "F4RHI_PATHTRACE" }, { "F4RHI_PT_NEON", "F4RHI_PT_GLOWAIM" }, { "F4RHI_PT_RES", "F4RHI_PATHTRACE" }, { "F4RHI_PT_PATHS", "F4RHI_PATHTRACE" }, { "F4RHI_PT_BOUNCES", "F4RHI_PATHTRACE" }, { "F4RHI_PT_LAMPS", "F4RHI_PATHTRACE" }, { "F4RHI_PT_ROULETTE", "F4RHI_PATHTRACE" }, { "F4RHI_PT_TAIL", "F4RHI_PATHTRACE" }, { "F4RHI_PT_SUN", "F4RHI_PATHTRACE" }, { "F4RHI_PT_SKY", "F4RHI_PATHTRACE" }, { "F4RHI_PT_LAMP", "F4RHI_PATHTRACE" }, { "F4RHI_PT_GLOW", "F4RHI_PATHTRACE" }, { "F4RHI_PT_ROOM", "F4RHI_PATHTRACE" }, { "F4RHI_PT_COLOUR", "F4RHI_PATHTRACE" }, { "F4RHI_PT_SUNRAYS", "F4RHI_PATHTRACE" }, { "F4RHI_PT_SUNSIZE", "F4RHI_PATHTRACE" }, { "F4RHI_PT_LAMPSIZE", "F4RHI_PATHTRACE" }, { "F4RHI_PT_REUSE", "F4RHI_PATHTRACE" }, { "F4RHI_PT_HISTORY", "F4RHI_PATHTRACE" }, { "F4RHI_PT_NEIGHBOURS", "F4RHI_PATHTRACE" }, { "F4RHI_PT_DENOISE", "F4RHI_PATHTRACE" }, { "F4RHI_PT_FILTER", "F4RHI_PATHTRACE" }, { "F4RHI_PT_SMOOTH", "F4RHI_PATHTRACE" }, { "F4RHI_PT_FIREFLY", "F4RHI_PATHTRACE" }, { "F4RHI_PT_STILL", "F4RHI_PATHTRACE" }, { "F4RHI_PT_REFLECT", "F4RHI_PATHTRACE" }, { "F4RHI_PT_REFLECT_BOUNCES", "F4RHI_PATHTRACE" }, { "F4RHI_PT_REFLECT_GLOSS", "F4RHI_PATHTRACE" }, { "F4RHI_PT_VIEW", "F4RHI_PATHTRACE" },
        { "F4RHI_MOCHI", "" }, { "F4RHI_MOCHI_FULL", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_SCALE", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_STRENGTH", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_NETWORK", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_NEUTRAL", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_STYLE", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_PASSES", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_FAST", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_STRUCTURE", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_TONE", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_DETAIL", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_COLOUR", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_LIMIT", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_HISTORY", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_ENLARGE", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_MASK", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_SKINSHAPE", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_SKIN", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_SKIN_DETAIL", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_SKIN_COLOUR", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_WORLD_DETAIL", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_WORLD_COLOUR", "F4RHI_MOCHI" }, { "F4RHI_MOCHI_VIEW", "F4RHI_MOCHI" },
        { "F4RHI_PIPBOYSCALE", "" }, { "F4RHI_POSTSCALE", "" }, { "F4RHI_FLARESCALE", "" }, { "F4RHI_LOADSCALE", "" },   // repairs under a render scale: on in play, seldom touched
    };
    *count = (int)(sizeof k / sizeof k[0]); return k;
}

#define F4OPT(name, label, group, type, cls, lo, hi, step, choices, labels, builtin, text) { name, label, group, type, cls, lo, hi, step, choices, labels, builtin, text, "", false, "", false, "", false, false }
struct Table
{
    enum { MAX = 176 }; Option o[MAX]; int count; SRWLOCK lock; char path[MAX_PATH]; bool fileRead; bool dirty = false; bool defaults = false; bool seeded[32] = {}; char extra[2048];   // defaults: StartDefaults ran (the play values are in effect); seeded: which of PlaySwitches it put into the environment   // dirty: a change waits for Flush   // extra: lines of the file that are not ours to interpret, kept on save
    Table() : o{
        F4OPT("F4RHI_DLSS", "Upscaling", "Upscaling", CHOICE, RESTART, 0, 0, 0, "0|quality|balanced|performance|dlaa", "Off|Quality|Balanced|Performance|Native (DLAA / FSR / XeSS native)", "0", "DLSS, FSR or XeSS (see Upscaler) in place of the game's anti-aliasing, and the resolution the world is rendered at."),
        F4OPT("F4RHI_UPSCALER", "Upscaler", "Upscaling", CHOICE, RESTART, 0, 0, 0, "auto|dlss|fsr|xess", "Auto|DLSS|FSR|XeSS-SR", "auto", "Auto: NVIDIA DLSS where the card has it, Intel XeSS on Intel cards, else AMD FSR. FSR and XeSS run on cards of every maker."),
        F4OPT("F4RHI_FSR_VERSION", "FSR version", "Upscaling", CHOICE, RESTART, 0, 0, 0, "auto|3.1", "Newest|FSR 3.1", "auto", "For Radeon cards that run FSR 4. FSR 3.1 takes less time each frame, FSR 4 has the cleaner picture. Other cards use FSR 3.1 either way."),
        F4OPT("F4RHI_DLSS_RR", "Ray Reconstruction", "Upscaling", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "DLSS Ray Reconstruction denoises the ray-traced light in place of our own denoisers. Needs DLSS."),
        F4OPT("F4RHI_DLSS_RR_HUE", "True colours in shade (%)", "Upscaling", SLIDER, LIVE, 0, 100, 5, "", "", "60", "How closely light bounced into the shade keeps the colour of the surface it falls on. Lower is more vivid: yellows turn orange and reds go deep. Needs Ray Reconstruction."),
        F4OPT("F4RHI_DLSS_HDR", "Upscale before effects", "Upscaling", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "The upscaler works on the scene's own light, before bloom, tone map and depth of field. A steadier picture, smoother skies and true black in dark rooms, which look darker for it. Needs DLSS."),
        F4OPT("F4RHI_HDR", "HDR output", "Display", CHOICE, RESTART, 0, 0, 0, "0|1|scrgb", "Off|HDR10|scRGB", "0", "The picture in HDR while HDR is on in Windows for this display. Off: the normal picture, HDR in Windows or not. With HDR off in Windows this row changes nothing."),
        F4OPT("F4RHI_HDR_PAPERWHITE", "HDR brightness of white (nits)", "Display", SLIDER, LIVE, 80, 500, 10, "", "", "200", "How bright white in the picture and in the menus is under HDR. Higher: the whole picture is brighter. Lamps, fire and the sun go beyond it."),
        F4OPT("F4RHI_HDR_PEAK", "HDR peak (nits, 0 = as the display reports)", "Display", SLIDER, LIVE, 0, 10000, 50, "", "", "0", "Brightest value sent to the display under HDR."),
        F4OPT("F4RHI_PICTURE_BRIGHT", "Picture brightness", "Display", SLIDER, LIVE, -50, 50, 5, "", "", "0", "Of the finished picture, without menus and the interface. Black stays black."),
        F4OPT("F4RHI_PICTURE_CONTRAST", "Picture contrast", "Display", SLIDER, LIVE, -50, 100, 5, "", "", "0", "Raise it if the picture looks washed out: darker shade, brighter light."),
        F4OPT("F4RHI_PICTURE_COLOUR", "Picture saturation (%)", "Display", SLIDER, LIVE, 0, 200, 5, "", "", "100", "How strong the colours of the finished picture are."),
        F4OPT("F4RHI_HDR_COLOUR", "HDR colour match (%)", "Display", SLIDER, LIVE, 0, 100, 5, "", "", "100", "How far bright colours under HDR keep the hue and strength they have without it. At 0 bright yellows lean to orange and bright reds are deeper."),
        F4OPT("F4RHI_FAR_COLOUR", "Distant colour strength", "Display", SLIDER, LIVE, 0.5, 1.5, 0.05, "", "", "1", "Colour of sunlit surfaces far away (100 m and more). 1 is the game's own. Needs GGX lighting."),
        F4OPT("F4RHI_METAL", "Metal surfaces", "Display", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "Bare metal reflects like metal: stronger, in its own colour, with less of a flat body colour. Armor, weapons and things from mods shine as much as their author made them. Off: no metal is changed. Needs Afterglow's highlights."),
        F4OPT("F4RHI_SKIN", "Realistic skin", "Display", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Light spreads under the skin: soft, reddish edges of shadows on faces, and ears and fingers that glow with the light behind them (with ray-traced shadows). Needs GGX lighting."),
        F4OPT("F4RHI_HAIR", "Realistic hair", "Display", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Hair shines as strands do: a white and a coloured highlight across it, and a glow with the light behind it. Needs GGX lighting."),
        F4OPT("F4RHI_CHARLIGHT", "Character light", "Materials", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "The soft light without a source that the game puts on people and creatures so that they stand out. Off: they are lit by what is around them alone, darker in dark places."),
        F4OPT("F4RHI_SHADOWS", "Ray-traced sun shadows", "Ray tracing", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "The sun's shadows traced with rays, in place of the game's shadow maps: right at every distance."),
        F4OPT("F4RHI_SOFTSHADOWS", "Soft sun shadows", "Ray tracing", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "Sun shadows that grow softer with the distance from what casts them."),
        F4OPT("F4RHI_SUNCASCADES", "Sun cascade plan (advanced)", "Ray tracing", SLIDER, RESTART, 0, 95, 1, "", "", "0", "Which of the game's own sun shadow work is left out under ray-traced sun shadows (a bit mask; 95 in the play configuration)."),
        F4OPT("F4RHI_GI", "Indirect light", "Ray tracing", CHOICE, RESTART, 0, 0, 0, "0|1|restir", "Off|On|ReSTIR", "0", "Light that bounces off sunlit ground, walls and lamps' surroundings into the shade, traced with rays. ReSTIR keeps good rays and shares them: calmer light. With DLSS Ray Reconstruction it is the same as On."),
        F4OPT("F4RHI_GI_HALF", "Half the bounced rays", "Ray tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Bounced light sends half as many rays each frame and fills the gaps from their neighbours. Faster, with slightly less exact light in the shade. Not used with path tracing, ReSTIR or Ray Reconstruction."),
        F4OPT("F4RHI_GI_INDOORS", "Indoor light bounces", "Ray tracing", CHOICE, LIVE, 0, 0, 0, "0|1|2", "One|Many|Many, brighter", "0", "Inside buildings light bounces on from surface to surface. Needs indirect light."),
        F4OPT("F4RHI_GI_SUNSCALE", "Bounced light strength", "Ray tracing", SLIDER, LIVE, 0, 4, 0.1, "", "", "1", "How much sunlight comes back from sunlit walls and ground into the shade outdoors. 1 is the measured amount. Needs indirect light."),
        F4OPT("F4RHI_GI_SHADE", "Shade brightness", "Ray tracing", SLIDER, LIVE, 0, 1, 0.05, "", "", "0", "Outdoors, with ray-traced indirect light: how much of the game's own sky light is added in the shade. 0 is the traced light alone."),
        F4OPT("F4RHI_GI_SKY", "Sky light", "Ray tracing", SLIDER, LIVE, 1, 3, 0.25, "", "", "2", "How much light a clear sky sends into the shade. 1 is the game's own amount; an overcast sky and the night are left as they are. Needs indirect light."),
        F4OPT("F4RHI_GLASS_LIGHT", "Ray-traced light on glass", "Ray tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "Glass outdoors is lit by the light that reaches it. Off: every pane is as bright as under an open sky, also in a dark alley. Needs indirect light."),
        F4OPT("F4RHI_GI_COLOUR", "Bounced light colour (%)", "Ray tracing", SLIDER, LIVE, 0, 100, 5, "", "", "100", "Colour of light bounced into the shade. High: true to life, walls look redder and more orange. Low: the hues of the original game, just as bright."),
        F4OPT("F4RHI_AO", "Ambient occlusion (ray-traced)", "Ray tracing", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "Darker corners and creases, traced with short rays. Hard to see while Indirect light is on."),
        F4OPT("F4RHI_CONTACTSHADOWS", "Contact shadows", "Ray tracing", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "Small shadows where things touch each other, for the sun and the lamps."),
        F4OPT("F4RHI_GODRAYS", "God rays", "Ray tracing", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "Shafts of sunlight between buildings and trees, traced with rays."),
        F4OPT("F4RHI_GODRAYS_SCALE", "God ray strength", "Ray tracing", SLIDER, LIVE, 0, 100, 1, "", "", "1", "How bright the shafts of sunlight are."),
        F4OPT("F4RHI_LIGHTSHADOWS", "Lamp shadows", "Ray tracing", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "Ray-traced shadows for lamps and other local lights."),
        F4OPT("F4RHI_LIGHTSHADOWS_SHADE", "Fitting-shadow distance", "Ray tracing", SLIDER, LIVE, 0, 252, 4, "", "", "64", "How far a lamp's own housing may shadow its light. Seen on lamps you come to after the change."),
        F4OPT("F4RHI_PLAYER_LIGHT", "RT Light Level", "Ray tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "The light level the game works with for you, for example when it decides how well enemies see you. On: measured with rays, from the light that reaches you in the picture. Off: the game's own count, which misses some lamps and takes others through walls. Needs ray-traced indirect light and lamp shadows."),
        F4OPT("F4RHI_LIGHTFILL", "Fill lights", "Ray tracing", CHOICE, RESTART, 0, 0, 0, "0|1|2|3|4", "As any light|Lit, not shadowed|Dimmed|Removed|Shadowed softly", "3", "What happens to the game's invisible fill lights under lamp shadows."),
        F4OPT("F4RHI_LIGHTFILL_SCALE", "Fill-light level", "Ray tracing", SLIDER, LIVE, 0, 4, 0.05, "", "", "0.25", "Brightness of the game's invisible helper lights, which light rooms without a lamp to be seen. Lower is darker and truer."),
        F4OPT("F4RHI_RTTRANSMIT", "Light through thin surfaces", "Ray tracing", CHOICE, RESTART, 0, 0, 0, "0|1|2", "Off|Foliage|Foliage and sheets", "0", "Leaves and thin sheets let part of the light through."),
        F4OPT("F4RHI_RTREFLECT", "Reflections", "Ray tracing", CHOICE, RESTART, 0, 0, 0, "0|1|lite|metal", "Off|On|Lite|Metal", "0", "Ray-traced reflections. Lite: shiny cube-mapped surfaces only, one ray for 4 x 4 pixels, short rays. Metal: metal alone, whole parts of it, cleaned up by Ray Reconstruction (needs Metal surfaces)."),
        F4OPT("F4RHI_RTREFLECT_RAYS", "Reflection rays", "Ray tracing", CHOICE, LIVE, 0, 0, 0, "1|2|4", "Every pixel|1 in 2|1 in 4", "1", "How many of the shiny pixels get a reflection ray each frame. Every pixel is clean; fewer rays are faster and leave fine grain on bright metal. Needs Reflections (On or Metal) and Ray Reconstruction."),
        F4OPT("F4RHI_RTREFLECT_WATER", "Better water", "Ray tracing", CHOICE, RESTART, 0, 0, 0, "0|1", "Off|On", "0", "Ray-traced: water mirrors the shore, bridges, trees, the land behind and the sky. Waves, foam and depth colour need it. Works with every choice of Reflections."),
        F4OPT("F4RHI_GGX", "Highlights", "Ray tracing", CHOICE, RESTART, 0, 0, 0, "0|1|2", "The game's|Afterglow's|Comparison (numpad + steps through the sets)", "0", "How light shines on metal and every other surface. The game's: all metal and every shine exactly as the game and your mods draw them; Metal surfaces, skin and hair are then off too."),
        F4OPT("F4RHI_CASTERS", "Shadow caster feed", "Ray tracing", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "Objects outside the view still cast ray-traced shadows."),
        F4OPT("F4RHI_CASTER_RANGE", "Caster range (units)", "Ray tracing", SLIDER, LIVE, 1000, 40000, 500, "", "", "10000", "How far away things outside the picture still cast shadows into it. 70 units are about a metre."),
        F4OPT("F4RHI_PLAYERSHADOW", "Your own shadow", "Ray tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "In first person your body casts a shadow that walks, runs and aims with you."),
        F4OPT("F4RHI_LOWSUN", "Long shadows", "Ray tracing", CHOICE, LIVE, 0, 0, 0, "0|12|8", "Off|Long|Longest", "0", "Lets the sun and the moon stand low in the morning, the evening and at night, so that people, trees and buildings cast long shadows. The game itself never lets its light sink below 30 degrees."),
        F4OPT("F4RHI_PIPBOYLIGHT_MODE", "Pip-Boy light", "Ray tracing", CHOICE, LIVE, 0, 0, 0, "0|1|2", "Game's own|Shadows|Flashlight", "0", "The Pip-Boy light (and a helmet's lamp) casts ray-traced shadows, or shines ahead as a flashlight. Needs lamp shadows."),
        F4OPT("F4RHI_FG", "Frame generation", "Upscaling", CHOICE, LIVE, 0, 0, 0, "0|2|3|4|auto", "Off|2x|3x|4x|Automatic", "0", "Made-up pictures between the rendered ones: smoother motion, a little more input delay. NVIDIA DLSS on RTX 40 and newer, Intel XeSS on Intel cards, AMD FSR on every other card. Best with low latency on. On displays of 90 to 130 Hz 2x is used while the game alone reaches less than some 85 % of the display's rate; it then renders half as many real frames as the display shows. On 60 and 75 Hz only when the game is slower than half of that."),
        F4OPT("F4RHI_FGMAKER", "Frame generation by", "Upscaling", CHOICE, RESTART, 0, 0, 0, "auto|dlss|fsr|xess", "Auto|NVIDIA DLSS|AMD FSR|Intel XeSS-FG", "auto", "Auto: NVIDIA DLSS on RTX 40 and newer, Intel XeSS on Intel cards, else AMD FSR. FSR and XeSS run on cards of every maker. XeSS brings Intel's own low latency with it, in the place of the card's."),
        F4OPT("F4RHI_LOWLATENCY", "Low latency", "Latency", CHOICE, LIVE, 0, 0, 0, "0|auto|1|2", "Off|On|Own method|AMD Anti-Lag 2", "0", "Less delay between mouse and picture: AMD Anti-Lag 2, NVIDIA Reflex or Intel XeLL, whichever the card has."),
        F4OPT("F4RHI_REFLEX", "Reflex", "Latency", CHOICE, RESTART, 0, 0, 0, "0|1|2", "Off|On|On + boost", "0", "NVIDIA Reflex low latency."),
        F4OPT("F4RHI_REFLEXFPS", "Reflex frame cap (0 = none)", "Latency", SLIDER, RESTART, 0, 1000, 1, "", "", "", "Frames a second held by Reflex. Not set: just under the display's refresh rate with frame generation on, otherwise no limit."),
        F4OPT("F4RHI_SPEEDFIX", "Game speed fix", "Latency", CHOICE, RESTART, 0, 0, 0, "auto|1|0", "Auto|On|Off", "auto", "Keeps the game's speed, physics and jumps right at high frame rates. Auto: on, but off by itself when the mod High FPS Physics Fix is installed, which does the same job. Choose Off only if you have that mod: without either, speed and physics go wrong at high frame rates."),
        F4OPT("F4RHI_FPSCAP", "Frame cap (0 = none)", "Latency", SLIDER, LIVE, 0, 1000, 1, "", "", "0", "The most frames a second the game may draw."),
        F4OPT("F4RHI_SMOOTH", "Smooth streaming", "Smoothness", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "Scene and acceleration-structure work off the main thread or inside a time budget."),
        F4OPT("F4RHI_RELEASEMS", "Release budget (ms a frame)", "Smoothness", SLIDER, RESTART, 0, 20, 0.5, "", "", "0", "Freed resources are released a little each frame."),
        F4OPT("F4RHI_PLACED", "Pooled video memory", "Smoothness", CHOICE, RESTART, 0, 0, 0, "0|1|2", "Off|First form|Pool", "0", "Textures and buffers placed in shared heaps."),
        F4OPT("F4RHI_LOADHOLD", "Hold after loading (seconds)", "Smoothness", SLIDER, RESTART, 0, 30, 1, "", "", "0", "The loading screen stays until the scene's work has caught up, at most this long."),
        F4OPT("F4RHI_EXTCACHE", "Keep the outdoors in memory", "Smoothness", TOGGLE, RESTART, 0, 1, 1, "", "", "0", "While you are in a building the world outside stays in memory, so leaving takes a fraction of the loading time. Left out by itself when memory is short."),
        F4OPT("F4RHI_DOORS", "Time at doors", "Smoothness", CHOICE, LIVE, 0, 0, 0, "0|1|2", "As the game|Short|No loading picture", "0", "After a door the game stays black for 1.5 seconds and fades in for another. Short: 0.3 and 0.5, as Afterglow has already waited until the place is complete. No loading picture: besides, it is left out where the other side is still in memory. Mods that wait for the loading screen do not see those trips."),
        F4OPT("F4RHI_MIRROR_MOTION", "Steady reflections", "Water and fog", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Upscaling and frame generation follow what water and mirrors show, not the surface under it: reflections stay sharp while you move."),
        F4OPT("F4RHI_WAVES", "Water waves", "Water and fog", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Rolling waves on lakes, rivers and the sea; lower in the shallows and indoors. Needs Better water."),
        F4OPT("F4RHI_FOAM", "Water foam", "Water and fog", SLIDER, LIVE, 0, 2, 0.1, "", "", "0", "Foam that runs up the shore and gathers around posts, rocks and wrecks. 0 is off. Needs Better water."),
        F4OPT("F4RHI_WATER_COLOUR", "Water depth", "Water and fog", SLIDER, LIVE, 0, 2, 0.1, "", "", "0", "How murky water is: its own colour grows and the bed fades the deeper it gets. 0 is the game's own. Needs Better water."),
        F4OPT("F4RHI_FOG_BRIGHT", "Fog brightness", "Water and fog", SLIDER, LIVE, 0.3, 1, 0.05, "", "", "1", "Brightness of the outdoor distance fog. 1 is the game's own."),
        F4OPT("F4RHI_FOG_FAR", "Fog amount", "Water and fog", SLIDER, LIVE, 0.04, 1, 0.04, "", "", "1", "How thick the outdoor distance fog is. 1 is the game's own."),
        F4OPT("F4RHI_GRASS_FAR", "Grass distance", "Water and fog", CHOICE, LIVE, 0, 0, 0, "0|3|4", "Game's own|Far|Farthest", "0", "Grass beyond the cells the game has loaded. Needs f4rhi_grass.bin beside the game; loads nothing else there."),
        F4OPT("F4RHI_FARLAND", "Distant land", "Water and fog", CHOICE, LIVE, 0, 0, 0, "0|1|2", "Game's own|Far|Farthest", "0", "How far away buildings, roads, trees and hills are drawn, and how detailed they are there. Far reaches at least as far as the game's Ultra setting: Boston's skyline shows from the north. Farthest adds more trees and detail. Loads no more cells (uGridsToLoad), so it does nothing to saves."),
        F4OPT("F4RHI_FOG_STYLE", "Fog and sunbeams", "Water and fog", CHOICE, LIVE, 0, 0, 0, "0|1", "Soft beams|Clear air", "0", "Soft beams: sunbeams in a thin ground fog, as the rows Ground fog, Fog amount and Sunbeam colour set them. Clear air: the look of version 1.0, no ground fog; those three rows then rest."),
        F4OPT("F4RHI_RAIN", "Realistic rain", "Water and fog", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Raindrops are clear and bend the picture behind them. Near lamps they catch the light, in the dark they are faint."),
        F4OPT("F4RHI_RAIN_TEXTURE", "Alternate texture", "Water and fog", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Finer raindrops in place of the ones from the game or a weather mod. Needs Realistic rain."),
        F4OPT("F4RHI_RAIN_LIGHT", "Light on raindrops", "Water and fog", SLIDER, LIVE, 0, 3, 0.25, "", "", "0.5", "How brightly raindrops shine where a lamp or the sky lights them. 0: they only bend the picture. Needs Realistic rain."),
        F4OPT("F4RHI_WETGROUND", "Wet streets", "Water and fog", CHOICE, LIVE, 0, 0, 0, "0|0.7|1|1.4", "Off|Subtle|On|Strong", "0", "Rain soaks streets and ground. Puddles grow while it rains, ripple under the drops, mirror sky, buildings, lights and people, and dry up within five minutes after it. Walls, roofs and people get wet only where the rain reaches them; under a roof everything stays dry."),
        F4OPT("F4RHI_RAINBOW", "Rainbows", "Water and fog", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "A rainbow opposite the sun when it comes out after rain."),
        F4OPT("F4RHI_CLOUDS", "Volumetric clouds", "Water and fog", CHOICE, LIVE, 0, 0, 0, "0|1|2", "Game's own|On|Fine", "0", "Three layers of clouds with depth, lit by the sun or the moon, that form, drift with the wind and close with the weather. Fine: sharper, for strong cards."),
        F4OPT("F4RHI_CLOUDSHADOWS", "Cloud shadows", "Water and fog", SLIDER, LIVE, 0, 1, 0.1, "", "", "0", "How dark the shadows are that the clouds draw over the land. 0 is off. Needs Volumetric clouds and ray-traced sun shadows."),
        F4OPT("F4RHI_SMOKE", "Volumetric smoke", "Water and fog", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Smoke and steam as a volume with ray-traced sunlight and firelight in it, instead of flat pictures. Needs ray-traced indirect light."),
        F4OPT("F4RHI_FIRE", "Hot flames", "Water and fog", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Flames coloured by their heat, from dark red to pale yellow, instead of flat orange pictures laid over each other."),
        F4OPT("F4RHI_FIRE_LIGHT", "Firelight", "Water and fog", SLIDER, LIVE, 0, 2, 0.1, "", "", "0", "Fires without a lamp of their own light their surroundings, with ray-traced shadows. 0 is off."),
        F4OPT("F4RHI_AIR", "Ground fog", "Water and fog", SLIDER, LIVE, 0, 3, 0.25, "", "", "0", "Fog that lies near the ground in drifting banks, lit by the sun and moon where they reach it. It comes and goes: next to none on a clear day, most at dawn, after rain and in foggy weather. 0 is off. Needs God rays."),
        F4OPT("F4RHI_AIR_WARM", "Sunbeam colour", "Water and fog", CHOICE, LIVE, 0, 0, 0, "0|0.5|1", "White|Half amber|Amber", "0", "Colour of the sunbeams in the ground fog when you look toward the sun. Amber is close to the original game's; just as bright. Needs Ground fog."),
        F4OPT("F4RHI_LAMPAIR", "Light in the air", "Water and fog", SLIDER, LIVE, 0, 2, 0.1, "", "", "0", "Lamps light the dust and fog around them, with ray-traced shadows, and rooms have a thin haze. 0 is off."),
        F4OPT("F4RHI_LAMPAIR_RAYS", "Lamp glow quality", "Water and fog", CHOICE, LIVE, 0, 0, 0, "1|2|4", "1 ray|2 rays|4 rays", "2", "How many shadow rays look for the lamps' glow each frame. More rays flicker less at fences and on dark walls. In our test in Diamond City at night, flicker fell by 14% with 1 ray, 24% with 2 and 30% with 4, compared with version 0.8.0."),
        F4OPT("F4RHI_CLASSIC", "Classic view", "Camera", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "The game seen from above, as in the first two Fallouts: hold the middle mouse button to turn the view, the wheel goes nearer and further. What hides the player is cut away. Needs the shader package made for it."),
        F4OPT("F4RHI_CLASSIC_SELF", "Yellow outline on your character", "Gameplay", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "Classic view: a yellow line round your character, also through whatever stands in front."),
        F4OPT("F4RHI_CLASSIC_WASD", "Walking keys move the camera", "Gameplay", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Classic view: W, A, S and D move the view over the ground instead of your character, who walks by clicks. The view stays where you put it; Home brings it back to him."),
        F4OPT("F4RHI_CLASSIC_CLEANSTEP", "Clean steps", "Gameplay", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "Classic view: your character turns at once, runs at full speed from the first step, keeps to the line and stops exactly on the hexagon, as in the old games. Off: he speeds up, runs in curves and glides to a stop, as Fallout 4 does it."),
        F4OPT("F4RHI_CLASSIC_SECTIONS", "Buildings in the way", "Gameplay", CHOICE, LIVE, 0, 0, 0, "6|4|3", "Whole objects|Whole pieces|Soft oval", "6", "Classic view, outdoors: what fades when something hides your character. Whole objects: every thing in the way, whole, with what hangs on it. Whole pieces: every part of a building in the way, cut at a height. Soft oval: only an oval round your character."),
        F4OPT("F4RHI_CLASSIC_PIPLIGHT", "Pip-Boy light indoors", "Gameplay", CHOICE, LIVE, 0, 0, 0, "2|1|0", "Beam|All round|Off", "2", "Classic view: your Pip-Boy lights up by itself in every interior and inside buildings outdoors, and goes out when you leave. A beam to where you look, or all round. Enemies do not see you better by it. Switching the game's own Pip-Boy light on and off again turns it off until you next come in."),
        F4OPT("F4RHI_CLASSIC_BOUNCES", "Light bounces in buildings", "Gameplay", CHOICE, LIVE, 0, 0, 0, "0|1|2", "One|Many|Many, brighter", "0", "Classic view, outdoors: light that falls into a building through windows, doors and holes, and that of its lamps, goes on from wall to wall. Needs indirect light."),
        F4OPT("F4RHI_FOV_FIRST", "First-person FOV (70 to 130)", "Camera", SLIDER, LIVE, 70, 130, 1, "", "", "", "Field of view of the world in first person, in degrees. Not set: the game's own (fDefault1stPersonFOV)."),
        F4OPT("F4RHI_FOV_HANDS", "Hands and weapon FOV (70 to 130)", "Camera", SLIDER, LIVE, 70, 130, 1, "", "", "", "Field of view the hands and the weapon are drawn with. Larger makes them smaller. Not set: what the save holds."),
        F4OPT("F4RHI_FOV_THIRD", "Third-person FOV (70 to 130)", "Camera", SLIDER, LIVE, 70, 130, 1, "", "", "", "The view in third person, in degrees. Not set: the game's own (fDefaultWorldFOV)."),
        F4OPT("F4RHI_LOADSCALE", "Loading screens at full size", "Screens", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Loading screens fill the whole screen while DLSS is on."),
        F4OPT("F4RHI_PIPBOYSCALE", "Pip-Boy keeps the render scale", "Screens", CHOICE, LIVE, 0, 0, 0, "0|1|2", "Off|Pip-Boy|All such screens", "1", "The world behind the Pip-Boy stays at the size DLSS renders it, so the frame rate does not drop when it opens."),
        F4OPT("F4RHI_POSTSCALE", "Effects after DLSS at full size", "Screens", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Effects drawn after DLSS (VATS and others) fill the whole screen."),
        F4OPT("F4RHI_FLARESCALE", "Sun glare follows the render scale", "Screens", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "The sun's glare stays hidden behind buildings while DLSS is on."),
        F4OPT("F4RHI_OPTIONS_KEY", "Key for this window", "Display", CHOICE, LIVE, 0, 0, 0, "F10|F7|F9|F11|Home|End|Insert|none", "F10|F7|F9|F11|Home|End|Insert|None", "F10", "The key that opens this window while playing, for when another mod uses F10. None: only through Settings > Display > Afterglow options."),
        F4OPT("F4RHI_COUNTER", "Frame counter", "Display", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Frames a second, the time of a frame and its curve over the last frames, in the top left corner of the picture."),
        F4OPT("F4RHI_PATHTRACE", "Path tracing", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Experimental. Light is followed ray by ray from surface to surface, as in films, instead of being estimated after one bounce. The heaviest setting here: for strong cards. Needs Indirect light."),
        F4OPT("F4RHI_PT_MATERIALS", "Full materials", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "What light bounces off and what reflections show keeps its own texture, bumps and shine. Off: one plain colour for a whole material."),
        F4OPT("F4RHI_PT_RES", "Resolution", "Path tracing", CHOICE, LIVE, 0, 0, 0, "2|1", "Half|Full", "2", "Half: one path for 2 x 2 pixels, cleaned up and spread over them. Full: every pixel has its own paths; finer light in corners, up to four times the work."),
        F4OPT("F4RHI_PT_PATHS", "Paths per pixel", "Path tracing", SLIDER, LIVE, 1, 8, 1, "", "", "1", "How many paths start at every pixel each frame. More is calmer and costs as many times more."),
        F4OPT("F4RHI_PT_BOUNCES", "Bounces", "Path tracing", SLIDER, LIVE, 1, 8, 1, "", "", "3", "How many surfaces a path visits. Rooms and narrow streets gain the most from more of them."),
        F4OPT("F4RHI_PT_LAMPS", "Lamps asked per bounce", "Path tracing", SLIDER, LIVE, 1, 4, 1, "", "", "1", "How many lamps are tested with a shadow ray at every surface a path visits. More is calmer in rooms with many lamps."),
        F4OPT("F4RHI_PT_ROULETTE", "End faint paths early", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "Paths that hardly carry any light stop at random, and the others stand in for them. Faster, with a little more noise and the same brightness."),
        F4OPT("F4RHI_PT_TAIL", "Light beyond the last bounce", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "The last surface of a path takes what earlier frames know about light that went still further. Off: the path simply ends there, which is darker."),
        F4OPT("F4RHI_PT_SUN", "Sunlight", "Path tracing", SLIDER, LIVE, 0, 4, 0.1, "", "", "1", "Strength of the sunlight that bounces around. 1 is the true amount. Direct sunlight stays as it is."),
        F4OPT("F4RHI_PT_SKY", "Sky light", "Path tracing", SLIDER, LIVE, 0, 4, 0.1, "", "", "1", "Strength of the light that comes from the open sky. 1 is the true amount."),
        F4OPT("F4RHI_PT_LAMP", "Lamplight", "Path tracing", SLIDER, LIVE, 0, 4, 0.1, "", "", "1", "Strength of the lamplight that bounces around. 1 is the true amount."),
        F4OPT("F4RHI_PT_GLOWAIM", "Glow as light sources", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "Neon signs and lit screens without a lamp of their own light up what is around them, and rays are aimed at everything that glows: less noise near it."),
        F4OPT("F4RHI_PT_NEON", "Neon beside lamps", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Neon signs and lit screens give light of their own even where the game has put a lamp beside them. Brighter near signs."),
        F4OPT("F4RHI_PT_GLOW", "Glowing surfaces", "Path tracing", SLIDER, LIVE, 0, 4, 0.1, "", "", "1", "How much signs, screens and other glowing surfaces light what is around them."),
        F4OPT("F4RHI_PT_ROOM", "Room light", "Path tracing", SLIDER, LIVE, 0, 1, 0.05, "", "", "0.25", "Indoors: the share of the game's own even room light that is kept where a path ends. 0 is traced light alone, and some rooms are then very dark."),
        F4OPT("F4RHI_PT_COLOUR", "Colour of bounced light (%)", "Path tracing", SLIDER, LIVE, 0, 100, 5, "", "", "100", "How much of a surface's colour goes on with the light it throws back."),
        F4OPT("F4RHI_PT_SUNRAYS", "Sun shadow rays", "Path tracing", SLIDER, LIVE, 1, 4, 1, "", "", "1", "Shadow rays to the sun for every pixel. More makes soft shadow edges cleaner."),
        F4OPT("F4RHI_PT_SUNSIZE", "Size of the sun (degrees)", "Path tracing", SLIDER, LIVE, 0, 3, 0.05, "", "", "0.27", "The bigger the sun, the softer the shadows get with distance. 0.27 is the real one."),
        F4OPT("F4RHI_PT_LAMPSIZE", "Size of lamps", "Path tracing", SLIDER, LIVE, 0, 20, 0.5, "", "", "3", "The bigger the lamps, the softer the shadows they cast. In game units; 70 are about a metre."),
        F4OPT("F4RHI_PT_REUSE", "Reuse paths (ReSTIR)", "Path tracing", CHOICE, LIVE, 0, 0, 0, "0|1|2", "Off|Over time|And neighbours", "2", "Good paths are kept and shared between frames, and between pixels next to each other. Much less noise at almost no cost. Not used with DLSS Ray Reconstruction."),
        F4OPT("F4RHI_PT_HISTORY", "Reuse length (frames)", "Path tracing", SLIDER, LIVE, 1, 60, 1, "", "", "8", "How many frames a good path may stand for. Longer is calmer; shorter follows changing light faster."),
        F4OPT("F4RHI_PT_NEIGHBOURS", "Neighbours shared with", "Path tracing", SLIDER, LIVE, 1, 8, 1, "", "", "3", "How many pixels around it a pixel borrows paths from."),
        F4OPT("F4RHI_PT_DENOISE", "Clean-up", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "Removes the grain that is left. Off shows the light as it was traced. With DLSS Ray Reconstruction on, that does the cleaning."),
        F4OPT("F4RHI_PT_FILTER", "Clean-up strength", "Path tracing", SLIDER, LIVE, 1, 5, 1, "", "", "5", "How far the clean-up looks around each pixel. Lower keeps finer shadows and more grain."),
        F4OPT("F4RHI_PT_SMOOTH", "Clean-up memory (frames)", "Path tracing", SLIDER, LIVE, 1, 120, 1, "", "", "24", "Over how many frames the light is averaged. Longer is calmer; shorter reacts faster."),
        F4OPT("F4RHI_PT_FIREFLY", "Brightest sparkle allowed", "Path tracing", SLIDER, LIVE, 1, 60, 1, "", "", "8", "A single path may bring in at most this much light. Lower removes sparkles; higher keeps strong light from small sources."),
        F4OPT("F4RHI_PT_STILL", "Refine while standing still", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "When the camera stands still the picture keeps gathering light and gets finer, for screenshots."),
        F4OPT("F4RHI_PT_REFLECT", "Path traced reflections", "Path tracing", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "Shiny surfaces mirror their surroundings, and what is mirrored is lit by light paths too. Takes the place of the Reflections setting while path tracing is on."),
        F4OPT("F4RHI_PT_REFLECT_BOUNCES", "Bounces in reflections", "Path tracing", SLIDER, LIVE, 1, 4, 1, "", "", "2", "How many surfaces the light in a reflection visits."),
        F4OPT("F4RHI_PT_REFLECT_GLOSS", "Shiny enough to reflect", "Path tracing", SLIDER, LIVE, 0.05, 0.9, 0.05, "", "", "0.3", "How shiny a surface has to be to get reflection rays. Lower adds duller surfaces and costs more."),
        F4OPT("F4RHI_PT_VIEW", "View", "Path tracing", CHOICE, LIVE, 0, 0, 0, "0|1|2|3|4", "Picture|Light alone|Weights|Age of paths|Paths kept", "0", "For the curious: all light on plain grey surfaces, or how the path tracer is doing."),
        F4OPT("F4RHI_MOCHI", "Neural rendering", "Neural rendering", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "Experimental. A neural network redraws light, skin, hair and materials. NVIDIA cards with DLSS, where NVIDIA allows it; AMD RX 7000 and RX 9000 with FSR. Needs NVIDIA's nvngx_dlssnr.dll, which you add yourself (see the README)."),
        F4OPT("F4RHI_MOCHI_FULL", "Full size after upscaling", "Neural rendering", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "The network works on the upscaled picture at its full size, the finest detail, and heavy. Network resolution is not used while this is on, and Passes only with Fast passes (AMD)."),
        F4OPT("F4RHI_MOCHI_SCALE", "Network resolution", "Neural rendering", CHOICE, LIVE, 0, 0, 0, "25|37.5|50|60|75|100", "25%|37.5%|50%|60%|75%|100%", "60", "The size the network works at, as a share of the screen's width and height. Lower is much faster, uses less video memory and loses fine detail."),
        F4OPT("F4RHI_MOCHI_STRENGTH", "Strength (%)", "Neural rendering", SLIDER, LIVE, 0, 100, 5, "", "", "100", "How strongly the network changes the picture. 0 switches the work off."),
        F4OPT("F4RHI_MOCHI_NETWORK", "Network", "Neural rendering", CHOICE, LIVE, 0, 0, 0, "0|1", "Fast|Full", "0", "NVIDIA's file holds two networks: a small, fast one and the large one DLSS 5 first came with. The large one costs more and changes the picture more."),
        F4OPT("F4RHI_MOCHI_NEUTRAL", "Neutral colours (%)", "Neural rendering", SLIDER, LIVE, 0, 100, 5, "", "", "0", "Takes the blue or green tint of the weather out of the picture and brightens dull days before the network works on it. Nights and lamplight hardly change. 0 keeps the game's own colours."),
        F4OPT("F4RHI_MOCHI_STYLE", "Style", "Neural rendering", CHOICE, LIVE, 0, 0, 0, "0|1|2", "Standard|Natural|Cinematic", "0", "The look the network aims for."),
        F4OPT("F4RHI_MOCHI_PASSES", "Passes", "Neural rendering", CHOICE, LIVE, 0, 0, 0, "1|2|3", "1|2|3", "2", "AMD cards only. How many times the network goes over the picture. One is mild, two give the strong look, three are extreme. Every pass costs as much as the first, unless Fast passes are on."),
        F4OPT("F4RHI_MOCHI_FAST", "Fast passes", "Neural rendering", CHOICE, LIVE, 0, 0, 0, "0|1|2|3", "Off|Stretched|Fed back|Both", "1", "AMD cards only. One pass of the network, made as strong as the number of passes above: nearly the same look for the price of one. The three ways differ in how the strength is made."),
        F4OPT("F4RHI_MOCHI_STRUCTURE", "Local structure", "Neural rendering", SLIDER, LIVE, 0, 2, 0.05, "", "", "1", "How much the network works on small shapes and textures."),
        F4OPT("F4RHI_MOCHI_TONE", "Local light and shade", "Neural rendering", SLIDER, LIVE, 0, 2, 0.05, "", "", "0.4", "How much the network changes light and shade in small areas."),
        F4OPT("F4RHI_MOCHI_DETAIL", "Detail kept", "Neural rendering", SLIDER, LIVE, 0, 2, 0.05, "", "", "1", "How much of the network's change in detail and brightness reaches the picture."),
        F4OPT("F4RHI_MOCHI_COLOUR", "Colour kept", "Neural rendering", SLIDER, LIVE, 0, 2, 0.05, "", "", "0.3", "How much of the network's change in colour reaches the picture. 0 keeps the game's colours."),
        F4OPT("F4RHI_MOCHI_LIMIT", "Highlight guard", "Neural rendering", SLIDER, LIVE, 1, 8, 0.25, "", "", "4", "The most a pixel may become brighter or darker, as a factor."),
        F4OPT("F4RHI_MOCHI_HISTORY", "Steadiness (%)", "Neural rendering", SLIDER, LIVE, 0, 100, 5, "", "", "100", "AMD cards only. How much the network leans on the last frame. High is calm; lower it if moving things leave trails."),
        F4OPT("F4RHI_MOCHI_ENLARGE", "Enlargement", "Neural rendering", CHOICE, LIVE, 0, 0, 0, "1|0|2|3", "Matched|Plain|Light + colour|Edge-aware", "1", "AMD cards only. Below 100 %: how the network's work is brought back to the full picture."),
        F4OPT("F4RHI_MOCHI_MASK", "Find characters", "Neural rendering", TOGGLE, LIVE, 0, 1, 1, "", "", "1", "The network finds people by itself and treats them differently from the world."),
        F4OPT("F4RHI_MOCHI_SKINSHAPE", "Skin structure", "Neural rendering", SLIDER, LIVE, -1, 2, 0.05, "", "", "-1", "How much the network works on the texture of skin. -1 follows Local structure."),
        F4OPT("F4RHI_MOCHI_SKIN", "Protect skin", "Neural rendering", TOGGLE, LIVE, 0, 1, 1, "", "", "0", "AMD cards only. Finds skin by its colour and holds the network back there. Things of a similar colour are held back too."),
        F4OPT("F4RHI_MOCHI_SKIN_DETAIL", "Detail on skin", "Neural rendering", SLIDER, LIVE, 0, 1, 0.05, "", "", "0", "With Protect skin: how much detail the network may change on skin."),
        F4OPT("F4RHI_MOCHI_SKIN_COLOUR", "Colour on skin", "Neural rendering", SLIDER, LIVE, 0, 1, 0.05, "", "", "0", "With Protect skin: how much colour the network may change on skin."),
        F4OPT("F4RHI_MOCHI_WORLD_DETAIL", "Detail elsewhere", "Neural rendering", SLIDER, LIVE, 0, 1, 0.05, "", "", "1", "With Protect skin: how much detail the network may change on everything else."),
        F4OPT("F4RHI_MOCHI_WORLD_COLOUR", "Colour elsewhere", "Neural rendering", SLIDER, LIVE, 0, 1, 0.05, "", "", "1", "With Protect skin: how much colour the network may change on everything else."),
        F4OPT("F4RHI_MOCHI_VIEW", "View", "Neural rendering", CHOICE, LIVE, 0, 0, 0, "0|1|2|3", "Picture|Input|Answer|Changes", "0", "For the curious: what the network is given, what it answers, or only what it changes."),
    }, count(0), lock(SRWLOCK_INIT), fileRead(false)
    {
        while (count < MAX && o[count].name) ++count;
        // Not offered in menus (decided 2026-12-25); still in the store, the file and the environment, for tests:
        if (Option* p = Find("F4RHI_LOWLATENCY")) p->offer = "0|auto";
        if (Option* p = Find("F4RHI_REFLEX")) p->offer = "";         // "Low latency" switches Reflex on NVIDIA cards; the switch stays for tests (2: boost)
        if (Option* p = Find("F4RHI_CLASSIC_BOUNCES")) p->offer = "";   // further bounces in opened buildings: hardly to be seen; for tests
        for (const char* n : { "F4RHI_CLASSIC", "F4RHI_CLASSIC_SELF", "F4RHI_CLASSIC_WASD", "F4RHI_CLASSIC_CLEANSTEP", "F4RHI_CLASSIC_SECTIONS", "F4RHI_CLASSIC_PIPLIGHT" }) if (Option* p = Find(n)) p->offer = "";   // Fallout Classic needs a shader package of its own that Afterglow does not carry
        if (Option* p = Find("F4RHI_FG")) p->offer = "0|2";          // more pictures than 2x would hold the renderer to a third or a quarter of the display's rate
        if (Option* p = Find("F4RHI_HDR")) p->offer = "0|1";         // scRGB shows the same picture (hdr/hdr_out.inl); for tests and capture tools
        if (Option* p = Find("F4RHI_DLSS_HDR")) p->offer = "";       // not part of this build (dlss/dlss_hdr.inl)
        if (Option* p = Find("F4RHI_GGX")) p->offer = "0|1";         // 2 is the comparison mode (lighting\ggx_hook.cpp), a developer's tool
        { int n = 0; const PlayValue* k = PlayOptions(&n); for (int i = 0; i < n; ++i) if (Option* p = Find(k[i].name)) p->play = k[i].value; }
        path[0] = 0; extra[0] = 0; Load();
    }

    Option* Find(const char* name) { if (!name || strncmp(name, "F4RHI_", 6)) return nullptr; for (int i = 0; i < count; ++i) if (!strcmp(o[i].name + 6, name + 6)) return &o[i]; return nullptr; }

    void Load()
    {
        HMODULE module = nullptr; char off[8];
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&InfoOf), &module)) return;
        DWORD n = F4WhereA(module, path, MAX_PATH); if (!n || n >= MAX_PATH) { path[0] = 0; return; }
        char* slash = strrchr(path, '\\'); if (!slash || (slash - path) + 12 >= MAX_PATH) { path[0] = 0; return; }
        strcpy_s(slash + 1, MAX_PATH - (slash + 1 - path), F4IsPlugin() ? "Afterglow.ini" : "f4rhi.ini");
        if (GetEnvironmentVariableA("F4RHI_INI", off, sizeof off) && off[0] == '0') return;   // the file is neither read nor (see Save) written over
        HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return;
        static char text[16384]; DWORD got = 0; if (!ReadFile(f, text, sizeof text - 1, &got, nullptr)) got = 0; CloseHandle(f); text[got] = 0; fileRead = true;
        for (char* line = text; line && *line; ) {
            char* end = strpbrk(line, "\r\n"); char* next = end ? end + 1 : nullptr; if (end) *end = 0;
            char* p = line; while (*p == ' ' || *p == '\t') ++p;
            char* eq = strchr(p, '=');
            Option* opt = nullptr;
            if (*p && *p != ';' && *p != '#' && *p != '[' && eq) {
                char* ne = eq; while (ne > p && (ne[-1] == ' ' || ne[-1] == '\t')) --ne; const char keep = *ne; *ne = 0; opt = Find(p); *ne = keep;
                if (opt) { char* v = eq + 1; while (*v == ' ' || *v == '\t') ++v; size_t len = strlen(v); while (len && (v[len - 1] == ' ' || v[len - 1] == '\t')) --len;
                           if (len && len < VALUE) { memcpy(opt->boot, v, len); opt->boot[len] = 0; opt->hasBoot = true; memcpy(opt->saved, opt->boot, VALUE); opt->hasSaved = true; } }
            }
            if (!opt && *p && strncmp(p, "; f4rhi.ini", 11) && strlen(extra) + strlen(line) + 3 < sizeof extra) { strcat_s(extra, sizeof extra, line); strcat_s(extra, sizeof extra, "\r\n"); }
            line = next;
        }
    }

    // Called with the lock held. The whole file is written anew: our header, the saved options, the lines we did not understand.
    bool Save()
    {
        char off[8]; if (!path[0] || (GetEnvironmentVariableA("F4RHI_INI", off, sizeof off) && off[0] == '0')) return false;
        static char text[8192]; size_t at = 0;
        at += sprintf_s(text + at, sizeof text - at, "; f4rhi.ini: options of f4rhi.dll saved from its menu. One NAME=value a line, the same names and values as the\r\n; f4rhi.ini: F4RHI_* environment variables, which win over this file when set. Delete the file to go back to the defaults.\r\n");
        for (int i = 0; i < count; ++i) if (o[i].hasSaved) at += sprintf_s(text + at, sizeof text - at, "%s=%s\r\n", o[i].name, o[i].saved);
        if (extra[0]) at += sprintf_s(text + at, sizeof text - at, "%s", extra);
        char tmp[MAX_PATH + 8]; sprintf_s(tmp, "%s.tmp", path);
        HANDLE f = CreateFileA(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
        DWORD wrote = 0; const bool ok = WriteFile(f, text, (DWORD)at, &wrote, nullptr) && wrote == at; CloseHandle(f);
        if (!ok || !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) { DeleteFileA(tmp); return false; }
        return true;
    }

    static void InfoOf() {}   // an address inside this module, for Load
};
#undef F4OPT

inline Table& T() { static Table t; return t; }

// GetEnvironmentVariableA for a switch that may be in the table. Same return values and last error.
inline DWORD Env(const char* name, char* buf, DWORD size)
{
    Table& t = T(); Option* o = t.Find(name);
    if (!o) return GetEnvironmentVariableA(name, buf, size);
    char v[VALUE]; bool have = false; if (o->forced) { strcpy_s(v, VALUE, o->forced); have = true; }
    if (!have && o->cls == LIVE) { AcquireSRWLockShared(&t.lock); if (o->hasSession) { memcpy(v, o->session, VALUE); have = true; } ReleaseSRWLockShared(&t.lock); }
    if (!have) {
        SetLastError(ERROR_SUCCESS); const DWORD n = GetEnvironmentVariableA(name, buf, size);
        if (n || GetLastError() != ERROR_ENVVAR_NOT_FOUND) return n;
        if (o->hasBoot) memcpy(v, o->boot, VALUE);
        else if (t.defaults && o->play) strcpy_s(v, VALUE, o->play);   // the play configuration (StartDefaults)
        else return 0;   // (the last error is ERROR_ENVVAR_NOT_FOUND)
    }
    const DWORD len = (DWORD)strlen(v);
    if (!buf || size <= len) return len + 1;
    memcpy(buf, v, len + 1); SetLastError(ERROR_SUCCESS); return len;
}

inline int Count() { return T().count; }
inline int IndexOf(const char* name) { Table& t = T(); Option* o = t.Find(name); return o ? (int)(o - t.o) : -1; }

// The value a menu shows: what the user last chose if anything was chosen this session, otherwise what is in effect.
// *source: SRC_*. Returns false for a bad index.
inline bool Get(int index, char* out, size_t size, int* source = nullptr, bool* envSet = nullptr)
{
    Table& t = T(); if (index < 0 || index >= t.count || !out || !size) return false;
    Option& o = t.o[index]; char env[VALUE] = ""; SetLastError(ERROR_SUCCESS);
    const DWORD n = GetEnvironmentVariableA(o.name, env, sizeof env); const bool inEnv = (n && n < sizeof env) || (!n && GetLastError() != ERROR_ENVVAR_NOT_FOUND);
    if (envSet) *envSet = inEnv;
    AcquireSRWLockShared(&t.lock);
    const char* v; int src;
    if (o.forced) { v = o.forced; src = SRC_DEFAULT; } else if (o.hasSession) { v = o.session; src = SRC_SESSION; } else if (o.pending) { v = o.saved; src = SRC_SESSION; }
    else if (inEnv) { v = env; src = SRC_ENV; } else if (o.hasBoot) { v = o.boot; src = SRC_INI; } else { v = t.defaults && o.play ? o.play : o.builtin; src = SRC_DEFAULT; }
    strncpy_s(out, size, v, _TRUNCATE);
    ReleaseSRWLockShared(&t.lock);
    if (source) *source = src; return true;
}

inline bool Valid(const Option& o, const char* value, char* clean)
{
    if (!value) return false; while (*value == ' ') ++value; const size_t len = strlen(value); if (!len || len >= VALUE) return false;
    if (o.type == TOGGLE) { if (strcmp(value, "0") && strcmp(value, "1")) return false; strcpy_s(clean, VALUE, value); return true; }
    if (o.type == CHOICE) { for (const char* c = o.choices; c && *c; ) { const char* bar = strchr(c, '|'); const size_t n = bar ? (size_t)(bar - c) : strlen(c); if (n == len && !_strnicmp(c, value, n)) { memcpy(clean, c, n); clean[n] = 0; return true; } c = bar ? bar + 1 : nullptr; } return false; }
    char* end = nullptr; const double d = strtod(value, &end); if (end == value || *end || !(d >= o.min && d <= o.max)) return false;
    sprintf_s(clean, VALUE, "%.6g", d); return true;
}

// Set by the module that owns the features (f4rhi.cpp): puts a LIVE option's new value to work. Returns false when
// it could not be applied now (the value then waits for a restart like any other).
typedef bool (*ApplyFn)(int index, const char* name, const char* value);
inline ApplyFn& Apply() { static ApplyFn fn = nullptr; return fn; }

// Returns 0 refused (bad index or value), 1 applied live, 2 saved for the next start; +4: the environment variable is
// set and will win over the saved value at the next start; +8: the file could not be written (or F4RHI_INI=0).
// saveNow false: the file is written by the next Flush (a slider dragged in a menu reports many values).
inline int Set(int index, const char* value, bool saveNow = true)
{
    Table& t = T(); if (index < 0 || index >= t.count) return 0;
    Option& o = t.o[index]; char clean[VALUE]; if (o.forced || !Valid(o, value, clean)) return 0;
    char env[VALUE]; SetLastError(ERROR_SUCCESS); const bool inEnv = GetEnvironmentVariableA(o.name, env, sizeof env) || GetLastError() != ERROR_ENVVAR_NOT_FOUND;
    bool live = false;
    if (o.cls == LIVE) {
        char before[VALUE]; bool had;
        AcquireSRWLockExclusive(&t.lock); had = o.hasSession; memcpy(before, o.session, VALUE); memcpy(o.session, clean, VALUE); o.hasSession = true; ReleaseSRWLockExclusive(&t.lock);
        live = Apply() && Apply()(index, o.name, clean);   // (outside the lock: the owner reads other options through Env)
        if (!live) { AcquireSRWLockExclusive(&t.lock); memcpy(o.session, before, VALUE); o.hasSession = had; ReleaseSRWLockExclusive(&t.lock); }
    }
    AcquireSRWLockExclusive(&t.lock);
    memcpy(o.saved, clean, VALUE); o.hasSaved = true; if (!live) o.pending = true; else o.pending = false;
    bool wrote = true; if (saveNow) { wrote = t.Save(); t.dirty = false; } else t.dirty = true;
    ReleaseSRWLockExclusive(&t.lock);
    return (live ? 1 : 2) | (inEnv ? 4 : 0) | (wrote ? 0 : 8);
}

// Writes the file if a change made with saveNow false is waiting. Returns true when the file is up to date.
inline bool Flush()
{
    Table& t = T(); AcquireSRWLockExclusive(&t.lock); bool ok = true; if (t.dirty) { ok = t.Save(); t.dirty = false; } ReleaseSRWLockExclusive(&t.lock); return ok;
}

inline bool Info(int index, F4RhiOptionInfo* out)
{
    Table& t = T(); if (index < 0 || index >= t.count || !out || out->size < sizeof(F4RhiOptionInfo)) return false;
    const Option& o = t.o[index]; char v[VALUE]; int src = 0; bool inEnv = false; Get(index, v, sizeof v, &src, &inEnv);
    out->type = o.type; out->cls = o.cls; out->source = src; out->pending = o.pending ? 1 : 0; out->envSet = inEnv ? 1 : 0; out->min = o.min; out->max = o.max; out->step = o.step;
    out->name = o.name; out->label = o.label; out->group = o.group; out->choices = o.choices; out->choiceLabels = o.choiceLabels; out->builtin = t.defaults && o.play ? o.play : o.builtin; out->description = o.text; out->offered = o.offer;
    return true;
}

// ---- release defaults ----
// Called once by f4rhi.dll at the start of its DllMain, before anything reads a switch (f4rhi.cpp). Returns whether the
// play configuration is now the default. It is not when F4RHI_DEFAULTS=0, or when F4RHI_MODE names another mode than
// native (dx11, on12 and the two-device mode are comparison paths: nothing is switched on for them unasked).
// A switch that is set in the environment, even to nothing, is never touched.
inline bool StartDefaults()
{
    char e[16]; SetLastError(ERROR_SUCCESS);
    DWORD n = GetEnvironmentVariableA("F4RHI_DEFAULTS", e, sizeof e); if (n && n < sizeof e && e[0] == '0') return false;
    n = GetEnvironmentVariableA("F4RHI_MODE", e, sizeof e); if (n && (n >= sizeof e || _stricmp(e, "native"))) return false;
    Table& t = T(); int count = 0; const PlayValue* k = PlaySwitches(&count);
    for (int i = 0; i < count && i < 32; ++i) {
        SetLastError(ERROR_SUCCESS);
        if (GetEnvironmentVariableA(k[i].name, nullptr, 0) || GetLastError() != ERROR_ENVVAR_NOT_FOUND) continue;
        t.seeded[i] = SetEnvironmentVariableA(k[i].name, k[i].value) != 0;
    }
    // The frame counter: off, and on in Fallout Classic (a start with F4RHI_CLASSIC=1). A choice in f4rhi.ini or the environment wins, as for every option.
    { char c[VALUE] = ""; const DWORD got = GetEnvironmentVariableA("F4RHI_CLASSIC", c, sizeof c); const Option* const view = t.Find("F4RHI_CLASSIC"); if (!got && view && view->hasBoot) strcpy_s(c, view->boot); if (Option* const p = t.Find("F4RHI_COUNTER")) p->play = !strcmp(c, "1") ? "1" : nullptr; }
    t.defaults = true; return true;
}
// Takes StartDefaults back: the switches it set are removed and the table's options read as unset again. For the one
// case where the play configuration cannot run at all: native mode failed to start and the game goes on in Direct3D 11.
// Values a feature has already read stay read; nothing but the device set-up has read any by then.
inline void StopDefaults()
{
    Table& t = T(); if (!t.defaults) return;
    int count = 0; const PlayValue* k = PlaySwitches(&count);
    for (int i = 0; i < count && i < 32; ++i) if (t.seeded[i]) { SetEnvironmentVariableA(k[i].name, nullptr); t.seeded[i] = false; }
    t.defaults = false;
}
inline bool DefaultsOn() { return T().defaults; }

// A notice shown once per install: true the first time `key` (e.g. "F4RHI_NOTICE_NATIVE") is asked about, and the line
// "key=1" is then kept in f4rhi.ini among the lines that are not options, so the next start answers false. With
// F4RHI_INI=0 (unattended runs) the answer is always false. If the file cannot be written the notice comes again at
// the next start, which is the honest side to err on.
inline bool NoticeOnce(const char* key)
{
    Table& t = T(); char off[8], line[80];
    if (!key || !t.path[0] || (GetEnvironmentVariableA("F4RHI_INI", off, sizeof off) && off[0] == '0')) return false;
    sprintf_s(line, "%s=1\r\n", key);
    AcquireSRWLockExclusive(&t.lock);
    const bool seen = strstr(t.extra, line) != nullptr;
    if (!seen && strlen(t.extra) + strlen(line) + 1 < sizeof t.extra) { strcat_s(t.extra, sizeof t.extra, line); t.Save(); }
    ReleaseSRWLockExclusive(&t.lock);
    return !seen;
}

}   // namespace f4opt
