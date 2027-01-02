/* The self-tests and the benchmark: go through the mod's features by themselves during a battle against bots or a replay, and say on the
 * screen and in dui.log what did not work, or how long frames took. Started on the DEV tab (dev.h), once the menu is closed.
 *
 * TS_QUICK tries the features and switches. TS_FULL also tries every setting at both its ends, the modes of the line of sight,
 * drawing and the rail's lists. TS_BENCH measures frames (ts_scene).
 *
 * What only the player can do comes first, as a list on the screen (ts_item): start the battle, and for TS_FULL one unit of each kind
 * the deck has (deck.h) and an order of each sort, whose lines and markers are looked for then. Once all is done, or the player says to go
 * on without the rest, nothing more is asked of them; the mouse is stood in for by an observer that walks by itself (los_mouse).
 *
 * It does what a player could do: selects own units, opens the line of sight tool, switches every switch off and on, plays
 * the alerts' sounds. No orders are given, nothing is written to dui.ini, and every setting is put back at the end, also
 * when the menu is opened or the battle ends in the middle. Each step is in dui.log before it is done, so that after a
 * crash the last line names it. UI thread, at the end of the battle HUD's draw; finding the units is the sim thread's. */
#ifndef WGMOD_SELFTEST_H
#define WGMOD_SELFTEST_H

#define TS_UNITS     8       /* selected together; the first TS_ALONE also one by one */
#define TS_ALONE     4
#define TS_STEPS     (5*(int)ST_ROWS+80)
#define TS_WAIT_MS   1000    /* after the menu closes */
#define TS_FIND_MS   3000
#define TS_READY_MS  6000    /* to let go of the mouse */
#define TS_SHOW_MS   15000   /* the result stays this long */
enum { TS_ALL, TS_UNIT, TS_MESH, TS_LAYER, TS_GROUP, TS_MOUSE, TS_RULE, TS_TABS, TS_OFF, TS_BACK, TS_SOUND,
       TS_LOW, TS_HIGH, TS_KEPT, TS_MODE, TS_RAIL, TS_TOOL, TS_DRAW, TS_DRAWN, TS_UNDO, TS_REDO, TS_SCENE, TS_LAST };
/* What the player is to do first: start the battle, a unit of each kind, an order of each sort. */
enum { TS_LAUNCH, TS_KIND0, TS_ASK_MOVE = TS_KIND0+DK_KINDS, TS_ASK_HELI, TS_ASK_FIRE, TS_ASK_PLANE, TS_ITEMS };
enum { TS_TODO, TS_DONE, TS_LEFT };
enum { TS_QUICK, TS_FULL, TS_BENCH };
_Static_assert(ST_ROWS < 256,"a step's arg is a row");
enum { TS_IDLE, TS_ARMED, TS_NEED, TS_READY, TS_FIND, TS_RUN, TS_SHOW };

typedef struct { u8 what; u8 arg; unsigned short ms; } ts_step;
static struct {
    int state, at, n, problems, own, rest;
    u32 since, faults, plates, had;       /* had: a bit per thing seen working before the switches: 1 rail, 2 panel, 4 tabs, 8 labels */
    long long frame; float worst; u32 frames;
    u32 kept[ST_ROWS], controls;
    u32 unit[TS_UNITS], units, seeing;      /* the first `seeing` of them have a line of sight to show */
    int mode, force, skipped; u32 asked, strokes, tool;       /* asked: a bit for each order seen */
    void *drawer; float scale; const void *root;
    ts_step step[TS_STEPS];
    char said[3][64];
} g_ts;

/* The benchmark's scenes, and what each came to. Times of frames go into steps of a quarter of a millisecond. */
enum { TS_OFF_1, TS_CLOSED, TS_BEST, TS_BALANCED, TS_OLDER, TS_GRID, TS_OFF_2, TS_SCENES };
static const char *const g_ts_scene[TS_SCENES] = {"THE MOD'S DRAWING OFF","ALL ON, LINE OF SIGHT CLOSED","LINE OF SIGHT, BEST","LINE OF SIGHT, BALANCED",
                                                  "LINE OF SIGHT, OLDER PC","LINE OF SIGHT, MODE GRID","THE MOD'S DRAWING OFF, AGAIN"};
#define TS_BINS 400
#define TS_WARM_MS 1500
static struct { u32 bin[TS_BINS], n; double sum; struct { float fps, ms, slow, draw; } of[TS_SCENES]; } g_ts_bench;

/* ---- the sim's thread: a few own units, of different kinds of movement where there are any ---- */

