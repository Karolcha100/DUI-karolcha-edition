/* INI settings shared by feature installers. Requires runtime.h and events_config(). */
#ifndef WGMOD_CONFIG_H
#define WGMOD_CONFIG_H

#include "colors.h"
#include "line_style.h"
#include "sketch_state.h"
#include "dev_state.h"

static int g_countdown = 1;   /* [airport] countdown */
static int g_label_redesign;     /* [labels] redesign: the redesigned label status elements (labels.h) */
static int g_label_tiles = 1;        /* [labels] tiles: packed status tiles instead of vanilla's squares */
static int g_label_lock_tile = 1;    /* [labels] lock_tile: lock-on tile left of the plate instead of the crosshair */
static u32 g_label_tile_scale = 175; /* [labels] tile_scale: status and lock-on tiles, percent of the size that fits the plate */
static u32 g_label_tile_name_ms = 500; /* [labels] tile_name_ms: the mouse on a tile this long shows its name, 0 never */
static int g_label_crit_line = 1;    /* [labels] crit_line: one line of crit words instead of the crit list */
static int g_label_morale_ring = 1;  /* [labels] morale_ring: morale-coloured plate edge */
static int g_label_stun_stripes = 1; /* [labels] stun_stripes: stun timer stripes instead of STUNNED; needs crit_line */
static int g_weapon_icons = 1;   /* [weapons] instant_icons */
static int g_los_overlay;        /* [los] enabled: sampled ground visibility */
static int g_los_several = 1;   /* [los] several: with several units selected one of them is shown; 0: the mouse */
static int g_los_mark_unit = 1; /* [los] mark_unit: a double ring around the one of several units that is shown */
/* [los] mode: how hidden ground is worked out and drawn. los_mode_apply (los.h) sets the two switches the code asks. */
enum { LOS_EXACT, LOS_GRID, LOS_SMOOTH };
static u32 g_los_mode = LOS_SMOOTH;
static const char *const g_los_mode_ini[] = {"exact","grid","smooth"};
static int g_los_smooth = 1;    /* one surface with a gliding edge, from a copy of the world (los_smooth.h) */
/* [los] precision: at how many points, and in how many directions, the smooth sight is worked out: all, which is as fine as the game's own
 * ground, a quarter of them or a sixteenth, and the rest only where those differ (los_smooth.h) */
enum { LOS_LOW, LOS_MEDIUM, LOS_HIGH };
static u32 g_los_precision = LOS_HIGH;
static const char *const g_los_precision_ini[] = {"low","medium","high"};
static u32 g_los_pictures = 100; /* [los] pictures: of the smooth sight a second, at most */
static u32 g_los_threads = 2; /* [los] threads: how many work on it, 1..4 (los_smooth.h) */
static u32 g_los_mark_width = 100;   /* [los] mark_width: percent, the lines of the ring of mark_unit */
static u32 g_los_mark_size = 70, g_los_mark_scaling = 50; /* percent: the ring of mark_unit, and how much it grows with distance */
static u32 g_los_range_m = 3500; /* [los] range_m: how far hidden ground is drawn, past what the unit itself can spot; 0: that far */
static u32 g_los_weapons_width = 200, g_los_armor_width = 150, g_los_optics_width = 200, g_los_stealth_width = 200;   /* [los] *_width: percent of 4 m, the lines of each layer */
static u32 g_los_name_size = 100, g_los_name_scaling;   /* [los] name_size, name_scaling: percent, the names on those rings (los_caption_grow) */
static u32 g_los_spots_width = 150; /* [los] spots_width: percent of 4 m, the ring at the spotting range */
static int g_los_end_ring = 1;  /* [los] end_ring: a circle where the smooth picture ends */
static u32 g_los_overlay_cells = 512;
static u32 g_los_overlay_budget = 3000;
static u32 g_los_overlay_opacity = 50;
static u32 g_los_overlay_grid_metres = 0; /* [los] grid_m: hidden-ground grid spacing */
static int g_los_true_colours = 1; /* [los] true_colours: colours on the ground turned into light (los_mesh.h) */
static int g_los_fast = 1;       /* the sight fan (los_fan.h); not in the exact mode */
static int g_los_profile;        /* [los] profile: bounded query/render timing logs */
static int g_sync_log;           /* [debug] sync_log: the simulation's state as numbers in dui.log (sync_log.h) */
static int g_los_alt_double_tap = 1; /* [los] alt_double_tap: double-tapping left Alt latches the tool */
static int g_artillery = 1;      /* [artillery] enabled: salvo markers for own and allied stacks (artillery.h) */
/* The text of the salvo and of the bomb markers, percent: its size, and how much of what it takes to stay readable from afar it
 * grows (ar_caption_size). [artillery] text_size, text_scaling; [aircraft] bomb_text_size, bomb_text_scaling */
