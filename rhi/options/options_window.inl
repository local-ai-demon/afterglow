// Our options in a window of their own (docs/port/options_menu.md section 7; CHANGES.md 3.13). Part of f4rhi.cpp; needs options_glue.inl, classic/camera.inl, classic/visibility.inl (detour).
//
// Settings > Display keeps three rows of ours: DLSS quality, frame generation and "Ray tracing options", which opens this window; so does F10 in play.
//   - It is drawn by the processor into the finished picture, like the frame counter (camera/path.inl): no second Windows window, no shader, no state of the game's.
//   - It stands on the left. In play the world is stopped and stays in view on the right, so a live change is seen as it is made. The pause menu it was opened from is
//     closed first (its settings saved, as its own "back" does); over the main menu it lies on top.
//   - While it is open every event of keyboard, mouse and controller is ours. The game hands its one queue of events to one receiver after another through
//     exe+0x1b2d300; that function is entered through a jump. Keys that were down when the window opened are let go for the game first, and the key that closed
//     it is kept from the game until it is up.
//   F4RHI_OPTIONS_WINDOW=0: no window; every row stands in the Display list, as before it.   =2: taken as there without the game (offline tests).
// Threads: in play the game hands its events out on a worker thread, everything else here is the main thread's. What the two share is under `lock`.

#pragma comment(lib, "gdi32.lib")

