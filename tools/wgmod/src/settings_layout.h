/* The mod's page in the game's options menu: its rows, layout, drawing and hit testing. Pure, so the host test
 * (tests/settings.c) renders the code the game runs; settings.h finds the native page and saves the changes.
 *
 * Two sorts of rows. ST_LIVE: the setting is read again on every use, so a click writes the live variable and shows at
 * once. ST_HOOKED: a feature with hooks, which may be missing or switched off by a fault; the click goes to g_st_want and
 * dui.ini, and live.h sets the running variable from it. A value outside a row's
 * steps (typed into dui.ini) is shown as it is; the next click moves to the nearest step on that side. Numbers also have a
 * slider over their steps; what it is dragged to counts when it is let go. A colour has a field of colours to click (colors.h),
 * which works as a slider over its cells, the colour itself beside it, and RESET. A sound has
 * a button with its name, which opens a grid of all there are (st_arrange_grid), and one to hear it (sound_choice.h).
 *
 * The page keeps a readable size ([panel] menu_scale) and scrolls by whole rows when a sub-tab does not fit.
 * Requires panel.h, rail_layout.h (rh_click), and config.h's and events.h's variables. */
#ifndef WGMOD_SETTINGS_LAYOUT_H
#define WGMOD_SETTINGS_LAYOUT_H

enum { ST_TOGGLE, ST_PERCENT, ST_METRES, ST_NUMBER, ST_THOUSANDTHS, ST_CHOICE, ST_COLOR, ST_SOUND, ST_ARROW, ST_CELLS, ST_MODES, ST_BUTTON, ST_INFO };
enum { ST_LIVE, ST_HOOKED };
enum { ST_START, ST_PANELS, ST_LABELS, ST_SIGHT, ST_RANGES, ST_ORDERS, ST_STRIKES, ST_ALERTS, ST_LOG, ST_ARROWS, ST_COLORS, ST_SOUNDS, ST_DEV, ST_SUBS };
static const char *const g_st_subs[ST_SUBS] = {"START","PANELS","LABELS","SIGHT","RANGES","ORDERS","STRIKES","ALERTS","LOG","ARROWS","COLORS","SOUNDS","DEV"};
/* DEV is the last, and only there when START has it switched on. */
static int st_subs(void) { return g_dev_tab ? ST_SUBS : ST_SUBS-1; }
/* The tabs with RESET THIS TAB and its dots. */
static int st_resets(int sub) { return sub < ST_COLORS || sub == ST_DEV; }

typedef struct {
    int sub;                      /* the sub-tab it is on */
    const char *group;            /* a heading above this row, or 0 */
    const char *section, *key;    /* in dui.ini */
    const char *label, *hint;
    int kind, when;
    u32 *value;                   /* what runs now */
    const int *needs;             /* the feature it belongs to, itself a row: this one is greyed while that is off */
    const char *zero;             /* shown for 0, or 0 */
    const char *unit;             /* ST_THOUSANDTHS: the unit the thousandths are of */
    const char *const *names, *const *ini;   /* ST_CHOICE: shown, and written to dui.ini */
    u32 lo, hi, step;             /* evenly spaced steps, or */
    u32 list[8], listed;          /* the steps themselves, ascending */
} st_row;

#define ST_TINT(sub,group,section,key,label,hint,which,needs) \
    {sub,group,section,key,label,hint,ST_COLOR,ST_LIVE,&g_co[which],needs,0,0,0,0,0,0,1,{0},0}

#define ST_CUE(sub,group,section,key,label,hint,which,needs) \
    {sub,group,section,key,label,hint,ST_SOUND,ST_LIVE,&g_sd_choice[which],needs,0,0,0,0,0,0,1,{0},0}

static int g_st_sure;       /* 1 + the tab whose RESET waits for the second click */
static int g_st_battle;     /* settings.h: a battle is on, so the game's own cues can be heard */

/* Two settings that are text in dui.ini, as numbers (st_remember). */
static u32 g_st_font, g_st_objectives;
static char g_st_font_file[64] = "BOMBARD_.ttf";
static const char *const g_st_font_names[] = {"BUILT-IN","BOMBARDIER"}, *const g_st_font_ini[] = {"",g_st_font_file};
static const char *const g_st_objective_names[] = {"BY SIDE","BLUE","RED"}, *const g_st_objective_ini[] = {"0","blue","red"};

/* DEV: a button that does something, and a line that only tells (dev_state.h). Neither is a setting. */
#define ST_PRESS(group,label,hint,which) \
    {ST_DEV,group,"","",label,hint,ST_BUTTON,ST_LIVE,&g_dv_button[which],0,0,0,0,0,0,0,1,{0},0}
#define ST_TELL(group,label,which) \
    {ST_DEV,group,"","",label,"The full test asks for one on the map. Without it, that part is left out.",ST_INFO,ST_LIVE,&g_dk_row[which],0,0,0,0,0,0,0,1,{0},0}

/* tests/check-settings.py reads these lines: one macro per row, the arguments in this order. */
#define ST_SWITCH(sub,group,section,key,label,hint,when,var,needs) \
    {sub,group,section,key,label,hint,ST_TOGGLE,when,(u32 *)&var,needs,0,0,0,0,0,1,1,{0},0}
#define ST_STEPS(sub,group,section,key,label,hint,kind,var,needs,zero,unit,lo,hi,step) \
    {sub,group,section,key,label,hint,kind,ST_LIVE,&var,needs,zero,unit,0,0,lo,hi,step,{0},0}
#define ST_LIST(sub,group,section,key,label,hint,kind,var,needs,zero,unit,count,...) \
    {sub,group,section,key,label,hint,kind,ST_LIVE,&var,needs,zero,unit,0,0,0,0,0,{__VA_ARGS__},count}
#define ST_PICK(sub,group,section,key,label,hint,var,names,ini,last) \
    {sub,group,section,key,label,hint,ST_CHOICE,ST_LIVE,&var,0,0,0,names,ini,0,last,1,{0},0}

/* One of a few, each a cell to click; which rows follow may depend on it (st_hidden). */
#define ST_MODE(sub,group,section,key,label,hint,var,names,ini,last) \
    {sub,group,section,key,label,hint,ST_MODES,ST_LIVE,&var,&g_los_overlay,0,0,names,ini,0,last,1,{0},0}
#define ST_MODES_MOST 4
static const char *const g_los_mode_names[] = {"EXACT","GRID","SMOOTH"};
static const char *const g_los_precision_names[] = {"LOW","MEDIUM","HIGH"};

/* START: settings for a stronger or a weaker computer, all at once. g_st_preset is the one that is set just now, worked out from
 * them (st_preset_now), or 3 when they are mixed; it has no line of its own in dui.ini. The first is what the mod comes with. */
#define ST_PRESETS 3
static u32 g_st_preset;
static const char *const g_st_preset_names[] = {"BEST","BALANCED","OLDER PC","-"};
static const struct { u32 *value; u32 set[ST_PRESETS]; } g_st_presets[] = {
    {&g_los_mode,{LOS_SMOOTH,LOS_SMOOTH,LOS_SMOOTH}}, {&g_los_precision,{LOS_HIGH,LOS_MEDIUM,LOS_MEDIUM}}, {&g_los_pictures,{100,60,30}}, {&g_los_threads,{1,1,1}},
    {&g_los_range_m,{3500,3500,3500}}, {&g_los_overlay_grid_metres,{0,0,0}},
    {(u32 *)&g_orders_always,{1,1,0}}, {(u32 *)&g_orders_queued_routes,{1,1,0}},
};
#define ST_PRESET_PARTS (sizeof g_st_presets/sizeof g_st_presets[0])
static void st_preset_now(void)
{
    for (g_st_preset = 0; g_st_preset < ST_PRESETS; g_st_preset++) {
        u32 k = 0;
        while (k < ST_PRESET_PARTS && *g_st_presets[k].value == g_st_presets[k].set[g_st_preset]) k++;
        if (k == ST_PRESET_PARTS) return;
    }
}

/* ARROWS: a row for each kind of arrow with a sample of it, as SOUNDS has one for each event. A click opens that arrow (g_ln_open):
 * its style and its arrowheads, each from a line of cells to click, then width and so on. Those rows edit g_ln_edit, a copy of
 * the opened one's look (line_style.h); a change goes from there into g_ln and dui.ini (settings.h, st_save_arrow).
 * tests/check-settings.py knows all these rows as EDIT. */
static u32 g_ln_open;               /* 0 none, 1 all of them, else 2+LN_* */
static ln_look g_ln_edit = {LN_SOLID,1,100,100,100,0,0};
static u32 g_ln_all;                /* the row for all of them has nothing of its own */
#define ST_LINE_CELLS 4             /* styles; 0 to 3 arrowheads */
_Static_assert(LN_STYLES == ST_LINE_CELLS && LN_HEADS+1 == ST_LINE_CELLS, "cells of the two rows");
#define ST_EDIT_ARROW(group,key,label,hint,var) \
    {ST_ARROWS,group,"arrows",key,label,hint,ST_ARROW,ST_LIVE,&var,0,0,0,0,0,0,0,1,{0},0}
#define ST_EDIT_CELLS(group,key,label,hint,var) \
    {ST_ARROWS,group,"arrows",key,label,hint,ST_CELLS,ST_LIVE,&var,0,0,0,0,0,0,ST_LINE_CELLS-1,1,{0},0}
#define ST_EDIT_STEPS(group,key,label,hint,var,zero,lo,hi,step) \
    {ST_ARROWS,group,"arrows",key,label,hint,ST_PERCENT,ST_LIVE,&var,0,zero,0,0,0,lo,hi,step,{0},0}
#define ST_EDIT_TINT(group,key,label,hint,var) \
    {ST_ARROWS,group,"arrows",key,label,hint,ST_COLOR,ST_LIVE,&var,0,0,0,0,0,0,0,1,{0},0}