static u32 g_salvo_text_size = 120, g_salvo_text_scaling = 50, g_bomb_text_size = 120, g_bomb_text_scaling = 50;
static int g_air_bombs = 1;      /* [aircraft] bombs: where own and allied planes will bomb, and when (aircraft.h) */
static int g_air_path = 1;       /* [aircraft] path: own planes' planned flight path */
static int g_air_heli_path = 1;  /* [aircraft] helicopters: own helicopters' way to where they were sent */
static int g_air_alert = 1;      /* [events] enemy_aircraft: an enemy plane came into sight */
static u32 g_watch_pause_ms = 10000; /* [events] watch_pause_ms: between two alerts of the bells, and of the binoculars */
/* [events] banner_aircraft_ms, banner_attack_ms, banner_contact_ms: how long each kind of banner stands, 0 none (banners.h) */
static u32 g_banner_ms[3] = {6000,6000,6000};
static int g_watch_bell = 1, g_watch_eyes = 1;   /* [events] bell, binoculars: the two buttons beside the unit panel */
static int g_bell_once = 1;      /* [events] bell_once: a stack's bell goes off after its first alert (unit_watch.h) */
static int g_eyes_once = 1;      /* [events] binoculars_once: the same for the binoculars */
static u32 g_orders_always_opacity = 100;   /* [orders] always_opacity: percent, of units that are not selected */
static int g_orders_always = 1;  /* [orders] always: every own unit's orders, not only the selected ones' */
static u32 g_orders_target_width = 100;     /* [orders] target_width: percent, that square's line */
static int g_orders_targets = 1;  /* [orders] targets: a square around what the selected units fire at (targets.h) */
static int g_orders_queued_routes = 1; /* [orders] queued_routes: Shift orders along the way the unit will take (queued.h) */
static int g_orders_incoming = 1; /* [orders] incoming: arrows for bought units that have not come yet (incoming.h) */
static int g_orders = 1;         /* [orders] enabled: own selected units' current and queued orders (orders.h) */
static int g_panel_redraw;      /* [panel] redraw: selected-unit panel replacement */
static int g_panel_batch = 1;   /* one vertex batch per frame; 0 (one FillRect per rectangle) only as the fallback when the batch path does not match the exe */
static int g_panel_detail_always;   /* [panel] fire_detail=1: fire detail above every weapon, not only engaged ones */
static u32 g_panel_scale = 125;     /* [panel] scale: percentage of the redesigned panel's original size */
static u32 g_menu_scale = 140;      /* [panel] menu_scale: the options page, percent of the game's HUD size */
static int g_selection;         /* [selection] enabled: unit, control group and airport tabs on the left (selection.h) */
static int g_start_3d;          /* [selection] start_3d: a match starts with the 3D view on */
static int g_start_groups;      /* [selection] start_groups: ... with the GROUPS tab open */
static int g_start_airport = 1; /* [selection] start_airport: ... with the AIRPORT tab, once there are planes */
static int g_rail_redraw;       /* [rail] redraw: right-side score/marker/player rail */
static int g_rail_ruler = 1;    /* [rail] ruler: the DIST button */
static int g_rail_timer;        /* [rail] timer: game clock at the top of the rail */
static int g_rail_wide = 1;     /* [rail] wide: a second column of LoS layers that stay on without Alt (los_controls.h) */
static int g_minimap_compass = 0; /* [minimap] compass: upright N/E/S/W on the minimap rim */
static int g_income_decimals = 1; /* [income] decimals: one decimal place on purchase-button counters */
static int g_zone_names = -1;     /* [objectives] names: -1 by side, 0 blue (NATO), 1 red (PACT) */
static char g_panel_font[64];   /* [panel] font: TTF next to dui.dll for the panel text ("" = built-in) */
static char g_panel_font_face[64]; /* [panel] font_face: its family name, checked against what GDI picks */