static struct { volatile int ask, done; u32 n, id[64]; u8 flies[64], blind[64]; signed char kind[64]; } g_ts_found;
static void ts_find(void)
{
    module_span spans[2];
    u32 n = 0;
    if (g_od_round.player && module_spans(module_collection(0,0xC8),spans))
        for (u32 s = 0; s < 2; s++) for (u32 k = 0; n < 64 && k < spans[s].n && k < 65536; k++) {
            const u8 *se = module_slot(&spans[s],k);
            if (!mapped_ptr(se,0x1C) || *(const u32 *)se != OD_VT_STATE_ENGINE) continue;
            u32 sim = *(const u32 *)(se+8), shown = id_shown_by(se);
            if (shown == ~0u || od_owner(sim) != g_od_round.player || !od_object(sim)) continue;
            int blind = !(los_ground_optical_strength(sim) > 0);
            int flies = sim_module(0,0xA8,sim,SL_HELI_VT) != 0;     /* planes, trucks and FOBs have no line of sight to show */
            if (!flies && !sim_module(0,0xA8,sim,OD_VT_LAND_HANDLER)) continue;
            g_ts_found.kind[n] = g_dk_ok > 0 ? (signed char)dk_kind_of_unit(sim) : -1; g_ts_found.blind[n] = (u8)blind;
            g_ts_found.id[n] = shown; g_ts_found.flies[n++] = (u8)flies;
        }
    g_ts_found.n = n;
    __sync_synchronize();
    g_ts_found.done = 1;
}

static void ts_find_hook(void)
{
    if (g_dev_tab) { WG_GUARD(WF_SETTINGS) { dk_look(GetTickCount()); } }
    if (g_ts_found.ask && !g_ts_found.done) { WG_GUARD(WF_SETTINGS) { ts_find(); } }
}

/* ---- the plan ---- */

static int st_row_by(const void *value)
{
    for (u32 i = 0; i < ST_ROWS; i++) if ((const void *)g_st_rows[i].value == value) return (int)i;
    return 0;
}

static void ts_add(u32 what, u32 arg, u32 ms)
{ if (g_ts.n < TS_STEPS) { ts_step s = {(u8)what,(u8)arg,(unsigned short)ms}; g_ts.step[g_ts.n++] = s; } }

/* Rows the tests switch and move: not those of DEV itself. */
static int ts_switch(u32 i) { return g_st_rows[i].kind == ST_TOGGLE && g_st_rows[i].sub != ST_DEV && g_st_rows[i].value != (u32 *)&g_dev_tab; }
static int ts_number(u32 i)
{
    const st_row *r = &g_st_rows[i];
    return r->sub != ST_DEV && r->sub != ST_ARROWS && r->value != &g_st_preset && (st_slides(r) || r->kind == ST_MODES || r->kind == ST_CHOICE);
}
/* The value at one end of row i. */
static u32 ts_end(u32 i, int high)
{
    const st_row *r = &g_st_rows[i];
    if (!st_slides(r)) return high ? r->hi : 0;
    u32 last = st_steps(r)-1;
    if (last && st_rank(r,0) == ~0u) last--;       /* the largest number, not the 0 after it */
    return st_step(r,high ? last : 0);
}

static void ts_plan_full(void)
{
    if (g_los_overlay) {
        for (u32 m = 0; m < 3; m++) ts_add(TS_MODE,m,m == LOS_EXACT ? 4000 : 3000);
        ts_add(TS_KEPT,(u32)st_row_by(&g_los_mode),300);
    }
    if (g_rail_redraw) { ts_add(TS_RAIL,1,900); if (g_events_active) ts_add(TS_RAIL,2,900); ts_add(TS_RAIL,0,500); }
    if (g_rail_draw && g_rail_redraw && g_los_overlay && g_sk_ok && !g_sk_full) for (u32 tool = 0; tool < 2; tool++) {
        ts_add(TS_TOOL,tool,500); ts_add(TS_DRAW,tool,2500); ts_add(TS_DRAWN,tool,500); ts_add(TS_UNDO,tool,500); ts_add(TS_REDO,tool,500); ts_add(TS_UNDO,tool,500);
    }
    for (u32 i = 0; i < ST_ROWS; i++) if (ts_number(i)) { ts_add(TS_LOW,i,250); ts_add(TS_HIGH,i,250); ts_add(TS_KEPT,i,100); }
}

static void ts_plan(void)
{
    g_ts.n = 0;
    if (g_ts.mode == TS_BENCH) { for (u32 i = 0; i < TS_SCENES; i++) ts_add(TS_SCENE,i,6500); return; }
    if (g_ts.units) {
        u32 alone = g_ts.mode == TS_FULL ? g_ts.units : TS_ALONE;
        if (g_ts.seeing) ts_add(TS_ALL,0,1500);
        for (u32 i = 0; i < g_ts.units && i < alone; i++) {
            ts_add(TS_UNIT,i,800);
            if (i < g_ts.seeing) ts_add(TS_MESH,i,2200); else ts_add(TS_LAYER,2,1000);      /* the resupply radius */
        }
        if (g_ts.seeing) {
            ts_add(TS_UNIT,0,600);
            for (u32 i = 0; i < 4; i++) ts_add(TS_LAYER,i,900);
            ts_add(TS_ALL,0,800); ts_add(TS_GROUP,0,2000); ts_add(TS_MOUSE,0,3000);
            ts_add(TS_UNIT,0,1000); ts_add(TS_MESH,0,1500);
        }
    }
    ts_add(TS_RULE,0,1000); ts_add(TS_TABS,0,1000);
    for (u32 i = 0; i < ST_ROWS; i++) if (ts_switch(i)) {
        u32 ms = g_st_rows[i].when == ST_HOOKED ? 1100 : 500;
        ts_add(TS_OFF,i,ms); ts_add(TS_BACK,i,ms);
    }
    ts_add(TS_SOUND,EQ_ENEMY_AIRCRAFT,1200); ts_add(TS_SOUND,EQ_UNDER_ATTACK,1200); ts_add(TS_SOUND,EQ_CONTACT,1200);
    if (g_ts.mode == TS_FULL) ts_plan_full();
}