static const st_row g_st_rows[] = {
    ST_MODE(ST_START,"PERFORMANCE","","","Ready-made settings","Sets mode, range, detail and pictures of the line of sight, its grid, and the orders of units not selected. Each can still be changed by itself.",g_st_preset,g_st_preset_names,g_st_preset_names,2),
    ST_STEPS(ST_START,"SIZE AND FONT","panel","menu_scale","Size of this menu","On top of the game's HUD size. The page scrolls: mouse wheel or the bar on the right.",ST_PERCENT,g_menu_scale,0,0,0,100,200,10),
    ST_STEPS(ST_START,0,"panel","scale","Panel and rail size","The unit panel and the right-side rail, on top of the game's HUD size.",ST_PERCENT,g_panel_scale,0,0,0,75,200,5),
    ST_PICK(ST_START,0,"panel","font","Font","Bombardier is the game's font. Its file is not included; without it the built-in font is used.",g_st_font,g_st_font_names,g_st_font_ini,1),
    ST_SWITCH(ST_START,"FOR TESTING","dev","tab","Developer tab","Adds the tab DEV: log, sync and speed checks, tests (DEV-README.txt). Under SIGHT it also allows a range below 3500 m and more than one thread.",ST_LIVE,g_dev_tab,0),

    ST_SWITCH(ST_PANELS,"UNIT PANEL","panel","redraw","Unit panel","Weapon ammo, unit tiles and firing details. Off: the game's panel.",ST_HOOKED,g_panel_redraw,0),
    ST_SWITCH(ST_PANELS,0,"panel","fire_detail","Always show firing details","Off: only while the weapon is engaged.",ST_LIVE,g_panel_detail_always,&g_panel_redraw),
    ST_SWITCH(ST_PANELS,0,"weapons","instant_icons","Weapon icons react at once","When ordering weapons off. The weapons still switch off at the usual time.",ST_HOOKED,g_weapon_icons,0),
    ST_SWITCH(ST_PANELS,"TABS ON THE LEFT","selection","enabled","Unit, group and airport tabs","The selection panel on the left. Off: the game's own.",ST_HOOKED,g_selection,0),
    ST_SWITCH(ST_PANELS,0,"selection","start_airport","Start with the AIRPORT tab","Opens as soon as you have planes. Before the GROUPS tab, if both are on.",ST_LIVE,g_start_airport,&g_selection),
    ST_SWITCH(ST_PANELS,0,"selection","start_groups","Start with the GROUPS tab","Your control groups.",ST_LIVE,g_start_groups,&g_selection),
    ST_SWITCH(ST_PANELS,0,"selection","start_3d","Start with the 3D view","The selected unit's 3D view.",ST_LIVE,g_start_3d,&g_selection),
    ST_SWITCH(ST_PANELS,"RIGHT-SIDE RAIL","rail","redraw","Right-side rail","Score, markers, players and event log. Off: the game's HUD.",ST_HOOKED,g_rail_redraw,0),
    ST_SWITCH(ST_PANELS,0,"rail","timer","Game clock","Click the clock to switch between time left and elapsed.",ST_LIVE,g_rail_timer,&g_rail_redraw),
    ST_SWITCH(ST_PANELS,0,"rail","ruler","Ruler (DIST)","The DIST button on the rail: two clicks on the map give the distance between them.",ST_LIVE,g_rail_ruler,&g_rail_redraw),
    ST_SWITCH(ST_PANELS,"DRAWING ON THE MAP","rail","draw","Drawing (DRAW)","The DRAW button on the rail: a pen and a highlighter for the map. Only you see it. Colours are under COLORS.",ST_LIVE,g_rail_draw,&g_rail_redraw),
    ST_STEPS(ST_PANELS,0,"draw","pen_width","Pen width","The same on the screen from any distance. Also in the toolbox. For new strokes.",ST_PERCENT,g_draw_width[0],&g_rail_draw,0,0,50,300,25),
    ST_STEPS(ST_PANELS,0,"draw","pen_opacity","Pen opacity","Lower values let more of the ground through. Also in the toolbox. For new strokes.",ST_PERCENT,g_draw_opacity[0],&g_rail_draw,0,0,10,100,5),
    ST_STEPS(ST_PANELS,0,"draw","marker_width","Highlighter width","As wide on the ground as it looks while you draw. Also in the toolbox. For new strokes.",ST_PERCENT,g_draw_width[1],&g_rail_draw,0,0,50,300,25),
    ST_STEPS(ST_PANELS,0,"draw","marker_opacity","Highlighter opacity","Lower values let more of the ground through. Also in the toolbox. For new strokes.",ST_PERCENT,g_draw_opacity[1],&g_rail_draw,0,0,10,100,5),
    ST_SWITCH(ST_PANELS,"OTHER","minimap","compass","Compass on the minimap","N, E, S and W on the minimap's rim.",ST_HOOKED,g_minimap_compass,0),
    ST_SWITCH(ST_PANELS,0,"income","decimals","Points and income to a tenth","Shared zone income shows your exact share. A number changes with its next update.",ST_HOOKED,g_income_decimals,0),
    ST_SWITCH(ST_PANELS,0,"airport","countdown","Seconds until a plane is ready","Off: the game's refit bar.",ST_HOOKED,g_countdown,0),
    ST_PICK(ST_PANELS,0,"objectives","names","Objective names","Blue: ALPHA, BRAVO... Red: ANNA, BORIS... By side: as the game picks them. From the next match on.",g_st_objectives,g_st_objective_names,g_st_objective_ini,2),

    ST_SWITCH(ST_LABELS,0,"labels","redesign","Redesigned labels","Off: the game's labels, and nothing below applies.",ST_HOOKED,g_label_redesign,0),
    ST_SWITCH(ST_LABELS,"TILES","labels","tiles","Status tiles","Small ammo, repair, fuel and supply tiles. Off: the game's squares.",ST_HOOKED,g_label_tiles,&g_label_redesign),
    ST_SWITCH(ST_LABELS,0,"labels","lock_tile","Lock-on tile","Fills while aiming, white when locked. Off: the game's crosshair.",ST_HOOKED,g_label_lock_tile,&g_label_redesign),
    ST_STEPS(ST_LABELS,0,"labels","tile_scale","Tile size","The status and lock-on tiles beside a label. The label itself keeps its size.",ST_PERCENT,g_label_tile_scale,&g_label_redesign,0,0,50,300,25),
    ST_LIST(ST_LABELS,0,"labels","tile_name_ms","Tile names after","Hold the mouse on a status tile to see what it means. Needs the right-side rail.",ST_THOUSANDTHS,g_label_tile_name_ms,&g_label_redesign,"OFF"," s",8,0,200,500,800,1000,1500,2000,3000),
    ST_SWITCH(ST_LABELS,"EFFECTS","labels","crit_line","Critical hits in one line","Short words with the seconds left. Off: the game's list.",ST_HOOKED,g_label_crit_line,&g_label_redesign),
    ST_SWITCH(ST_LABELS,0,"labels","stun_stripes","Stun stripes","Stripes that count down a stun. Off: the STUNNED text.",ST_HOOKED,g_label_stun_stripes,&g_label_crit_line),
    ST_SWITCH(ST_LABELS,0,"labels","morale_ring","Morale-coloured edge","Off: the game's panic square comes back.",ST_LIVE,g_label_morale_ring,&g_label_redesign),

    ST_SWITCH(ST_SIGHT,0,"los","enabled","Line of sight tool","Hold left Alt. Orders and artillery markers need it too.",ST_HOOKED,g_los_overlay,0),
    ST_MODE(ST_SIGHT,"HIDDEN GROUND","los","mode","Mode","SMOOTH: one surface whose edge glides, on threads of its own. GRID: redrawn step by step. EXACT: every point asked of the game, which takes seconds.",g_los_mode,g_los_mode_names,g_los_mode_ini,2),
    ST_LIST(ST_SIGHT,0,"los","range_m","Drawing range","How far hidden ground is drawn. Nobody spots past 3500 m; only SMOOTH goes further. SPOTS: as far as the unit spots. Less than 3500 m needs the Developer tab.",ST_METRES,g_los_range_m,&g_los_overlay,"SPOTS",0,8,2000,2500,3000,3500,4500,5500,7000,0),
    ST_SWITCH(ST_SIGHT,0,"los","end_ring","Circle where it ends","Around everything that is drawn.",ST_LIVE,g_los_end_ring,&g_los_overlay),
    ST_STEPS(ST_SIGHT,0,"los","threads","Processor threads","One thread works out the line of sight. More than one, up to 4, needs the Developer tab (under START).",ST_NUMBER,g_los_threads,&g_los_overlay,0,0,1,4,1),
    ST_PICK(ST_SIGHT,0,"los","precision","Precision","How many points are worked out. High: every 14 m, as fine as the game's ground. Medium and low: every 28 or 55 m and the rest where those differ; smaller hidden spots can be missed.",g_los_precision,g_los_precision_names,g_los_precision_ini,2),
    ST_LIST(ST_SIGHT,0,"los","pictures","Pictures a second","At most. Fewer leave more of the processor to the game, and the edge glides less smoothly.",ST_NUMBER,g_los_pictures,&g_los_overlay,0,0,5,15,30,45,60,100),
    ST_LIST(ST_SIGHT,0,"los","cells","Precision","How many points the circle is across. Lower values update faster, with coarser edges.",ST_NUMBER,g_los_overlay_cells,&g_los_overlay,0,0,6,64,128,192,256,384,512),
    ST_STEPS(ST_SIGHT,0,"los","budget_us","Time per frame","More makes it follow faster and may lower the frame rate.",ST_THOUSANDTHS,g_los_overlay_budget,&g_los_overlay,0," ms",1000,10000,1000),
    ST_STEPS(ST_SIGHT,0,"los","opacity","Shading strength","Hidden ground only; rings and outlines stay as they are.",ST_PERCENT,g_los_overlay_opacity,&g_los_overlay,0,0,10,100,10),
    ST_LIST(ST_SIGHT,0,"los","grid_m","Grid spacing","The grid over hidden ground.",ST_METRES,g_los_overlay_grid_metres,&g_los_overlay,"OFF",0,8,0,25,50,100,200,250,500,1000),
    ST_SWITCH(ST_SIGHT,"WHEN AND WHOSE","los","alt_double_tap","Double-tap left Alt keeps it open","Double-tap again to close it.",ST_LIVE,g_los_alt_double_tap,&g_los_overlay),
    ST_SWITCH(ST_SIGHT,0,"los","several","With several units selected","Shows what one of them sees; Tab goes to the next stack. Off: follows the mouse.",ST_LIVE,g_los_several,&g_los_overlay),
    ST_SWITCH(ST_SIGHT,0,"rail","wide","Layers always on the rail","A second column: a layer clicked on stays on for the selected unit without Alt.",ST_LIVE,g_rail_wide,&g_rail_redraw),

    ST_STEPS(ST_RANGES,"WEAPON RANGES (WPN)","los","weapons_width","Width of the lines","100% is 4 m on the ground.",ST_PERCENT,g_los_weapons_width,&g_los_overlay,0,0,50,500,50),
    ST_TINT(ST_RANGES,0,"colors","los_weapon_1","First weapon","The left one on the unit panel: its rings and their names.",CO_WEAPON_1,&g_los_overlay),
    ST_TINT(ST_RANGES,0,"colors","los_weapon_2","Second weapon","The middle one on the unit panel: its rings and their names.",CO_WEAPON_2,&g_los_overlay),
    ST_TINT(ST_RANGES,0,"colors","los_weapon_3","Third weapon","The right one on the unit panel: its rings and their names.",CO_WEAPON_3,&g_los_overlay),
    ST_TINT(ST_RANGES,0,"colors","los_supply","Resupply radius","Of supply units, with the WPN layer.",CO_RESUPPLY,&g_los_overlay),
    ST_STEPS(ST_RANGES,"OPTICS (OPT) AND STEALTH (SLT)","los","optics_width","Optics: width of the lines","100% is 4 m on the ground.",ST_PERCENT,g_los_optics_width,&g_los_overlay,0,0,50,500,50),
    ST_STEPS(ST_RANGES,0,"los","stealth_width","Stealth: width of the lines","100% is 4 m on the ground.",ST_PERCENT,g_los_stealth_width,&g_los_overlay,0,0,50,500,50),
    ST_TINT(ST_RANGES,0,"colors","los_poor","Bad and poor","Rings named so, in both layers.",CO_POOR,&g_los_overlay),
    ST_TINT(ST_RANGES,0,"colors","los_medium","Medium","The ring named so, in both layers.",CO_MEDIUM,&g_los_overlay),
    ST_TINT(ST_RANGES,0,"colors","los_good","Good and very good","Rings named so, in both layers.",CO_GOOD,&g_los_overlay),
    ST_TINT(ST_RANGES,0,"colors","los_best","Exceptional","The ring named so, in both layers.",CO_BEST,&g_los_overlay),
    ST_STEPS(ST_RANGES,"RING AT THE SPOTTING RANGE","los","spots_width","Width of its line","How far the unit itself spots, where the drawing goes on past that. 100% is 4 m on the ground.",ST_PERCENT,g_los_spots_width,&g_los_overlay,0,0,50,500,50),
    ST_TINT(ST_RANGES,0,"colors","los_spotting","Its colour","Of the line and its name.",CO_SPOTS,&g_los_overlay),
    ST_STEPS(ST_RANGES,"FRONT ARMOR (FA)","los","armor_width","Width of the lines","100% is 4 m on the ground.",ST_PERCENT,g_los_armor_width,&g_los_overlay,0,0,50,500,50),
    ST_TINT(ST_RANGES,0,"colors","los_armor","Colour","Of the cone in front of the unit.",CO_ARMOR,&g_los_overlay),
    ST_STEPS(ST_RANGES,"NAMES ON THE RINGS","los","name_size","Text size","Of weapons, optics, stealth and the spotting range. Small rings keep theirs small.",ST_PERCENT,g_los_name_size,&g_los_overlay,0,0,50,300,10),
    ST_STEPS(ST_RANGES,0,"los","name_scaling","Text grows with distance","100%: stays readable when you zoom out. 0%: shrinks with the ground.",ST_PERCENT,g_los_name_scaling,&g_los_overlay,"0%",0,0,100,10),
    ST_SWITCH(ST_RANGES,"RING AROUND THE UNIT","los","mark_unit","With several selected","With several selected, a double ring under the one it is from. Tab goes to the next.",ST_LIVE,g_los_mark_unit,&g_los_several),
    ST_STEPS(ST_RANGES,0,"los","mark_width","Width of its lines","Of both rings, near and far.",ST_PERCENT,g_los_mark_width,&g_los_mark_unit,0,0,50,500,50),
    ST_TINT(ST_RANGES,0,"colors","los_unit","Its colour","Of the double ring around the unit shown.",CO_SIGHT_UNIT,&g_los_mark_unit),
    ST_STEPS(ST_RANGES,0,"los","mark_size","Size of the ring","Of the double ring, near and far.",ST_PERCENT,g_los_mark_size,&g_los_mark_unit,0,0,50,300,10),
    ST_STEPS(ST_RANGES,0,"los","mark_scaling","Ring grows with distance","100%: stays as large when you zoom out. 0%: shrinks with the ground.",ST_PERCENT,g_los_mark_scaling,&g_los_mark_unit,"0%",0,0,100,10),
    ST_STEPS(ST_RANGES,"SQUARE AROUND TARGETS","orders","target_width","Width of its line","On the ground, and the least width on the screen from afar.",ST_PERCENT,g_orders_target_width,&g_orders_targets,0,0,50,500,50),
    ST_TINT(ST_RANGES,0,"colors","target","Its colour","Around enemies the selected units are firing at. Switched on under ORDERS.",CO_TARGET,&g_orders_targets),

    ST_SWITCH(ST_ORDERS,0,"orders","enabled","Orders of selected units","The current order's route, then the queued ones.",ST_HOOKED,g_orders,&g_los_overlay),
    ST_SWITCH(ST_ORDERS,0,"orders","always","Orders of all your units, always","Routes and arrows stay when nothing is selected.",ST_LIVE,g_orders_always,&g_orders),
    ST_STEPS(ST_ORDERS,0,"orders","always_opacity","Strength when not selected","Lower values make the orders of units that are not selected fainter.",ST_PERCENT,g_orders_always_opacity,&g_orders_always,0,0,20,100,10),
    ST_SWITCH(ST_ORDERS,0,"orders","queued_routes","Shift orders along their route","The way the unit will take, by road for a fast move. Off: straight lines.",ST_LIVE,g_orders_queued_routes,&g_orders),
    ST_SWITCH(ST_ORDERS,"ALSO SHOW","orders","targets","Square around their targets","Around the enemies the selected units are firing at, while your side sees them. Its look is set under RANGES.",ST_LIVE,g_orders_targets,&g_orders),
    ST_SWITCH(ST_ORDERS,0,"orders","incoming","Bought units on their way","A dashed arrow, blue or red as your side, from where they will enter to where you sent them.",ST_LIVE,g_orders_incoming,&g_orders),

    ST_SWITCH(ST_STRIKES,"ARTILLERY","artillery","enabled","Artillery markers","Your own and allied salvos: aim, rounds in the air, rounds landed.",ST_HOOKED,g_artillery,&g_los_overlay),
    ST_STEPS(ST_STRIKES,0,"artillery","text_size","Text size","The text under the rings, near and far.",ST_PERCENT,g_salvo_text_size,&g_artillery,0,0,50,300,10),
    ST_STEPS(ST_STRIKES,0,"artillery","text_scaling","Text grows with distance","100%: stays readable when you zoom out. 0%: shrinks with the ground.",ST_PERCENT,g_salvo_text_scaling,&g_artillery,"0%",0,0,100,10),
    ST_SWITCH(ST_STRIKES,"BOMBING","aircraft","bombs","Bombing markers","A red X where your side's planes will bomb: seconds to the drop and to impact.",ST_LIVE,g_air_bombs,&g_los_overlay),
    ST_STEPS(ST_STRIKES,0,"aircraft","bomb_text_size","Text size","The text under the red X, near and far.",ST_PERCENT,g_bomb_text_size,&g_air_bombs,0,0,50,300,10),
    ST_STEPS(ST_STRIKES,0,"aircraft","bomb_text_scaling","Text grows with distance","100%: stays readable when you zoom out. 0%: shrinks with the ground.",ST_PERCENT,g_bomb_text_scaling,&g_air_bombs,"0%",0,0,100,10),
    ST_SWITCH(ST_STRIKES,"FLIGHT PATHS","aircraft","path","Planes","White dashes along your planes' planned path.",ST_LIVE,g_air_path,&g_los_overlay),
    ST_SWITCH(ST_STRIKES,0,"aircraft","helicopters","Helicopters","White dashes over the ground to where your helicopters are going, Shift orders included.",ST_LIVE,g_air_heli_path,&g_los_overlay),

    ST_SWITCH(ST_ALERTS,"ENEMY AIRCRAFT","events","enemy_aircraft","Warn of enemy aircraft","An alarm, a banner beside the rail and a row.",ST_LIVE,g_air_alert,&g_events_enabled),
    ST_LIST(ST_ALERTS,0,"events","banner_aircraft_ms","Banner shown for","Several banners stand one under the other. The sound and the log row stay when this is off.",ST_THOUSANDTHS,g_banner_ms[0],&g_events_enabled,"OFF"," s",8,0,3000,6000,10000,15000,20000,30000,60000),
    ST_SWITCH(ST_ALERTS,"BELL: A UNIT OF YOURS IS ATTACKED","events","bell","Bell button","Left of the unit panel; click it for the units to watch. Needs the unit panel.",ST_LIVE,g_watch_bell,&g_events_enabled),
    ST_SWITCH(ST_ALERTS,0,"events","bell_once","Off after the first attack","The bell of that stack goes out once it has rung.",ST_LIVE,g_bell_once,&g_watch_bell),
    ST_LIST(ST_ALERTS,0,"events","banner_attack_ms","Banner shown for","The bell's banner. The sound and the log row stay when this is off.",ST_THOUSANDTHS,g_banner_ms[1],&g_events_enabled,"OFF"," s",8,0,3000,6000,10000,15000,20000,30000,60000),
    ST_SWITCH(ST_ALERTS,"BINOCULARS: A UNIT OF YOURS SEES AN ENEMY","events","binoculars","Binoculars button","Left of the unit panel. Need the unit panel and the line of sight tool.",ST_LIVE,g_watch_eyes,&g_events_enabled),
    ST_SWITCH(ST_ALERTS,0,"events","binoculars_once","Off after the first enemy","The binoculars of that stack go out once they have reported.",ST_LIVE,g_eyes_once,&g_watch_eyes),
    ST_LIST(ST_ALERTS,0,"events","banner_contact_ms","Banner shown for","The binoculars' banner. The sound and the log row stay when this is off.",ST_THOUSANDTHS,g_banner_ms[2],&g_events_enabled,"OFF"," s",8,0,3000,6000,10000,15000,20000,30000,60000),
    ST_LIST(ST_ALERTS,"ALL ALERTS","events","watch_pause_ms","Pause between bells, binoculars","One bell keeps the other bells quiet this long, and so do the binoculars. Log rows still come.",ST_THOUSANDTHS,g_watch_pause_ms,&g_events_enabled,"NONE"," s",8,0,5000,10000,15000,20000,30000,45000,60000),
    ST_LIST(ST_ALERTS,0,"events","sound_cooldown_ms","Pause between alert sounds","Beacons always sound.",ST_THOUSANDTHS,g_events_sound_ms,&g_events_enabled,"NONE"," s",8,0,500,1000,1500,2000,3000,5000,10000),

    ST_SWITCH(ST_LOG,0,"events","enabled","Event log","On the rail; replaces the game's alert sounds. Off: the game's notifications.",ST_HOOKED,g_events_enabled,&g_rail_redraw),
    ST_LIST(ST_LOG,0,"events","merge_ms","Merge repeated events within","Game time. Off: every event gets its own row.",ST_THOUSANDTHS,g_events_merge_ms,&g_events_enabled,"OFF"," s",8,0,5000,10000,15000,20000,30000,45000,60000),
    ST_SWITCH(ST_LOG,"HITS","events","offscreen_only","Only units off screen","Damage, suppression and losses. Off: units anywhere.",ST_LIVE,g_events_offscreen,&g_events_enabled),
    ST_LIST(ST_LOG,0,"events","damage_threshold","Damage worth a row","Hits on one unit add up over the time below.",ST_NUMBER,g_events_damage_min,&g_events_enabled,"ANY",0,8,0,1,2,3,4,5,7,10),
    ST_LIST(ST_LOG,0,"events","suppression_threshold","Suppression worth a row","Hits on one unit add up over the time below.",ST_NUMBER,g_events_suppression_min,&g_events_enabled,"ANY",0,8,0,50,100,200,300,400,500,1000),
    ST_LIST(ST_LOG,0,"events","threshold_window_ms","Hits add up over","Game time.",ST_THOUSANDTHS,g_events_hit_ms,&g_events_enabled,0," s",8,1000,2000,4000,6000,8000,10000,20000,60000),
    ST_SWITCH(ST_LOG,"MATCH","events","match_start","End of deployment","A row when the match starts.",ST_LIVE,g_events_match_start,&g_events_enabled),
    ST_SWITCH(ST_LOG,0,"events","match_end","End of the match","A row with the result.",ST_LIVE,g_events_match_end,&g_events_enabled),
    ST_SWITCH(ST_LOG,0,"events","score_margin","A team starts or stops winning","Once it has stayed that way for a minute of game time.",ST_LIVE,g_events_score_margin,&g_events_enabled),

    ST_EDIT_ARROW(0,"all","All arrows","Set one thing for all of them at once; the rest of each stays.",g_ln_all),
    ST_EDIT_ARROW("ORDERS","move","Move","A move, by the shortest way. Click for its style.",g_ln[LN_MOVE].style),
    ST_EDIT_ARROW(0,"fast_move","Fast move","A move by road. Click for its style.",g_ln[LN_FAST].style),
    ST_EDIT_ARROW(0,"reverse","Reverse","Driving backwards. Its arrowheads point back at the unit. Click for its style.",g_ln[LN_REVERSE].style),
    ST_EDIT_ARROW(0,"attack_move","Attack-move","Moving, and stopping to fire. Click for its style.",g_ln[LN_HUNT].style),
    ST_EDIT_ARROW(0,"attack","Attack","To the target of an attack order. Click for its style.",g_ln[LN_ATTACK].style),
    ST_EDIT_ARROW(0,"unload","Unload","To where passengers get out. Click for its style.",g_ln[LN_UNLOAD].style),
    ST_EDIT_ARROW(0,"load","Load","On the way into a transport. Click for its style.",g_ln[LN_LOAD].style),
    ST_EDIT_ARROW(0,"supply","Supply","On the way to resupply. Click for its style.",g_ln[LN_SUPPLY].style),
    ST_EDIT_ARROW(0,"other","Any other order","Orders without a look of their own. Click for its style.",g_ln[LN_OTHER].style),
    ST_EDIT_ARROW("ON THEIR WAY","bought","Bought units","From where they will enter to where you sent them. Click for its style.",g_ln[LN_BOUGHT].style),
    ST_EDIT_ARROW(0,"plane_path","Planes' flight paths","Along their planned path. Click for its style.",g_ln[LN_PLANE].style),
    ST_EDIT_ARROW(0,"helicopter_path","Helicopters' paths","In the air, Shift orders included. Click for its style.",g_ln[LN_HELICOPTER].style),
    ST_EDIT_CELLS(0,"style","Style","A line, dashes, dots, or dashes and dots.",g_ln_edit.style),
    ST_EDIT_CELLS(0,"heads","Arrowheads","None, one, two or three.",g_ln_edit.heads),
    ST_EDIT_STEPS(0,"width","Width","On the ground, and the least width on the screen from afar.",g_ln_edit.width,0,50,300,25),
    ST_EDIT_STEPS(0,"opacity","Strength","Lower values let more of the ground through. Its colour is set under COLORS.",g_ln_edit.opacity,0,10,100,10),
    ST_EDIT_STEPS(0,"head","Arrowhead size","It also grows with the width.",g_ln_edit.head,0,50,300,25),
    ST_EDIT_STEPS("BORDER","border","Border width","Along both sides, as a part of half the line's width.",g_ln_edit.border,"NONE",0,100,25),
    ST_EDIT_TINT(0,"border_color","Border colour","Dark ones set a line off from bright fields, light ones from woods.",g_ln_edit.rgb),

    ST_SWITCH(ST_COLORS,0,"los","true_colours","True colours on the ground","The colours below as they were given. Off: much paler.",ST_LIVE,g_los_true_colours,&g_los_overlay),
    ST_TINT(ST_COLORS,"ORDERS","colors","move","Move","A move, by the shortest way.",CO_MOVE,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","fast_move","Fast move","A move by road.",CO_FAST,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","reverse","Reverse","Driving backwards.",CO_REVERSE,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","attack_move","Attack-move","Moving, and stopping to fire.",CO_HUNT,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","attack","Attack","The line to the target of an attack order.",CO_ATTACK,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","unload","Unload","Where passengers get out.",CO_UNLOAD,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","load","Load","On the way into a transport.",CO_LOAD,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","altitude","Land, climb and descend","The circle around the helicopter.",CO_ALTITUDE,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","evacuate","Evacuate","The circle where a plane is sent home.",CO_EVACUATE,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","supply","Supply","On the way to resupply.",CO_SUPPLY,&g_orders),
    ST_TINT(ST_COLORS,0,"colors","other","Any other order","Orders without a colour of their own.",CO_OTHER,&g_orders),
    ST_TINT(ST_COLORS,"BOUGHT UNITS","colors","bought_blue","Bought units, left side","When your team is on the left of the score.",CO_BOUGHT_BLUE,&g_orders_incoming),
    ST_TINT(ST_COLORS,0,"colors","bought_red","Bought units, right side","When your team is on the right of the score.",CO_BOUGHT_RED,&g_orders_incoming),
    ST_TINT(ST_COLORS,"AIRCRAFT AND ARTILLERY","colors","plane_path","Planes' flight paths","The dashes along their planned path.",CO_PLANE,&g_air_path),
    ST_TINT(ST_COLORS,0,"colors","helicopter_path","Helicopters' paths","The dashes in the air, Shift orders included.",CO_HELICOPTER,&g_air_heli_path),
    ST_TINT(ST_COLORS,0,"colors","bombs","Bombing markers","The X, and the bombs under it.",CO_BOMBS,&g_air_bombs),
    ST_TINT(ST_COLORS,0,"colors","salvo_own","Your artillery","The ring of your salvos. Its darker and lighter shades follow.",CO_SALVO_OWN,&g_artillery),
    ST_TINT(ST_COLORS,0,"colors","salvo_ally","Allies' artillery","The ring of their salvos. Its darker and lighter shades follow.",CO_SALVO_ALLY,&g_artillery),
    ST_TINT(ST_COLORS,"LINE OF SIGHT","colors","los_hidden","Hidden ground","The shading and the grid. Their strength is set under SIGHT, the rings under RANGES.",CO_GRID,&g_los_overlay),
    ST_TINT(ST_COLORS,0,"colors","los_edge","Edge of sight","The line between seen and hidden ground.",CO_EDGE,&g_los_overlay),
    ST_TINT(ST_COLORS,0,"colors","ruler","Ruler","The line and the distance at its end.",CO_RULER,&g_los_overlay),
    ST_TINT(ST_COLORS,"DRAWING ON THE MAP","colors","draw_1","Colour 1","Of the DRAW toolbox. What is already drawn with it changes too.",CO_DRAW_1,&g_rail_draw),
    ST_TINT(ST_COLORS,0,"colors","draw_2","Colour 2","Of the DRAW toolbox. What is already drawn with it changes too.",CO_DRAW_2,&g_rail_draw),
    ST_TINT(ST_COLORS,0,"colors","draw_3","Colour 3","Of the DRAW toolbox. What is already drawn with it changes too.",CO_DRAW_3,&g_rail_draw),
    ST_TINT(ST_COLORS,0,"colors","draw_4","Colour 4","Of the DRAW toolbox. What is already drawn with it changes too.",CO_DRAW_4,&g_rail_draw),
    ST_TINT(ST_COLORS,0,"colors","draw_5","Colour 5","Of the DRAW toolbox. What is already drawn with it changes too.",CO_DRAW_5,&g_rail_draw),

    ST_CUE(ST_SOUNDS,"ALERTS","event_sounds","enemy_aircraft_spotted","Enemy aircraft in sight","The alarm when your side first sees an enemy plane.",EQ_ENEMY_AIRCRAFT,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","watched_unit_attacked","Bell: watched unit attacked","For the units you rang the bell on.",EQ_UNDER_ATTACK,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","watched_unit_contact","Binoculars: enemy seen","For the units you gave the binoculars.",EQ_CONTACT,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","beacon_placed","Beacon placed","By you or a teammate. Always heard.",EQ_BEACON,&g_events_enabled),
    ST_CUE(ST_SOUNDS,"YOUR UNITS","event_sounds","unit_destroyed","Unit destroyed","One of yours.",EQ_DESTROYED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","unit_damaged","Unit damaged","From the damage set under LOG.",EQ_DAMAGED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","unit_suppressed","Unit suppressed","From the suppression set under LOG.",EQ_SUPPRESSED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","fob_lost","FOB lost","Taken by the enemy.",EQ_FOB_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","supply_vehicle_lost","Supply vehicle lost","Taken by the enemy.",EQ_SUPPLY_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","supply_boat_lost","Supply boat lost","Taken by the enemy.",EQ_BOAT_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","fob_captured","FOB captured","From the enemy.",EQ_FOB_CAPTURED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","supply_vehicle_captured","Supply vehicle captured","From the enemy.",EQ_SUPPLY_CAPTURED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","supply_boat_captured","Supply boat captured","From the enemy.",EQ_BOAT_CAPTURED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,"ZONES","event_sounds","objective_secured","Zone secured","By your side.",EQ_OBJECTIVE_SECURED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","objective_lost","Zone lost","Your side no longer holds it.",EQ_OBJECTIVE_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","objective_secured_by_enemy","Zone taken by the enemy","The enemy holds it now.",EQ_OBJECTIVE_ENEMY,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","objective_contested","Zone contested","Command units of both sides are in it.",EQ_OBJECTIVE_CONTESTED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","objective_lost_by_enemy","Zone lost by the enemy","Left without a command unit.",EQ_OBJECTIVE_LOST_ENEMY,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","spawn_point_secured","Spawn point secured","By your side.",EQ_SPAWN_SECURED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","spawn_point_lost","Spawn point lost","By your side.",EQ_SPAWN_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","spawn_point_secured_by_enemy","Spawn point taken by the enemy","The enemy can bring units in there.",EQ_SPAWN_ENEMY,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","spawn_point_lost_by_enemy","Spawn point lost by the enemy","The enemy can no longer bring units in there.",EQ_SPAWN_LOST_ENEMY,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","air_corridor_secured","Air corridor secured","By your side.",EQ_AIR_SECURED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","air_corridor_lost","Air corridor lost","By your side.",EQ_AIR_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","naval_corridor_secured","Sea corridor secured","By your side.",EQ_NAVAL_SECURED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","naval_corridor_lost","Sea corridor lost","By your side.",EQ_NAVAL_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,"MATCH","event_sounds","match_started","Match started","When deployment ends.",EQ_MATCH_STARTED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","match_ended","Match ended","Needs the end of the match switched on under LOG.",EQ_MATCH_ENDED,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","match_won","Match won","On top of the one above.",EQ_MATCH_WON,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","match_lost","Match lost","On top of the one above.",EQ_MATCH_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","match_draw","Match drawn","On top of the one above.",EQ_MATCH_DRAW,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","time_half_elapsed","Half of the time gone","Of the battle time.",EQ_HALF,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","time_quarter_remaining","A quarter of the time left","Of the battle time.",EQ_QUARTER,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","team_winning","Your team is winning","Once it has stayed that way for a minute.",EQ_TEAM_WINNING,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","team_winning_lost","Your team no longer winning","Once it has stayed that way for a minute.",EQ_TEAM_WINNING_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","enemy_winning","Enemy team is winning","Once it has stayed that way for a minute.",EQ_ENEMY_WINNING,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","enemy_winning_lost","Enemy team no longer winning","Once it has stayed that way for a minute.",EQ_ENEMY_WINNING_LOST,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","player_left","Player left","Any player.",EQ_PLAYER_LEFT,&g_events_enabled),
    ST_CUE(ST_SOUNDS,0,"event_sounds","player_surrendered","Player surrendered","Any player.",EQ_PLAYER_SURRENDERED,&g_events_enabled),

    ST_PICK(ST_DEV,"LOG","dev","log","Detail of dui.log","See DEV-README.txt.",g_log_level,g_log_names,g_log_ini,2),
    ST_LIST(ST_DEV,0,"dev","log_mb","Largest size of dui.log","In megabytes. When it is reached, only faults are still written. Each start of the game begins a new log.",ST_NUMBER,g_log_mb,0,"NO LIMIT",0,7,0,1,5,10,20,50,100),
    ST_SWITCH(ST_DEV,"SYNC IN MULTIPLAYER","dev","sync_code","Sync code on the screen","A code made of the whole simulation every 10 s. Two players with this on should see the same one at the same time.",ST_LIVE,g_dev_sync,0),
    ST_SWITCH(ST_DEV,0,"debug","sync_log","Sync numbers in the log","Writes the same check to dui.log, to compare two players' logs or a match with its replay later.",ST_LIVE,g_sync_log,0),
    ST_SWITCH(ST_DEV,"PERFORMANCE","dev","frames","Frame times on the screen","Frames a second, the average and the longest frame, and the mod's own drawing. For dui.log set its detail to NORMAL; this is not needed for that.",ST_LIVE,g_dev_frames,0),
    ST_SWITCH(ST_DEV,0,"los","profile","Line of sight timing in the log","A line every second while the line of sight is worked out. For the modes EXACT and GRID.",ST_LIVE,g_los_profile,&g_los_overlay),
    ST_PRESS(0,"Graphics benchmark","Measures 45 seconds with the mod's drawing off and on, and all line of sight settings. Click, close the menu, keep the camera still.",DV_BENCH),
    ST_PRESS("TESTS","Self-test","Tries every feature by itself, in a minute and a half. Play against bots or watch a replay, have a few units on the map, click here and close the menu.",DV_SELFTEST),
    ST_PRESS(0,"Test everything","As above, and every setting and drawing. First it lists what you have to do: units to buy, orders to give. Then it runs alone for some two and a half minutes. Against bots.",DV_ALL),
    ST_TELL("UNITS FOR \"TEST EVERYTHING\"","Tank",DK_TANK),
    ST_TELL(0,"Infantry",DK_INFANTRY),
    ST_TELL(0,"Helicopter",DK_HELICOPTER),
    ST_TELL(0,"Recon",DK_RECON),
    ST_TELL(0,"Artillery (support)",DK_SUPPORT),
    ST_TELL(0,"Supply",DK_SUPPLY),
    ST_TELL(0,"Plane",DK_PLANE),
    ST_PRESS(0,"Example deck with all of them","Copies the code of a US deck. In the game's armoury: import a deck, and paste it with Ctrl+V. Your own decks stay as they are.",DV_DECK),
    ST_PRESS("THIS COMPUTER","Write dui-system.txt","COLLECTS: processor, memory, graphics card and driver, screen, Windows or Proton, changed settings. No names, files or addresses. Nothing is sent.",DV_SYSTEM),
};
#define ST_ROWS (sizeof g_st_rows/sizeof g_st_rows[0])

/* What a setting costs as it is now: 0 nothing to speak of, 1 little, 2 some, 3 a lot, or -1 when it never matters. Estimates, from
 * what matches logged: a 25 m grid is most of what the line of sight draws in a frame, and without the smooth mode the
 * sight is worked out on the game's own thread. */
static int st_load(u32 i, u32 v)
{
    const u32 *var = g_st_rows[i].value;
    int smooth = g_los_mode == LOS_SMOOTH;
    if (var == &g_los_overlay_grid_metres) return !v ? 0 : v <= 25 ? 3 : v <= 50 ? 2 : 1;
    if (var == &g_los_mode) return v == LOS_EXACT ? 3 : 1;
    if (var == &g_los_range_m) return !v ? 0 : v <= 3500 || !smooth ? 1 : v <= 5500 ? 2 : 3;
    if (var == &g_los_precision) return !smooth ? 0 : v >= LOS_HIGH ? 1 : 0;
    if (var == &g_los_pictures) return !smooth ? 0 : v > 60 ? 1 : 0;
    if (var == &g_los_threads) return !smooth ? 0 : v > 2 ? 2 : 1;
    if (var == &g_los_overlay_cells) return smooth ? 0 : v > 256 ? 2 : v > 128 ? 1 : 0;
    if (var == &g_los_overlay_budget) return smooth ? 0 : v > 4000 ? 3 : v > 2000 ? 2 : 1;
    if (var == (const u32 *)&g_orders_always || var == (const u32 *)&g_orders_queued_routes) return v ? 1 : 0;
    return -1;
}
#define ST_LOAD_MOST 14       /* parts of the bar at the top */
static const char *const g_st_loads[4] = {"NONE","LOW","MEDIUM","HIGH"};
static int st_load_level(int sum) { return !sum ? 0 : sum <= 5 ? 1 : sum <= 10 ? 2 : 3; }
static int st_blocker(u32 i, int now); static int st_hidden(u32 i);
/* Of all that is switched on; *most: the row that costs the most, or -1. */
static int st_load_all(int *most)
{
    int sum = 0, top = 0;
    *most = -1;
    for (u32 i = 0; i < ST_ROWS; i++) {
        int c = st_load(i,*g_st_rows[i].value);
        if (c <= 0 || st_hidden(i) || st_blocker(i,1) >= 0) continue;
        sum += c;
        if (c > top) { top = c; *most = (int)i; }
    }
    return sum > ST_LOAD_MOST ? ST_LOAD_MOST : sum;
}
/* Measured in the last battle: microseconds of each frame that the mod's drawing on the ground took (los_render_task.h). */
static float g_load_us;      /* settings.h copies it */

/* The switches of whole features. They stand out on their own tabs, and START has them all, each with the way to its tab. */
#define ST_MAINS 8
static const int *const g_st_main[ST_MAINS] = {&g_panel_redraw,&g_selection,&g_rail_redraw,&g_label_redesign,&g_los_overlay,&g_orders,&g_artillery,&g_events_enabled};
static int st_main_row(int k)
{
    for (u32 i = 0; i < ST_ROWS; i++) if ((const int *)g_st_rows[i].value == g_st_main[k]) return (int)i;
    return 0;
}
static int st_is_main(u32 i)
{
    for (int k = 0; k < ST_MAINS; k++) if ((const int *)g_st_rows[i].value == g_st_main[k]) return 1;
    return 0;
}

#define ST_WIDTH  575
#define ST_HEAD   36
#define ST_LOAD   24     /* how much the settings cost, under the title */
#define ST_TOP    (ST_HEAD+ST_LOAD)
#define ST_SUB_H  (g_dev_tab ? 22 : 24)   /* one of the tabs in the column on the left; with DEV they stand closer, so that the page keeps its size */
#define ST_SIDE   96     /* that column */
#define ST_GROUP  24
#define ST_ROW    30
#define ST_FOOT   48
#define ST_PAD    14
#define ST_TAB_W  150
#define ST_TAB_H  26
#define ST_CONTROL 156   /* a row's buttons and slider, at least; up to ST_CONTROL_MAX where the page is wider */
#define ST_CONTROL_MAX 250
#define ST_VALUE  56     /* a number's value, left of them */
#define ST_PLAY   44     /* a sound's button to hear it */
#define ST_DEFAULTS_W 150
#define ST_CELL_X 96     /* where a row's cells begin */
#define ST_RESET  52     /* a colour's reset button */
#define ST_BAR_W  12     /* the scroll bar, in the right margin */
#define ST_LEAST_ROWS 5  /* the page is never so large that fewer show */

enum { ST_NONE, ST_TAB, ST_SUB0, ST_DOWN0 = ST_SUB0+ST_SUBS, ST_UP0 = ST_DOWN0+(int)ST_ROWS, ST_TRACK0 = ST_UP0+(int)ST_ROWS,
       ST_SCROLL = ST_TRACK0+(int)ST_ROWS, ST_BACK, ST_DEFAULTS, ST_CELL0, ST_HITS = ST_CELL0+SD_MOST };
typedef struct {
    float s, tab[4], body[4], sub[ST_SUBS][4];
    /* A toggle has only `up`: the whole control. track: a number's slider. All 0 on the other sub-tabs and scrolled away. */
    float row[ST_ROWS][4], down[ST_ROWS][4], up[ST_ROWS][4], track[ST_ROWS][4];
    float bar[4], thumb[4];             /* the scroll bar; 0 when everything fits */
    int open, shown;                    /* shown: the sub-tab */
    int pick;                           /* the event whose sounds are shown in place of the rows, or -1 */
    float defaults[4];                  /* puts the tab's settings back; in the title bar */
    float preview[4];                   /* on ARROWS, where there is room for it */
    float back[4], cell[SD_MOST][4];
    int scroll, scrolls;                /* rows scrolled away at the top, and how many can be */
} st_layout;

/* ST_HOOKED rows: what dui.ini says. */
static u32 g_st_want[ST_ROWS];

/* Once, with dui.ini just read: before an installer or a fault marker switches anything off. */
static void st_remember(const char *font, int objectives)
{
    g_st_font = font[0] != 0; g_st_objectives = (u32)(objectives+1);
    if (font[0]) {
        u32 n = 0;
        for (; font[n] && n < sizeof g_st_font_file-1; n++) g_st_font_file[n] = font[n];
        g_st_font_file[n] = 0;
    }
    for (u32 i = 0; i < ST_ROWS; i++) g_st_want[i] = *g_st_rows[i].value;
}

static u32 g_st_default[ST_ROWS];       /* the shipped settings */
static void st_note_defaults(void) { for (u32 i = 0; i < ST_ROWS; i++) g_st_default[i] = *g_st_rows[i].value; }

static u32 *st_value(u32 i) { return g_st_rows[i].when == ST_HOOKED ? &g_st_want[i] : g_st_rows[i].value; }

/* The row of the feature that keeps row i from having an effect, or -1. now: go by what runs, not by dui.ini. */
static int st_blocker(u32 i, int now)
{
    for (const int *n = g_st_rows[i].needs; n;) {
        u32 k = 0;
        while (k < ST_ROWS && (const int *)g_st_rows[k].value != n) k++;
        if (k == ST_ROWS) return -1;
        if (!(now ? *g_st_rows[k].value : *st_value(k))) return (int)k;
        n = g_st_rows[k].needs;
    }
    return -1;
}

static int st_is_arrow(const st_row *r) { return r->value >= &g_ln_edit.style && r->value < &g_ln_edit.style+LN_FIELDS; }
/* The copy for the rows: of the picked arrow, or of the first for all. */
static u32 st_ln_kind(void) { return g_ln_open > 1 ? g_ln_open-2 : 0; }
static void st_ln_load(void) { g_ln_edit = g_ln[st_ln_kind()]; }
/* The arrow a row of the list is for, or LN_COUNT for all. */
static u32 st_ln_row(const st_row *r) { return r->value == &g_ln_all ? LN_COUNT : (u32)((const ln_look *)r->value-g_ln); }
static ln_look st_ln_default(u32 k) { ln_look l = {0,1,100,100,100,0,0}; ln_read(g_ln_default[k],&l); return l; }
static int st_ln_changed(u32 k) { ln_look d = st_ln_default(k); return !ln_same(&g_ln[k],&d); }
static u32 st_color_default(const st_row *r)
{ return st_is_arrow(r) ? st_ln_default(st_ln_kind()).rgb : g_co_default[r->value-g_co]; }

static u32 st_default(u32 i)
{
    if (g_st_rows[i].kind == ST_ARROW) { u32 k = st_ln_row(&g_st_rows[i]); return k < LN_COUNT ? st_ln_default(k).style : 0; }
    if (st_is_arrow(&g_st_rows[i])) { ln_look d = st_ln_default(st_ln_kind()); return (&d.style)[g_st_rows[i].value-&g_ln_edit.style]; }
    const st_row *r = &g_st_rows[i];
    return r->kind == ST_SOUND ? g_sd_default[r->value-g_sd_choice] : g_st_default[i];
}
/* Whether row i differs from what the mod comes with. */
static int st_changed(u32 i)
{
    if (g_st_rows[i].kind == ST_ARROW) { u32 k = st_ln_row(&g_st_rows[i]); return k < LN_COUNT && st_ln_changed(k); }
    if (g_st_rows[i].value == &g_st_preset) return 0;       /* its parts are on their own tabs */
    u32 d = st_default(i); return *st_value(i) != d && !(g_st_rows[i].kind == ST_SOUND && d == ~0u); }

/* A number's steps in order: how many, the k-th, and which is nearest to v. */
static u32 st_steps(const st_row *r) { return r->kind == ST_COLOR ? CO_CELLS : r->listed ? r->listed : (r->hi-r->lo)/r->step+1; }
static u32 st_step(const st_row *r, u32 k)
{ u32 n = st_steps(r); if (k >= n) k = n-1; return r->kind == ST_COLOR ? g_co_cells[k] : r->listed ? r->list[k] : r->lo+k*r->step; }
/* Where v stands among the steps: a list may end with 0, for something past its largest number. */
static u32 st_rank(const st_row *r, u32 v) { return !v && r->listed && !r->list[r->listed-1] ? ~0u : v; }
static u32 st_step_near(const st_row *r, u32 v)
{
    u32 best = 0, off = ~0u;
    v = st_rank(r,v);
    for (u32 k = 0; k < st_steps(r); k++) {
        u32 at = st_rank(r,st_step(r,k)), d = at > v ? at-v : v-at;
        if (d < off) { off = d; best = k; }
    }
    return best;
}
static int st_slides(const st_row *r) { return r->kind != ST_TOGGLE && r->kind != ST_CHOICE && r->kind != ST_COLOR && r->kind != ST_SOUND && r->kind != ST_ARROW && r->kind != ST_CELLS && r->kind != ST_MODES && r->kind != ST_BUTTON && r->kind != ST_INFO; }
/* A sound's play button sits where others have their slider; it is clicked, not dragged. */
static int st_plays(int hit);

/* The rows that need the DEV tab for some of their values (dv_limit): whether v is one of those, and the value allowed instead. */
static int st_limited(const st_row *r) { return r->value == &g_los_range_m || r->value == &g_los_threads; }
static u32 st_within(const st_row *r, u32 v)
{
    u32 range = DV_RANGE_LEAST, threads = DV_THREADS;
    dv_limit(r->value == &g_los_range_m ? &v : &range,r->value == &g_los_threads ? &v : &threads);
    return v;
}
static int st_daring(const st_row *r, u32 v)
{ return r->value == &g_los_range_m ? v && v < DV_RANGE_LEAST : r->value == &g_los_threads && v != DV_THREADS; }

/* The next step from v upwards (dir 1) or downwards (-1); v itself at the end. */
static u32 st_next(const st_row *r, u32 v, int dir)
{
    if (r->kind == ST_TOGGLE) return !v;
    if (r->kind == ST_COLOR) return st_color_default(r);      /* its one button puts the default back */
    if (r->kind == ST_SOUND || r->kind == ST_ARROW || r->kind == ST_CELLS || r->kind == ST_MODES || r->kind == ST_BUTTON || r->kind == ST_INFO) return v;      /* chosen in the grid */
    if (r->listed) {
        if (dir > 0) { for (u32 i = 0; i < r->listed; i++) if (st_rank(r,r->list[i]) > st_rank(r,v)) return r->list[i]; }
        else for (u32 i = r->listed; i-- > 0;) if (st_rank(r,r->list[i]) < st_rank(r,v)) return r->list[i];
        return v;
    }
    if (dir > 0) { v = (v/r->step+1)*r->step; return v < r->lo ? r->lo : v > r->hi ? r->hi : v; }
    v = v ? (v-1)/r->step*r->step : 0;
    return v < r->lo ? r->lo : v > r->hi ? r->hi : v;
}

static float st_px(const st_layout *l, float v) { float p = snap(v*l->s); return p < 1 ? 1 : p; }

static int st_sound_row(u32 kind)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].value == &g_sd_choice[kind]) return (int)i;
    return 0;
}
/* A setting of another mode: not on the page. */
static int st_hidden(u32 i)
{
    const u32 *var = g_st_rows[i].value;
    int smooth = g_los_mode == LOS_SMOOTH;
    return var == &g_los_overlay_cells || var == &g_los_overlay_budget ? smooth : var == &g_los_threads || var == &g_los_pictures || var == &g_los_precision || var == (const u32 *)&g_los_end_ring ? !smooth : 0;
}
/* The k-th row of the sub-tab, or -1. */
static int st_row_of(int sub, int k)
{
    if (sub == ST_START) {        /* the ready-made settings, the main switches, and then its own rows */
        if (!k--) for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].value == &g_st_preset) return (int)i;
        if (k < ST_MAINS) return st_main_row(k);
        k -= ST_MAINS;
    }
    for (u32 i = 0; i < ST_ROWS; i++) {
        if (g_st_rows[i].sub != sub || st_hidden(i) || g_st_rows[i].value == &g_st_preset) continue;
        if (sub == ST_ARROWS && (g_st_rows[i].kind == ST_ARROW) != !g_ln_open) continue;     /* the list, or the opened one */
        if (!k--) return (int)i;
        if (sub != ST_ALERTS) continue;
        /* ALERTS: each alert's sound, from the SOUNDS tab, under its banner */
        for (u32 b = 0; b < 3; b++) if (g_st_rows[i].value == &g_banner_ms[b] && !k--) return st_sound_row(b == 0 ? EQ_ENEMY_AIRCRAFT : b == 1 ? EQ_UNDER_ATTACK : EQ_CONTACT);
    }
    return -1;
}
/* The heading over row i on tab sub, or 0. */
static const char *st_group(int sub, int i)
{ return g_st_rows[i].sub == sub ? g_st_rows[i].group : sub == ST_START && i == st_main_row(0) ? "MAIN SWITCHES" : 0; }
static float st_row_height(const st_layout *l, int sub, int i)
{ return st_px(l,ST_ROW)+(st_group(sub,i) ? st_px(l,ST_GROUP) : 0); }