IMPORT u32 WINAPI GetShortPathNameW(const unsigned short *, unsigned short *, u32);
IMPORT int WINAPI WideCharToMultiByte(u32, u32, const unsigned short *, int, char *, int, const char *, BOOL *);

/* A folder in the system's ANSI code page; 0 when that cannot spell it. */
static int folder_ansi(const unsigned short *folder, char *out, int cap)
{
    BOOL lost = 0;
    return WideCharToMultiByte(0 /* CP_ACP */, 0x400 /* WC_NO_BEST_FIT_CHARS */, folder, -1, out, cap, 0, &lost) > 0 && !lost;
}

/* g_dir, this DLL's folder. The mod's file calls take ANSI paths, so a folder that code page cannot spell goes by its
 * short (8.3) name. A drive without short names leaves the lossy path: no settings, log or font file then. */
static void find_folder(HANDLE self)
{
    GetModuleFileNameA(self, g_dir, sizeof g_dir);
    for (int i = (int)slen(g_dir) - 1; i >= 0 && g_dir[i] != '\\' && g_dir[i] != '/'; i--) g_dir[i] = 0;
    unsigned short folder[260], brief[260];
    char ansi[sizeof g_dir];
    u32 n = GetModuleFileNameW(self, folder, 260);
    if (!n || n >= 260) return;
    while (n && folder[n-1] != '\\' && folder[n-1] != '/') n--;
    folder[n] = 0;
    if (folder_ansi(folder, ansi, sizeof ansi)) return;
    n = GetShortPathNameW(folder, brief, 260);
    if (n && n < 260 && folder_ansi(brief, ansi, sizeof ansi)) { g_dir[0] = 0; scat(g_dir, ansi); }
}

/* Every setting from the file at path; what is not there gets its default. */
static void load_settings(const char *path);