namespace optwin {
using classic::At; using classic::Exe; using classic::Global;
enum : unsigned { kOpener = kIngameIdBase + 0xF0 };   // the ID of the row that opens the window: no option has it
static const size_t kQueue = RVA(0x5a5fa60), kMain = RVA(0x5aa4278), kMessages = RVA(0x58d0ac8), kHandOut = RVA(0x1b2d300), kAddButton = RVA(0x1b2d3f0), kAddStick = RVA(0x1b2d5e0), kAddMessage = RVA(0x204cb90), kSaveSettings = RVA(0xbbd100), kPauseName = RVA(0x204bc10), kMainName = RVA(0x204b970), kLoadingName = RVA(0x204b6d0);

// ---- what stands where ----
// needs: the conditions under which the row does anything, "&" between them: NAME (anything but 0), NAME=value or A/B (one of them is enough). cost: measured where a figure is given.
struct Place { const char* name; int tab; const char* head; const char* needs; const char* cost; };
static const char* const kTabs[] = { "Ray Tracing", "Path Tracing", "Neural Rendering", "Reflections", "Lamps", "Air and Water", "Performance", "Picture" }; enum { kTabCount = 8 };
static const char* const kLead[kTabCount] = { nullptr, "F4RHI_PATHTRACE", "F4RHI_MOCHI" };   // the pages that are one thing: its switch, shown as a light beside the name
static const Place kPlaces[] = {
    { "F4RHI_SHADOWS",            0, "Sun", "", "Saves time: with a low sun a frame took 8 ms with it and 17 ms without (at 2560 x 1440)." },
    { "F4RHI_SOFTSHADOWS",        0, "Sun", "F4RHI_SHADOWS", "Not measured on its own." },
    { "F4RHI_CASTER_RANGE",       0, "Sun", "F4RHI_SHADOWS", "Not measured on its own." },
    { "F4RHI_PLAYERSHADOW",       0, "Sun", "F4RHI_SHADOWS", "Not measured on its own." },
    { "F4RHI_LOWSUN",             0, "Sun", "F4RHI_SHADOWS", "Free." },
    { "F4RHI_CONTACTSHADOWS",     0, "Sun", "", "Too little to measure." },
    { "F4RHI_GI",                 0, "Bounced light", "", "About 1.1 ms a frame outdoors, up to 2.7 ms in large rooms." },
    { "F4RHI_GI_SUNSCALE",        0, "Bounced light", "F4RHI_GI", "Free." },
    { "F4RHI_GI_SKY",             0, "Bounced light", "F4RHI_GI", "Free." },
    { "F4RHI_GLASS_LIGHT",        0, "Bounced light", "F4RHI_GI", "Under 0.1 ms a frame." },
    { "F4RHI_GI_SHADE",           0, "Bounced light", "F4RHI_GI", "Free." },
    { "F4RHI_GI_COLOUR",          0, "Bounced light", "F4RHI_GI", "Free." },
    { "F4RHI_GI_HALF",            0, "Bounced light", "F4RHI_GI", "Saves 0.4 ms in Sanctuary by day and 0.6 ms in Diamond City at night (2560 x 1440, Quality, RX 7900 XTX)." },
    { "F4RHI_GI_INDOORS",         0, "Bounced light", "F4RHI_GI", "Many: 0.4 to 0.8 ms a frame indoors." },
    { "F4RHI_AO",                 0, "Bounced light", "", "About 2 ms a frame outdoors (at 2560 x 1440)." },
    { "F4RHI_PATHTRACE",           1, "Rays", "F4RHI_GI", "About 2 to 4 ms a frame at 2560 x 1440 with FSR Quality on an RX 7900 XTX." },
    { "F4RHI_PT_MATERIALS",        1, "Rays", "F4RHI_GI&F4RHI_PATHTRACE", "256 MB of video memory." },
    { "F4RHI_PT_RES",              1, "Rays", "F4RHI_GI&F4RHI_PATHTRACE", "Full: about 8 ms more a frame than Half at 2560 x 1440 with FSR Quality on an RX 7900 XTX." },
    { "F4RHI_PT_PATHS",            1, "Rays", "F4RHI_GI&F4RHI_PATHTRACE", "Each further path costs about as much as the first." },
    { "F4RHI_PT_BOUNCES",          1, "Rays", "F4RHI_GI&F4RHI_PATHTRACE", "Every bounce adds rays; those after the third are cheap, as few paths get that far." },
    { "F4RHI_PT_LAMPS",            1, "Rays", "F4RHI_GI&F4RHI_PATHTRACE", "One more ray per bounce for each." },
    { "F4RHI_PT_ROULETTE",         1, "Rays", "F4RHI_GI&F4RHI_PATHTRACE", "Saves time." },
    { "F4RHI_PT_TAIL",             1, "Rays", "F4RHI_GI&F4RHI_PATHTRACE", "Next to nothing." },
    { "F4RHI_PT_SUN",              1, "Light", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_SKY",              1, "Light", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_LAMP",             1, "Light", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_GLOWAIM",          1, "Light", "F4RHI_GI&F4RHI_PATHTRACE", "Low." },
    { "F4RHI_PT_NEON",             1, "Light", "F4RHI_GI&F4RHI_PATHTRACE&F4RHI_PT_GLOWAIM", "Low." },
    { "F4RHI_PT_GLOW",             1, "Light", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_ROOM",             1, "Light", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_COLOUR",           1, "Light", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_SUNRAYS",          1, "Shadows", "F4RHI_GI&F4RHI_PATHTRACE", "One more ray per pixel for each." },
    { "F4RHI_PT_SUNSIZE",          1, "Shadows", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_LAMPSIZE",         1, "Shadows", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_REUSE",            1, "Noise", "F4RHI_GI&F4RHI_PATHTRACE", "Small." },
    { "F4RHI_PT_HISTORY",          1, "Noise", "F4RHI_GI&F4RHI_PATHTRACE&F4RHI_PT_REUSE", "None." },
    { "F4RHI_PT_NEIGHBOURS",       1, "Noise", "F4RHI_GI&F4RHI_PATHTRACE&F4RHI_PT_REUSE=2", "Small." },
    { "F4RHI_PT_DENOISE",          1, "Noise", "F4RHI_GI&F4RHI_PATHTRACE", "Small." },
    { "F4RHI_PT_FILTER",           1, "Noise", "F4RHI_GI&F4RHI_PATHTRACE&F4RHI_PT_DENOISE", "Small." },
    { "F4RHI_PT_SMOOTH",           1, "Noise", "F4RHI_GI&F4RHI_PATHTRACE&F4RHI_PT_DENOISE", "None." },
    { "F4RHI_PT_FIREFLY",          1, "Noise", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_STILL",            1, "Noise", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_PT_REFLECT",          1, "Reflections", "F4RHI_GI&F4RHI_PATHTRACE", "About 1 ms at 2560 x 1440 on an RX 7900 XTX; more where much is shiny." },
    { "F4RHI_PT_REFLECT_BOUNCES",  1, "Reflections", "F4RHI_GI&F4RHI_PATHTRACE&F4RHI_PT_REFLECT", "Depends on how much of the picture is shiny." },
    { "F4RHI_PT_REFLECT_GLOSS",    1, "Reflections", "F4RHI_GI&F4RHI_PATHTRACE&F4RHI_PT_REFLECT", "Lower costs more." },
    { "F4RHI_PT_VIEW",             1, "Looking inside", "F4RHI_GI&F4RHI_PATHTRACE", "None." },
    { "F4RHI_MOCHI",               2, "Network", "F4RHI_DLSS", "About 6 ms at 2560 x 1440 on an RX 7900 XTX as it is set at first, 14 at full size." },
    { "F4RHI_MOCHI_FULL",          2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "About 14 ms at 2560 x 1440 on an RX 7900 XTX." },
    { "F4RHI_MOCHI_SCALE",         2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "At 4K on an RX 7900 XTX, by its makers: 56 ms at 100 %, 34 at 75 %, 16 at 50 %, 11 at 37.5 %, 8 at 25 %." },
    { "F4RHI_MOCHI_STRENGTH",      2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_NETWORK",       2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "The large network takes about 1.6 times as long." },
    { "F4RHI_MOCHI_NEUTRAL",       2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "Next to nothing." },
    { "F4RHI_MOCHI_STYLE",         2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_PASSES",        2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "Nothing with Fast passes on; without, each pass costs as much as the first." },
    { "F4RHI_MOCHI_FAST",          2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "Two or three passes for little more than the price of one." },
    { "F4RHI_MOCHI_STRUCTURE",     2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_TONE",          2, "Network", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_DETAIL",        2, "What reaches the picture", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_COLOUR",        2, "What reaches the picture", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_LIMIT",         2, "What reaches the picture", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_HISTORY",       2, "What reaches the picture", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_ENLARGE",       2, "What reaches the picture", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_MASK",          2, "People", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_SKINSHAPE",     2, "People", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_SKIN",          2, "People", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_MOCHI_SKIN_DETAIL",   2, "People", "F4RHI_DLSS&F4RHI_MOCHI&F4RHI_MOCHI_SKIN", "None." },
    { "F4RHI_MOCHI_SKIN_COLOUR",   2, "People", "F4RHI_DLSS&F4RHI_MOCHI&F4RHI_MOCHI_SKIN", "None." },
    { "F4RHI_MOCHI_WORLD_DETAIL",  2, "People", "F4RHI_DLSS&F4RHI_MOCHI&F4RHI_MOCHI_SKIN", "None." },
    { "F4RHI_MOCHI_WORLD_COLOUR",  2, "People", "F4RHI_DLSS&F4RHI_MOCHI&F4RHI_MOCHI_SKIN", "None." },
    { "F4RHI_MOCHI_VIEW",          2, "Looking inside", "F4RHI_DLSS&F4RHI_MOCHI", "None." },
    { "F4RHI_SKIN",               3, "People", "F4RHI_GGX", "Too little to measure." },
    { "F4RHI_HAIR",               3, "People", "F4RHI_GGX", "Too little to measure." },
    { "F4RHI_CHARLIGHT",          3, "People", "", "Free." },
    { "F4RHI_GGX",                3, "Material", "", "Free." },
    { "F4RHI_METAL",              3, "Material", "F4RHI_GGX", "Free without reflections." },
    { "F4RHI_RTREFLECT",          3, "Rays", "", "Metal: 0.3 to 1.1 ms a frame. Lite: 0.3 to 0.6 ms." },
    { "F4RHI_RTREFLECT_RAYS",     3, "Rays", "F4RHI_RTREFLECT&F4RHI_DLSS_RR", "Every pixel: 0.3 to 1.1 ms a frame, most where there is much metal. 1 in 2: up to 0.7. 1 in 4: up to 0.6." },
    { "F4RHI_RTREFLECT_WATER",    3, "Rays", "", "0.5 to 0.7 ms a frame where there is water in view, else free (Radeon RX 7900 XTX, 1440p)." },
    { "F4RHI_LIGHTSHADOWS",       4, "Rooms", "", "0.6 to 1.1 ms a frame indoors." },
    { "F4RHI_PLAYER_LIGHT",       4, "Rooms", "F4RHI_GI&F4RHI_LIGHTSHADOWS", "Too little to measure." },
    { "F4RHI_LIGHTFILL_SCALE",    4, "Rooms", "F4RHI_LIGHTSHADOWS", "Free." },
    { "F4RHI_LIGHTSHADOWS_SHADE", 4, "Rooms", "F4RHI_LIGHTSHADOWS", "Free." },
    { "F4RHI_PIPBOYLIGHT_MODE",   4, "Your own light", "F4RHI_LIGHTSHADOWS", "0.2 to 0.4 ms a frame while it is lit." },
    { "F4RHI_GODRAYS",            5, "Sunbeams", "", "0.1 to 0.2 ms a frame." },
    { "F4RHI_GODRAYS_SCALE",      5, "Sunbeams", "F4RHI_GODRAYS", "Free." },
    { "F4RHI_FOG_STYLE",          5, "Sunbeams", "", "Free." },
    { "F4RHI_AIR",                5, "Sunbeams", "F4RHI_GODRAYS&F4RHI_FOG_STYLE=0", "0.02 to 0.04 ms a frame." },
    { "F4RHI_AIR_WARM",           5, "Sunbeams", "F4RHI_GODRAYS&F4RHI_FOG_STYLE=0&F4RHI_AIR", "Free." },
    { "F4RHI_LAMPAIR",            5, "Sunbeams", "", "0.1 to 0.4 ms a frame with 2 rays (Lamp glow quality)." },
    { "F4RHI_LAMPAIR_RAYS",       5, "Sunbeams", "F4RHI_LAMPAIR", "1 ray 0.19 ms, 2 rays 0.35 ms, 4 rays 0.65 ms a frame (Radeon RX 7900 XTX, 1440p)." },
    { "F4RHI_WETGROUND",          5, "Sky", "F4RHI_SHADOWS", "In rain and until it has dried: 0.4 to 1.2 ms a frame (Radeon RX 7900 XTX, 1440p). In dry weather about 0.1." },
    { "F4RHI_WET_FOOTSTEPS",      5, "Sky", "F4RHI_SHADOWS&F4RHI_WETGROUND&F4RHI_SOFTSHADOWS/F4RHI_GI/F4RHI_LIGHTSHADOWS", "Only while there are puddles." },
    { "F4RHI_WET_FOOTSTEPS_VOLUME", 5, "Sky", "F4RHI_SHADOWS&F4RHI_WETGROUND&F4RHI_WET_FOOTSTEPS", "Free." },
    { "F4RHI_RAINBOW",            5, "Sky", "", "Free." },
    { "F4RHI_CLOUDS",             5, "Sky", "", "0.1 to 0.2 ms a frame (Radeon RX 7900 XTX, 1440p)." },
    { "F4RHI_CLOUDSHADOWS",       5, "Sky", "F4RHI_CLOUDS&F4RHI_SHADOWS", "Under 0.1 ms a frame." },
    { "F4RHI_SMOKE",              5, "Smoke", "", "0.4 to 0.5 ms a frame in front of a large fire (Radeon RX 7900 XTX, 1440p)." },
    { "F4RHI_FIRE",               5, "Fire", "", "Free." },
    { "F4RHI_FIRE_LIGHT",         5, "Fire", "", "About as much as as many lamps." },
    { "F4RHI_FOG_FAR",            5, "Distance", "F4RHI_FOG_STYLE=0", "Free." },
    { "F4RHI_FOG_BRIGHT",         5, "Distance", "", "Free." },
    { "F4RHI_MIRROR_MOTION",      5, "Water and grass", "F4RHI_RTREFLECT_WATER", "Under 0.1 ms a frame." },
    { "F4RHI_WAVES",              5, "Water and grass", "F4RHI_RTREFLECT_WATER", "Free." },
    { "F4RHI_FOAM",               5, "Water and grass", "F4RHI_RTREFLECT_WATER", "Free." },
    { "F4RHI_WATER_COLOUR",       5, "Water and grass", "F4RHI_RTREFLECT_WATER", "Free." },
    { "F4RHI_GRASS_FAR",          5, "Water and grass", "", "Far: 0.05 to 0.14 ms a frame. Farthest: 0.3 ms." },
    { "F4RHI_FARLAND",            5, "Water and grass", "", "Outdoors up to 0.3 ms a frame." },
    { "F4RHI_DLSS",               6, "Upscaling", "", "9.6 ms a frame at Quality and 8.0 ms at Balanced in the same place." },
    { "F4RHI_UPSCALER",           6, "Upscaling", "F4RHI_DLSS", "XeSS 0.8 ms a frame, FSR 4 1.1 ms, FSR 3.1 0.3 ms (2560 x 1440, Quality, RX 7900 XTX)." },
    { "F4RHI_FSR_VERSION",        6, "Upscaling", "F4RHI_DLSS", "FSR 3.1 takes 0.3 ms a frame, FSR 4 1.1 ms (2560 x 1440, Quality, RX 7900 XTX)." },
    { "F4RHI_DLSS_RR",            6, "Upscaling", "F4RHI_DLSS", "About 1.5 ms a frame." },
    { "F4RHI_DLSS_RR_HUE",        6, "Upscaling", "F4RHI_DLSS&F4RHI_DLSS_RR", "Free." },
    { "F4RHI_DLSS_HDR",           6, "Upscaling", "F4RHI_DLSS", "0.1 to 0.4 ms a frame." },
    { "F4RHI_FG",                 6, "Frame rate", "", "About 10 ms more delay. On a 120 Hz display the game renders 58 real frames for 116 shown; it stays off while the game alone reaches about 100." },
    { "F4RHI_FGMAKER",            6, "Frame rate", "F4RHI_FG", "FSR 198 pictures a second from 99 real ones, XeSS 181 from 90 (2560 x 1440, Quality, RX 7900 XTX)." },
    { "F4RHI_FPSCAP",             6, "Frame rate", "", "Free." },
    { "F4RHI_SPEEDFIX",           6, "Frame rate", "", "Free. Off only with High FPS Physics Fix installed." },
    { "F4RHI_LOWLATENCY",         6, "Frame rate", "", "Free. The mouse feels more direct." },
    { "F4RHI_REFLEX",             6, "Frame rate", "", "Free. The mouse feels more direct." },
    { "F4RHI_COUNTER",            6, "Frame rate", "", "Too little to measure." },
    { "F4RHI_EXTCACHE",           6, "Loading", "", "Leaving Faneuil Hall: 0.7 s of loading screen, not 3.3. Free in play." },
    { "F4RHI_DOORS",              6, "Loading", "", "Free. The Museum of Freedom's door: 1.5 s in all, not 3.3." },
    { "F4RHI_OPTIONS_KEY",           6, "Frame rate", "", "Free." },
    { "F4RHI_FOV_FIRST",          7, "Field of view", "", "Not measured." },
    { "F4RHI_FOV_THIRD",          7, "Field of view", "", "Not measured." },
    { "F4RHI_FOV_HANDS",          7, "Field of view", "", "Not measured." },
    { "F4RHI_CLASSIC",            7, "Camera", "", "Depends on how much of the city is in view." },
    { "F4RHI_PICTURE_BRIGHT",     7, "Colour", "", "Nothing at the default, one small pass otherwise." },
    { "F4RHI_PICTURE_CONTRAST",   7, "Colour", "", "Nothing at the default, one small pass otherwise." },
    { "F4RHI_PICTURE_COLOUR",     7, "Colour", "", "Nothing at the default, one small pass otherwise." },
    { "F4RHI_HDR",                7, "Colour", "", "None seen." },
    { "F4RHI_HDR_PAPERWHITE",     7, "Colour", "F4RHI_HDR", "Free." },
    { "F4RHI_HDR_PEAK",           7, "Colour", "F4RHI_HDR", "Free." },
    { "F4RHI_HDR_COLOUR",         7, "Colour", "F4RHI_HDR", "Free." },
    { "F4RHI_FAR_COLOUR",         7, "Colour", "F4RHI_GGX", "Free." },
    { "F4RHI_PIPBOYSCALE",        7, "Repairs while upscaling is on", "F4RHI_DLSS", "Saves time while the Pip-Boy is open." },
    { "F4RHI_POSTSCALE",          7, "Repairs while upscaling is on", "F4RHI_DLSS", "Free. Without it these effects fill only a corner of the picture." },
    { "F4RHI_FLARESCALE",         7, "Repairs while upscaling is on", "F4RHI_DLSS", "Free. Without it the glare shows through walls." },
    { "F4RHI_LOADSCALE",          7, "Repairs while upscaling is on", "F4RHI_DLSS", "Free." },
};
struct Line { int option; const char* head; const char* needs; const char* cost; int depth; };
static std::vector<Line> lines[kTabCount];
static const char* Under(const char* name) { int n = 0; const f4opt::MenuPlace* k = f4opt::MenuOrder(&n); for (int i = 0; i < n; ++i) if (!strcmp(k[i].name, name)) return k[i].under; return ""; }
static void Arrange()   // once: every option that menus offer on the Display side stands on exactly one page; one the list above forgets comes at the end of the last
{
    if (!lines[0].empty()) return; bool done[f4opt::Table::MAX] = {}; const f4opt::Table& t = f4opt::T(); std::vector<int> all; for (int r = 0; r < f4opt::Table::MAX; ++r) { const int i = IngameOption(r); if (i < 0) break; all.push_back(i); }
    for (const Place& p : kPlaces) { const int i = f4opt::IndexOf(p.name); bool offered = false; for (int a : all) offered = offered || a == i; if (i < 0 || !offered || done[i]) continue; done[i] = true;
        int depth = 0; for (const char* u = Under(p.name); u[0] && depth < 3; u = Under(u)) for (const Place& q : kPlaces) if (q.tab == p.tab && !strcmp(q.head, p.head) && !strcmp(q.name, u)) { ++depth; break; } lines[p.tab].push_back({ i, p.head, p.needs, p.cost, depth }); }
    for (int i : all) if (!done[i]) { Log("options window: %s has no page: shown at the end of the last", t.o[i].name); lines[kTabCount - 1].push_back({ i, "Other", "", "Not measured.", 0 }); }
}

// ---- values ----
static bool Value(int option, char* v, size_t size) { v[0] = 0; if (!f4opt::Get(option, v, size)) return false; fovopt::Shown(f4opt::T().o[option].name, v, size); return true; }
static int Choice(const IngameShape& s, bool number, const char* v)   // which of the named steps a value is; a number: the nearest
{
    int at = -1; double best = 1e300; size_t n; for (int c = 0; c < 8; ++c) { const char* p = IngamePart(s.values, c, &n); if (!p) break; if (number) { const double d = fabs(atof(p) - atof(v)); if (d < best) { best = d; at = c; } } else if (strlen(v) == n && !_strnicmp(p, v, n)) return c; } return at;
}
static void NameOf(int option, const char* v, char* out, size_t size)   // a value as the window writes it
{
    F4RhiOptionInfo in = {}; in.size = sizeof in; if (!f4opt::Info(option, &in)) { out[0] = 0; return; } const IngameShape s = IngameShapeOf(option, in); size_t n = 0;
    if (s.movieType == 2) strcpy_s(out, size, v[0] && strcmp(v, "0") ? "On" : "Off"); else if (s.movieType == 1) { const int c = Choice(s, in.type == f4opt::SLIDER, v); const char* p = c < 0 ? nullptr : IngamePart(s.names, c, &n); if (p) strncpy_s(out, size, p, n); else strcpy_s(out, size, v); } else sprintf_s(out, size, "%s", v[0] ? v : "the game's own");
}
static bool AnyOf(char* names)   // "A/B/C": is one of them on? If not, `names` is left with the first
{
    if (!strchr(names, '/')) return false; bool on = false; char v[f4opt::VALUE];
    for (const char* p = names; p; ) { const char* e = strchr(p, '/'); char one[64]; strncpy_s(one, p, e ? (size_t)(e - p) : strlen(p)); p = e ? e + 1 : nullptr; const int i = f4opt::IndexOf(one); on |= i >= 0 && f4opt::Get(i, v, sizeof v) && v[0] && strcmp(v, "0"); }
    *strchr(names, '/') = 0; return on;
}
static bool Holds(const char* needs, char* missing, size_t size)   // false: `missing` says which condition is not met
{
    for (const char* p = needs; *p; ) { const char* e = strchr(p, '&'); char one[64]; strncpy_s(one, p, e ? (size_t)(e - p) : strlen(p)); p = e ? e + 1 : ""; if (AnyOf(one)) continue; char* want = strchr(one, '='); if (want) *want++ = 0; const int i = f4opt::IndexOf(one); char v[f4opt::VALUE]; if (i < 0 || !f4opt::Get(i, v, sizeof v)) continue;
        if (want ? !_stricmp(v, want) : v[0] && strcmp(v, "0")) continue; F4RhiOptionInfo in = {}; in.size = sizeof in; f4opt::Info(i, &in); char name[48] = "On"; if (want) NameOf(i, want, name, sizeof name); if (missing) sprintf_s(missing, size, want ? "Does nothing now. It needs \"%s\": %s." : "Does nothing now. It needs \"%s\".", IngameShapeOf(i, in).label, name); return false; }
    return true;
}
static void Started(int option, char* v, size_t size) { const f4opt::Option& o = f4opt::T().o[option]; F4RhiOptionInfo in = {}; in.size = sizeof in; if (!f4opt::Env(o.name, v, (DWORD)size)) strcpy_s(v, size, f4opt::Info(option, &in) ? in.builtin : ""); }   // what a restart option began this session with
static bool Waits(int option) { const f4opt::Option& o = f4opt::T().o[option]; if (!o.pending) return false; char a[f4opt::VALUE] = "", b[f4opt::VALUE] = ""; Started(option, a, sizeof a); f4opt::Get(option, b, sizeof b); return _stricmp(a, b) != 0; }
static int Waiting() { int n = 0; for (int i = 0; i < f4opt::Count(); ++i) n += Waits(i); return n; }

// ---- what the user does ----
struct In { int kind, device, code; float x, y; };   // 0 pressed, 1 still down, 2 let go, 3 the mouse moved by x, y, 4 the wheel (x: up or down), 5 the stick (code: 0 none, 1 up, 2 right, 3 down, 4 left)
struct Held { int device, code; float secs; };
static SRWLOCK lock = SRWLOCK_INIT; static std::vector<In> came; static std::vector<Held> held; static bool stickOut = false, rawMouse = false; static int cursorX = INT_MIN, cursorY = 0;
static bool open = false, holding = false, lettingGo = false; static void* told[8]; static int toldCount = 0; static int byDevice = -1, byCode = 0; static double shutAt = 0; static UINT64 upAt = 0;   // under `lock`
static void Hear(char* e)   // the queue's events since the last time, in order; under `lock`
{
    __try {
        for (int n = 0; e && n < 200; e = At<char*>(e, 0x18), ++n) {
            const int device = At<int>(e, 8), type = At<int>(e, 0x10); In i = { -1, device, 0, 0, 0 };
            if (type == 0) { i.code = At<int>(e, 0x30); const float value = At<float>(e, 0x38), secs = At<float>(e, 0x3c);
                if (device == 1 && i.code >= 0x800) { if (value == 0) continue; i.kind = 4; i.x = i.code == 0x800 ? 1.f : -1.f; }
                else { i.kind = value == 0 ? 2 : secs == 0 ? 0 : 1; size_t h = 0; while (h < held.size() && (held[h].device != device || held[h].code != i.code)) ++h; if (value == 0) { if (h < held.size()) held.erase(held.begin() + h); } else if (h < held.size()) held[h].secs = secs; else held.push_back({ device, i.code, secs }); } }
            else if (type == 1) { i.kind = 3; i.x = (float)At<int>(e, 0x38); i.y = (float)At<int>(e, 0x3c); rawMouse = true; }
            else if (type == 2) { const int x = At<int>(e, 0x38), y = At<int>(e, 0x3c); if (!rawMouse && cursorX != INT_MIN) { i.kind = 3; i.x = (float)(x - cursorX); i.y = (float)(y - cursorY); } cursorX = x; cursorY = y; }   // (only where the mouse does not tell its own movement)
            else if (type == 4) { if (At<int>(e, 0x30) != 0xb) continue; i.kind = 5; i.code = At<int>(e, 0x44); stickOut = At<float>(e, 0x38) != 0 || At<float>(e, 0x3c) != 0; }
            if (i.kind >= 0 && came.size() < 256) came.push_back(i);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { static int said = 0; if (said++ < 3) Log("options window: an event could not be read"); }
}
struct Ear { virtual void Events(void* first) { Hear(static_cast<char*>(first)); } int last = -1; };   // as the game's own receivers are laid out: one function, then the number of the last event they had
static Ear ear; using HandOutFn = void (__fastcall*)(void* queue, void* receiver); static HandOutFn handOut = nullptr;
static void AddButton(void* queue, int device, int code, float value, float secs) { reinterpret_cast<void (*)(void*, int, int, int, float, float)>(Exe() + kAddButton)(queue, device, 0, code, value, secs); }

// The pause menu goes the way its movie sends it (0x140b7f6c0, call 0); first its settings are saved, as on the way back out of the page (0x140bbd100). Main thread, where the interface has its input.
static bool pauseAway = false;
// Over the main menu the settings page stays where it was behind the window, with the values it was given. They are given again the way its own "reset to defaults" shows new ones
// (each entry's value, then UpdateList with allowValueOverwrite on): the row that opened the window stands in its middle again, and DLSS and frame generation show what was chosen here.
// Main thread, before the frame's work begins.
static bool rowsOld = false;
static bool RowOf(UINT id, F4RhiMenuRow* r) { bool found = false; g_rowsQuiet = true; for (int page = 0; page < 2 && !found; ++page) for (int i = 0; i < 64 && !found; ++i) { r->size = sizeof *r; if (!IngameRow(i, r, page == 1)) break; found = r->id == id; } g_rowsQuiet = false; return found; }
static double AsNumber(const gamemenu::Value& v) { const UINT t = v.type & 0x8f; return t == 5 ? v.number : t == 4 ? (double)(UINT)v.whole : t == 3 ? (double)(int)v.whole : t == 2 ? (double)(v.whole & 1) : -1; }
static void RefreshRows()
{
    using gamemenu::Value; const auto Member = [](const Value& of, const char* name, Value* v) { return (of.type & 0x8f) >= 8 && of.owner && reinterpret_cast<bool (*)(void*, void*, const char*, Value*, bool)>(Exe() + RVA(0x20a8060))(of.owner, of.object, name, v, (of.type & 0x8f) == 10); };
    __try {
        char* const ui = static_cast<char*>(Global(classic::kUi)); if (!ui) return; const void* const* const name = reinterpret_cast<const void* const* (*)()>(Exe() + kMainName)(); const UINT n = At<UINT>(ui, 0x1a0); void** const menus = n && n < 64 ? At<void**>(ui, 0x190) : nullptr; char* menu = nullptr;
        for (UINT i = 0; menus && i < n; ++i) if (menus[i] && At<const void*>(menus[i], 0x50) == *name) menu = static_cast<char*>(menus[i]); if (!menu || !At<void*>(menu, 0x40)) return;
        Value panel, fader, list, rows; int changed = 0; const bool there = Member(At<Value>(menu, 0x20), "OptionsPanel_mc", &panel) && Member(panel, "Fader_mc", &fader) && Member(fader, "List_mc", &list) && Member(list, "entryList", &rows) && (rows.type & 0x8f) == 9;
        const UINT count = there ? reinterpret_cast<UINT (*)(void*, void*)>(Exe() + RVA(0x20a1e60))(rows.owner, rows.object) : 0;
        for (UINT i = 0; i < count && i < 128; ++i) {
            Value e, id, was; F4RhiMenuRow r; if (!reinterpret_cast<bool (*)(void*, void*, UINT, Value*)>(Exe() + RVA(0x20a5b50))(rows.owner, rows.object, i, &e)) continue;
            if (Member(e, "ID", &id) && AsNumber(id) >= kIngameIdBase && RowOf((UINT)AsNumber(id), &r) && Member(e, "value", &was) && AsNumber(was) != r.value) { gamemenu::Number(e, "value", r.value); ++changed; }
            gamemenu::Release(was); gamemenu::Release(id); gamemenu::Release(e);
        }
        if (changed) { Value yes; yes.type = 2; yes.whole = 1; gamemenu::Set(list, "allowValueOverwrite", yes); reinterpret_cast<bool (*)(void*, void*, Value*, const char*, const Value*, size_t, bool)>(Exe() + RVA(0x20b1d20))(list.owner, list.object, nullptr, "UpdateList", nullptr, 0, (list.type & 0x8f) == 10); yes.whole = 0; gamemenu::Set(list, "allowValueOverwrite", yes); }
        if (there) g_openerMoved = false; Log("options window: the settings page behind it: %s, %u rows, %d shown anew", there ? "found" : "not found", count, changed);
        gamemenu::Release(rows); gamemenu::Release(list); gamemenu::Release(fader); gamemenu::Release(panel);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("options window: the settings page behind it could not be brought up to date"); }
}
static void ClosePause()
{
    __try {
        char* const ui = static_cast<char*>(Global(classic::kUi)); void* const messages = Global(kMessages); if (!ui || !messages) return; const void* const* const name = reinterpret_cast<const void* const* (*)()>(Exe() + kPauseName)(); const UINT n = At<UINT>(ui, 0x1a0); void** const list = n && n < 64 ? At<void**>(ui, 0x190) : nullptr;
        for (UINT i = 0; list && i < n; ++i) if (list[i] && At<const void*>(list[i], 0x50) == *name) { reinterpret_cast<void (*)(void*)>(Exe() + kSaveSettings)(list[i]); reinterpret_cast<void (*)(void*, const void*, int)>(Exe() + kAddMessage)(messages, name, 3); Log("options window: the pause menu is closed, its settings saved"); return; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("options window: the pause menu could not be closed"); }
}

static void __fastcall HandOut(void* queue, void* receiver)
{
    bool pass = true, pause = false;
    AcquireSRWLockExclusive(&lock);
    handOut(queue, &ear);   // ours first; each event reaches us once
    if (open || holding) {
        if (lettingGo) { lettingGo = false; for (const Held& h : held) if (h.device >= 0 && h.device <= 2) AddButton(queue, h.device, h.code, 0, h.secs); if (stickOut) reinterpret_cast<void (*)(void*, int, int, float, float, int, int)>(Exe() + kAddStick)(queue, 0, 0xb, 0, 0, 0, 0); }
        bool seen = false; for (int i = 0; i < toldCount; ++i) seen = seen || told[i] == receiver;
        if (seen || toldCount == 8) { pass = false; At<UINT>(receiver, 8) = At<UINT>(queue, VER(0xef0, 0x1490)); }   // as 0x141b2d3a0: what has come so far is never told to it
        else told[toldCount++] = receiver;   // once more: it hears that every key is up
        if (holding && !open) { bool down = false; for (const Held& h : held) down = down || (h.device == byDevice && h.code == byCode); if (down && NowMs() - shutAt < 1500) upAt = 0; else if (!upAt) upAt = g_presentIndex + 1; else if (g_presentIndex > upAt) holding = false; came.clear(); }   // up: two presents more, until every receiver has passed over that too
    } else {
        came.clear();
    }
    pause = pauseAway && OnMainThread() && receiver == Global(classic::kUi); if (pause) pauseAway = false;
    ReleaseSRWLockExclusive(&lock);
    if (pause) ClosePause();
    if (pass) handOut(queue, receiver);
}

// ---- open and shut ----
static int state = -1; static bool dead = false;   // state 1: the game's input is ours to take
static bool Ready() { if (state < 0) state = EnvIs("F4RHI_OPTIONS_WINDOW", "2") ? 1 : 0; return state == 1 && !dead; }
static void Start()   // once, at the first present
{
    if (!IngameAsked()) { state = 0; return; }
    if (EnvIs("F4RHI_OPTIONS_WINDOW", "0")) { state = 0; Log("options window: off (F4RHI_OPTIONS_WINDOW=0): all rows stand in Settings > Display"); return; } if (EnvIs("F4RHI_OPTIONS_WINDOW", "2")) { state = 1; return; }
    const IMAGE_NT_HEADERS* const nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(Exe() + reinterpret_cast<const IMAGE_DOS_HEADER*>(Exe())->e_lfanew); state = 0; if (!GameKnown()) return;
    static const unsigned char first[] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20 }, add[] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10 }, save[] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x40 };
    static const unsigned char add2[] = { 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18 }, save2[] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };   // 1.11.240: the same functions, other registers saved first
    if (memcmp(Exe() + kAddButton, VER(add, add2), sizeof add) || memcmp(Exe() + kSaveSettings, VER(save, save2), sizeof save)) { Log("options window: not the executable that was expected: no window, all rows stand in Settings > Display"); return; }
    if (detour::Entry("the options window: the game's input", kHandOut, first, sizeof first, reinterpret_cast<void*>(HandOut), reinterpret_cast<void**>(&handOut))) { state = 1; Log("options window: ready: Settings > Display > Afterglow options, or F10 in play"); }
}
enum { kNowhere, kMainMenu, kPauseMenu, kPlay };
static int WhereWeAre()
{
    if (!handOut) return kMainMenu;   // (an offline test)
    __try { if (classic::MenuNamed(kLoadingName)) return kNowhere; if (classic::MenuNamed(kMainName)) return kMainMenu; char* const p = static_cast<char*>(Global(classic::kPlayer)); const bool world = p && At<void*>(p, 0xb8); if (classic::MenuNamed(kPauseName)) return world ? kPauseMenu : kNowhere; return world && !classic::MenuOpen() ? kPlay : kNowhere; } __except (EXCEPTION_EXECUTE_HANDLER) { return kNowhere; }
}
struct Hit { RECT r; int kind, at, choice; }; static std::vector<Hit> hits;   // what the mouse can point at. kind 0 a page, 1 a row, 2 one of its choices, 3 its slider, 4 reset, 5 close
static int tab = 0, row = 0; static bool dirty = true, world = false, frozen = false, byPad = false, arrow = false; static int resetAsked = -1; static float mx = 0, my = 0;
static void Get(const char* name, char* v, size_t n) { if (!f4opt::Get(f4opt::IndexOf(name), v, n)) v[0] = 0; }
static bool drag = false; static Hit dragged;   // a slider held by the mouse
static bool Open(bool row_)
{
    if (!Ready() || open) return false; const int at = WhereWeAre(); if (at == kNowhere) { Log("options window: not here (a menu of the game's or a loading screen is up)"); return false; }
    Arrange(); world = at != kMainMenu; rowsOld = !world; if (row_) { tab = 0; row = 0; } dirty = true; resetAsked = -1; arrow = false;
    AcquireSRWLockExclusive(&lock); open = true; holding = false; lettingGo = true; toldCount = 0; came.clear(); drag = false; hits.clear(); pauseAway = at == kPauseMenu; ReleaseSRWLockExclusive(&lock);
    Log("options window: opened from %s", at == kPlay ? "play" : at == kPauseMenu ? "the pause menu" : "the main menu"); return true;
}
static void Shut(int device, int code)
{
    AcquireSRWLockExclusive(&lock); open = false; holding = true; byDevice = device; byCode = code; shutAt = NowMs(); upAt = 0;
    rowsOld = !world;
    ReleaseSRWLockExclusive(&lock);
    F4RHI_OptionsFlush(); Log("options window: closed");
}
// At the very start of a frame of the game's (Main::OnIdle), before it asks whether time runs: the same flag as its console's "tfc 1" sets.
static void FrameStart()
{
    if (state != 1 || !handOut) return; if (rowsOld) { rowsOld = false; RefreshRows(); } if (!open && !frozen) return;
    __try { char* const m = static_cast<char*>(Global(kMain)); if (!m) return; bool& stopped = At<bool>(m, 0x2a); if (open && world && !stopped) { stopped = true; frozen = true; } else if (!open && frozen) { stopped = false; frozen = false; } } __except (EXCEPTION_EXECUTE_HANDLER) { frozen = false; }
}

// ---- the picture ----
// Drawn by the processor into one bitmap: shapes by hand (Shape, soft edges and gradients), words by GDI over them. The colours are those of
// the mod's banner: soot, burnt wood, firelight. The strip at the top is cut out of the banner itself (banner.jpg beside the DLL's other
// files); without the file the name stands there in words. The page's rows scroll when there are more than fit.
enum { kW = 1880, kH = 1690, kTop = 214, kNav = 412, kRowsTop = 236, kRowsEnd = 1176, kFoot = 1560 };   // at 2160 lines: the strip, the pages' column, the rows' window, the bottom line
static float s = 1; static int W = 0, H = 0, X = 0, Y = 0; static HDC dc = nullptr; static HBITMAP bitmap = nullptr; static UINT* px = nullptr; static HFONT fTitle, fTab, fHead, fRow, fBold, fText;
static std::vector<UINT> ground; static bool strip = false; static int scroll = 0, scrollMost = 0; static bool follow = true; static RECT clip = {};   // ground: everything that never changes; scroll: in pixels
enum : COLORREF { cText = RGB(246, 231, 207), cDim = RGB(184, 160, 131), cOff = RGB(116, 99, 82), cFire = RGB(255, 170, 72), cHot = RGB(226, 96, 22), cEdge = RGB(128, 78, 36), cSeg = RGB(52, 36, 25), cPit = RGB(20, 13, 9), cDark = RGB(34, 16, 5), cNote = RGB(255, 208, 112), cDead = RGB(84, 68, 54), cDead2 = RGB(66, 53, 43) };
static int S(double v) { return (int)(v * s + 0.5); }
static RECT Box(int x, int y, int w, int h) { return { x, y, x + w, y + h }; }
static UINT Mix(UINT a, COLORREF c, float t) { const auto m = [t](int x, int y) { return (UINT)(x + (y - x) * t + 0.5f); }; return m(a >> 16 & 255, GetRValue(c)) << 16 | m(a >> 8 & 255, GetGValue(c)) << 8 | m(a & 255, GetBValue(c)); }
static COLORREF Between(COLORREF a, COLORREF b, float t) { const auto m = [t](int x, int y) { return (int)(x + (y - x) * t + 0.5f); }; return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b))); }
// A rounded box from colour a (top) to b (bottom), or left to right; strength 0..1; line > 0: only its outline, that wide.
static void Shape(const RECT& r, float round, COLORREF a, COLORREF b, float strength = 1, bool across = false, float line = 0)
{
    GdiFlush(); const float hw = (r.right - r.left) * 0.5f, hh = (r.bottom - r.top) * 0.5f, cx = r.left + hw, cy = r.top + hh; if (hw <= 0 || hh <= 0) return; if (round > hw) round = hw; if (round > hh) round = hh;
    const int x0 = (std::max)(r.left, clip.left), x1 = (std::min)(r.right, clip.right), y0 = (std::max)(r.top, clip.top), y1 = (std::min)(r.bottom, clip.bottom);
    for (int y = y0; y < y1; ++y) {
        const float qy = fabsf(y + 0.5f - cy) - (hh - round); UINT* const o = px + (size_t)y * W; COLORREF c = across ? a : Between(a, b, (y - r.top + 0.5f) / (hh * 2));
        for (int x = x0; x < x1; ++x) {
            const float qx = fabsf(x + 0.5f - cx) - (hw - round), ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0; float d = (ox > 0 && oy > 0 ? sqrtf(ox * ox + oy * oy) : ox + oy) + (std::min)((std::max)(qx, qy), 0.f) - round;
            if (line > 0) d = fabsf(d + line * 0.5f) - line * 0.5f; const float in = 0.5f - d; if (in <= 0) continue; if (across) c = Between(a, b, (x - r.left + 0.5f) / (hw * 2)); o[x] = Mix(o[x], c, (in < 1 ? in : 1) * strength); }
    }
}
static void Light(float cx, float cy, float reach, COLORREF c, float strength)   // a soft round glow
{
    GdiFlush(); const int x0 = (std::max)((LONG)(cx - reach), clip.left), x1 = (std::min)((LONG)(cx + reach) + 1, clip.right), y0 = (std::max)((LONG)(cy - reach), clip.top), y1 = (std::min)((LONG)(cy + reach) + 1, clip.bottom);
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) { const float dx = (x + 0.5f - cx) / reach, dy = (y + 0.5f - cy) / reach, t = 1 - dx * dx - dy * dy; if (t > 0) { UINT& o = px[(size_t)y * W + x]; o = Mix(o, c, t * t * strength); } }
}
static void Clip(const RECT& r) { clip = r; SelectClipRgn(dc, nullptr); IntersectClipRect(dc, r.left, r.top, r.right, r.bottom); }
static void Put(HFONT f, COLORREF c, RECT r, const char* t, UINT how = 0) { SelectObject(dc, f); SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT); DrawTextA(dc, t, -1, &r, how | DT_NOPREFIX | ((how & DT_WORDBREAK) ? 0u : (UINT)(DT_SINGLELINE | DT_VCENTER))); }
static int Wide(HFONT f, const char* t) { SelectObject(dc, f); SIZE z = {}; GetTextExtentPoint32A(dc, t, (int)strlen(t), &z); return z.cx; }
static void Head(COLORREF c, const RECT& r, const char* t) { char up[64]; size_t n = 0; for (; t[n] && n < sizeof up - 1; ++n) up[n] = (char)toupper((unsigned char)t[n]); up[n] = 0; SetTextCharacterExtra(dc, S(3)); Put(fHead, c, r, up); SetTextCharacterExtra(dc, 0); }
static const char* Face()   // Segoe UI is Windows' own; under Proton that name can stand for a face with serifs, so what the system really gives is asked for
{
    static char name[LF_FACESIZE] = ""; if (name[0]) return name; strcpy_s(name, "Segoe UI");
    for (const char* n : { "Segoe UI", "Noto Sans", "Open Sans", "Arial", "Liberation Sans", "DejaVu Sans", "Tahoma", "Verdana" }) {
        HFONT f = CreateFontA(-32, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, n); if (!f) continue; HGDIOBJ was = SelectObject(dc, f);
        char got[128] = ""; unsigned char panose[10] = {}; std::vector<BYTE> room(GetOutlineTextMetricsA(dc, 0, nullptr)); if (room.size() >= sizeof(OUTLINETEXTMETRICA)) { auto* m = reinterpret_cast<OUTLINETEXTMETRICA*>(room.data()); m->otmSize = (UINT)room.size(); if (GetOutlineTextMetricsA(dc, (UINT)room.size(), m)) { memcpy(panose, &m->otmPanoseNumber, 10); strncpy_s(got, reinterpret_cast<const char*>(m) + (size_t)m->otmpFamilyName, _TRUNCATE); } }
        SelectObject(dc, was); DeleteObject(f); const bool plain = got[0] && !strstr(got, "Serif") && !strstr(got, "Times") && !strstr(got, "Roman") && !(panose[0] == 2 && panose[1] >= 2 && panose[1] <= 10);
        Log("options window: the face \"%s\" is %s here (%u %u)%s", n, got[0] ? got : "a bitmap", panose[0], panose[1], plain ? ": taken" : ""); if (plain) { strcpy_s(name, n); break; }
    }
    return name;
}
static HFONT Font(double h, int weight) { return CreateFontA(-S(h), 0, 0, 0, weight, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, Face()); }
static void Ground()   // what stands behind every page
{
    const RECT all = { 0, 0, W, H }; Clip(all); Shape(all, 0, RGB(34, 23, 16), RGB(13, 9, 7)); const int top = S(kTop); strip = false;
    wchar_t file[MAX_PATH]; const DWORD n = F4WhereW(F4Self(), file, MAX_PATH); wchar_t* const name = n && n < MAX_PATH ? wcsrchr(file, L'\\') : nullptr; std::vector<unsigned char> pic; UINT w = 0, h = 0;
    if (name && name + 12 < file + MAX_PATH) { wcscpy_s(name + 1, MAX_PATH - (name + 1 - file), L"banner.jpg"); if (n11::ReadPicture(file, (UINT)W, 1u << 14, pic, w, h) && w == (UINT)W) { const int from = (int)(h * 0.055f); strip = true;
        for (int y = 0; y < top && y + from < (int)h; ++y) { const unsigned char* q = pic.data() + (size_t)(y + from) * w * 4; const float low = (float)y / top, fade = low > 0.86f ? (low - 0.86f) / 0.14f : 0; for (int x = 0; x < W; ++x, q += 4) { UINT& o = px[(size_t)y * W + x]; const UINT there = o; o = Mix((UINT)q[0] << 16 | (UINT)q[1] << 8 | q[2], RGB(there >> 16 & 255, there >> 8 & 255, there & 255), fade * fade * 0.6f); } } } }
    if (!strip) { Light(W * 0.3f, top * 0.4f, W * 0.4f, cHot, 0.35f); Put(fTitle, cText, Box(S(48), 0, W, top), "Afterglow"); }
    Shape(Box(0, top, S(kNav), H - top), 0, RGB(10, 7, 5), RGB(10, 7, 5), 0.45f); Light(0, (float)H, (float)S(700), cHot, 0.16f); Shape(Box(0, top, W, S(3)), 0, cHot, cFire, 0.9f, true); Shape(Box(S(kNav), top, S(2), H - top), 0, cEdge, RGB(40, 26, 16), 0.8f);
    Shape(all, 0, cEdge, cEdge, 1, false, (float)(S(3) > 1 ? S(3) : 1)); GdiFlush(); ground.assign(px, px + (size_t)W * H);
}
static bool Fit(int w, int h)   // the window's size and place in a picture of w x h; under the frame counter where that is on
{
    char c[64]; const DWORD n = f4opt::Env("F4RHI_COUNTER", c, sizeof c); const bool counter = n && (n >= sizeof c || strcmp(c, "0")); float want = h / 2160.f; const int top = counter ? 314 : (int)(185 * want), room = h - top - (int)(24 * want); if (want * kH > room) want = (float)room / kH; if (want * kW > w * 0.6f) want = w * 0.6f / kW; if (want < 0.25f) return false;
    X = (int)(60 * h / 2160.f); if (Y != top) { Y = top; dirty = true; } if (px && fabsf(want - s) < 0.001f) return true;
    s = want; W = S(kW); H = S(kH); dirty = true; if (!dc) dc = CreateCompatibleDC(nullptr); BITMAPINFO b = {}; b.bmiHeader = { sizeof b.bmiHeader, W, -H, 1, 32 }; UINT* bits = nullptr; HBITMAP m = CreateDIBSection(dc, &b, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0); if (!dc || !m || !bits) { dead = true; return false; }
    SelectObject(dc, m); if (bitmap) DeleteObject(bitmap); bitmap = m; px = bits; for (HFONT* f : { &fTitle, &fTab, &fHead, &fRow, &fBold, &fText }) if (*f) DeleteObject(*f);
    fTitle = Font(76, FW_BOLD); fTab = Font(33, FW_SEMIBOLD); fHead = Font(24, FW_BOLD); fRow = Font(33, FW_NORMAL); fBold = Font(33, FW_SEMIBOLD); fText = Font(28, FW_NORMAL); Ground(); follow = true; return true;
}
static void Catch(RECT r, int kind, int at, int choice) { if (r.left < clip.left) r.left = clip.left; if (r.top < clip.top) r.top = clip.top; if (r.right > clip.right) r.right = clip.right; if (r.bottom > clip.bottom) r.bottom = clip.bottom; if (r.left < r.right && r.top < r.bottom) hits.push_back({ r, kind, at, choice }); }   // only what is to be seen can be pointed at
static void Control(const Line& l, int at, const RECT& r, bool live)   // the right-hand side of a row: a switch, its choices side by side, or a slider with its number
{
    F4RhiOptionInfo in = {}; in.size = sizeof in; f4opt::Info(l.option, &in); const IngameShape sh = IngameShapeOf(l.option, in); char v[f4opt::VALUE]; Value(l.option, v, sizeof v); const int right = r.right - S(20), mid = (r.top + r.bottom) / 2; const COLORREF hot = live ? cHot : cDead2, fire = live ? cFire : cDead;
    if (sh.movieType == 0) {
        Put(fBold, live ? cText : cOff, { right - S(120), r.top, right, r.bottom }, v[0] ? v : "-", DT_RIGHT); const RECT track = Box(right - S(140 + 420), mid - S(5), S(420), S(10)); double x = sh.hi > sh.lo ? (atof(v) - sh.lo) / (sh.hi - sh.lo) : 0; x = x < 0 || !v[0] ? 0 : x > 1 ? 1 : x; const int k = track.left + (int)(x * (track.right - track.left));
        Shape(track, (float)S(5), cPit, cSeg); if (k > track.left) Shape({ track.left, track.top, k, track.bottom }, (float)S(5), hot, fire, 1, true); if (live && at == row) Light((float)k, (float)mid, (float)S(38), cHot, 0.55f); Shape(Box(k - S(14), mid - S(14), S(28), S(28)), (float)S(14), live ? RGB(255, 236, 204) : cOff, live ? cFire : cDead); Catch({ track.left - S(8), r.top, track.right + S(8), r.bottom }, 3, at, 0); return; }
    if (sh.movieType == 2) {
        const bool on = v[0] && strcmp(v, "0"); const RECT b = Box(right - S(92), mid - S(22), S(92), S(44)); if (on && live) Light((b.left + b.right) * 0.5f, (float)mid, (float)S(76), cHot, 0.35f); if (on) Shape(b, (float)S(22), fire, hot); else Shape(b, (float)S(22), cPit, cSeg); if (!on) Shape(b, (float)S(22), cEdge, cEdge, live ? 0.9f : 0.4f, false, (float)(S(2) > 1 ? S(2) : 1));
        Shape(Box(on ? b.right - S(40) : b.left + S(4), mid - S(18), S(36), S(36)), (float)S(18), !live ? cOff : on ? RGB(255, 246, 228) : cDim, !live ? cOff : on ? RGB(255, 222, 170) : RGB(140, 118, 94)); Put(fText, live ? on ? cText : cDim : cOff, { b.left - S(120), r.top, b.left - S(18), r.bottom }, on ? "On" : "Off", DT_RIGHT); Catch({ b.left - S(80), r.top, r.right, r.bottom }, 2, at, on ? 0 : 1); return; }
    char name[8][40]; int n = 0, wide = 0, w[8], pad = S(36); for (size_t len; n < 8; ++n) { const char* p = IngamePart(sh.names, n, &len); if (!p) break; strncpy_s(name[n], p, len < 39 ? len : 39); }
    for (int i = 0; i < n; ++i) wide += w[i] = Wide(fText, name[i]); if (n && wide + n * pad > S(830)) pad = (S(830) - wide) / n; const int now = Choice(sh, in.type == f4opt::SLIDER, v); int x = right - wide - n * pad; const RECT all = { x - S(4), r.top + S(7), right + S(4), r.bottom - S(7) }; Shape(all, (float)S(12), cPit, cSeg);
    for (int i = 0; i < n; ++i) { const RECT b = { x, r.top + S(11), x + w[i] + pad, r.bottom - S(11) }; if (i == now) Shape(b, (float)S(9), fire, hot); Put(fText, i != now ? (live ? cDim : cOff) : live ? cDark : cText, b, name[i], DT_CENTER); Catch({ b.left, r.top, b.right, r.bottom }, 2, at, i); x = b.right; }
}
static void Button(const RECT& r, const char* t, bool chosen, bool asks) { if (chosen) { Light((r.left + r.right) * 0.5f, (r.top + r.bottom) * 0.5f, (float)S(170), cHot, 0.35f); Shape(r, (float)S(12), cFire, cHot); } else { Shape(r, (float)S(12), cSeg, RGB(34, 23, 16)); Shape(r, (float)S(12), cEdge, cEdge, 0.9f, false, (float)(S(2) > 1 ? S(2) : 1)); } Put(fBold, chosen ? cDark : asks ? cNote : cText, r, t, DT_CENTER); }
static const char* Trouble(const char* name);   // options_glue's side of it: why something that is on does nothing, or null
static void Draw()
{
    const RECT all = { 0, 0, W, H }; GdiFlush(); if (ground.size() == (size_t)W * H) memcpy(px, ground.data(), ground.size() * 4); Clip(all); hits.clear(); const std::vector<Line>& page = lines[tab]; const int n = (int)page.size();
    if (world) { const char* const t = "The world stands still"; const int w = Wide(fText, t); const RECT b = Box(W - S(40) - w - S(44), S(28), w + S(44), S(52)); Shape(b, (float)S(26), cPit, cPit, 0.62f); Put(fText, cText, b, t, DT_CENTER); }
    // the pages, one under the other
    for (int i = 0; i < kTabCount; ++i) { const RECT b = Box(S(16), S(kTop + 26 + i * 88), S(kNav - 32), S(78)); if (i == tab) { Light((float)b.left, (b.top + b.bottom) * 0.5f, (float)S(230), cHot, 0.35f); Shape(b, (float)S(12), RGB(112, 58, 20), RGB(58, 34, 20), 0.95f, true); Shape(Box(b.left, b.top + S(12), S(7), S(54)), (float)S(3), cFire, cHot); }
        Put(fTab, i == tab ? cText : cDim, { b.left + S(30), b.top, b.right, b.bottom }, kTabs[i]); hits.push_back({ b, 0, i, 0 });
        if (const char* const lead = kLead[i]) { char v[f4opt::VALUE]; Get(lead, v, sizeof v); const bool on = v[0] && strcmp(v, "0"); const float cx = (float)(b.right - S(26)), cy = (b.top + b.bottom) * 0.5f; if (on) Light(cx, cy, (float)S(26), cFire, 0.7f); Shape(Box((int)cx - S(8), (int)cy - S(8), S(16), S(16)), (float)S(8), on ? cFire : cPit, on ? cFire : cPit); if (!on) Shape(Box((int)cx - S(8), (int)cy - S(8), S(16), S(16)), (float)S(8), cOff, cOff, 1, false, (float)(S(2) > 1 ? S(2) : 1)); } }
    // the rows
    const int rh = S(66), hh = S(62), left = S(kNav + 24), right = W - S(24), room = S(kRowsEnd - kRowsTop); int tall = 0, at0 = 0, at1 = 0; for (int i = 0; i < n; ++i) { const bool head = !i || strcmp(page[i].head, page[i - 1].head); const int from = tall; if (head) tall += hh; if (i == row) { at0 = from; at1 = tall + rh; } tall += rh; }
    scrollMost = tall > room ? tall - room : 0; if (follow && row < n) { if (at1 - scroll > room) scroll = at1 - room; if (at0 < scroll) scroll = at0; } if (scroll > scrollMost) scroll = scrollMost; if (scroll < 0) scroll = 0; follow = false; const RECT view = { left, S(kRowsTop), right, S(kRowsEnd) }; Clip(view); const int edge = scrollMost ? right - S(26) : right; int y = view.top - scroll;
    for (int i = 0; i < n; ++i) {
        const Line& l = page[i]; if (!i || strcmp(l.head, page[i - 1].head)) { if (y + hh > view.top && y < view.bottom) { Head(cFire, Box(left + S(20), y + S(12), S(900), hh - S(12)), l.head); Shape(Box(left + S(20), y + hh - S(3), edge - left - S(20), S(2)), 0, cEdge, RGB(34, 23, 16), 0.9f, true); } y += hh; }
        if (y + rh <= view.top || y >= view.bottom) { y += rh; continue; }
        F4RhiOptionInfo in = {}; in.size = sizeof in; f4opt::Info(l.option, &in); const bool live = Holds(l.needs, nullptr, 0), waits = Waits(l.option); const RECT r = { left, y, edge, y + rh }; const char* label = IngameShapeOf(l.option, in).label;
        if (i == row) { Shape({ r.left, r.top + S(2), r.right, r.bottom - S(2) }, (float)S(12), RGB(96, 54, 24), RGB(48, 31, 21), 0.85f, true); Shape(Box(r.left, r.top + S(14), S(6), rh - S(28)), (float)S(3), cFire, cHot); } Catch(r, 1, i, 0);
        const int lx = left + S(24 + 34 * l.depth); HFONT const f = i == row ? fBold : fRow; Put(f, live ? cText : cOff, { lx, r.top, edge, r.bottom }, label);
        if (in.cls == f4opt::RESTART) Put(fHead, waits ? cNote : cOff, { lx + Wide(f, label) + S(16), r.top + S(4), edge, r.bottom }, waits ? "after a restart" : "restart"); Control(l, i, r, live); y += rh;
    }
    if (scrollMost) { const RECT bar = { right - S(10), view.top + S(6), right, view.bottom - S(6) }; const int h = bar.bottom - bar.top, k = (std::max)(S(60), (int)((INT64)h * room / tall)), t = bar.top + (int)((INT64)(h - k) * scroll / scrollMost); Shape(bar, (float)S(5), cPit, cPit); Shape({ bar.left, t, bar.right, t + k }, (float)S(5), cFire, cHot); Catch({ bar.left - S(12), bar.top, bar.right, bar.bottom }, 6, 0, k); }
    Clip(all);
    if (kLead[tab]) { const char* const t = "Experimental: heavy, may show glitches"; const int w = Wide(fHead, t) + S(36); const RECT b = Box(right - S(40) - w, S(kRowsTop) + S(8), w, S(42)); if (scroll < S(20)) { Shape(b, (float)S(21), cPit, cPit); Shape(b, (float)S(21), cNote, cNote, 0.9f, false, (float)(S(2) > 1 ? S(2) : 1)); Put(fHead, cNote, b, t, DT_CENTER); } }   // these two pages
    // what the chosen row does
    const RECT box = Box(left, S(kRowsEnd + 18), right - left, S(kFoot - kRowsEnd - 36)); Shape(box, (float)S(16), RGB(22, 15, 11), RGB(28, 19, 14), 0.94f); Shape(box, (float)S(16), cEdge, cEdge, 0.6f, false, (float)(S(2) > 1 ? S(2) : 1)); const int bx = box.left + S(26), bw = box.right - box.left - S(52);
    if (row < n) {
        const Line& l = page[row]; F4RhiOptionInfo in = {}; in.size = sizeof in; f4opt::Info(l.option, &in); char t[256], d[48], miss[160] = ""; NameOf(l.option, in.builtin, d, sizeof d); Put(fBold, cFire, Box(bx, box.top + S(14), bw, S(46)), IngameShapeOf(l.option, in).label); sprintf_s(t, "Default: %s", in.builtin[0] ? d : "the game's own"); Put(fText, cDim, Box(bx, box.top + S(14), bw, S(46)), t, DT_RIGHT);
        Put(fText, cText, Box(bx, box.top + S(66), bw, S(148)), in.description, DT_WORDBREAK); sprintf_s(t, "Cost: %s", l.cost); Put(fText, cDim, Box(bx, box.top + S(218), bw, S(76)), t, DT_WORDBREAK);
        char metal[8]; Get("F4RHI_METAL", metal, sizeof metal); char value[f4opt::VALUE]; Value(l.option, value, sizeof value); if (!strcmp(in.name, "F4RHI_RTREFLECT") && !_stricmp(value, "metal") && strcmp(metal, "1")) strcpy_s(miss, "The choice Metal needs \"Metal surfaces\", which is off.");
        const bool live = Holds(l.needs, miss[0] ? nullptr : miss, sizeof miss); const char* const trouble = live && value[0] && strcmp(value, "0") ? Trouble(in.name) : nullptr; const char* note = !live || miss[0] ? miss : trouble ? trouble : Waits(l.option) ? "Changed. It takes effect when the game is started again." : in.envSet ? "The start file of the game sets this too, and wins at the next start." : in.cls == f4opt::RESTART ? "Takes effect when the game is started again." : "Takes effect at once."; Put(fText, live && !miss[0] && !trouble && !Waits(l.option) ? cDim : cNote, Box(bx, box.bottom - S(52), bw, S(40)), note);
    } else Put(fText, cText, Box(bx, box.top + S(20), bw, S(200)), row == n ? (tab == kTabCount - 1 ? "Puts every row of this page back to its default, except the fields of view." : "Puts every row of this page back to its default.") : world ? "Back to the game. Everything is saved." : "Back to the menu. Everything is saved.", DT_WORDBREAK);
    // the bottom line, and under the pages what waits
    char t[96]; const int w = Waiting(); if (w) sprintf_s(t, w == 1 ? "1 change waits for a restart" : "%d changes wait for a restart", w); else strcpy_s(t, "Changes are saved as you make them"); const RECT side = Box(S(32), S(kFoot - 130), S(kNav - 56), S(110)); Put(fText, w ? cNote : cDim, side, t, DT_WORDBREAK);
    const char* const reset = resetAsked == tab ? "Once more to reset" : "Reset this page"; const int cw = Wide(fBold, "Close") + S(80), rw = Wide(fBold, "Once more to reset") + S(64); const RECT c = Box(right - cw, S(kFoot + 16), cw, S(74)), rs = Box(c.left - S(18) - rw, S(kFoot + 16), rw, S(74));
    Button(rs, reset, row == n, resetAsked == tab); hits.push_back({ rs, 4, n, 0 }); Button(c, "Close", row == n + 1, false); hits.push_back({ c, 5, n + 1, 0 });
    Put(fHead, cOff, Box(left, S(kFoot + 10), S(820), S(40)), "Costs: RTX 5090 at 4K, unless noted."); Put(fHead, cOff, Box(left, S(kFoot + 48), S(820), S(40)), byPad ? "Stick: choose, change   LB, RB: page   B: close" : "Arrows: choose, change   Tab: page   Esc: close"); GdiFlush();
}