/* The scroll bar beside what starts at y and has `room` of its `total` height; l->scroll and l->scrolls are set. */
static void st_bar(st_layout *l, float y, float room, float total)
{
    float in = st_px(l,4), width = st_px(l,ST_BAR_W), tall = snap(room-2*in), size = snap(tall*room/total), x = l->body[2]-in-width;
    if (size < st_px(l,24)) size = st_px(l,24);
    pl_set(l->bar,x,y+in,x+width,y+in+tall);
    float at = snap(l->bar[1]+(tall-size)*(float)l->scroll/(float)l->scrolls);
    pl_set(l->thumb,l->bar[0],at,l->bar[2],at+size);
}

/* page: the native options page's rectangle, which ours covers and may outgrow; screen: the whole UI. The tab depends
 * on those alone, so it stays under the mouse when the page opens and closes. s: the wanted size, kept unless the page would
 * be wider than the screen or show hardly any rows. scroll: rows scrolled away, limited to what makes sense. */
static int st_arrange(st_layout *l, const float *page, const float *screen, float s, int open, int shown, int scroll)
{
    memset(l,0,sizeof *l);
    l->pick = -1;
    float sw = screen[2]-screen[0], sh = screen[3]-screen[1];
    if (!(s > 0) || !(sw > 0) || !(sh > 0)) return 0;
    float least = ST_TAB_H+8+ST_TOP+ST_FOOT+ST_GROUP+ST_LEAST_ROWS*ST_ROW, side = ST_TAB_H+8+ST_TOP+ST_FOOT+(float)(st_subs()*ST_SUB_H)+14+(g_dev_tab ? 8 : 0);
    if (least < side) least = side;
    if ((least+8)*s > sh) s = sh/(least+8);
    if (ST_WIDTH*s > sw) s = sw/ST_WIDTH;
    if (s < 0.5f) return 0;
    l->s = s; l->open = open; l->shown = shown;
    /* room for the longest sub-tab, whichever is shown */
    float height = 0;
    for (int k = 0; k < st_subs(); k++) {
        float used = 0;
        for (int n = 0, i; (i = st_row_of(k,n)) >= 0; n++) used += st_row_height(l,k,i);
        if (used > height) height = used;
    }
    float gap = st_px(l,4), tw = st_px(l,ST_TAB_W), th = st_px(l,ST_TAB_H);
    float h = height+st_px(l,ST_TOP)+st_px(l,ST_FOOT)+st_px(l,6), most = snap(sh-th-gap-1);
    if (h > most) h = most;
    float right = page[2] < screen[2] ? page[2] : screen[2], top = page[1]-gap-th;
    if (right < screen[0]+tw) right = screen[0]+tw;
    if (top > screen[3]-h-gap-th) top = screen[3]-h-gap-th;   /* high enough for our page to fit under it */
    if (top < screen[1]) top = screen[1];               /* no room above: over the page's title line */
    right = snap(right); top = snap(top);
    pl_set(l->tab,right-tw,top,right,top+th);
    if (!open) return 1;

    float w = snap(ST_WIDTH*s), cx = (page[0]+page[2])/2;
    if (page[2]-page[0] > w) w = snap(page[2]-page[0]);
    if (w > sw) w = snap(sw);
    float x0 = snap(cx-w/2), y0 = snap(top+th+gap);
    if (x0+w > screen[2]) x0 = snap(screen[2]-w);
    if (x0 < screen[0]) x0 = snap(screen[0]);
    if (page[3]-y0 > h) h = snap(page[3]-y0);
    if (y0+h > screen[3]) h = snap(screen[3]-y0);
    pl_set(l->body,x0,y0,x0+w,y0+h);
    if (st_resets(shown)) pl_set(l->defaults,x0+w-st_px(l,ST_PAD)-st_px(l,ST_DEFAULTS_W),y0+st_px(l,6),x0+w-st_px(l,ST_PAD),y0+st_px(l,ST_HEAD-6));
    float y = y0+st_px(l,ST_TOP), pad = st_px(l,ST_PAD), rh = st_px(l,ST_ROW), in = st_px(l,4), bw = st_px(l,26);
    float side_w = st_px(l,ST_SIDE), tall = st_px(l,ST_SUB_H);
    for (int i = 0; i < st_subs(); i++) {
        float at = y+st_px(l,4)+(float)i*tall+(i >= ST_ARROWS ? st_px(l,8) : 0)+(i == ST_DEV ? st_px(l,8) : 0);
        pl_set(l->sub[i],x0+in,at,x0+side_w,at+tall-snap(in/2));
    }
    y += st_px(l,6);
    /* Whole rows only. The last scroll position is the first from which the rest fits. */
    float room = y0+h-st_px(l,ST_FOOT)-y-(shown == ST_ARROWS && g_ln_open ? st_px(l,ST_ROW) : 0), total = 0, tail = 0;
    int count = 0;
    while (st_row_of(shown,count) >= 0) total += st_row_height(l,shown,st_row_of(shown,count)), count++;
    int last = count;
    while (last > 0 && tail+st_row_height(l,shown,st_row_of(shown,last-1)) <= room) { last--; tail += st_row_height(l,shown,st_row_of(shown,last)); }
    l->scrolls = last;
    l->scroll = scroll < 0 ? 0 : scroll > last ? last : scroll;
    float x1 = x0+w-pad, cw = st_px(l,ST_CONTROL)+w-st_px(l,ST_WIDTH), left = x0+side_w+pad, foot = y+room;
    if (cw > st_px(l,ST_CONTROL_MAX)) cw = st_px(l,ST_CONTROL_MAX);
    if (cw < st_px(l,ST_CONTROL)) cw = st_px(l,ST_CONTROL);
    if (last) { st_bar(l,y,room,total); x1 = l->bar[0]-st_px(l,8); }
    if (shown == ST_ARROWS && g_ln_open) {     /* its name, and the way back */
        pl_set(l->back,x1-st_px(l,ST_CONTROL/2),y+in/2,x1,y+rh-in/2);
        y += rh; foot = y0+h-st_px(l,ST_FOOT);
    }
    for (int k = l->scroll; k < count; k++) {
        int i = st_row_of(shown,k);
        if (y+st_row_height(l,shown,i) > foot) break;
        if (st_group(shown,i)) y += st_px(l,ST_GROUP);
        pl_set(l->row[i],left,y,x1,y+rh);
        if (g_st_rows[i].kind == ST_INFO) { y += rh; continue; }
        if (g_st_rows[i].kind == ST_TOGGLE || g_st_rows[i].kind == ST_BUTTON) pl_set(l->up[i],x1-cw,y+in,x1,y+rh-in);
        else if (g_st_rows[i].kind == ST_ARROW) pl_set(l->up[i],x1-cw-st_px(l,ST_VALUE),y+in/2,x1,y+rh-in/2);
        else if (g_st_rows[i].kind == ST_MODES) {
            int n = (int)g_st_rows[i].hi+1;
            float from = x1-cw-st_px(l,ST_VALUE), each = (float)(int)((x1-from-in*(float)(n-1))/(float)n);
            for (int c = 0; c < n; c++) pl_set(l->cell[c],from+(each+in)*(float)c,y+in,c == n-1 ? x1 : from+(each+in)*(float)c+each,y+rh-in);
        }
        else if (g_st_rows[i].kind == ST_CELLS) {
            int first = g_st_rows[i].value == &g_ln_edit.style ? 0 : ST_LINE_CELLS;
            float from = left+st_px(l,ST_CELL_X), each = (float)(int)((x1-from-in*(ST_LINE_CELLS-1))/ST_LINE_CELLS);
            for (int c = 0; c < ST_LINE_CELLS; c++) pl_set(l->cell[first+c],from+(each+in)*(float)c,y+in/2,from+(each+in)*(float)c+each,y+rh-in/2);
        }
        else if (g_st_rows[i].kind == ST_COLOR) {
            /* whole pixels per cell, so that all are the same size */
            float reset = x1-st_px(l,ST_RESET), cell = (float)(int)((reset-in-(x1-cw))/CO_COLUMNS), tall = (float)(int)((rh-in)/CO_SHADES);
            float top = y+(float)(int)((rh-tall*CO_SHADES)/2);
            pl_set(l->up[i],reset,y+in,x1,y+rh-in);
            pl_set(l->track[i],reset-in-cell*CO_COLUMNS,top,reset-in,top+tall*CO_SHADES);
        } else if (g_st_rows[i].kind == ST_SOUND) {
            float play = x1-st_px(l,ST_PLAY), box = x1-cw-st_px(l,ST_VALUE);
            pl_set(l->up[i],box,y+in,play-in,y+rh-in);
            pl_set(l->track[i],play,y+in,x1,y+rh-in);
        } else {
            pl_set(l->down[i],x1-cw,y+in,x1-cw+bw,y+rh-in);
            pl_set(l->up[i],x1-bw,y+in,x1,y+rh-in);
            if (st_slides(&g_st_rows[i])) pl_set(l->track[i],l->down[i][2]+in,y+in,l->up[i][0]-in,y+rh-in);
        }
        y += rh;
    }
    if (shown == ST_ARROWS && g_ln_open && !last && foot-y >= st_px(l,64)) {
        float tall = foot-y-st_px(l,ST_GROUP+4), deep = st_px(l,110);
        pl_set(l->preview,left,y+st_px(l,ST_GROUP),x1,y+st_px(l,ST_GROUP)+(tall < deep ? tall : deep));
    }
    return 1;
}
/* Whether anything on a tab differs from what the mod comes with: ARROWS has more than its rows show. */
static int st_tab_differs(int sub)
{
    if (sub == ST_ARROWS) { for (u32 k = 0; k < LN_COUNT; k++) if (st_ln_changed(k)) return 1; return 0; }
    for (int k = 0, i; (i = st_row_of(sub,k)) >= 0; k++) if (st_changed((u32)i)) return 1;
    return 0;
}