/* dui.ini's path in g_ini. */
static char g_ini[300];
static void load_config(HANDLE self)
{
    char path[300];
    find_folder(self);

    /* The log of the last run stays as dui-previous.log: starting the game once more after a match must not lose it. */
    char before[300];
    before[0] = 0; scat(before, g_dir); scat(before, "dui-previous.log");
    path[0] = 0; scat(path, g_dir); scat(path, "dui.log");
    MoveFileExA(path, before, 1 /*REPLACE_EXISTING*/);
    g_log = CreateFileA(path, 0x40000000 /*GENERIC_WRITE*/, 1 /*SHARE_READ*/, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0);

    path[0] = 0; scat(path, g_dir); scat(path, "dui.ini");
    /* Missing keys, or the whole file, mean the shipped settings (tests/check-config.py compares them). */
    HANDLE ini = CreateFileA(path, 0x80000000u /*GENERIC_READ*/, 3 /*SHARE_READ|WRITE*/, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (ini != (HANDLE)-1) CloseHandle(ini);
    else log_s("dui: dui.ini not found beside dui.dll (is it named dui.ini.txt?); using the default settings\n");
    g_ini[0] = 0; scat(g_ini, path);
}

/* A [los] key of before v1.0-karolcha.10 that a player's file may still have; the ones now read instead: mode, range_m. */
static u32 config_old(const char *key, int otherwise, const char *path) { return GetPrivateProfileIntA("los",key,otherwise,path); }
static int config_has(const char *key, const char *path) { char b[8]; b[0] = 0; GetPrivateProfileStringA("los",key,"",b,sizeof b,path); return b[0] != 0; }

static void load_settings(const char *path)
{
    events_config(path);
    g_countdown = (int)GetPrivateProfileIntA("airport", "countdown", 1, path);
    g_label_redesign = (int)GetPrivateProfileIntA("labels", "redesign", 1, path);
    g_label_tiles = (int)GetPrivateProfileIntA("labels", "tiles", 1, path) != 0;
    g_label_lock_tile = (int)GetPrivateProfileIntA("labels", "lock_tile", 1, path) != 0;
    g_label_tile_scale = GetPrivateProfileIntA("labels", "tile_scale", 175, path);
    if (g_label_tile_scale < 50 || g_label_tile_scale > 300) g_label_tile_scale = 175;
    g_label_tile_name_ms = GetPrivateProfileIntA("labels", "tile_name_ms", 500, path);
    if (g_label_tile_name_ms > 10000) g_label_tile_name_ms = 500;
    g_label_crit_line = (int)GetPrivateProfileIntA("labels", "crit_line", 1, path) != 0;
    g_label_morale_ring = (int)GetPrivateProfileIntA("labels", "morale_ring", 1, path) != 0;
    g_label_stun_stripes = (int)GetPrivateProfileIntA("labels", "stun_stripes", 1, path) != 0;
    g_weapon_icons = (int)GetPrivateProfileIntA("weapons", "instant_icons", 1, path);
    g_los_overlay = (int)GetPrivateProfileIntA("los", "enabled", 1, path);
    g_los_several = (int)GetPrivateProfileIntA("los", "several", 1, path) != 0;
    g_los_mark_unit = (int)GetPrivateProfileIntA("los", "mark_unit", 1, path) != 0;
    char mode[16];
    GetPrivateProfileStringA("los", "mode", "smooth", mode, sizeof mode, path);
    g_los_mode = LOS_SMOOTH;
    for (u32 i = 0; i < 3; i++) { const char *a = mode, *b = g_los_mode_ini[i]; while (*a && *a == *b) a++, b++; if (!*a && !*b) g_los_mode = i; }
    if (!config_has("mode",path)) g_los_mode = !config_old("fast",1,path) ? LOS_EXACT : !config_old("smooth",1,path) ? LOS_GRID : LOS_SMOOTH;
    char precision[16];
    GetPrivateProfileStringA("los", "precision", "high", precision, sizeof precision, path);
    g_los_precision = LOS_HIGH;
    for (u32 i = 0; i < 3; i++) { const char *a = precision, *b = g_los_precision_ini[i]; while (*a && *a == *b) a++, b++; if (!*a && !*b) g_los_precision = i; }
    if (!config_has("precision",path) && !config_old("fine",1,path)) g_los_precision = LOS_MEDIUM;        /* .11 */
    g_los_pictures = GetPrivateProfileIntA("los", "pictures", 100, path);
    if (g_los_pictures < 15 || g_los_pictures > 100) g_los_pictures = 100;
    g_los_threads = GetPrivateProfileIntA("los", "threads", 2, path);
    if (g_los_threads < 1 || g_los_threads > 4) g_los_threads = 2;
    g_los_mark_size = GetPrivateProfileIntA("los", "mark_size", 70, path);
    if (g_los_mark_size < 50 || g_los_mark_size > 300) g_los_mark_size = 70;
    g_los_mark_width = GetPrivateProfileIntA("los", "mark_width", 100, path);
    if (g_los_mark_width < 50 || g_los_mark_width > 500) g_los_mark_width = 100;
    g_los_mark_scaling = GetPrivateProfileIntA("los", "mark_scaling", 50, path);
    if (g_los_mark_scaling > 100) g_los_mark_scaling = 50;
    g_los_range_m = GetPrivateProfileIntA("los", "range_m", 3500, path);
    if (g_los_range_m && (g_los_range_m < 500 || g_los_range_m > 7000)) g_los_range_m = 3500;
    if (!config_old("full_range",1,path) && !config_has("range_m",path)) g_los_range_m = 0;
    g_los_spots_width = GetPrivateProfileIntA("los", "spots_width", 150, path);
    if (g_los_spots_width < 50 || g_los_spots_width > 500) g_los_spots_width = 150;
    g_los_weapons_width = GetPrivateProfileIntA("los", "weapons_width", 200, path);
    if (g_los_weapons_width < 50 || g_los_weapons_width > 500) g_los_weapons_width = 200;
    g_los_armor_width = GetPrivateProfileIntA("los", "armor_width", 150, path);
    if (g_los_armor_width < 50 || g_los_armor_width > 500) g_los_armor_width = 150;
    g_los_optics_width = GetPrivateProfileIntA("los", "optics_width", 200, path);
    if (g_los_optics_width < 50 || g_los_optics_width > 500) g_los_optics_width = 200;
    g_los_stealth_width = GetPrivateProfileIntA("los", "stealth_width", 200, path);
    if (g_los_stealth_width < 50 || g_los_stealth_width > 500) g_los_stealth_width = 200;
    g_los_name_size = GetPrivateProfileIntA("los", "name_size", 100, path);
    if (g_los_name_size < 50 || g_los_name_size > 300) g_los_name_size = 100;
    g_los_name_scaling = GetPrivateProfileIntA("los", "name_scaling", 0, path);
    if (g_los_name_scaling > 100) g_los_name_scaling = 0;
    g_los_end_ring = (int)GetPrivateProfileIntA("los", "end_ring", 1, path) != 0;
    g_los_overlay_cells = GetPrivateProfileIntA("los", "cells", 512, path);
    g_los_overlay_budget = GetPrivateProfileIntA("los", "budget_us", 3000, path);
    g_los_overlay_opacity = GetPrivateProfileIntA("los", "opacity", 50, path);
    g_los_overlay_grid_metres = GetPrivateProfileIntA("los", "grid_m", 0, path);
    g_los_true_colours = (int)GetPrivateProfileIntA("los", "true_colours", 1, path) != 0;
    g_los_profile = (int)GetPrivateProfileIntA("los", "profile", 0, path) != 0;
    g_sync_log = (int)GetPrivateProfileIntA("debug", "sync_log", 0, path) != 0;
    g_dev_tab = (int)GetPrivateProfileIntA("dev", "tab", 0, path) != 0;
    g_dev_frames = (int)GetPrivateProfileIntA("dev", "frames", 0, path) != 0;
    g_dev_sync = (int)GetPrivateProfileIntA("dev", "sync_code", 0, path) != 0;
    char level[16];
    GetPrivateProfileStringA("dev", "log", "small", level, sizeof level, path);
    g_log_level = LOG_SMALL;
    for (u32 i = 0; i < 3; i++) { const char *a = level, *b = g_log_ini[i]; while (*a && *a == *b) a++, b++; if (!*a && !*b) g_log_level = i; }
    g_log_mb = GetPrivateProfileIntA("dev", "log_mb", 20, path);
    if (g_log_mb > 1000) g_log_mb = 20;
    g_los_alt_double_tap = (int)GetPrivateProfileIntA("los", "alt_double_tap", 1, path) != 0;
    g_orders = (int)GetPrivateProfileIntA("orders", "enabled", 1, path) != 0;
    g_orders_always = (int)GetPrivateProfileIntA("orders", "always", 1, path) != 0;
    g_orders_always_opacity = GetPrivateProfileIntA("orders", "always_opacity", 100, path);
    if (g_orders_always_opacity < 10 || g_orders_always_opacity > 100) g_orders_always_opacity = 100;
    g_orders_target_width = GetPrivateProfileIntA("orders", "target_width", 100, path);
    if (g_orders_target_width < 50 || g_orders_target_width > 500) g_orders_target_width = 100;
    g_orders_targets = (int)GetPrivateProfileIntA("orders", "targets", 1, path) != 0;
    g_orders_queued_routes = (int)GetPrivateProfileIntA("orders", "queued_routes", 1, path) != 0;
    g_orders_incoming = (int)GetPrivateProfileIntA("orders", "incoming", 1, path) != 0;
    g_artillery = (int)GetPrivateProfileIntA("artillery", "enabled", 1, path) != 0;
    g_salvo_text_size = GetPrivateProfileIntA("artillery", "text_size", 120, path);
    if (g_salvo_text_size < 50 || g_salvo_text_size > 300) g_salvo_text_size = 120;
    g_salvo_text_scaling = GetPrivateProfileIntA("artillery", "text_scaling", 50, path);
    if (g_salvo_text_scaling > 100) g_salvo_text_scaling = 50;
    g_bomb_text_size = GetPrivateProfileIntA("aircraft", "bomb_text_size", 120, path);
    if (g_bomb_text_size < 50 || g_bomb_text_size > 300) g_bomb_text_size = 120;
    g_bomb_text_scaling = GetPrivateProfileIntA("aircraft", "bomb_text_scaling", 50, path);
    if (g_bomb_text_scaling > 100) g_bomb_text_scaling = 50;
    g_air_bombs = (int)GetPrivateProfileIntA("aircraft", "bombs", 1, path) != 0;
    g_air_path = (int)GetPrivateProfileIntA("aircraft", "path", 1, path) != 0;
    g_air_heli_path = (int)GetPrivateProfileIntA("aircraft", "helicopters", 1, path) != 0;
    g_air_alert = (int)GetPrivateProfileIntA("events", "enemy_aircraft", 1, path) != 0;
    g_watch_pause_ms = GetPrivateProfileIntA("events", "watch_pause_ms", 10000, path);
    if (g_watch_pause_ms > 60000) g_watch_pause_ms = 10000;
    g_banner_ms[0] = GetPrivateProfileIntA("events", "banner_aircraft_ms", 6000, path);
    g_banner_ms[1] = GetPrivateProfileIntA("events", "banner_attack_ms", 6000, path);
    g_banner_ms[2] = GetPrivateProfileIntA("events", "banner_contact_ms", 6000, path);
    for (u32 i = 0; i < 3; i++) if (g_banner_ms[i] > 60000) g_banner_ms[i] = 6000;
    g_watch_bell = (int)GetPrivateProfileIntA("events", "bell", 1, path) != 0;
    g_watch_eyes = (int)GetPrivateProfileIntA("events", "binoculars", 1, path) != 0;
    g_bell_once = (int)GetPrivateProfileIntA("events", "bell_once", 1, path) != 0;
    g_eyes_once = (int)GetPrivateProfileIntA("events", "binoculars_once", 1, path) != 0;
    g_panel_redraw = (int)GetPrivateProfileIntA("panel", "redraw", 1, path);
    g_panel_detail_always = (int)GetPrivateProfileIntA("panel", "fire_detail", 0, path) == 1;
    g_panel_scale = GetPrivateProfileIntA("panel", "scale", 125, path);
    if (g_panel_scale > 200) g_panel_scale = 125;
    if (g_panel_scale < 75) g_panel_scale = 75;   /* smaller, the text can't shrink any more and overlaps */
    g_menu_scale = GetPrivateProfileIntA("panel", "menu_scale", 140, path);
    if (g_menu_scale < 100 || g_menu_scale > 200) g_menu_scale = 140;
    g_selection = (int)GetPrivateProfileIntA("selection", "enabled", 1, path) != 0;
    g_start_3d = (int)GetPrivateProfileIntA("selection", "start_3d", 0, path) != 0;
    g_start_groups = (int)GetPrivateProfileIntA("selection", "start_groups", 0, path) != 0;
    g_start_airport = (int)GetPrivateProfileIntA("selection", "start_airport", 1, path) != 0;
    g_rail_redraw = (int)GetPrivateProfileIntA("rail", "redraw", 1, path);
    g_rail_ruler = (int)GetPrivateProfileIntA("rail", "ruler", 1, path) != 0;
    g_rail_draw = (int)GetPrivateProfileIntA("rail", "draw", 1, path) != 0;
    g_draw_width[0] = GetPrivateProfileIntA("draw", "pen_width", 100, path);
    g_draw_width[1] = GetPrivateProfileIntA("draw", "marker_width", 100, path);
    g_draw_opacity[0] = GetPrivateProfileIntA("draw", "pen_opacity", 95, path);
    g_draw_opacity[1] = GetPrivateProfileIntA("draw", "marker_opacity", 45, path);
    for (u32 i = 0; i < 2; i++) {
        if (g_draw_width[i] < SK_WIDTH_LEAST || g_draw_width[i] > SK_WIDTH_MOST) g_draw_width[i] = 100;
        if (g_draw_opacity[i] < SK_OPACITY_LEAST || g_draw_opacity[i] > SK_OPACITY_MOST) g_draw_opacity[i] = i ? 45 : 95;
    }
    g_rail_timer = (int)GetPrivateProfileIntA("rail", "timer", 1, path);
    g_rail_wide = (int)GetPrivateProfileIntA("rail", "wide", 1, path) != 0;
    g_minimap_compass = (int)GetPrivateProfileIntA("minimap", "compass", 0, path);
    g_income_decimals = (int)GetPrivateProfileIntA("income", "decimals", 1, path);
    char names[8];
    GetPrivateProfileStringA("objectives", "names", "blue", names, sizeof names, path);
    for (char *c = names; *c; c++) *c |= 0x20; /* BLUE = blue */
    g_zone_names = !memcmp(names, "blue", 5) ? 0 : !memcmp(names, "red", 4) ? 1 : -1;
    GetPrivateProfileStringA("panel", "font", "BOMBARD_.ttf", g_panel_font, sizeof g_panel_font, path);
    GetPrivateProfileStringA("panel", "font_face", "Bombardier", g_panel_font_face, sizeof g_panel_font_face, path);
    for (u32 i = 0; i < LN_COUNT; i++) {
        char text[80];
        GetPrivateProfileStringA("arrows", g_ln_keys[i], "", text, sizeof text, path);
        ln_parse(text, i, &g_ln[i]);
    }
    for (u32 i = 0; i < CO_COUNT; i++) {
        char text[16];
        GetPrivateProfileStringA("colors", g_co_keys[i], "", text, sizeof text, path);
        g_co[i] = co_parse(text, g_co_default[i]);
    }
    if (g_los_overlay_cells < 16 || g_los_overlay_cells > 512 || (g_los_overlay_cells & 1))
        g_los_overlay_cells = 512;
    if (g_los_overlay_budget < 1000 || g_los_overlay_budget > 10000) g_los_overlay_budget = 3000;
    if (g_los_overlay_opacity < 1 || g_los_overlay_opacity > 100) g_los_overlay_opacity = 50;
    if (g_los_overlay_grid_metres > 1000) g_los_overlay_grid_metres = 0;
    /* A closer grid is a white sheet on screen, and takes millions of quads. */
    if (g_los_overlay_grid_metres && g_los_overlay_grid_metres < 25) g_los_overlay_grid_metres = 25;
}

#endif