static void ts_name(sbuf *b, const ts_step *s)
{
    static const char *const layer[4] = {"SLT","OPT","WPN","FA"};
    switch (s->what) {
    case TS_ALL: sb_s(b,"SEVERAL UNITS SELECTED"); break;
    case TS_UNIT: sb_s(b,"ONE UNIT SELECTED, "); sb_u(b,s->arg+1u); break;
    case TS_MESH: sb_s(b,"LINE OF SIGHT, UNIT "); sb_u(b,s->arg+1u); break;
    case TS_LAYER: sb_s(b,"LAYER "); sb_s(b,layer[s->arg&3]); break;
    case TS_GROUP: sb_s(b,"LINE OF SIGHT OF A GROUP"); break;
    case TS_MOUSE: sb_s(b,"LINE OF SIGHT OF A MOVING OBSERVER"); break;
    case TS_RULE: sb_s(b,"RULER"); break;
    case TS_TABS: sb_s(b,"GROUPS TAB"); break;
    case TS_SOUND: sb_s(b,"SOUND: "); sb_s(b,eq_labels[s->arg]); break;
    case TS_LOW: case TS_HIGH: case TS_KEPT:
        sb_s(b,g_st_rows[s->arg].label); sb_s(b,": "); st_number_text(b,&g_st_rows[s->arg],s->what == TS_KEPT ? g_ts.kept[s->arg] : ts_end(s->arg,s->what == TS_HIGH)); break;
    case TS_MODE: sb_s(b,"LINE OF SIGHT, MODE "); sb_s(b,g_los_mode_names[s->arg%3]); break;
    case TS_RAIL: sb_s(b,s->arg == 2 ? "EVENT LOG" : s->arg ? "PLAYERS" : "PLAYERS CLOSED"); break;
    case TS_TOOL: sb_s(b,s->arg ? "HIGHLIGHTER PICKED" : "PEN PICKED"); break;
    case TS_DRAW: sb_s(b,s->arg ? "DRAWING: HIGHLIGHTER" : "DRAWING: PEN"); break;
    case TS_DRAWN: sb_s(b,"DRAWING STAYS"); break;
    case TS_UNDO: sb_s(b,"DRAWING: UNDO"); break;
    case TS_REDO: sb_s(b,"DRAWING: REDO"); break;
    case TS_SCENE: sb_s(b,g_ts_scene[s->arg%TS_SCENES]); break;
    default:
        sb_s(b,g_st_rows[s->arg].label); sb_s(b,(s->what == TS_OFF) == (g_ts.kept[s->arg] != 0) ? ": OFF" : ": ON");
    }
}

/* ---- running it ---- */

/* The tool open without the key, with these toggles; 0 closes it. */
static void ts_los(u32 toggles)
{
    u32 before, after;
    do {
        before = los_controls_raw();
        after = toggles ? (before & ~(LOS_CONTROL_TOGGLES | LOS_CONTROL_FOLLOW_MOUSE)) | LOS_CONTROL_HELD | LOS_CONTROL_LATCHED | toggles : g_ts.controls;
    } while (!__sync_bool_compare_and_swap(&g_los_controls,before,after));
}
static int ts_los_shown(u32 now)
{
    /* The smooth picture stands in for the mesh, which the published frame then goes without (los_update.h). */
    u32 front = g_sm_front, id = g_los_authorized_id;
    if (g_los_smooth && front && front <= 3 && los_smooth_shown(id) && g_sm_picture[front-1].id == id) return 1;
    const los_overlay_header *h = &g_los_overlay_published.header;
    return h->active && h->mesh && h->shooter_id == g_los_authorized_id && now-h->tick < 1000;
}
static int ts_running(u32 i)
{ const st_row *r = &g_st_rows[i]; return r->when == ST_HOOKED ? *r->value != 0 : *st_value(i) != 0; }

static void ts_set(u32 row, u32 v) { *st_value(row) = v; live_apply(); }

/* Everything as it was. */
static void ts_restore(void)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (ts_switch(i) || ts_number(i)) *st_value(i) = g_ts.kept[i];
    g_rule_on = 0; g_bench_on = 0;
    if (g_ts.mode == TS_FULL) { sk_off(); g_sk_tool = g_ts.tool; g_rh_open = 0; }
    ts_los(0);
    live_apply();
}

static void ts_problem(const ts_step *s, const char *what)
{
    sbuf name = SBUF(64), b = SBUF(200);
    ts_name(&name,s);
    sb_s(&b,"dui: self-test: PROBLEM: "); sb_s(&b,name.b); sb_s(&b,": "); sb_s(&b,what);
    sb_log(&b);
    if (g_ts.problems < 3) eq_copy(g_ts.said[g_ts.problems],name.b,sizeof g_ts.said[0]);
    g_ts.problems++;
}

/* A benchmark's scene: the features on or off, one of the ready-made settings, and the line of sight of an observer that goes round
 * a square where the mouse was (los_mouse). */