// ---- doing it ----
static void Change(const Line& l, double to) { if (!Holds(l.needs, nullptr, 0)) return; F4RHI_OptionsMenuChange(kIngameIdBase + (unsigned)l.option, to); dirty = true; }
static void Step(int way, bool round)   // the chosen row's value one step on; round: from the last choice to the first
{
    const Line& l = lines[tab][row]; F4RhiOptionInfo in = {}; in.size = sizeof in; f4opt::Info(l.option, &in); const IngameShape sh = IngameShapeOf(l.option, in); char v[f4opt::VALUE]; Value(l.option, v, sizeof v);
    if (sh.movieType == 2) { const bool on = v[0] && strcmp(v, "0"); if (round || on != (way > 0)) Change(l, on ? 0 : 1); return; }
    if (sh.movieType == 1) { int n = 0; size_t len; while (n < 8 && IngamePart(sh.values, n, &len)) ++n; const int now = Choice(sh, in.type == f4opt::SLIDER, v); int to = now < 0 ? 0 : now + way; if (round && to >= n) to = 0; if (to >= 0 && to < n && to != now) Change(l, to); return; }
    if (round) return; const double x = ((v[0] ? atof(v) : sh.lo) + way * sh.step - sh.lo) / (sh.hi - sh.lo); Change(l, x < 0 ? 0 : x > 1 ? 1 : x);
}
static void Reset()
{
    if (resetAsked != tab) { resetAsked = tab; dirty = true; return; } resetAsked = -1; dirty = true; int n = 0;
    for (const Line& l : lines[tab]) { F4RhiOptionInfo in = {}; in.size = sizeof in; char v[f4opt::VALUE]; if (!f4opt::Info(l.option, &in) || !in.builtin[0] || !f4opt::Get(l.option, v, sizeof v) || !_stricmp(v, in.builtin) || (in.type == f4opt::SLIDER && atof(v) == atof(in.builtin))) continue; f4opt::Apply() = OptionApply; if (f4opt::Set(l.option, in.builtin, false)) ++n; }
    if (n) g_optionsSaveAt.store(GetTickCount64() + 1000, std::memory_order_relaxed); Log("options window: page \"%s\" reset: %d options changed", kTabs[tab], n);
}
static void Page(int to) { tab = (to + kTabCount) % kTabCount; row = 0; scroll = 0; follow = true; resetAsked = -1; dirty = true; drag = false; hits.clear(); }   // (what was under the mouse is not there any more)
enum { aNone, aUp, aDown, aLeft, aRight, aPress, aBack, aPrev, aNext, aReset };
static int Meaning(int device, int code)
{
    if (device == 2) switch (code) { case 1: return aUp; case 2: return aDown; case 4: return aLeft; case 8: return aRight; case 0x1000: return aPress; case 0x2000: return aBack; case 0x100: return aPrev; case 0x200: return aNext; case 0x4000: return aReset; }
    if (device == 0) switch (code) { case VK_UP: case 'W': return aUp; case VK_DOWN: case 'S': return aDown; case VK_LEFT: case 'A': return aLeft; case VK_RIGHT: case 'D': return aRight; case VK_RETURN: case VK_SPACE: case 'E': return aPress; case VK_ESCAPE: return aBack; case VK_PRIOR: return aPrev; case VK_NEXT: case VK_TAB: return aNext; case 'R': return aReset; }
    return aNone;
}
static void Do(int a, int device, int code)
{
    follow = true; const int n = (int)lines[tab].size(); if (a != aReset && !(a == aPress && row == n) && resetAsked >= 0) { resetAsked = -1; dirty = true; }
    switch (a) {
    case aUp: if (row > 0) row = row > n ? n - 1 : row - 1; dirty = true; break;
    case aDown: if (row < n) ++row; dirty = true; break;
    case aLeft: if (row < n) Step(-1, false); else row = n; dirty = true; break;
    case aRight: if (row < n) Step(1, false); else row = n + 1; dirty = true; break;
    case aPress: if (row < n) Step(1, true); else if (row == n) Reset(); else Shut(device, code); dirty = true; break;
    case aBack: Shut(device, code); break;
    case aPrev: Page(tab - 1); break; case aNext: Page(tab + 1); break; case aReset: Reset(); break;
    }
}
static const Hit* Under(int x, int y) { const Hit* found = nullptr; for (const Hit& h : hits) if (x >= h.r.left && x < h.r.right && y >= h.r.top && y < h.r.bottom) found = &h; return found; }   // (the last is the one on top)
static void Slide(const Hit& h) { if (h.kind == 6) { const int span = h.r.bottom - h.r.top - h.choice; const double t = span > 0 ? (my - h.r.top - h.choice * 0.5) / span : 0; scroll = (int)((t < 0 ? 0 : t > 1 ? 1 : t) * scrollMost); dirty = true; return; } const double x = (double)(mx - h.r.left) / (h.r.right - h.r.left); Change(lines[tab][h.at], x < 0 ? 0 : x > 1 ? 1 : x); }
static void Act(const std::vector<In>& list, double now)
{
    static int repDevice = -1, repCode = 0, stick = 0; static double repAt = 0; if (!open) return;
    for (const In& i : list) {
        if (!open) return; if (i.kind <= 2 && i.device == 2 && !byPad) { byPad = true; dirty = true; } if ((i.kind == 0 && i.device == 0) || i.kind == 3) if (byPad) { byPad = false; dirty = true; }
        if (i.kind == 3) { if (!arrow && !mx && !my) { mx = W * 0.5f; my = H * 0.4f; } arrow = true; mx += i.x; my += i.y; mx = mx < 0 ? 0 : mx > W - 2 ? (float)(W - 2) : mx; my = my < 0 ? 0 : my > H - 2 ? (float)(H - 2) : my; if (drag) { Slide(dragged); continue; } if (const Hit* h = Under((int)mx, (int)my)) if (h->kind && h->kind != 6 && h->at != row) { row = h->at; dirty = true; } continue; }
        if (i.kind == 4) { if (scrollMost) { scroll -= (int)(i.x * S(132)); scroll = scroll < 0 ? 0 : scroll > scrollMost ? scrollMost : scroll; dirty = true; continue; } const Hit* h = Under((int)mx, (int)my); if (arrow && h && h->kind == 3) Step(i.x > 0 ? 1 : -1, false); continue; }
        if (i.kind == 5) { const int a = i.code == 1 ? aUp : i.code == 2 ? aRight : i.code == 3 ? aDown : i.code == 4 ? aLeft : aNone; if (i.code != stick) { stick = i.code; repAt = now + 400; if (a) { if (!byPad) byPad = dirty = true; arrow = false; Do(a, 2, 0); } } else if (a && now >= repAt) { repAt = now + 80; Do(a, 2, 0); } continue; }
        if (i.device == 1) {
            if (i.code == 0 && i.kind == 2) drag = false; if (i.code != 0 || i.kind != 0) continue; const Hit* h = Under((int)mx, (int)my); if (!arrow || !h) continue; const Hit at = *h; if (at.kind != 4 && resetAsked >= 0) { resetAsked = -1; dirty = true; }
            if (at.kind == 0) { if (at.at != tab) Page(at.at); } else if (at.kind == 2) Change(lines[tab][at.at], at.choice); else if (at.kind == 3 || at.kind == 6) { drag = true; dragged = at; Slide(at); } else if (at.kind == 4) Reset(); else if (at.kind == 5) Shut(1, 0); continue; }
        const int a = Meaning(i.device, i.code); if (!a) continue;
        if (i.kind == 0) { repDevice = i.device; repCode = i.code; repAt = now + 400; arrow = false; Do(a, i.device, i.code); } else if (i.kind == 1 && a <= aRight && repDevice == i.device && repCode == i.code && now >= repAt) { repAt = now + 80; Do(a, i.device, i.code); }
    }
}