/* The grid of sounds for event `pick`, in place of the rows of a page just arranged: its name and BACK, then three to a line, the
 * game's nine first, so that the player's own start a line. scroll: lines scrolled away, limited. */
#define ST_ACROSS 3
static void st_arrange_grid(st_layout *l, int pick, int scroll)
{
    memset(l->row,0,sizeof l->row); memset(l->up,0,sizeof l->up); memset(l->down,0,sizeof l->down); memset(l->track,0,sizeof l->track);
    memset(l->bar,0,sizeof l->bar); memset(l->thumb,0,sizeof l->thumb);
    l->pick = pick;
    float pad = st_px(l,ST_PAD), in = st_px(l,4), rh = st_px(l,ST_ROW), x0 = l->sub[0][2]+pad, x1 = l->body[2]-pad, y = l->body[1]+st_px(l,ST_TOP);
    pl_set(l->back,x1-st_px(l,ST_CONTROL/2),y+in*2,x1,y+rh+in);
    y += rh+2*in;
    float foot = l->body[3]-st_px(l,ST_FOOT), room = foot-y;
    int n = (int)sd_count((u32)pick), lines = (n+ST_ACROSS-1)/ST_ACROSS, fit = (int)(room/rh);
    if (fit < 1) fit = 1;
    l->scrolls = lines > fit ? lines-fit : 0;
    l->scroll = scroll < 0 ? 0 : scroll > l->scrolls ? l->scrolls : scroll;
    if (l->scrolls) { st_bar(l,y,room,rh*(float)lines); x1 = l->bar[0]-st_px(l,8); }
    float w = (float)(int)((x1-x0-in*(ST_ACROSS-1))/ST_ACROSS);
    for (int c = l->scroll*ST_ACROSS; c < n && c < (l->scroll+fit)*ST_ACROSS; c++) {
        float x = x0+(w+in)*(float)(c%ST_ACROSS), top = y+rh*(float)(c/ST_ACROSS-l->scroll);
        pl_set(l->cell[c],x,top+in/2,x+w,top+rh-in/2);
    }
}