static void ts_scene(u32 scene)
{
    int off = scene == TS_OFF_1 || scene == TS_OFF_2, sight = scene >= TS_BEST && scene <= TS_GRID;
    for (int k = 0; k < ST_MAINS; k++) *st_value((u32)st_main_row(k)) = !off;
    u32 preset = scene == TS_BALANCED ? 1 : scene == TS_OLDER ? 2 : 0;
    for (u32 k = 0; k < ST_PRESET_PARTS; k++) *st_value((u32)st_row_by(g_st_presets[k].value)) = g_st_presets[k].set[preset];
    if (scene == TS_GRID) *st_value((u32)st_row_by(&g_los_mode)) = LOS_GRID;
    live_apply();
    ts_los(0);
    if (sight) { ts_los(LOS_CONTROL_MESH); __sync_fetch_and_or(&g_los_controls,LOS_CONTROL_FOLLOW_MOUSE); }
}
static void ts_measure(float ms)
{
    u32 k = ms > 0 ? (u32)(ms*4) : 0;
    g_ts_bench.bin[k < TS_BINS ? k : TS_BINS-1]++; g_ts_bench.n++; g_ts_bench.sum += ms;
}
/* slow: the time that one frame in a hundred takes longer than. */
static void ts_scene_done(u32 scene)
{
    u32 over = 0, most = g_ts_bench.n/100, k = TS_BINS;
    while (k > 1 && over <= most) over += g_ts_bench.bin[--k];
    float ms = g_ts_bench.n ? (float)(g_ts_bench.sum/g_ts_bench.n) : 0;
    g_ts_bench.of[scene].ms = ms; g_ts_bench.of[scene].fps = ms > 0 ? 1000/ms : 0; g_ts_bench.of[scene].slow = (float)(k+1)/4;
    g_ts_bench.of[scene].draw = g_los_load_n ? (float)g_los_load_sum/(float)g_los_load_n/1000 : 0;
}
static void ts_scene_text(sbuf *b, u32 scene)
{
    sb_s(b,g_ts_scene[scene]); sb_s(b,": FPS "); sb_u(b,(u32)(g_ts_bench.of[scene].fps+.5f)); sb_s(b,", MS "); sb_f(b,g_ts_bench.of[scene].ms,1);
    sb_s(b,", SLOWEST 1% "); sb_f(b,g_ts_bench.of[scene].slow,1); sb_s(b,", MOD'S DRAWING "); sb_f(b,g_ts_bench.of[scene].draw,2);
}

/* The orders the player is asked for that show on the ground now, as bits: read from the order display's newest frame. */
static u32 ts_orders_shown(void)
{
    const od_frame *f = &g_od_published;
    if (GetTickCount()-f->h.tick > 1000) return 0;
    u32 seen = (f->h.orders != 0) << TS_ASK_MOVE | (u32)(f->h.rings > f->h.orders) << TS_ASK_FIRE;
    for (u32 i = f->h.rings; i < f->h.air && i < OD_MAX_STRIPS; i++) {
        if (f->strip[i].look == LN_HELICOPTER) seen |= 1u << TS_ASK_HELI;
        if (f->strip[i].look == LN_PLANE) seen |= 1u << TS_ASK_PLANE;
    }
    return seen;
}
static int ts_there(u32 k) { return g_dk.map[k] || (k == DK_PLANE && g_sl_planes); }
/* How one thing on the player's list stands. Left: not asked for, as the deck has no such unit or the feature is off. */
static int ts_item(u32 i)
{
    if (i == TS_LAUNCH) return g_events_phase == 1 ? TS_TODO : TS_DONE;
    if (g_ts.mode != TS_FULL) return TS_LEFT;
    if (i < TS_ASK_MOVE) { u32 k = i-TS_KIND0; return ts_there(k) ? TS_DONE : !g_dk.known || !g_dk.cards[k] ? TS_LEFT : TS_TODO; }
    if (g_ts.asked & 1u << i) return TS_DONE;
    #define TS_HAS(k) (!g_dk.known || g_dk.cards[k] || ts_there(k))
    int wanted = i == TS_ASK_MOVE ? g_orders && (TS_HAS(DK_TANK) || TS_HAS(DK_INFANTRY) || TS_HAS(DK_RECON)) : i == TS_ASK_HELI ? g_air_ok && g_air_heli_path && TS_HAS(DK_HELICOPTER) :
        i == TS_ASK_FIRE ? g_artillery && TS_HAS(DK_SUPPORT) : g_air_ok && g_air_path && TS_HAS(DK_PLANE);
    return wanted ? TS_TODO : TS_LEFT;
}
static void ts_item_text(sbuf *b, u32 i)
{
    static const char *const orders[4] = {"GIVE A GROUND UNIT A MOVE ORDER","SEND A HELICOPTER SOMEWHERE","LET ARTILLERY FIRE AT THE GROUND","SEND A PLANE TO THE BATTLEFIELD"};
    if (i == TS_LAUNCH) { sb_s(b,"CLICK LAUNCH BATTLE"); return; }
    if (i >= TS_ASK_MOVE) { sb_s(b,orders[i-TS_ASK_MOVE]); return; }
    u32 k = i-TS_KIND0;
    sb_s(b,"BUY: "); sb_s(b,g_dk_names[k]);
    if (g_dk.name[k][0]) { sb_s(b,", E.G. "); sb_s(b,g_dk.name[k]); if (!g_dk.left[k] && !ts_there(k)) sb_s(b," (NONE LEFT)"); }
}
static int ts_todo(void) { int n = 0; for (u32 i = 0; i < TS_ITEMS; i++) n += ts_item(i) == TS_TODO; return n; }