// ---- onto the screen ----
static std::vector<UINT> shown_; static ComPtr<ID3D11Texture2D> tex, tip; static ComPtr<ID3D11Device> of; static DXGI_FORMAT as = DXGI_FORMAT_UNKNOWN;
static USHORT half[256];
static void Convert(int kind, const UINT* from, int n, void* to)   // as the counter does (camera/path.inl): the back buffer holds the same signal values in every format
{
    if (kind == 4) { UINT64* o = static_cast<UINT64*>(to); for (int i = 0; i < n; ++i) { const UINT c = from[i]; o[i] = 0x3c00ull << 48 | (UINT64)half[c & 255] << 32 | (UINT64)half[c >> 8 & 255] << 16 | half[c >> 16 & 255]; } return; }
    UINT* o = static_cast<UINT*>(to); for (int i = 0; i < n; ++i) { const UINT c = from[i], r = c >> 16 & 255, g_ = c >> 8 & 255, b = c & 255; o[i] = kind == 1 ? 0xff000000u | b << 16 | g_ << 8 | r : kind == 3 ? 0xff000000u | c : 0xc0000000u | (b * 1023 / 255) << 20 | (g_ * 1023 / 255) << 10 | r * 1023 / 255; }
}
enum { kTipW = 32, kTipH = 48 };
static bool InArrow(int x, int y, bool* edge)   // the mouse arrow, drawn by rule: a slanted triangle with a black edge
{
    const auto in = [](int a, int b) { return a >= 0 && b >= 0 && b < 34 && a <= b * 0.68f && a <= (34 - b) * 1.9f; }; *edge = !(in(x - 2, y) && in(x + 2, y) && in(x, y - 2) && in(x, y + 2)); return in(x, y);
}
static void Give(const game::RendererData* rd)
{
    ComPtr<ID3D11Texture2D> bb; if (!rd || !rd->renderWindow[0].swapChain || FAILED(rd->renderWindow[0].swapChain->GetBuffer(0, IID_PPV_ARGS(&bb)))) return; D3D11_TEXTURE2D_DESC d; bb->GetDesc(&d); if (!Fit((int)d.Width, (int)d.Height)) return; if (X + W > (int)d.Width || Y + H > (int)d.Height) return;
    const int kind = d.Format == DXGI_FORMAT_R8G8B8A8_UNORM || d.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || d.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS ? 1 : d.Format == DXGI_FORMAT_R10G10B10A2_UNORM ? 2 : d.Format == DXGI_FORMAT_B8G8R8A8_UNORM ? 3 : d.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 4 : 0;
    ComPtr<ID3D11Device> dev; bb->GetDevice(&dev); ComPtr<ID3D11DeviceContext> cx; if (dev) dev->GetImmediateContext(&cx); if (!kind || !cx) { dead = true; Log("options window: the picture's format is %d: the window cannot be drawn; the rows stand in Settings > Display again", (int)d.Format); Shut(-1, 0); return; }
    if (kind == 4 && !half[255]) for (int i = 1; i < 256; ++i) { int e; const float m = frexpf(i / 255.0f, &e); half[i] = (USHORT)(((e + 14) << 10) + (int)((m * 2 - 1) * 1024 + 0.5f)); }
    static int tw = 0, th = 0; const UINT bytes = kind == 4 ? 8 : 4;
    if (!tex || of != dev || as != d.Format || tw != W || th != H) { of = dev; as = d.Format; tw = W; th = H; D3D11_TEXTURE2D_DESC t = {}; t.Width = (UINT)W; t.Height = (UINT)H; t.MipLevels = t.ArraySize = 1; t.Format = d.Format; t.SampleDesc.Count = 1; t.Usage = D3D11_USAGE_DEFAULT; t.BindFlags = D3D11_BIND_SHADER_RESOURCE; tex.Reset(); tip.Reset(); HRESULT hr = dev->CreateTexture2D(&t, nullptr, &tex); t.Width = kTipW; t.Height = kTipH; if (SUCCEEDED(hr)) hr = dev->CreateTexture2D(&t, nullptr, &tip); if (FAILED(hr)) { dead = true; Log("options window: no texture (0x%08lx)", hr); Shut(-1, 0); return; } shown_.clear(); dirty = true; }
    if (dirty) {   // drawn anew, then only the lines that came out different are sent, in strips of at most 128
        dirty = false; const double t0 = NowMs(); Draw(); const bool first = shown_.empty(); if (first) shown_.resize((size_t)W * H); static std::vector<unsigned char> strip; int sent = 0;
        const auto same = [&](int y) { return !first && !memcmp(px + (size_t)y * W, shown_.data() + (size_t)y * W, (size_t)W * 4); };
        for (int y = 0; y < H; ) { if (same(y)) { ++y; continue; } int e = y + 1; while (e < H && e - y < 128 && !same(e)) ++e; const int rows = e - y; strip.resize((size_t)W * rows * bytes); Convert(kind, px + (size_t)y * W, W * rows, strip.data()); const D3D11_BOX part = { 0, (UINT)y, 0, (UINT)W, (UINT)e, 1 }; cx->UpdateSubresource(tex.Get(), 0, &part, strip.data(), (UINT)W * bytes, 0); memcpy(shown_.data() + (size_t)y * W, px + (size_t)y * W, (size_t)W * rows * 4); sent += rows; y = e; }
        static int said = 0; if (said++ < 5) Log("options window: drawn in %.1f ms, %d of %d lines new", NowMs() - t0, sent, H);
    }
    cx->CopySubresourceRegion(bb.Get(), 0, (UINT)X, (UINT)Y, 0, tex.Get(), 0, nullptr);
    if (!arrow) return; static UINT mark[kTipW * kTipH]; static UINT64 wide[kTipW * kTipH]; const int ax = (int)mx, ay = (int)my, w = ax + kTipW > W ? W - ax : (int)kTipW, h = ay + kTipH > H ? H - ay : (int)kTipH; if (w < 1 || h < 1) return;
    for (int y = 0; y < kTipH; ++y) for (int x = 0; x < kTipW; ++x) { bool edge; const bool in = InArrow(x, y, &edge); mark[y * kTipW + x] = in ? (edge ? 0x1a0c04u : 0xffd9a0) : x < w && y < h ? px[(size_t)(ay + y) * W + ax + x] & 0xffffffu : 0u; }
    Convert(kind, mark, kTipW * kTipH, wide); cx->UpdateSubresource(tip.Get(), 0, nullptr, wide, kTipW * bytes, 0); const D3D11_BOX part = { 0, 0, 0, (UINT)w, (UINT)h, 1 }; cx->CopySubresourceRegion(bb.Get(), 0, (UINT)(X + ax), (UINT)(Y + ay), 0, tip.Get(), 0, &part);
}
static int Key()   // F4RHI_OPTIONS_KEY, read again twice a second
{
    static int key = VK_F10; static UINT64 at = 0; const UINT64 now = GetTickCount64(); if (now < at) return key; at = now + 500;
    static const struct { const char* name; int code; } k[] = { { "F10", VK_F10 }, { "F7", VK_F7 }, { "F9", VK_F9 }, { "F11", VK_F11 }, { "Home", VK_HOME }, { "End", VK_END }, { "Insert", VK_INSERT }, { "none", 0 } };
    char v[f4opt::VALUE]; if (f4opt::Env("F4RHI_OPTIONS_KEY", v, sizeof v)) for (const auto& e : k) if (!_stricmp(v, e.name)) { if (key != e.code) Log("options window: opened with %s", e.name); key = e.code; }
    return key;
}
// F4RHI_CHARLIGHT=0: the game's character light off, by its own switch (BSShaderManager::State::CharacterLightEnabled, what the console's "cl" turns). On again only what was switched off here.
static void CharacterLight()
{
    static bool off = false; static UINT64 at = 0; const UINT64 now = GetTickCount64(); if (now < at) return; at = now + 250;
    char v[f4opt::VALUE]; const bool want = f4opt::Env("F4RHI_CHARLIGHT", v, sizeof v) && !strcmp(v, "0"); if (!want && !off) return; if (!GameKnown()) return;
    __try { bool* on = reinterpret_cast<bool*>(reinterpret_cast<char*>(GetModuleHandleA(nullptr)) + RVA(0x6721bc4)) + 0xc; if (want != off) Log("character light: %s", want ? "off" : "on"); if (want) *on = false; else *on = true; off = want; } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void Frame(const game::RendererData* rd)   // every frame of the main thread, over the finished picture and the frame counter
{
    if (OnMainThread()) CharacterLight();
    if (state != 1 || dead || !OnMainThread()) return;
    if (!g_background) { static bool was = false; const int key = Key(); const bool down = key && (GetAsyncKeyState(key) & 0x8000) && GetForegroundWindow() == g_gameWindow; if (down && !was) { if (open) Shut(-1, 0); else Open(false); } was = down; }
    if (!open) { if (tex && !holding) { tex.Reset(); tip.Reset(); shown_.clear(); shown_.shrink_to_fit(); } return; }
    std::vector<In> list; AcquireSRWLockExclusive(&lock); list.swap(came); ReleaseSRWLockExclusive(&lock); Act(list, NowMs()); if (open) Give(rd);
}
// "options open | page N | row N | shut | press DEVICE CODE | mouse X Y (a click there) | picture FILE [WIDTH HEIGHT]" (tests; in the console list, and without the game through F4RHI_OptionsWindowTest)
static bool Console(const char* c)
{
    int a = 0, b = 0; float x = 0, y = 0; char file[260] = ""; if (!strcmp(c, "open")) return Open(false); if (!strcmp(c, "shut")) { if (open) Shut(-1, 0); return true; } if (!open) return false;
    if (sscanf_s(c, "page %d", &a) == 1 && a >= 0 && a < kTabCount) { Page(a); return true; } if (sscanf_s(c, "row %d", &a) == 1 && a >= 0 && a <= (int)lines[tab].size() + 1) { row = a; follow = true; dirty = true; return true; }
    if (sscanf_s(c, "press %d %x", &a, &b) == 2) { Act({ { 0, a, b, 0, 0 }, { 2, a, b, 0, 0 } }, NowMs()); return true; }
    if (sscanf_s(c, "mouse %f %f", &x, &y) == 2) { if (!px) return false; if (dirty) { Draw(); shown_.clear(); } arrow = true; mx = x * s; my = y * s; Act({ { 3, 1, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 2, 1, 0, 0, 0 } }, NowMs()); return true; }
    a = 3840; b = 2160; if (sscanf_s(c, "picture %259s %d %d", file, (unsigned)sizeof file, &a, &b) >= 1) {
        if (!Fit(a, b)) return false; Draw(); BITMAPINFOHEADER h = { sizeof h, W, -H, 1, 32 }; BITMAPFILEHEADER fh = {}; fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof h; fh.bfSize = fh.bfOffBits + (DWORD)(W * H * 4); FILE* f = nullptr; if (fopen_s(&f, file, "wb") || !f) return false; fwrite(&fh, sizeof fh, 1, f); fwrite(&h, sizeof h, 1, f); fwrite(px, 4, (size_t)W * H, f); fclose(f); shown_.clear(); dirty = true; return true; }
    return false;
}
static const char* Trouble(const char* name)
{
    if (!strcmp(name, "F4RHI_PATHTRACE") && pathTune.failed) return "The path tracer could not start; Afterglow.log says why.";
    if (strcmp(name, "F4RHI_MOCHI")) return nullptr;
    const bool nvidia = g_upscaler == 1 || f4nr::Testing(); if (const char* const t = (nvidia ? f4nr::told : agmochi::told).load()) return t;
    return (nvidia ? f4nr::askedAt : agmochi::askedAt).load() + 600 < g_presentIndex ? nvidia ? "Waiting: it runs in the game world, with DLSS on." : "Waiting: it runs in the game world, with FSR (AMD cards) or DLSS (NVIDIA cards)." : nullptr;
}
}   // namespace optwin
extern "C" __declspec(dllexport) int __cdecl F4RHI_OptionsWindowTest(const char* words) { return words && optwin::Ready() && !optwin::handOut && optwin::Console(words) ? 1 : 0; }   // without the game only