/* The slider's knob for step k of row i, and the step under x. */
static void st_knob(const st_layout *l, u32 i, u32 k, float *o)
{
    const float *t = l->track[i];
    float w = st_px(l,10), n = (float)(st_steps(&g_st_rows[i])-1), x = snap(t[0]+(t[2]-t[0]-w)*(n > 0 ? (float)k/n : 0));
    pl_set(o,x,t[1],x+w,t[3]);
}
static u32 st_step_at(const st_layout *l, u32 i, float x)
{
    const float *t = l->track[i];
    float w = st_px(l,10), n = (float)(st_steps(&g_st_rows[i])-1), at = (x-t[0]-w/2)/(t[2]-t[0]-w)*n+.5f;
    u32 k = !(at > 0) ? 0 : at >= n ? (u32)n : (u32)at;
    const st_row *r = &g_st_rows[i];
    return st_limited(r) ? st_step_near(r,st_within(r,st_step(r,k))) : k;       /* the knob stops there too */
}
/* The cell of a colour row under the mouse, the nearest one when it was dragged out. */
static u32 st_cell_at(const st_layout *l, u32 i, float x, float y)
{
    const float *t = l->track[i];
    int column = (int)((x-t[0])/(t[2]-t[0])*CO_COLUMNS), shade = (int)((y-t[1])/(t[3]-t[1])*CO_SHADES);
    column = x < t[0] ? 0 : column >= CO_COLUMNS ? CO_COLUMNS-1 : column;
    shade = y < t[1] ? 0 : shade >= CO_SHADES ? CO_SHADES-1 : shade;
    return (u32)(shade*CO_COLUMNS+column);
}
/* The scroll position with the thumb's middle at y. */
static int st_scroll_at(const st_layout *l, float y)
{
    float size = l->thumb[3]-l->thumb[1], way = l->bar[3]-l->bar[1]-size;
    if (!l->scrolls || !(way > 0)) return 0;
    float at = (y-l->bar[1]-size/2)/way*(float)l->scrolls+.5f;
    return !(at > 0) ? 0 : at >= (float)l->scrolls ? l->scrolls : (int)at;
}