/* What a step does. 1: the units of g_ts are to be handed to the game's selection, n of them from `from`. */
static int ts_enter(const ts_step *s, u32 *from, u32 *n)
{
    switch (s->what) {
    case TS_ALL: *from = 0; *n = g_ts.units; return 1;
    case TS_UNIT: *from = s->arg; *n = 1; return 1;
    case TS_MESH: case TS_GROUP: ts_los(LOS_CONTROL_MESH); break;
    case TS_LAYER: ts_los(1u << s->arg); break;
    case TS_MOUSE: ts_los(LOS_CONTROL_MESH); __sync_fetch_and_or(&g_los_controls,LOS_CONTROL_FOLLOW_MOUSE); break;
    case TS_RULE: g_rule_on = 1; g_rule_marks++; break;
    case TS_TABS: g_sl_tab = SL_GROUPS_TAB; break;
    case TS_OFF: ts_set(s->arg,!g_ts.kept[s->arg]); break;
    case TS_BACK: ts_set(s->arg,g_ts.kept[s->arg]); break;
    case TS_LOW: case TS_HIGH: ts_set(s->arg,ts_end(s->arg,s->what == TS_HIGH)); break;
    case TS_KEPT: ts_set(s->arg,g_ts.kept[s->arg]); break;
    case TS_MODE: ts_set((u32)st_row_by(&g_los_mode),s->arg); ts_los(LOS_CONTROL_MESH); __sync_fetch_and_or(&g_los_controls,LOS_CONTROL_FOLLOW_MOUSE); break;
    case TS_RAIL: g_rh_open = s->arg; break;
    case TS_TOOL: ts_los(0); g_rule_on = 0; g_sk_tool = s->arg; g_sk_on = 1; break;
    case TS_DRAW: g_ts.strokes = g_sk_strokes; g_sk_on = 1; g_sk_down = 1; __sync_fetch_and_add(&g_sk_press,1); break;
    case TS_DRAWN: g_sk_down = 0; break;
    case TS_UNDO: __sync_fetch_and_add(&g_sk_undo,1); break;
    case TS_REDO: __sync_fetch_and_add(&g_sk_redo,1); break;
    case TS_SCENE: ts_scene(s->arg); memset(g_ts_bench.bin,0,sizeof g_ts_bench.bin); g_ts_bench.n = 0; g_ts_bench.sum = 0; break;
    case TS_SOUND: g_events_sound_warned &= ~EQ_BIT(s->arg); st_hear(s->arg); break;
    }
    return 0;
}

/* What can be told after it. */
static void ts_check(const ts_step *s, u32 now)
{
    if (g_fault_ours != g_ts.faults) ts_problem(s,"a fault in the mod (see above)");
    int rail = g_rh_visible != 0, panel = g_pl_hits.shown && ui_fresh(g_wb_tick,g_wb_events), tabs = now-g_sl_tick < 500, labels = g_lr_n[LR_PLATES] != g_ts.plates;
    switch (s->what) {
    case TS_ALL: if (g_selection && !tabs) ts_problem(s,"the unit tabs do not show"); break;
    case TS_UNIT: if (g_panel_redraw && !panel) ts_problem(s,"the unit panel does not show"); break;
    case TS_MESH: case TS_GROUP: case TS_MOUSE:
        if (g_los_overlay && !ts_los_shown(now)) ts_problem(s,"no picture of what is seen");
        if (g_los_fast && g_fan_rest.ms && !g_ts.rest) ts_problem(s,"the fast way disagrees with the game and rests");
        g_ts.rest = g_fan_rest.ms != 0;
        break;
    case TS_MODE: if (g_los_overlay && s->arg != LOS_EXACT && !ts_los_shown(now)) ts_problem(s,"no picture of what is seen"); break;
    case TS_RAIL: if (g_rh_visible && g_rh_layout.open != s->arg) ts_problem(s,"the list does not open or close"); break;
    case TS_DRAWN: if (g_sk_strokes != g_ts.strokes+1) ts_problem(s,"nothing was drawn"); break;
    case TS_UNDO: if (g_sk_strokes != g_ts.strokes) ts_problem(s,"the stroke is still there"); break;
    case TS_REDO: if (g_sk_strokes != g_ts.strokes+1) ts_problem(s,"the stroke did not come back"); break;
    case TS_SCENE: ts_scene_done(s->arg); break;
    case TS_RULE: g_rule_on = 0; break;
    case TS_TABS: g_sl_tab = SL_UNITS_TAB; break;
    case TS_SOUND: if (g_events_sound_warned & EQ_BIT(s->arg)) ts_problem(s,"its file could not be played"); break;
    case TS_OFF: case TS_BACK: {
        const u32 *v = g_st_rows[s->arg].value;
        int on = (s->what == TS_OFF) != (g_ts.kept[s->arg] != 0), seen, bit;
        if (ts_running(s->arg) != on) { ts_problem(s,on ? "does not start" : "does not stop"); break; }
        if (v == (const u32 *)&g_rail_redraw) { seen = rail; bit = 1; }
        else if (v == (const u32 *)&g_panel_redraw) { seen = panel; bit = 2; }
        else if (v == (const u32 *)&g_selection) { seen = tabs; bit = 4; }
        else if (v == (const u32 *)&g_label_redesign) { seen = labels; bit = 8; }
        else break;
        if (!on && seen) ts_problem(s,"still drawn");
        if (on && !seen && g_ts.had & (u32)bit) ts_problem(s,"did not come back");
    } }
    g_ts.had |= (u32)(rail | panel << 1 | tabs << 2 | labels << 3);
}

