#include "edition.h"
#include "app/app.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

#include "settings/settings.h"

extern "C" void* xbox_FramebufferWindowHwnd(void);
extern "C" void xbox_FramebufferWindowStart(void);
extern "C" void xbox_FramebufferWindowSetDisplay(int mode, int w, int h);

namespace app {

namespace {

const char* const kDisplayNames[] = {"windowed", "borderless", "fullscreen"};
const char* const kAspectNames[] = {"4:3", "16:9", "stretch"};
const char* const kColorBlindNames[] = {"off", "protanopia", "deuteranopia", "tritanopia"};
const char* const kPadIconNames[] = {"xbox", "xbox_one", "playstation", "switch"};
#if HPPS_NTSC
const char* const kLanguageNames[] = {"english", "spanish"};
constexpr uint32_t kLanguages = 2;
#else
const char* const kLanguageNames[] = {"english", "french", "german", "spanish", "italian", "dutch", "swedish"};
constexpr uint32_t kLanguages = 7;
#endif
const char* const kPadSourceNames[kPadInputs + 1] = {"A",  "B",    "X",     "Y",    "Black", "White",  "LT",
                                                     "RT", "Up",   "Down",  "Left", "Right", "Start",  "Back",
                                                     "LThumb", "RThumb", "none"};
const char* const kFpsNames[] = {"0", "30", "unlocked"};
const uint32_t kFpsValues[] = {0, 30, kFpsUnlocked};

#define FIELD(m) offsetof(Settings, m)
const setting kOptions[] = {
    {"show_launcher", nullptr, SETTING_BOOL, FIELD(show_launcher), 0, 0, nullptr, 0,
     "the launcher's settings page at startup: true shows it, false starts the game at once (also: hold Shift while "
     "starting, or F10 > Show the launcher at startup)"},
    {"display_mode", "RECOMP_DISPLAY_MODE", SETTING_NAME, FIELD(display_mode), 0, 0, kDisplayNames, 3,
     "'windowed', 'borderless' (covers the monitor) or 'fullscreen' (switches the monitor to width x height)"},
    {"width", nullptr, SETTING_U32, FIELD(width), 0, 16384, nullptr, 0,
     "window size, or the fullscreen mode; 0 0 is the desktop's (RECOMP_WINDOW_SIZE=WxH overrides both)"},
    {"height", nullptr, SETTING_U32, FIELD(height), 0, 16384, nullptr, 0, nullptr},
    {"aspect", "RECOMP_ASPECT", SETTING_NAME, FIELD(aspect), 0, 0, kAspectNames, 3,
     "'4:3' (black bars), '16:9' (the game's widescreen camera) or 'stretch'; takes a restart"},
    {"internal_height", "RECOMP_INTERNAL_HEIGHT", SETTING_U32, FIELD(internal_height), 0, 8640, nullptr, 0,
     "internal resolution: lines the 3D is drawn at (480 is the Xbox's, 960 2x, 1440 3x, 2160 4.5x); 0 follows the window"},
    {"render_percent", "RECOMP_RENDER_PERCENT", SETTING_U32, FIELD(render_percent), 25, 400, nullptr, 0,
     "with internal_height 0: the render height as % of the window's"},
    {"render_height_limit", "RECOMP_RENDER_MAX_HEIGHT", SETTING_U32, FIELD(render_max_height), 0, 8640, nullptr, 0,
     "with internal_height 0: the most lines it follows the window to, 0 no limit"},
    {"msaa", "RECOMP_MSAA", SETTING_U32, FIELD(msaa), 0, 8, nullptr, 0, "multisample anti-aliasing of the frame's targets: 0 off, 2, 4 or 8 samples"},
    {"smaa", "RECOMP_SMAA", SETTING_BOOL, FIELD(smaa), 0, 0, nullptr, 0,
     "SMAA anti-aliasing over the finished frame; combines with msaa"},
    {"fsr", "RECOMP_FSR", SETTING_U32, FIELD(fsr), 0, 4, nullptr, 0,
     "AMD FSR 1 upscaling: 0 off, 1 ultra quality (the window's height / 1.3), 2 quality (/ 1.5), 3 balanced (/ 1.7), "
     "4 performance (/ 2); sets the render height in place of internal_height and render_percent"},
    {"fsr_sharpness", nullptr, SETTING_U32, FIELD(fsr_sharpness), 0, 100, nullptr, 0,
     "FSR's sharpening, 0 to 100 (90 is AMD's default)"},
    {"anisotropic_filtering", "RECOMP_ANISO", SETTING_U32, FIELD(aniso), 0, 16, nullptr, 0, "0 as the game asks, 2, 4, 8 or 16"},
    {"brightness", nullptr, SETTING_U32, FIELD(brightness), 0, 100, nullptr, 0, "0 to 100, 50 leaves the picture alone"},
    {"contrast", nullptr, SETTING_U32, FIELD(contrast), 0, 100, nullptr, 0, nullptr},
    {"vsync", "RECOMP_VSYNC", SETTING_BOOL, FIELD(vsync), 0, 0, nullptr, 0, nullptr},
    {"fps_counter", nullptr, SETTING_BOOL, FIELD(fps_counter), 0, 0, nullptr, 0, nullptr},
    {"fov", "RECOMP_FOV", SETTING_U32, FIELD(fov), 80, 130, nullptr, 0, "field of view, % of the game's"},
    {"intro_on_new_game", "RECOMP_INTRO_ON_NEW_GAME", SETTING_BOOL, FIELD(intro_on_new_game), 0, 0, nullptr, 0,
     "Enhancement: the opening cutscene (Privet Drive, hpm01) plays when a new game starts, before the first day, and "
     "the boot shows the trailer the main menu plays when idle in its place; false: hpm01 after the legal screen, as "
     "the console"},
    {"skip_intro", "RECOMP_SKIP_INTRO", SETTING_BOOL, FIELD(skip_intro), 0, 0, nullptr, 0,
     "the Warner Bros. and EA logo movies at start skipped; false: played, as the console does"},
    {"cutscene_skip", "RECOMP_CUTSCENE_SKIP", SETTING_BOOL, FIELD(cutscene_skip), 0, 0, nullptr, 0,
     "EXPERIMENTAL: hold Start (or its key) for a second in a cutscene to skip it, with the game's own skip (it fades "
     "out and ends the cutscene as if played out); false: as the game, only cutscenes seen before skip, with A"},
    {"cutscene_bars", nullptr, SETTING_BOOL, FIELD(cutscene_bars), 0, 0, nullptr, 0,
     "cutscenes keep the console's black bars over the picture (subtitles in the bottom one); false: no bars, the same "
     "uncropped shot"},
    {"debug_logs", "RECOMP_DEBUG_LOGS", SETTING_BOOL, FIELD(debug_logs), 0, 0, nullptr, 0,
     "extra traces in the logs (speech and the like), from the next start (F10 > Debug). The logs themselves are "
     "always written: bin/logs/cpu_<date_time>.log, gpu_ and apu_, the newest 10 runs kept"},
    {"controller", nullptr, SETTING_BOOL, FIELD(controller), 0, 0, nullptr, 0,
     "false: the game ignores the PC's controller (keyboard and mouse still play)"},
    {"async_shaders", "RECOMP_ASYNC_SHADERS", SETTING_BOOL, FIELD(async_shaders), 0, 0, nullptr, 0,
     "a draw whose pipeline is still compiling is skipped instead of waited for"},
    {"start_menu", "RECOMP_START_MENU", SETTING_BOOL, FIELD(start_menu), 0, 0, nullptr, 0,
     "the settings page before the game starts (aspect ratio, resolution, quality)"},
    {"fps_limit", "RECOMP_FPS_LIMIT", SETTING_NAME, FIELD(fps_limit), 0, 0, kFpsNames, 3,
     "frame rate: 0 the game's own (59.94), 30 caps it at 30 fps, 'unlocked' as fast as vsync / the PC allow (experimental: the game was made for 60)", kFpsValues},
    {"language", "RECOMP_LANGUAGE", SETTING_NAME, FIELD(language), 0, 0, kLanguageNames, kLanguages,
     "the language the game starts in: 'english', 'french', 'german', 'spanish', 'italian', 'dutch' or 'swedish' "
     "(the NTSC-US disc: 'english' or 'spanish'); takes a restart"},
    {"speakers", "RECOMP_SPEAKERS", SETTING_U32, FIELD(speakers), 2, 6, nullptr, 0,
     "no effect: the game is stereo only (its own code sets DirectSound to stereo, 0x148D00, and never reads the "
     "console's audio setting), so 2 and 6 sound the same; kept so older settings files still load"},
    {"colorblind", nullptr, SETTING_NAME, FIELD(colorblind), 0, 0, kColorBlindNames, 4,
     "colour-blind correction over the finished frame: 'off', 'protanopia', 'deuteranopia' or 'tritanopia'"},
    {"colorblind_strength", nullptr, SETTING_U32, FIELD(colorblind_strength), 0, 100, nullptr, 0, "0 to 100 %"},
    {"sharpen", "RECOMP_SHARPEN", SETTING_U32, FIELD(sharpen), 0, 100, nullptr, 0, "0 (off) to 100: contrast adaptive sharpening"},
    {"bean_names", "RECOMP_BEAN_NAMES", SETTING_BOOL, FIELD(bean_names), 0, 0, nullptr, 0,
     "a bean's flavour said aloud as Harry picks it up, as the game does; false: not spoken"},
    {"free_look", "RECOMP_FREE_LOOK", SETTING_BOOL, FIELD(free_look), 0, 0, nullptr, 0,
     "enhanced free look: White starts the first-person look and White again stops it, and the look turns with the "
     "stick (or mouse) and stays where it is left, all the way round; false: as the console, held on White, "
     "following the stick up to 40 degrees and springing back"},
    {"camera_auto_center", "RECOMP_CAMERA_AUTO_CENTER", SETTING_BOOL, FIELD(camera_auto_center), 0, 0, nullptr, 0,
     "the chase camera swings round behind Harry as he runs across the view, as the console's; false: it moves with "
     "him and stays at the angle the stick left it, only its distance kept"},
    {"show_hints", "RECOMP_SHOW_HINTS", SETTING_BOOL, FIELD(show_hints), 0, 0, nullptr, 0,
     "the game's hint boxes come up, as the console's; false: none opens (each still shows later when set back)"},
    {"texture_pack", "RECOMP_TEXTURE_PACK", SETTING_BOOL, FIELD(texture_pack), 0, 0, nullptr, 0,
     "texture packs: a PNG in textures/HPPS beside the game (any folder under it) named tex_<16 hex digits> as its "
     "dumped original is drawn in that texture's place, any size; false: the game's own textures"},
    {"texture_dump", "RECOMP_TEXTURE_DUMP", SETTING_BOOL, FIELD(texture_dump), 0, 0, nullptr, 0,
     "each texture the game uploads is written once to textures/dump/HPPS as tex_<hash>_<w>x<h>_<format>.png, the "
     "names a texture pack uses (the hash is of the texture's own bytes: the same on PAL and NTSC)"},
    {"wide_menus", "RECOMP_WIDE_MENUS", SETTING_BOOL, FIELD(wide_menus), 0, 0, nullptr, 0,
     "in 16:9 the title's menu pictures, its moving background and the loading screens fill the width, zoomed with "
     "their shape kept (the top and bottom cut); false: all of them 4:3 between bars"},
    {"camera_slide", "RECOMP_CAMERA_SLIDE", SETTING_BOOL, FIELD(camera_slide), 0, 0, nullptr, 0,
     "enhanced camera, as in Prisoner of Azkaban: a turn into a wall slides along it, the camera coming in toward "
     "Harry to keep him in view and back out past the wall, and left alone it turns away from a wall; it goes back "
     "behind Harry by itself (as the right bumper puts it) when a wall comes between them for half a second or it "
     "stays put 3 seconds while he walks away; and it stops turning when the stick or mouse stops, instead of "
     "coasting on; false: all as the console does"},
    {"jump_button", "RECOMP_JUMP_BUTTON", SETTING_BOOL, FIELD(jump_button), 0, 0, nullptr, 0,
     "Harry's running jump only while A is held (a press while running jumps); false: as the console, he jumps by "
     "himself when running fast; the jumps a level places stay automatic either way"},
    {"menu_mouse", "RECOMP_MENU_MOUSE", SETTING_BOOL, FIELD(menu_mouse), 0, 0, nullptr, 0,
     "in the game's menus and the inventory the mouse works them: the wheel moves up and down, the left button is A, "
     "the right B, the middle Start (their own bindings rest there); false: the mouse buttons keep their bindings"},
    {"pause_hover_sound", "RECOMP_PAUSE_HOVER_SOUND", SETTING_BOOL, FIELD(pause_hover_sound), 0, 0, nullptr, 0,
     "the pause menu's move sound when the mouse pointer passes onto a row (the title's menus always play it); "
     "false: silent there, the keys and the pad keep their sound"},
    {"walk_sprint", "RECOMP_WALK_SPRINT", SETTING_BOOL, FIELD(walk_sprint), 0, 0, nullptr, 0,
     "a full push of the stick walks Harry briskly; L3 (the left stick's click, or the key bound to LThumb) runs "
     "until the stick is let go or L3 is pressed again, and the game no longer sees L3; false: as the console, a "
     "full push runs"},
    {"full_heal_potion", "RECOMP_FULL_HEAL_POTION", SETTING_BOOL, FIELD(full_heal_potion), 0, 0, nullptr, 0,
     "a Wiggenweld potion fills every health bolt Harry has; false: as the console, one bolt"},
    {"full_detail_students", "RECOMP_FULL_DETAIL_STUDENTS", SETTING_BOOL, FIELD(full_detail_students), 0, 0, nullptr, 0,
     "students far off in the grounds are drawn as themselves at any distance; false: as the console, past 3000 units "
     "one generic stand-in figure, past 8000 none"},
    {"broom_land_higher", "RECOMP_BROOM_LAND_HIGHER", SETTING_BOOL, FIELD(broom_land_higher), 0, 0, nullptr, 0,
     "the broom's land prompt (A to get off) comes on from 150 units higher; false: as the console, only very close "
     "to the ground"},
    {"fast_books", "RECOMP_FAST_BOOKS", SETTING_BOOL, FIELD(fast_books), 0, 0, nullptr, 0,
     "the books (inventory, Folio Bruti, Folio Magi, spellbook, the Remembrall) open, close and turn their pages at 2.5 times the console's speed; false: as the console"},
    {"lake_clean", "RECOMP_LAKE_CLEAN", SETTING_BOOL, FIELD(lake_clean), 0, 0, nullptr, 0,
     "Enhancement (the console shows it too): the lake shows only what lies under its surface, in play and in the cutscenes: "
     "Harry (on the shore, or up the hill with the lake behind him), posts, the shore and the castle no longer show in "
     "it as a shifted, blurred or bent ghost, and a lit wand, lanterns and flames over the water stay where they are; "
     "false: as the console"},
    {"keyboard_mouse", nullptr, SETTING_BOOL, FIELD(kbm), 0, 0, nullptr, 0,
     "keyboard and mouse play as controller 1, alongside a pad (key names below; Mouse1-5 the mouse buttons)"},
    {"pad_icons", nullptr, SETTING_NAME, FIELD(pad_icons), 0, 0, kPadIconNames, 4,
     "the controller's button pictures: 'xbox' (the game's own), 'xbox_one' (Xbox One / Series), 'playstation' "
     "(classic colours: cross, circle, square, triangle) or 'switch' (labelled by position: the game's A is Switch B)"},
    {"button_prompts", nullptr, SETTING_U32, FIELD(button_prompts), 0, 2, nullptr, 0,
     "the game's button pictures: 0 follow the device used last, 1 controller buttons, 2 the bound keys"},
    {"mouse_sensitivity", nullptr, SETTING_U32, FIELD(mouse_sensitivity), 1, 100, nullptr, 0, "1 to 100, the camera's speed with the mouse"},
    {"move_mode", nullptr, SETTING_U32, FIELD(move_mode), 0, 2, nullptr, 0,
     "the movement keys' pace: 0 sneak, 1 walk, 2 run; the mouse wheel steps it"},
    {"pace_sneak", nullptr, SETTING_U32, FIELD(pace_sneak), 5, 100, nullptr, 0,
     "the keys' push sneaking (and the sneak toggle's), % of the stick's full push"},
    {"pace_walk", nullptr, SETTING_U32, FIELD(pace_walk), 5, 100, nullptr, 0, "the keys' push walking, %"},
    {"mouse_invert_y", nullptr, SETTING_BOOL, FIELD(mouse_invert_y), 0, 0, nullptr, 0, nullptr},
    {"deadzone_left", nullptr, SETTING_U32, FIELD(deadzone_left), 0, 50, nullptr, 0,
     "controller: % of full tilt read as centred, the stick's response past it in %, the camera's axes inverted"},
    {"deadzone_right", nullptr, SETTING_U32, FIELD(deadzone_right), 0, 50, nullptr, 0, nullptr},
    {"sensitivity_left", nullptr, SETTING_U32, FIELD(sensitivity_left), 25, 200, nullptr, 0, nullptr},
    {"sensitivity_right", nullptr, SETTING_U32, FIELD(sensitivity_right), 25, 200, nullptr, 0, nullptr},
    {"stick_camera_speed", nullptr, SETTING_U32, FIELD(stick_camera_speed), 100, 400, nullptr, 0,
     "100 to 400, the camera's turning speed with the right stick in % of the game's (the mouse goes up to 400)"},
    {"invert_camera_x", nullptr, SETTING_BOOL, FIELD(invert_x), 0, 0, nullptr, 0, nullptr},
    {"invert_camera_y", nullptr, SETTING_BOOL, FIELD(invert_y), 0, 0, nullptr, 0, nullptr},
    {"vibration", nullptr, SETTING_BOOL, FIELD(vibration), 0, 0, nullptr, 0, nullptr},
    {"vibration_strength", nullptr, SETTING_U32, FIELD(vibration_strength), 0, 100, nullptr, 0, "%"},
    {"pad_a", nullptr, SETTING_NAME, FIELD(pad_map[0]), 0, 0, kPadInputNames, kPadInputs, "controller remapping: the pad button each game button reads (A B X Y Black White LT RT Up Down Left Right Start Back LThumb RThumb; on a 360/One pad LB is White, RB Black)"},
    {"pad_b", nullptr, SETTING_NAME, FIELD(pad_map[1]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_x", nullptr, SETTING_NAME, FIELD(pad_map[2]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_y", nullptr, SETTING_NAME, FIELD(pad_map[3]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_black", nullptr, SETTING_NAME, FIELD(pad_map[4]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_white", nullptr, SETTING_NAME, FIELD(pad_map[5]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_lt", nullptr, SETTING_NAME, FIELD(pad_map[6]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_rt", nullptr, SETTING_NAME, FIELD(pad_map[7]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_up", nullptr, SETTING_NAME, FIELD(pad_map[8]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_down", nullptr, SETTING_NAME, FIELD(pad_map[9]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_left", nullptr, SETTING_NAME, FIELD(pad_map[10]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_right", nullptr, SETTING_NAME, FIELD(pad_map[11]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_start", nullptr, SETTING_NAME, FIELD(pad_map[12]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_back", nullptr, SETTING_NAME, FIELD(pad_map[13]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_lthumb", nullptr, SETTING_NAME, FIELD(pad_map[14]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_rthumb", nullptr, SETTING_NAME, FIELD(pad_map[15]), 0, 0, kPadInputNames, kPadInputs, nullptr},
    {"pad_a_2", nullptr, SETTING_NAME, FIELD(pad_map2[0]), 0, 0, kPadSourceNames, kPadInputs + 1, "controller remapping, more buttons for a game button (issue #12): pad_<button>_2 and _3 are pressed with it as well; 'none' unused"},
    {"pad_b_2", nullptr, SETTING_NAME, FIELD(pad_map2[1]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_x_2", nullptr, SETTING_NAME, FIELD(pad_map2[2]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_y_2", nullptr, SETTING_NAME, FIELD(pad_map2[3]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_black_2", nullptr, SETTING_NAME, FIELD(pad_map2[4]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_white_2", nullptr, SETTING_NAME, FIELD(pad_map2[5]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_lt_2", nullptr, SETTING_NAME, FIELD(pad_map2[6]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_rt_2", nullptr, SETTING_NAME, FIELD(pad_map2[7]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_up_2", nullptr, SETTING_NAME, FIELD(pad_map2[8]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_down_2", nullptr, SETTING_NAME, FIELD(pad_map2[9]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_left_2", nullptr, SETTING_NAME, FIELD(pad_map2[10]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_right_2", nullptr, SETTING_NAME, FIELD(pad_map2[11]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_start_2", nullptr, SETTING_NAME, FIELD(pad_map2[12]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_back_2", nullptr, SETTING_NAME, FIELD(pad_map2[13]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_lthumb_2", nullptr, SETTING_NAME, FIELD(pad_map2[14]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_rthumb_2", nullptr, SETTING_NAME, FIELD(pad_map2[15]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_a_3", nullptr, SETTING_NAME, FIELD(pad_map3[0]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_b_3", nullptr, SETTING_NAME, FIELD(pad_map3[1]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_x_3", nullptr, SETTING_NAME, FIELD(pad_map3[2]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_y_3", nullptr, SETTING_NAME, FIELD(pad_map3[3]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_black_3", nullptr, SETTING_NAME, FIELD(pad_map3[4]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_white_3", nullptr, SETTING_NAME, FIELD(pad_map3[5]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_lt_3", nullptr, SETTING_NAME, FIELD(pad_map3[6]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_rt_3", nullptr, SETTING_NAME, FIELD(pad_map3[7]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_up_3", nullptr, SETTING_NAME, FIELD(pad_map3[8]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_down_3", nullptr, SETTING_NAME, FIELD(pad_map3[9]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_left_3", nullptr, SETTING_NAME, FIELD(pad_map3[10]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_right_3", nullptr, SETTING_NAME, FIELD(pad_map3[11]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_start_3", nullptr, SETTING_NAME, FIELD(pad_map3[12]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_back_3", nullptr, SETTING_NAME, FIELD(pad_map3[13]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_lthumb_3", nullptr, SETTING_NAME, FIELD(pad_map3[14]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"pad_rthumb_3", nullptr, SETTING_NAME, FIELD(pad_map3[15]), 0, 0, kPadSourceNames, kPadInputs + 1, nullptr},
    {"key_a", nullptr, SETTING_KEY, FIELD(keys[0]), 0, 0, nullptr, 0, "keyboard and mouse bindings: a key name (A-Z, 0-9, F1-F12, Space, Enter, Escape, Tab, Shift, Ctrl, Alt, Up, Down, Left, Right, Num0-Num9, ...), Mouse1-Mouse5 or none"},
    {"key_b", nullptr, SETTING_KEY, FIELD(keys[1]), 0, 0, nullptr, 0, nullptr},
    {"key_x", nullptr, SETTING_KEY, FIELD(keys[2]), 0, 0, nullptr, 0, nullptr},
    {"key_y", nullptr, SETTING_KEY, FIELD(keys[3]), 0, 0, nullptr, 0, nullptr},
    {"key_black", nullptr, SETTING_KEY, FIELD(keys[4]), 0, 0, nullptr, 0, nullptr},
    {"key_white", nullptr, SETTING_KEY, FIELD(keys[5]), 0, 0, nullptr, 0, nullptr},
    {"key_lt", nullptr, SETTING_KEY, FIELD(keys[6]), 0, 0, nullptr, 0, nullptr},
    {"key_rt", nullptr, SETTING_KEY, FIELD(keys[7]), 0, 0, nullptr, 0, nullptr},
    {"key_up", nullptr, SETTING_KEY, FIELD(keys[8]), 0, 0, nullptr, 0, nullptr},
    {"key_down", nullptr, SETTING_KEY, FIELD(keys[9]), 0, 0, nullptr, 0, nullptr},
    {"key_left", nullptr, SETTING_KEY, FIELD(keys[10]), 0, 0, nullptr, 0, nullptr},
    {"key_right", nullptr, SETTING_KEY, FIELD(keys[11]), 0, 0, nullptr, 0, nullptr},
    {"key_start", nullptr, SETTING_KEY, FIELD(keys[12]), 0, 0, nullptr, 0, nullptr},
    {"key_back", nullptr, SETTING_KEY, FIELD(keys[13]), 0, 0, nullptr, 0, nullptr},
    {"key_lthumb", nullptr, SETTING_KEY, FIELD(keys[14]), 0, 0, nullptr, 0, nullptr},
    {"key_rthumb", nullptr, SETTING_KEY, FIELD(keys[15]), 0, 0, nullptr, 0, nullptr},
    {"key_move_forward", nullptr, SETTING_KEY, FIELD(keys[16]), 0, 0, nullptr, 0, nullptr},
    {"key_move_back", nullptr, SETTING_KEY, FIELD(keys[17]), 0, 0, nullptr, 0, nullptr},
    {"key_move_left", nullptr, SETTING_KEY, FIELD(keys[18]), 0, 0, nullptr, 0, nullptr},
    {"key_move_right", nullptr, SETTING_KEY, FIELD(keys[19]), 0, 0, nullptr, 0, nullptr},
    {"key_camera_up", nullptr, SETTING_KEY, FIELD(keys[20]), 0, 0, nullptr, 0, nullptr},
    {"key_camera_down", nullptr, SETTING_KEY, FIELD(keys[21]), 0, 0, nullptr, 0, nullptr},
    {"key_camera_left", nullptr, SETTING_KEY, FIELD(keys[22]), 0, 0, nullptr, 0, nullptr},
    {"key_camera_right", nullptr, SETTING_KEY, FIELD(keys[23]), 0, 0, nullptr, 0, nullptr},
    {"key_sneak", nullptr, SETTING_KEY, FIELD(keys[kKeySneak]), 0, 0, nullptr, 0,
     "sneak toggle: press once to sneak (Harry's slowest pace, as a gentle push of the stick), again to walk and run"},
    {"pad_sneak", nullptr, SETTING_NAME, FIELD(sneak_pad), 0, 0, kPadSourceNames, kPadInputs + 1,
     "the controller button that toggles sneaking instead of its game action, or 'none' (a gentle push sneaks anyway)"},
};
#undef FIELD

const char kHeader[] =
    "# " HPPS_GAME_TITLE " (xboxrecomp) settings.\n"
    "# F10 in game changes them too. Saved while the game runs, this file applies at once,\n"
    "# except aspect. A RECOMP_* environment variable of the same setting wins over its line.\n";

Settings g_cur;
settings* g_store;
AspectMode g_boot_aspect = AspectMode::Standard;
std::once_flag g_once;

std::string FilePathUtf8() {
    const auto u8 = (ExeDir() / "hpps.toml").u8string();
    return std::string(reinterpret_cast<const char*>(u8.c_str()), u8.size());
}

void SetEnvDefault(const char* name, const std::string& v) { _putenv_s(name, v.c_str()); }

struct QolFix {
    const char* env;
    bool Settings::*field;
};
const QolFix kQolFixes[] = {
    {"RECOMP_EMPTY_CHESTS", &Settings::empty_chests},       {"RECOMP_STOP_RUN_AT_IDLE", &Settings::stop_run_at_idle},
    {"RECOMP_MIRROR_IDLE", &Settings::mirror_idle},         {"RECOMP_HOUSE_CUP_ROBES", &Settings::house_cup_robes},
    {"RECOMP_VOLUME_ZERO", &Settings::volume_zero},         {"RECOMP_A_LABEL_CENTRED", &Settings::a_label_centred},
    {"RECOMP_CALM_CROWD", &Settings::calm_crowd},           {"RECOMP_ANTIDOTE_RED", &Settings::antidote_red},
    {"RECOMP_RESPAWN_FIX", &Settings::respawn_fix},         {"RECOMP_HEALTH_BAR_EMPTY", &Settings::health_bar_empty},
    {"RECOMP_IDLE_PUPILS", &Settings::idle_pupils},
    {"RECOMP_NIGHT_POST_PUPILS", &Settings::night_post_pupils},
    {"RECOMP_CARD_PREFECTS", &Settings::card_prefects},
    {"RECOMP_GROUND_PUPIL", &Settings::ground_pupil},
};

void Open() {
    g_store = settings_open(FilePathUtf8().c_str(), kHeader, kOptions, std::size(kOptions), &g_cur, sizeof g_cur);
    for (const QolFix& q : kQolFixes) {
        const char* e = std::getenv(q.env);
        g_cur.*q.field = !(e && (*e == '0' || *e == 'f' || *e == 'F'));
    }
    if (const char* sz = std::getenv("RECOMP_WINDOW_SIZE")) {
        unsigned w = 0, h = 0;
        if (std::sscanf(sz, "%ux%u", &w, &h) == 2) {
            g_cur.width = w;
            g_cur.height = h;
            settings_hold(g_store, "width");
            settings_hold(g_store, "height");
        }
    }
    g_boot_aspect = g_cur.aspect;
    SetEnvDefault("RECOMP_LANGUAGE", kLanguageNames[std::min(g_cur.language, kLanguages - 1)]);
}

void WindowSize(const Settings& s, uint32_t& w, uint32_t& h) {
    w = s.width;
    h = s.height;
    if (w && h) return;
    w = GetSystemMetrics(SM_CXSCREEN);
    h = GetSystemMetrics(SM_CYSCREEN);
    if (s.display_mode == DisplayMode::Windowed) w = w * 3 / 4, h = h * 3 / 4;
}

uint32_t ClientHeight(HWND w) {
    RECT r{};
    GetClientRect(w, &r);
    return uint32_t(std::max<LONG>(r.bottom - r.top, 1));
}

}

Settings& Get() {
    std::call_once(g_once, Open);
    return g_cur;
}

void Save() {
    Get();
    settings_save(g_store);
}

void Poll() {
    Get();
    const Settings before = g_cur;
    if (!settings_poll(g_store)) return;
    if (before.display_mode != g_cur.display_mode || before.width != g_cur.width || before.height != g_cur.height)
        ApplyDisplay();
}

void ApplyDisplay() {
    const Settings& s = Get();
    uint32_t w, h;
    WindowSize(s, w, h);
    if (s.display_mode == DisplayMode::Fullscreen && !(s.width && s.height)) w = h = 0;
    xbox_FramebufferWindowSetDisplay(int(s.display_mode), int(w), int(h));
}

void* Window() {
    xbox_FramebufferWindowStart();
    for (int i = 0; i < 500 && !xbox_FramebufferWindowHwnd(); i++) Sleep(10);
    return xbox_FramebufferWindowHwnd();
}

float RenderScale(uint32_t guest_height) {
    const Settings& s = Get();
    const uint32_t wh = s.internal_height && !s.fsr ? 0 : ClientHeight(static_cast<HWND>(Window()));
    const float lines = float(RenderLines(s, wh));
    return std::max(1.0f, lines / float(std::max<uint32_t>(guest_height, 1)));
}

AspectMode BootAspect() {
    Get();
    return g_boot_aspect;
}

AspectMode LiveAspect() { return Get().aspect; }

void SetBootAspect(AspectMode a) {
    Get();
    g_boot_aspect = a;
    SetEnvDefault("RECOMP_ASPECT", kAspectNames[uint32_t(a)]);
}

float Aspect() {
    switch (LiveAspect()) {
        case AspectMode::Wide:
            return 16.0f / 9.0f;
        case AspectMode::Stretch: {
            RECT r{};
            GetClientRect(static_cast<HWND>(Window()), &r);
            const float w = float(std::max<LONG>(r.right - r.left, 1)), h = float(std::max<LONG>(r.bottom - r.top, 1));
            return std::max(4.0f / 3.0f, w / h);
        }
        default:
            return 4.0f / 3.0f;
    }
}

std::filesystem::path ExeDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(std::wstring(buf, n)).parent_path();
#else
    std::error_code ec;
    return std::filesystem::read_symlink("/proc/self/exe", ec).parent_path();
#endif
}

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

}

extern "C" int hpps_BeanNames(void) { return app::Get().bean_names; }
extern "C" int hpps_JumpButton(void) { return app::Get().jump_button; }
extern "C" int hpps_FullHealPotion(void) { return app::Get().full_heal_potion; }
extern "C" int hpps_FullDetailStudents(void) { return app::Get().full_detail_students; }
extern "C" int hpps_BroomLandHigher(void) { return app::Get().broom_land_higher; }
extern "C" int hpps_EmptyChests(void) { return app::Get().empty_chests; }
extern "C" int hpps_StopRunAtIdle(void) { return app::Get().stop_run_at_idle; }
extern "C" int hpps_CardPrefects(void) { return app::Get().card_prefects; }
extern "C" int hpps_GroundPupil(void) { return app::Get().ground_pupil; }
extern "C" int hpps_NightPostPupils(void) { return app::Get().night_post_pupils; }
extern "C" int hpps_IdlePupils(void) { return app::Get().idle_pupils; }
extern "C" int hpps_MirrorIdle(void) { return app::Get().mirror_idle; }
extern "C" int hpps_AntidoteRed(void) { return app::Get().antidote_red; }
extern "C" int hpps_CalmCrowd(void) { return app::Get().calm_crowd; }
extern "C" int hpps_RespawnFix(void) { return app::Get().respawn_fix; }
extern "C" int hpps_HealthBarEmpty(void) { return app::Get().health_bar_empty; }
extern "C" int hpps_HouseCupRobes(void) { return app::Get().house_cup_robes; }
extern "C" int hpps_VolumeZero(void) { return app::Get().volume_zero; }
extern "C" int hpps_ALabelCentred(void) { return app::Get().a_label_centred; }
extern "C" uint32_t hpps_BookOpenSpeed(void) { return app::Get().fast_books ? 250 : 100; }
extern "C" int hpps_CutsceneSkipOn(void) { return app::Get().cutscene_skip; }
extern "C" uint32_t hpps_PageTurnSpeed(void) { return app::Get().fast_books ? 250 : 100; }
extern "C" int hpps_FreeLook(void) { return app::Get().free_look; }
extern "C" int hpps_LookToggle(void) { return app::Get().free_look; }
extern "C" int hpps_CameraThroughObjects(void) { return 0; }
extern "C" int hpps_CameraAutoCenter(void) { return app::Get().camera_auto_center; }
extern "C" int hpps_ShowHints(void) { return app::Get().show_hints; }
extern "C" int hpps_CameraSlide(void) { return app::Get().camera_slide; }
extern "C" int hpps_CameraGuard(void) { return app::Get().camera_slide; }
extern "C" int hpps_StairSteps(void) { return 1; }
extern "C" int hpps_SkipIntro(void) { return app::Get().skip_intro; }
extern "C" int hpps_IntroOnNewGame(void) { return app::Get().intro_on_new_game; }
extern "C" uint32_t hpps_FovPercent(void) { return std::clamp<uint32_t>(app::Get().fov, 80, 130); }
extern "C" uint32_t hpps_FpsLimit(void) { return app::Get().fps_limit; }
extern "C" int app_Speakers(void) { return app::Get().speakers == 6 ? 6 : 2; }

extern "C" void hpps_SettingsInit(void) {
    const app::Settings& s = app::Get();
    uint32_t w, h;
    app::WindowSize(s, w, h);
    app::SetEnvDefault("RECOMP_WINDOW_SIZE", std::to_string(w) + "x" + std::to_string(h));
    app::SetEnvDefault("RECOMP_DISPLAY_MODE", app::kDisplayNames[uint32_t(s.display_mode)]);
    app::SetEnvDefault("RECOMP_ASPECT", app::kAspectNames[uint32_t(s.aspect)]);
    if (s.debug_logs) app::SetEnvDefault("RECOMP_DEBUG_LOGS", "1");
}