static int st_hit(const st_layout *l, float x, float y)
{
    if (pl_in(l->tab,x,y)) return ST_TAB;
    if (l->open) for (int i = 0; i < st_subs(); i++) if (pl_in(l->sub[i],x,y)) return ST_SUB0+i;
    if (l->open && pl_in(l->defaults,x,y)) return ST_DEFAULTS;
    if (l->open && pl_in(l->bar,x,y)) return ST_SCROLL;
    if (l->open && l->pick >= 0) {
        if (pl_in(l->back,x,y)) return ST_BACK;
        for (int c = 0; c < SD_MOST; c++) if (pl_in(l->cell[c],x,y)) return ST_CELL0+c;
        return ST_NONE;
    }
    if (l->open && (l->shown == ST_SIGHT || l->shown == ST_START)) for (int c = 0; c < ST_MODES_MOST; c++) if (pl_in(l->cell[c],x,y)) return ST_CELL0+c;
    if (l->open && l->shown == ST_ARROWS && g_ln_open) {
        if (pl_in(l->back,x,y)) return ST_BACK;
        for (int c = 0; c < 2*ST_LINE_CELLS; c++) if (pl_in(l->cell[c],x,y)) return ST_CELL0+c;
    }
    if (l->open) for (u32 i = 0; i < ST_ROWS; i++) {
        if (pl_in(l->down[i],x,y)) return ST_DOWN0+(int)i;
        if (pl_in(l->up[i],x,y)) return ST_UP0+(int)i;
        if (pl_in(l->track[i],x,y)) return ST_TRACK0+(int)i;
        if (g_st_rows[i].sub != l->shown && pl_in(l->row[i],x,y)) return ST_SUB0+g_st_rows[i].sub;      /* on START: to its tab */
    }
    return ST_NONE;
}
static int st_plays(int hit)
{ return hit >= ST_TRACK0 && hit < ST_SCROLL && g_st_rows[hit-ST_TRACK0].kind == ST_SOUND; }
/* Which of DEV's buttons this is, or -1. */
static int st_presses(int hit)
{ return hit >= ST_UP0 && hit < ST_TRACK0 && g_st_rows[hit-ST_UP0].kind == ST_BUTTON ? (int)(g_st_rows[hit-ST_UP0].value-g_dv_button) : -1; }
/* The event whose grid a click on this opens, or -1. */
static int st_opens(int hit)
{
    if (hit < ST_UP0 || hit >= ST_TRACK0 || g_st_rows[hit-ST_UP0].kind != ST_SOUND) return -1;
    return (int)(g_st_rows[hit-ST_UP0].value-g_sd_choice);
}
/* The arrow a click on this opens, as g_ln_open, or 0. */
static u32 st_opens_arrow(int hit)
{
    if (hit < ST_UP0 || hit >= ST_TRACK0 || g_st_rows[hit-ST_UP0].kind != ST_ARROW) return 0;
    u32 k = st_ln_row(&g_st_rows[hit-ST_UP0]);
    return k < LN_COUNT ? k+2 : 1;
}
static int st_over(const st_layout *l, float x, float y)
{ return pl_in(l->tab,x,y) || (l->open && pl_in(l->body,x,y)); }

static int st_row_at(const st_layout *l, float x, float y)
{
    if (l->open) for (u32 i = 0; i < ST_ROWS; i++) if (pl_in(l->row[i],x,y)) return (int)i;
    return -1;
}

/* Applies a click on `hit` to the setting: the live one, or the one for the next start. The row that changed, or -1. */
static int st_apply(int hit)
{
    if (hit < ST_DOWN0 || hit >= ST_TRACK0) return -1;
    int up = hit >= ST_UP0, i = hit-(up ? ST_UP0 : ST_DOWN0);
    const st_row *r = &g_st_rows[i];
    u32 *value = st_value((u32)i), next = st_within(r,st_next(r,*value,up ? 1 : -1));
    if (next == *value) return -1;
    *value = next;
    return i;
}

/* A mode's cell clicked: the row that changed, or -1. */
static int st_mode(int sub, u32 c)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].sub == sub && g_st_rows[i].kind == ST_MODES && c <= g_st_rows[i].hi && *g_st_rows[i].value != c) { *g_st_rows[i].value = c; return (int)i; }
    return -1;
}

/* A slider let go at step k: the row that changed, or -1. */
static int st_slide(u32 i, u32 k)
{
    u32 *value = st_value(i), next = st_within(&g_st_rows[i],st_step(&g_st_rows[i],k));
    if (next == *value) return -1;
    *value = next;
    return (int)i;
}

static void st_number_text(sbuf *b, const st_row *r, u32 v)
{
    if (r->kind == ST_TOGGLE) { sb_s(b,v ? "ON" : "OFF"); return; }
    if (r->kind == ST_CHOICE || r->kind == ST_MODES) { sb_s(b,r->names[v <= r->hi ? v : 0]); return; }
    if (r->kind == ST_COLOR) { co_text(b,v); return; }
    if (r->kind == ST_ARROW || r->kind == ST_CELLS) { sb_u(b,v); return; }
    if (r->kind == ST_SOUND) { u32 kind = (u32)(r->value-g_sd_choice); sd_name(b,kind,g_sd_choice[kind]); return; }
    if (!v && r->zero) { sb_s(b,r->zero); return; }
    if (r->kind == ST_THOUSANDTHS) { if (v%1000) sb_f(b,(float)v/1000,1); else sb_u(b,v/1000); sb_s(b,r->unit); return; }
    sb_u(b,v);
    if (r->kind == ST_PERCENT) sb_s(b,"%");
    if (r->kind == ST_METRES) sb_s(b," m");
}

static void st_value_text(sbuf *b, u32 i) { st_number_text(b,&g_st_rows[i],*st_value(i)); }

/* What dui.ini gets for row i. */
static void st_ini_text(sbuf *b, u32 i)
{
    const st_row *r = &g_st_rows[i];
    u32 v = *st_value(i);
    if (r->kind == ST_CHOICE || r->kind == ST_MODES) sb_s(b,r->ini[v <= r->hi ? v : 0]); else if (r->kind == ST_COLOR) co_text(b,v); else if (r->kind == ST_SOUND) sb_s(b,sd_ini((u32)(r->value-g_sd_choice))); else sb_u(b,v);
}