static void ts_say_step(const char *what, const ts_step *s, int done)
{
    sbuf b = SBUF(200);
    sb_s(&b,"dui: self-test "); sb_i(&b,g_ts.at+1); sb_s(&b,"/"); sb_i(&b,g_ts.n); sb_s(&b,what); ts_name(&b,s);
    if (done) { sb_s(&b,", frames "); sb_u(&b,g_ts.frames); sb_s(&b,", the longest "); sb_f(&b,g_ts.worst,1); sb_s(&b," ms"); }
    sb_log(&b);
}

static void ts_stop(const char *why)
{
    if (g_ts.state == TS_RUN) ts_restore();
    if (g_ts.state != TS_IDLE && g_ts.state != TS_SHOW) { log_s("dui: self-test: stopped, "); log_s(why); log_s("; settings are back as they were\n"); }
    g_ts.state = TS_IDLE; g_ts_found.ask = 0;
}

static void ts_begin(u32 now)
{
    sl_game g;
    g_ts.units = 0;
    /* The full test takes one of each kind first. Then helicopters, then the rest, so that both are among those looked at alone;
     * units without a sight of their own (supply) last, and only in the full test. */
    static u8 taken[64];
    memset(taken,0,sizeof taken);
    for (int blind = 0; blind <= (g_ts.mode == TS_FULL); blind++) {
        for (int k = -2; k < DK_KINDS; k++) {
            int flies = k == -2, full = g_ts.mode == TS_FULL;
            if (k >= 0 && !full) break;
            if (k == -1) continue;
            for (u32 i = 0; g_ts_found.done && i < g_ts_found.n && g_ts.units < TS_UNITS; i++)
                if (!taken[i] && g_ts_found.blind[i] == blind && (flies ? g_ts_found.flies[i] : g_ts_found.kind[i] == k) && sl_open(&g) && sl_selectable(&g,sl_own(&g,g_ts_found.id[i]))) {
                    taken[i] = 1; g_ts.unit[g_ts.units++] = g_ts_found.id[i]; break;
                }
        }
        u32 most = g_ts.mode == TS_FULL ? blind ? g_ts.units : TS_UNITS-1 : TS_UNITS;       /* room for a supply truck */
        for (u32 i = 0; g_ts_found.done && i < g_ts_found.n && g_ts.units < most; i++)
            if (!taken[i] && g_ts_found.blind[i] == blind && !g_ts_found.flies[i] && sl_open(&g) && sl_selectable(&g,sl_own(&g,g_ts_found.id[i]))) { taken[i] = 1; g_ts.unit[g_ts.units++] = g_ts_found.id[i]; }
        if (!blind) g_ts.seeing = g_ts.units;
    }
    g_ts_found.ask = 0;
    g_ts.controls = los_controls_raw();
    for (u32 i = 0; i < ST_ROWS; i++) g_ts.kept[i] = *st_value(i);
    g_ts.at = -1; g_ts.problems = g_ts.skipped = 0; g_ts.tool = g_sk_tool; g_ts.had = 0; g_ts.rest = g_fan_rest.ms != 0; g_ts.own = g_ts.units != 0;
    ts_plan();
    sbuf b = SBUF(160);
    sb_s(&b,g_ts.mode == TS_BENCH ? "dui: benchmark: starts, own units " : g_ts.mode == TS_FULL ? "dui: self-test: starts, everything, own units " : "dui: self-test: starts, own units "); sb_u(&b,g_ts.units); sb_s(&b,", steps "); sb_i(&b,g_ts.n);
    if (!g_ts.units && g_ts.mode != TS_BENCH) sb_s(&b,"; without units the line of sight and the unit panel are left out");
    sb_log(&b);
    for (u32 i = 0; g_ts.mode != TS_BENCH && i < TS_ITEMS; i++) {
        int how = ts_item(i);
        if (how == TS_DONE || (g_ts.mode != TS_FULL && i)) continue;
        sbuf w = SBUF(200);
        sb_s(&w,"dui: self-test: not tested, "); sb_s(&w,how == TS_LEFT ? "nothing for it in the deck, or switched off: " : "not done: "); ts_item_text(&w,i);
        sb_log(&w); g_ts.skipped++;
    }
    static u32 run;
    g_bench_on = ++run;         /* the observer walks from where the mouse is now */
    g_ts.state = TS_RUN; g_ts.since = now;
}