/* The line at the bottom: about the row under the mouse, or about the page. */
static void st_hint(sbuf *b, int row, int unsaved)
{
    if (unsaved) { sb_s(b,"dui.ini could not be written: nothing is kept after the game closes."); return; }
    if (row < 0) {
        sb_s(b,"Changes show at once and are saved to dui.ini. Objective texts are set in that file."); return;
    }
    const st_row *r = &g_st_rows[row];
    int off = st_blocker((u32)row,r->when == ST_LIVE);
    if (off >= 0) {
        sb_s(b,"Has no effect without \"");
        sb_s(b,g_st_rows[off].label); sb_s(b,"\"."); return;
    }
    /* wanted and not running: an installer or a fault guard did that */
    if (r->when == ST_HOOKED && r->kind == ST_TOGGLE && g_st_want[row] && !*r->value && st_blocker((u32)row,1) < 0) {
        sb_s(b,"Off for now because of a problem; dui.log has the details."); return;
    }
    if (r->kind == ST_SOUND && g_events_sound[r->value-g_sd_choice].red) sb_s(b,"For NATO; dui.ini has another one for PACT. ");
    if (r->value == &g_log_level) {
        static const char *const what[3] = {"SMALL: what was installed, changes of settings, the end of a match, problems and faults. No measurements.",
            "NORMAL: also frame rates every minute, how long the mod's drawing takes, line of sight and its checks with the game, orders, shells.",
            "FULL: as NORMAL, but frame rates every 10 seconds and no measurement stops after a number of lines. For hunting a problem."};
        sb_s(b,what[g_log_level < 3 ? g_log_level : 0]); return;
    }
    if (g_dev_tab && r->value == &g_los_range_m) { sb_s(b,"Red: less than 3500 m, for tests only. Hidden ground further out is then not drawn. SPOTS: as far as the unit itself spots."); return; }
    if (g_dev_tab && r->value == &g_los_threads) { sb_s(b,"Red: more than one, for tests. 2: smoother. 3 and 4 share the work of a large circle, for processors with cores to spare."); return; }
    sb_s(b,r->hint);
}

static void st_text_c(pdraw *d, const pf_size *f, const float *r, const char *s, u32 rgba)
{ pd_text(d,f,(r[0]+r[2]-pl_text_w(f,s))/2,pl_base(f,r[1],r[3]),s,rgba); }

static void st_button(pdraw *d, const pf_size *f, const float *r, const char *s, float t, int lit, int hover, u32 rgba)
{
    pd_rect(d,r[0],r[1],r[2],r[3],lit ? GP_BLOCK_32 : PL_BG);
    pl_button(d,r[0],r[1],r[2],r[3],t,0);
    if (hover) pl_hover(d,r[0],r[1],r[2],r[3],t);
    st_text_c(d,f,r,s,hover ? PL_TEXT : rgba);   /* the wash swallows the muted colour */
}

/* Where s has to go on in a second line to fit the width: the last space the first has room for. 0: it fits. */
static u32 st_break(const pf_size *f, char *s, float width)
{
    if (pl_text_w(f,s) <= width) return 0;
    u32 best = 0;
    for (u32 i = 1; s[i]; i++) {
        if (s[i] != ' ') continue;
        s[i] = 0;
        int fits = pl_text_w(f,s) <= width;
        s[i] = ' ';
        if (!fits) break;
        best = i;
    }
    return best;
}

/* A colour row: the colour, the cells with the chosen one framed, and RESET while it is not the default. */
static void st_draw_color(pdraw *d, const st_layout *l, u32 i, u32 v, int hover, int held, u32 held_cell, int off)
{
    const st_row *r = &g_st_rows[i];
    const float *g = l->track[i], *up = l->up[i];
    float t = snap(l->s) < 1 ? 1 : snap(l->s), w = (g[2]-g[0])/CO_COLUMNS, h = (g[3]-g[1])/CO_SHADES;
    const pf_size *small = pf_pick(11*l->s);
    if (held) v = st_step(r,held_cell);
    float x1 = g[0]-st_px(l,ST_PAD)/2, x0 = x1-st_px(l,ST_VALUE-ST_PAD);
    pd_rect(d,x0,g[1],x1,g[3],v << 8 | 0xFF);
    pd_frame(d,x0,g[1],x1,g[3],t,off ? PL_OFF : PL_EDGE);
    int chosen = -1;
    for (u32 k = 0; k < CO_CELLS; k++) {
        float x = g[0]+w*(float)(k%CO_COLUMNS), y = g[1]+h*(float)(k/CO_COLUMNS);
        pd_rect(d,x,y,x+w,y+h,g_co_cells[k] << 8 | 0xFF);
        if (g_co_cells[k] == v) chosen = (int)k;
    }
    if (chosen >= 0) {      /* dark around light, to be seen on every colour */
        float x = g[0]+w*(float)(chosen%CO_COLUMNS), y = g[1]+h*(float)(chosen/CO_COLUMNS);
        pd_frame(d,x-t,y-t,x+w+t,y+h+t,t,0x000000FF);
        pd_frame(d,x,y,x+w,y+h,t,0xFFFFFFFF);
    }
    int changed = *r->value != st_next(r,v,1);
    st_button(d,small,up,"RESET",t,0,changed && hover == ST_UP0+(int)i,changed ? PL_TEXT : PL_OFF);
}

/* A sound's box: green the game's, blue the player's own, neither for silence. */
#define ST_GAME_SOUND GP_BLOCK_11
#define ST_OWN_SOUND  0x0F55CCFFu
static void st_draw_choice(pdraw *d, const pf_size *f, const float *r, u32 kind, u32 c, float t, float s, int lit, int hover)
{
    char name[SD_NAME+8];
    sbuf b = {name,0,sizeof name};
    sb_clear(&b); sd_name(&b,kind,c);
    float pad = 5*s, room = r[2]-r[0]-2*pad, w = pl_text_w(f,name);
    pd_rect(d,r[0],r[1],r[2],r[3],!c ? PL_BG : c < SD_BUILT ? ST_GAME_SOUND : ST_OWN_SOUND);
    pl_button(d,r[0],r[1],r[2],r[3],t,0);
    if (lit) pd_frame(d,r[0],r[1],r[2],r[3],2*t,GP_LINE_1);
    if (hover) pl_hover(d,r[0],r[1],r[2],r[3],t);
    pl_text_fit(d,f,r[0]+pad+(w < room ? snap((room-w)/2) : 0),pl_base(f,r[1],r[3]),name,room,GP_LINE_1);
}

/* A sound row: what it plays, which opens the grid, and the button to hear it. */
static void st_draw_sound(pdraw *d, const st_layout *l, u32 i, int hover)
{
    float t = snap(l->s) < 1 ? 1 : snap(l->s);
    const pf_size *small = pf_pick(11*l->s);
    u32 kind = (u32)(g_st_rows[i].value-g_sd_choice);
    int silent = !g_sd_choice[kind];
    st_draw_choice(d,small,l->up[i],kind,g_sd_choice[kind],t,l->s,0,hover == ST_UP0+(int)i);
    st_button(d,small,l->track[i],"PLAY",t,0,!silent && hover == ST_TRACK0+(int)i,silent ? PL_OFF : PL_TEXT);
}

static void st_draw_grid(pdraw *d, const st_layout *l, int hover)
{
    float t = snap(l->s) < 1 ? 1 : snap(l->s);
    const pf_size *small = pf_pick(11*l->s), *text = pf_pick(12*l->s);
    const char *label = "";
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].value == &g_sd_choice[l->pick]) label = g_st_rows[i].label;
    float from = l->sub[0][2]+st_px(l,ST_PAD);
    pl_text_fit(d,text,from,pl_base(text,l->back[1],l->back[3]),label,l->back[0]-from-st_px(l,ST_PAD),PL_TEXT);
    st_button(d,text,l->back,"BACK",t,0,hover == ST_BACK,PL_TEXT);
    for (u32 c = 0; c < SD_MOST; c++) if (l->cell[c][2] > 0)
        st_draw_choice(d,small,l->cell[c],(u32)l->pick,c,t,l->s,c == g_sd_choice[l->pick],hover == ST_CELL0+(int)c);
}

/* A sample of an arrow, lying flat from x0 to tip at height y; k: pixels to a metre of its width. */
static void st_draw_sample(pdraw *d, const ln_look *look, u32 kind, float x0, float tip, float y, float k)
{
    static const u8 colour[LN_COUNT] = {CO_MOVE,CO_FAST,CO_REVERSE,CO_HUNT,CO_ATTACK,CO_UNLOAD,CO_LOAD,CO_SUPPLY,CO_OTHER,CO_BOUGHT_BLUE,CO_PLANE,CO_HELICOPTER};
    u32 ink = g_co[colour[kind]] << 8 | (0xE0*look->opacity/100), edge = look->rgb << 8 | (0xE0*look->opacity/100);
    int heads = (int)look->heads, back = kind == LN_REVERSE;
    float half = 2.5f*k*ln_width(look), side = half*(float)look->border/100, head = 24*k*ln_grow(look)*(float)look->head/100, wide = (back ? 14 : 9)*k*ln_grow(look)*(float)look->head/100;
    float end = tip-head*(float)heads;
    if (half < .5f) half = .5f;
    ln_pattern p;
    int cut = ln_pattern_of(look,k,2*half,&p), on = 1;
    for (int n = 0; on && n < 200; n++) for (u32 part = 0; on && part < (cut ? p.pieces : 1); part++) {
        float b = cut ? end-p.period*(float)n-p.from[part] : end, a = cut ? end-p.period*(float)n-p.to[part] : x0;
        if ((!cut && n) || b <= x0) { on = 0; break; }
        if (a < x0) a = x0;
        if (side > 0) { pd_rect(d,a-side,y-half-side,b+(cut ? side : 0),y-half,edge); pd_rect(d,a-side,y+half,b+(cut ? side : 0),y+half+side,edge); pd_rect(d,a-side,y-half,a,y+half,edge); if (cut && (n || part || p.dot[0])) pd_rect(d,b,y-half,b+side,y+half,edge); }
        pd_rect(d,a,y-half,b,y+half,ink);
    }
    for (int h = 0; h < heads; h++) {
        float base = back ? tip-head*(float)h : tip-head*(float)(h+1), dir = back ? -1.0f : 1.0f, s = side > 0 ? side*1.2f : 0;      /* columns, from the wide side to the point */
        for (float c = 0; c < head; c += 1) {
            float w = wide*(1-c/head), x = base+dir*c, x2 = x+dir, l = x < x2 ? x : x2, r = x < x2 ? x2 : x;
            pd_rect(d,l,y-w,r,y+w,ink);
            if (s > 0) { pd_rect(d,l,y-w-s,r,y-w,edge); pd_rect(d,l,y+w,r,y+w+s,edge); }
        }
    }
}
static const char *const g_ln_names[LN_COUNT] = { LN_LIST(LN_LABEL) };
#define ST_GROUND 0x5F6B33FFu
/* A cell or a row's button with a sample on ground. */
static void st_draw_sample_box(pdraw *d, const float *r, const ln_look *look, u32 kind, float t, float s, int lit, int hover)
{
    pd_rect(d,r[0],r[1],r[2],r[3],ST_GROUND);
    st_draw_sample(d,look,kind,r[0]+7*s,r[2]-7*s,(r[1]+r[3])/2,s*.55f);
    pd_frame(d,r[0],r[1],r[2],r[3],lit ? 2*t : t,lit ? GP_LINE_1 : PL_EDGE);
    if (hover) pl_hover(d,r[0],r[1],r[2],r[3],t);
}
/* The opened arrow: its name and BACK, the cells of its two rows, and a large sample as from close by and from far away. */
static void st_draw_arrow(pdraw *d, const st_layout *l, int hover)
{
    float t = snap(l->s) < 1 ? 1 : snap(l->s), from = l->sub[0][2]+st_px(l,ST_PAD);
    const pf_size *small = pf_pick(11*l->s), *text = pf_pick(12*l->s), *title = pf_pick(15*l->s);
    u32 kind = st_ln_kind();
    pd_text(d,title,from,pl_base(title,l->back[1],l->back[3]),g_ln_open > 1 ? g_ln_names[kind] : "ALL ARROWS",PL_TEXT);
    st_button(d,text,l->back,"BACK",t,0,hover == ST_BACK,PL_TEXT);
    for (u32 c = 0; c < 2*ST_LINE_CELLS; c++) if (l->cell[c][2] > 0) {
        ln_look one = g_ln_edit;
        one.width = one.opacity = one.head = 100; one.border = 0;
        if (c < ST_LINE_CELLS) { one.style = c; one.heads = 0; } else { one.heads = c-ST_LINE_CELLS; one.style = LN_SOLID; }
        st_draw_sample_box(d,l->cell[c],&one,kind,t,l->s*(c < ST_LINE_CELLS ? 1 : 1.15f),c == (c < ST_LINE_CELLS ? g_ln_edit.style : ST_LINE_CELLS+g_ln_edit.heads),hover == ST_CELL0+(int)c);
    }
    const float *r = l->preview;
    if (!(r[2] > 0)) return;
    pd_text(d,small,r[0],pl_base(small,r[1]-st_px(l,ST_GROUP-5),r[1]),"SAMPLE",PL_MUTE);
    pd_rect(d,r[0],r[1],r[2],r[3],ST_GROUND);
    for (int far = 0; far < 2; far++) st_draw_sample(d,&g_ln_edit,kind,r[0]+10*l->s,r[2]-14*l->s,snap(r[1]+(r[3]-r[1])*(far ? .84f : .4f)),l->s*(far ? .6f : 1.3f));
}