/* One frame. 1: hand over units, as ts_enter. */
static int ts_frame(const void *root, u32 *from, u32 *n)
{
    u32 now = GetTickCount();
    int menu = g_st.open && g_st.page && now-g_st.tick < 300;
    if (g_rail_redraw && g_rh_frame.drawer && g_rh_frame.scale > 0) { g_ts.drawer = g_rh_frame.drawer; g_ts.scale = g_rh_frame.scale; }
    if (g_ts.root != root) { if (g_ts.state != TS_ARMED) ts_stop("another battle"); g_ts.root = root; g_ts.since = now; }
    long long t = 0; QueryPerformanceCounter(&t);
    float ms = g_pd_freq && g_ts.frame ? (float)((double)(t-g_ts.frame)*1000/(double)g_pd_freq) : 0;
    g_ts.frame = t;
    if (menu) {
        if (g_ts.state == TS_ARMED || g_ts.state == TS_NEED || g_ts.state == TS_READY) g_ts.since = now; else ts_stop("the menu was opened");
        return 0;
    }
    switch (g_ts.state) {
    case TS_ARMED:
        if (now-g_ts.since < TS_WAIT_MS) return 0;
        if (g_ts.mode != TS_BENCH) { g_ts.state = TS_NEED; g_ts.since = now; return 0; }
        g_ts_found.done = 0; g_ts_found.ask = 1; g_ts.state = TS_FIND; g_ts.since = now;
        return 0;
    case TS_NEED:       /* the deck is looked at once a second; without an answer go on with what there is */
        if (ts_item(TS_LAUNCH) == TS_DONE) g_ts.asked |= ts_orders_shown();
        if (!g_ts.force && (ts_todo() || (g_ts.mode == TS_FULL && !g_dk.known && g_dk_ok && now-g_ts.since < TS_FIND_MS))) return 0;
        g_ts.state = TS_READY; g_ts.since = now;
        return 0;
    case TS_READY:
        if (now-g_ts.since < TS_READY_MS) return 0;
        g_ts_found.done = 0; g_ts_found.ask = 1; g_ts.state = TS_FIND; g_ts.since = now;
        return 0;
    case TS_FIND:
        if (g_ts_found.done || now-g_ts.since >= TS_FIND_MS) ts_begin(now);
        return 0;
    case TS_RUN:
        if (g_ts.at >= 0) {
            const ts_step *s = &g_ts.step[g_ts.at];
            g_ts.frames++; if (ms > g_ts.worst) g_ts.worst = ms;
            if (s->what == TS_SCENE) { if (now-g_ts.since >= TS_WARM_MS) ts_measure(ms); else g_los_load_sum = g_los_load_n = 0; }
            if (now-g_ts.since < s->ms) return 0;
            ts_check(s,now);
            ts_say_step(" done: ",s,1);
        }
        g_ts.since = now; g_ts.frames = 0; g_ts.worst = 0;
        if (++g_ts.at >= g_ts.n) {
            ts_restore();
            g_ts.state = TS_SHOW;
            sbuf b = SBUF(120);
            sb_s(&b,"dui: self-test: finished, steps "); sb_i(&b,g_ts.n); sb_s(&b,", problems "); sb_i(&b,g_ts.problems); sb_s(&b,", not tested "); sb_i(&b,g_ts.skipped);
            sb_log(&b);
            for (u32 i = 0; g_ts.mode == TS_BENCH && i < TS_SCENES; i++) { sbuf w = SBUF(200); sb_s(&w,"dui: benchmark: "); ts_scene_text(&w,i); sb_log(&w); }
            return 0;
        }
        ts_say_step(": ",&g_ts.step[g_ts.at],0);
        g_ts.faults = g_fault_ours; g_ts.plates = g_lr_n[LR_PLATES];
        return ts_enter(&g_ts.step[g_ts.at],from,n);
    case TS_SHOW: if (now-g_ts.since > (g_ts.mode == TS_BENCH ? 4*TS_SHOW_MS : TS_SHOW_MS)) g_ts.state = TS_IDLE; return 0;
    default: return 0;
    }
}

static void ts_line(pdraw *d, const pf_size *f, const char *s, float middle, float *y, u32 rgba)
{
    float w = pl_text_w(f,s)+20*d->s, h = snap(26*d->s), x = snap(middle-w/2);
    pd_rect(d,x,*y,x+w,*y+h,GP_BLOCK_33);
    pd_text(d,f,x+10*d->s,pl_base(f,*y,*y+h),s,rgba);
    *y += h;
}