#define ST_DARING 0x8A231CFFu        /* behind a value only the DEV tab allows */
static u32 st_load_ink(int level) { return level < 1 ? PL_MUTE : level == 1 ? GP_LINE_1 : level == 2 ? GP_BLOCK_30 : 0xE0503CFFu; }
/* The line under the title: a bar for all that is switched on, what costs the most, and what a battle has shown. */
static void st_draw_load(pdraw *d, const st_layout *l)
{
    const float *b = l->body;
    float s = l->s, pad = st_px(l,ST_PAD), t = snap(s) < 1 ? 1 : snap(s), y0 = b[1]+st_px(l,ST_HEAD), y1 = b[1]+st_px(l,ST_TOP), x = b[0]+pad;
    const pf_size *small = pf_pick(11*s);
    int most, sum = st_load_all(&most), level = st_load_level(sum);
    pd_text(d,small,x,pl_base(small,y0,y1),"PERFORMANCE COST",PL_MUTE);
    x += pl_text_w(small,"PERFORMANCE COST")+pad/2;
    float w = st_px(l,7), h = st_px(l,10), top = snap((y0+y1-h)/2);
    for (int k = 0; k < ST_LOAD_MOST; k++) {
        pd_rect(d,x,top,x+w,top+h,k < sum ? st_load_ink(level) : PL_BTN);
        x += w+t;
    }
    x += pad/2;
    pd_text(d,small,x,pl_base(small,y0,y1),g_st_loads[level],st_load_ink(level));
    x += pl_text_w(small,"MEDIUM")+pad;
    sbuf o = SBUF(120);
    if (g_load_us > 0) { sb_s(&o,"DRAWING TAKES "); sb_f(&o,g_load_us/1000,1); sb_s(&o," MS A FRAME"); }
    float right = b[2]-pad, room = pl_text_w(small,o.b);
    if (o.n) pd_text(d,small,right-room,pl_base(small,y0,y1),o.b,PL_MUTE);
    sbuf m = SBUF(80);
    if (most >= 0 && level > 1) { sb_s(&m,"MOST: "); sb_s(&m,g_st_rows[most].label); }
    room = right-room-pad-x;
    if (m.n && room > st_px(l,60)) pl_text_fit(d,small,x,pl_base(small,y0,y1),m.b,room,PL_MUTE);
    pd_rect(d,b[0]+pad,y1-t,b[2]-pad,y1,PL_LINE);
}

/* hover: st_hit's; row: the row under the mouse or -1, whose hint is shown; unsaved: dui.ini could not be written. drag: the
 * slider (or ST_SCROLL) being dragged, and to which step. */
static void st_draw(pdraw *d, const st_layout *l, int hover, int row, int unsaved, int drag, u32 drag_step)
{
    float s = l->s, t = snap(s) < 1 ? 1 : snap(s), pad = st_px(l,ST_PAD);
    const pf_size *text = pf_pick(12*s), *value = pf_num(pf_pick(12*s)), *small = pf_pick(11*s), *title = pf_pick(15*s);
    if (l->open) {
        const float *b = l->body;
        pd_rect(d,b[0],b[1],b[2],b[3],GP_BLOCK_33);   /* opaque: the menu's backdrop is busy, and the native page is not drawn */
        pd_rect(d,b[0],b[1],b[2],b[1]+st_px(l,ST_HEAD),PL_BTN);
        pd_frame(d,b[0],b[1],b[2],b[3],t,PL_EDGE);
        pd_text(d,title,b[0]+pad,pl_base(title,b[1],b[1]+st_px(l,ST_HEAD)),"DOSTOYEVSKY UI",PL_TEXT);
        int changes = st_tab_differs(l->shown);
        if (l->defaults[2] > 0)
            st_button(d,small,l->defaults,g_st_sure == l->shown+1 ? "SURE? CLICK AGAIN" : "RESET THIS TAB",t,changes && g_st_sure == l->shown+1,
                      changes && hover == ST_DEFAULTS,changes ? PL_TEXT : PL_OFF);
        st_draw_load(d,l);
        float column = l->sub[0][2]+st_px(l,ST_PAD)/2;
        pd_rect(d,column,b[1]+st_px(l,ST_TOP),column+t,b[3]-st_px(l,ST_FOOT),PL_LINE);
        for (int i = 0; i < st_subs(); i++)
            st_button(d,text,l->sub[i],g_st_subs[i],t,l->shown == i,hover == ST_SUB0+i,l->shown == i ? PL_TEXT : PL_MUTE);
        for (u32 i = 0; i < ST_ROWS; i++) {
            const st_row *r = &g_st_rows[i];
            const float *q = l->row[i];
            if (q[2] <= q[0]) continue;
            const char *group = st_group(l->shown,(int)i);
            int large = r->sub == l->shown && st_is_main(i), there = r->sub != l->shown;
            u32 v = *st_value(i);
            int off = st_blocker(i,r->when == ST_LIVE) >= 0;
            if (group) {
                pd_text(d,small,q[0],pl_base(small,q[1]-st_px(l,ST_GROUP-5),q[1]),group,PL_MUTE);
                pd_rect(d,q[0],q[1]-t,q[2],q[1],PL_LINE);
            }
            if (large) pd_rect(d,q[0]-pad/4,q[1]+t,q[2],q[3]-t,PL_BTN);
            if ((int)i == row) pd_rect(d,q[0]-pad/4,q[1],q[2]+pad/4,q[3],PL_HEAD);
            if (!there && st_daring(r,drag == ST_TRACK0+(int)i ? st_step(r,drag_step) : v)) pd_rect(d,q[0]-pad/4,q[1]+t,q[2]+pad/4,q[3]-t,ST_DARING);
            const float *up = l->up[i], *down = l->down[i];
            int slides = st_slides(r);
            int color = r->kind == ST_COLOR;
            float room = (r->kind == ST_INFO ? q[0]+pl_text_w(text,r->label)+2*pad : r->kind == ST_TOGGLE || r->kind == ST_BUTTON || r->kind == ST_SOUND || r->kind == ST_ARROW ? up[0] : r->kind == ST_MODES ? l->cell[0][0] : r->kind == ST_CELLS ? q[0]+st_px(l,ST_CELL_X)+pad : color ? l->track[i][0] : down[0])-q[0]-pad-(slides || color ? st_px(l,ST_VALUE) : 0);
            const pf_size *font = large ? title : text;
            if (large && pl_text_w(title,r->label) > room) font = text;
            const char *label = there && l->shown == ST_ALERTS ? "Sound" : r->label;
            if (st_resets(l->shown) && st_changed(i)) {       /* a dot: not as shipped */
                float size = st_px(l,5), mid = snap((q[1]+q[3]-size)/2), at = q[0]-pad/2-size/2;
                pd_rect(d,at,mid,at+size,mid+size,GP_BLOCK_30);
            }
            pl_text_fit(d,font,q[0],pl_base(font,q[1],q[3]),label,room,off ? PL_OFF : PL_TEXT);
            if (there) {        /* START: which tab has the rest of it */
                sbuf to = SBUF(24);
                sb_s(&to,g_st_subs[r->sub]); sb_s(&to," >");
                float w = pl_text_w(small,to.b);
                if (pl_text_w(text,label)+w+pad < room) pd_text(d,small,q[0]+room-w,pl_base(small,q[1],q[3]),to.b,(int)i == row ? PL_TEXT : PL_MUTE);
            }
            int load = there ? -1 : st_load(i,drag == ST_TRACK0+(int)i ? st_step(r,drag_step) : v);
            if (load >= 0) {    /* what it costs, as it is set */
                sbuf to = SBUF(24);
                sb_s(&to,"COST: "); sb_s(&to,g_st_loads[load]);
                float w = pl_text_w(small,to.b);
                if (pl_text_w(text,label)+w+pad < room) pd_text(d,small,q[0]+room-w,pl_base(small,q[1],q[3]),to.b,off ? PL_OFF : st_load_ink(load));
            }
            sbuf b2 = SBUF(24);
            st_value_text(&b2,i);
            if (r->kind == ST_BUTTON) {
                u32 k = (u32)(r->value-g_dv_button);
                st_button(d,small,up,g_dv_say[k],t,g_dv_lit[k],g_dv_can[k] && hover == ST_UP0+(int)i,g_dv_can[k] ? PL_TEXT : PL_OFF);
                continue;
            }
            if (r->kind == ST_INFO) {
                const char *say = g_dk_say[r->value-g_dk_row];
                float from = q[0]+st_px(l,120), w = pl_text_w(small,say), most = q[2]-from;
                pl_text_fit(d,small,w < most ? q[2]-w : from,pl_base(small,q[1],q[3]),say,most,PL_MUTE);
                continue;
            }
            if (r->kind == ST_TOGGLE) { st_button(d,text,up,b2.b,t,v != 0,hover == ST_UP0+(int)i,v ? PL_TEXT : PL_MUTE); continue; }
            if (color) { st_draw_color(d,l,i,v,hover,drag == ST_TRACK0+(int)i,drag_step,off); continue; }
            if (r->kind == ST_SOUND) { st_draw_sound(d,l,i,hover); continue; }
            if (r->kind == ST_CELLS) continue;
            if (r->kind == ST_MODES) {
                for (u32 c = 0; c <= r->hi; c++) st_button(d,text,l->cell[c],r->names[c],t,v == c,hover == ST_CELL0+(int)c,v == c ? PL_TEXT : PL_MUTE);
                continue;
            }
            if (r->kind == ST_ARROW) {
                u32 kind = st_ln_row(r);
                if (kind < LN_COUNT) st_draw_sample_box(d,up,&g_ln[kind],kind,t,s,0,hover == ST_UP0+(int)i);
                else st_button(d,small,up,"SET FOR ALL",t,0,hover == ST_UP0+(int)i,PL_TEXT);
                continue;
            }
            int choice = r->kind == ST_CHOICE;
            int less = !st_limited(r) || st_within(r,st_next(r,v,-1)) != v, more = !st_limited(r) || st_within(r,st_next(r,v,1)) != v;
            st_button(d,text,down,choice ? "<" : "-",t,0,less && hover == ST_DOWN0+(int)i,less ? PL_TEXT : PL_OFF);
            st_button(d,text,up,choice ? ">" : "+",t,0,more && hover == ST_UP0+(int)i,more ? PL_TEXT : PL_OFF);
            if (!slides) {
                float middle[4] = {down[2],q[1],up[0],q[3]};
                st_text_c(d,small,middle,b2.b,off ? PL_OFF : PL_TEXT);
                continue;
            }
            /* The slider: a groove, filled up to the knob, and the value left of the buttons. */
            int held = drag == ST_TRACK0+(int)i;
            u32 k = held ? drag_step : st_step_near(r,v);
            if (held) { sb_clear(&b2); st_number_text(&b2,r,st_step(r,k)); }
            pl_text_fit(d,value,down[0]-pad/2-pl_text_w(value,b2.b),pl_base(value,q[1],q[3]),b2.b,st_px(l,ST_VALUE),off ? PL_OFF : PL_TEXT);
            const float *g = l->track[i];
            float knob[4], mid = snap((g[1]+g[3])/2), thick = st_px(l,2);
            st_knob(l,i,k,knob);
            pd_rect(d,g[0],mid-thick,g[2],mid+thick,PL_BTN);
            pd_rect(d,g[0],mid-thick,knob[0],mid+thick,off ? PL_OFF : PL_TEXT);
            pd_rect(d,knob[0],knob[1],knob[2],knob[3],off ? PL_OFF : PL_TEXT);
            if (held || hover == ST_TRACK0+(int)i) pl_hover(d,knob[0],knob[1],knob[2],knob[3],t);
        }
        if (l->pick >= 0) st_draw_grid(d,l,hover);
        if (l->shown == ST_ARROWS && g_ln_open) st_draw_arrow(d,l,hover);
        if (l->bar[2] > l->bar[0]) {
            pd_rect(d,l->bar[0],l->bar[1],l->bar[2],l->bar[3],PL_BTN);
            pd_rect(d,l->thumb[0],l->thumb[1],l->thumb[2],l->thumb[3],PL_EDGE);
            if (drag == ST_SCROLL || hover == ST_SCROLL) pl_hover(d,l->thumb[0],l->thumb[1],l->thumb[2],l->thumb[3],t);
        }
        float fy = b[3]-st_px(l,ST_FOOT);
        pd_rect(d,b[0]+pad,fy,b[2]-pad,fy+t,PL_LINE);
        sbuf hint = SBUF(240);
        if (hover == ST_DEFAULTS && !unsaved) sb_s(&hint,"Puts every setting on this tab back to what the mod comes with. A dot marks those that differ.");
        else if ((l->shown == ST_SOUNDS || l->pick >= 0) && row < 0 && !unsaved)
            sb_s(&hint,l->pick >= 0 && !g_st_battle ? "Green: the game's, heard here only during a battle. Blue: your own, .wav files from the folder \"" SD_FOLDER "\"." :
                 "Green: the game's. Blue: your own: put .wav files into the folder \"" SD_FOLDER "\" beside dui.dll and open this tab again.");
        else if (l->shown == ST_ARROWS && row < 0 && !unsaved) sb_s(&hint,g_ln_open ? "Click a sample to choose it. Colours are on the COLORS tab." : "Click an arrow to change how it looks. Colours are on the COLORS tab.");
        else if (l->shown == ST_DEV && row < 0 && !unsaved) sb_s(&hint,"Nothing here is needed to play. DEV-README.txt beside dui.dll says exactly what each of these does.");
        else if (l->shown == ST_START && row < 0 && !unsaved) sb_s(&hint,"Click a name for the rest of its settings. Changes show at once and are saved to dui.ini.");
        else st_hint(&hint,row,unsaved);
        /* one line, or two */
        float width = b[2]-b[0]-2*pad, mid = snap((fy+b[3])/2), in = st_px(l,4);
        u32 cut = st_break(small,hint.b,width), color = unsaved ? PL_BAD : PL_TEXT;
        if (!cut) pl_text_fit(d,small,b[0]+pad,pl_base(small,fy,b[3]),hint.b,width,color);
        else {
            hint.b[cut] = 0;
            pl_text_fit(d,small,b[0]+pad,pl_base(small,fy+in,mid+in/2),hint.b,width,color);
            pl_text_fit(d,small,b[0]+pad,pl_base(small,mid-in/2,b[3]-in),hint.b+cut+1,width,color);
        }
    }
    st_button(d,text,l->tab,"DOSTOYEVSKY UI",t,l->open,hover == ST_TAB,PL_TEXT);
}

#endif