static void ts_draw(const u8 *root, void *ctx)
{
    if (!ctx || !g_ts.drawer || (g_ts.state != TS_RUN && g_ts.state != TS_SHOW && g_ts.state != TS_NEED && g_ts.state != TS_READY) || !(g_ts.scale > 0 && g_ts.scale <= 16)) return;
    pf_load_once();
    const float *screen = (const float *)(root+0x14);
    pdraw d = {g_ts.drawer,ctx,g_ts.scale,0,0};
    const pf_size *f = pf_pick(14*d.s);
    for (int again = 0; again < 2; again++) {
        float y = snap(90*d.s), middle = (screen[0]+screen[2])/2;
        g_pb_n = 0;
        sbuf b = SBUF(160);
        if (g_ts.state == TS_NEED) {
            ts_line(&d,f,g_ts.mode == TS_FULL ? "BEFORE THE TEST, PLEASE DO THIS:" : "BEFORE THE TEST:",middle,&y,PL_TEXT);
            for (u32 i = 0; i < TS_ITEMS; i++) {
                int how = ts_item(i);
                if (how == TS_LEFT) continue;
                sb_clear(&b); sb_s(&b,how == TS_DONE ? "DONE:  " : "TO DO:  "); ts_item_text(&b,i);
                ts_line(&d,f,b.b,middle,&y,how == TS_DONE ? PL_MUTE : PL_TEXT);
            }
            ts_line(&d,f,"The test starts by itself then. To start without the rest: options, DEV, same button again.",middle,&y,PL_MUTE);
        } else if (g_ts.state == TS_READY) {
            ts_line(&d,f,"THANK YOU, THAT WAS ALL. THE TEST STARTS NOW.",middle,&y,PL_TEXT);
            ts_line(&d,f,"Leave mouse and keyboard alone until it says FINISHED.",middle,&y,PL_TEXT);
        } else if (g_ts.state == TS_RUN) {
            if (g_ts.at < 0 || g_ts.at >= g_ts.n) return;
            sb_s(&b,g_ts.mode == TS_BENCH ? "BENCHMARK " : "SELF-TEST "); sb_i(&b,g_ts.at+1); sb_s(&b,"/"); sb_i(&b,g_ts.n); sb_s(&b,"   "); ts_name(&b,&g_ts.step[g_ts.at]);
            ts_line(&d,f,b.b,middle,&y,PL_TEXT);
            u32 left = 0, gone = GetTickCount()-g_ts.since;
            for (int i = g_ts.at; i < g_ts.n; i++) left += g_ts.step[i].ms;
            sb_clear(&b); sb_clock(&b,(left > gone ? left-gone : 0)/1000); sb_s(&b," LEFT. DO NOTHING UNTIL IT SAYS FINISHED. The options menu stops it.");
            ts_line(&d,f,b.b,middle,&y,PL_MUTE);
        } else if (g_ts.mode == TS_BENCH) {
            ts_line(&d,f,"BENCHMARK FINISHED",middle,&y,PL_TEXT);
            for (u32 i = 0; i < TS_SCENES; i++) { sb_clear(&b); ts_scene_text(&b,i); ts_line(&d,f,b.b,middle,&y,i == TS_OFF_1 || i == TS_OFF_2 ? PL_MUTE : PL_TEXT); }
            ts_line(&d,f,"Also in dui.log. The same everywhere: a frame limit, or the graphics card, decides and not the mod.",middle,&y,PL_MUTE);
        } else {
            if (g_ts.problems) { sb_s(&b,"SELF-TEST FINISHED: PROBLEMS "); sb_i(&b,g_ts.problems); } else sb_s(&b,"SELF-TEST FINISHED: NO PROBLEMS FOUND");
            ts_line(&d,f,b.b,middle,&y,g_ts.problems ? PL_BAD : PL_TEXT);
            for (int i = 0; i < g_ts.problems && i < 3; i++) ts_line(&d,f,g_ts.said[i],middle,&y,PL_BAD);
            if (g_ts.skipped) { sb_clear(&b); sb_s(&b,"NOT TESTED: "); sb_i(&b,g_ts.skipped); ts_line(&d,f,b.b,middle,&y,PL_MUTE); }
            ts_line(&d,f,g_ts.own ? "Details are in dui.log." : "No units of yours were there: line of sight and the unit panel were not tested.",middle,&y,PL_MUTE);
        }
        if (!pd_submit(&d,"self-test")) return;
    }
}

/* After the battle HUD's draw (rail.h); root 0: the HUD is going away. The selection is the game's own code, outside the guard. */
static void ts_hud(void *root, void *ctx)
{
    static u32 from, n;
    static int hand;
    if (!root) { ts_stop("the battle ended"); g_ts.root = 0; g_ts.drawer = 0; return; }
    hand = 0;
    WG_GUARD(WF_SETTINGS) { hand = ts_frame(root,&from,&n); }
    if (hand) {
        static sl_game g;
        static int open;
        open = 0;
        WG_GUARD(WF_SETTINGS) { open = sl_open(&g); }
        if (open) {
            u32 replace = 0;
            sl_ids ids = {n,0,g_ts.unit+from,n};
            SL_SELECT(g.handler,&replace,&ids);
        }
    }
    WG_GUARD(WF_SETTINGS) { ts_draw(root,ctx); }
}

/* A button of the DEV tab: ready to start once the menu is closed, or not after all. One that waits for the player starts
 * without the rest. */
static void ts_arm(int mode)
{
    if (g_ts.state == TS_ARMED && g_ts.mode == mode) { g_ts.state = TS_IDLE; return; }
    if (g_ts.state == TS_NEED && g_ts.mode == mode) { g_ts.force = 1; return; }
    ts_stop("started again");
    if (g_st_battle) { g_ts.state = TS_ARMED; g_ts.mode = mode; g_ts.force = 0; g_ts.asked = 0; g_ts.since = GetTickCount(); }
}
#endif
