/* The self-test: goes through the mod's features by itself during a battle against bots or a replay, and says on the screen
 * and in dui.log what did not work. Started by the button in the options page's title bar (settings.h), once that is closed.
 *
 * It does what a player could do: selects own units, opens the line of sight tool, switches every switch off and on, plays
 * the alerts' sounds. No orders are given, nothing is written to dui.ini, and every setting is put back at the end, also
 * when the menu is opened or the battle ends in the middle. Each step is in dui.log before it is done, so that after a
 * crash the last line names it. UI thread, at the end of the battle HUD's draw; finding the units is the sim thread's. */
#ifndef WGMOD_SELFTEST_H
#define WGMOD_SELFTEST_H

#define TS_UNITS     8       /* selected together; the first TS_ALONE also one by one */
#define TS_ALONE     4
#define TS_STEPS     (2*(int)ST_ROWS+40)
#define TS_WAIT_MS   1000    /* after the menu closes */
#define TS_FIND_MS   3000
#define TS_SHOW_MS   15000   /* the result stays this long */
enum { TS_ALL, TS_UNIT, TS_MESH, TS_LAYER, TS_GROUP, TS_MOUSE, TS_RULE, TS_TABS, TS_OFF, TS_BACK, TS_SOUND, TS_LAST };
enum { TS_IDLE, TS_ARMED, TS_FIND, TS_RUN, TS_SHOW };

typedef struct { u8 what; u8 arg; unsigned short ms; } ts_step;
static struct {
    int state, at, n, problems, own, rest;
    u32 since, faults, plates, had;       /* had: a bit per thing seen working before the switches: 1 rail, 2 panel, 4 tabs, 8 labels */
    long long frame; float worst; u32 frames;
    u32 kept[ST_ROWS], controls;
    u32 unit[TS_UNITS], units;
    void *drawer; float scale; const void *root;
    ts_step step[TS_STEPS];
    char said[3][64];
} g_ts;

/* ---- the sim's thread: a few own units, of different kinds of movement where there are any ---- */

static struct { volatile int ask, done; u32 n, id[64]; u8 flies[64]; } g_ts_found;
static void ts_find(void)
{
    module_span spans[2];
    u32 n = 0;
    if (g_od_round.player && module_spans(module_collection(0,0xC8),spans))
        for (u32 s = 0; s < 2; s++) for (u32 k = 0; n < 64 && k < spans[s].n && k < 65536; k++) {
            const u8 *se = module_slot(&spans[s],k);
            if (!mapped_ptr(se,0x1C) || *(const u32 *)se != OD_VT_STATE_ENGINE) continue;
            u32 sim = *(const u32 *)(se+8), shown = id_shown_by(se);
            if (shown == ~0u || od_owner(sim) != g_od_round.player || !(los_ground_optical_strength(sim) > 0)) continue;
            int flies = sim_module(0,0xA8,sim,SL_HELI_VT) != 0;     /* planes, trucks and FOBs have no line of sight to show */
            if (!flies && !sim_module(0,0xA8,sim,OD_VT_LAND_HANDLER)) continue;
            g_ts_found.id[n] = shown; g_ts_found.flies[n++] = (u8)flies;
        }
    g_ts_found.n = n;
    __sync_synchronize();
    g_ts_found.done = 1;
}

static void ts_find_hook(void) { if (g_ts_found.ask && !g_ts_found.done) { WG_GUARD(WF_SETTINGS) { ts_find(); } } }

/* ---- the plan ---- */

static void ts_add(u32 what, u32 arg, u32 ms)
{ if (g_ts.n < TS_STEPS) { ts_step s = {(u8)what,(u8)arg,(unsigned short)ms}; g_ts.step[g_ts.n++] = s; } }

static void ts_plan(void)
{
    g_ts.n = 0;
    if (g_ts.units) {
        ts_add(TS_ALL,0,1500);
        for (u32 i = 0; i < g_ts.units && i < TS_ALONE; i++) { ts_add(TS_UNIT,i,800); ts_add(TS_MESH,i,2200); }
        for (u32 i = 0; i < 4; i++) ts_add(TS_LAYER,i,900);
        ts_add(TS_ALL,0,800); ts_add(TS_GROUP,0,2000); ts_add(TS_MOUSE,0,3000);
        ts_add(TS_UNIT,0,1000); ts_add(TS_MESH,0,1500);
    }
    ts_add(TS_RULE,0,1000); ts_add(TS_TABS,0,1000);
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].kind == ST_TOGGLE) {
        u32 ms = g_st_rows[i].when == ST_HOOKED ? 1100 : 500;
        ts_add(TS_OFF,i,ms); ts_add(TS_BACK,i,ms);
    }
    ts_add(TS_SOUND,EQ_ENEMY_AIRCRAFT,1200); ts_add(TS_SOUND,EQ_UNDER_ATTACK,1200); ts_add(TS_SOUND,EQ_CONTACT,1200);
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
    case TS_MOUSE: sb_s(b,"LINE OF SIGHT AT THE MOUSE: MOVE IT"); break;
    case TS_RULE: sb_s(b,"RULER"); break;
    case TS_TABS: sb_s(b,"GROUPS TAB"); break;
    case TS_SOUND: sb_s(b,"SOUND: "); sb_s(b,eq_labels[s->arg]); break;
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
    const los_overlay_header *h = &g_los_overlay_published.header;
    return h->active && h->mesh && h->shooter_id == g_los_authorized_id && now-h->tick < 1000;
}
static int ts_running(u32 i)
{ const st_row *r = &g_st_rows[i]; return r->when == ST_HOOKED ? *r->value != 0 : *st_value(i) != 0; }

static void ts_set(u32 row, u32 v) { *st_value(row) = v; live_apply(); }

/* Everything as it was. */
static void ts_restore(void)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].kind == ST_TOGGLE) *st_value(i) = g_ts.kept[i];
    g_rule_on = 0;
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
    case TS_SOUND: g_events_sound_warned &= ~EQ_BIT(s->arg); st_hear(s->arg); break;
    }
    return 0;
}

/* What can be told after it. */
static void ts_check(const ts_step *s, u32 now)
{
    if (g_fault_ours != g_ts.faults) ts_problem(s,"a fault in the mod (see above)");
    int rail = g_rh_visible != 0, panel = g_pl_hits.shown != 0, tabs = now-g_sl_tick < 500, labels = g_lr_n[LR_PLATES] != g_ts.plates;
    switch (s->what) {
    case TS_ALL: if (g_selection && !tabs) ts_problem(s,"the unit tabs do not show"); break;
    case TS_UNIT: if (g_panel_redraw && !panel) ts_problem(s,"the unit panel does not show"); break;
    case TS_MESH: case TS_GROUP: case TS_MOUSE:
        if (g_los_overlay && !ts_los_shown(now)) ts_problem(s,"no picture of what is seen");
        if (g_los_fast && g_fan_rest.ms && !g_ts.rest) ts_problem(s,"the fast way disagrees with the game and rests");
        g_ts.rest = g_fan_rest.ms != 0;
        break;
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
    /* helicopters first, then the rest, so that both are among those looked at alone */
    for (int flies = 1; flies >= 0; flies--) {
        u32 most = flies ? 1 : TS_UNITS;
        for (u32 i = 0; g_ts_found.done && i < g_ts_found.n && g_ts.units < most; i++)
            if (g_ts_found.flies[i] == flies && sl_open(&g) && sl_selectable(&g,sl_own(&g,g_ts_found.id[i]))) g_ts.unit[g_ts.units++] = g_ts_found.id[i];
    }
    g_ts_found.ask = 0;
    g_ts.controls = los_controls_raw();
    for (u32 i = 0; i < ST_ROWS; i++) g_ts.kept[i] = *st_value(i);
    g_ts.at = -1; g_ts.problems = 0; g_ts.had = 0; g_ts.rest = g_fan_rest.ms != 0; g_ts.own = g_ts.units != 0;
    ts_plan();
    sbuf b = SBUF(160);
    sb_s(&b,"dui: self-test: starts, own units "); sb_u(&b,g_ts.units); sb_s(&b,", steps "); sb_i(&b,g_ts.n);
    if (!g_ts.units) sb_s(&b,"; without units the line of sight and the unit panel are left out");
    sb_log(&b);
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
        if (g_ts.state == TS_ARMED) g_ts.since = now; else ts_stop("the menu was opened");
        return 0;
    }
    switch (g_ts.state) {
    case TS_ARMED:
        if (now-g_ts.since < TS_WAIT_MS) return 0;
        g_ts_found.done = 0; g_ts_found.ask = 1; g_ts.state = TS_FIND; g_ts.since = now;
        return 0;
    case TS_FIND:
        if (g_ts_found.done || now-g_ts.since >= TS_FIND_MS) ts_begin(now);
        return 0;
    case TS_RUN:
        if (g_ts.at >= 0) {
            const ts_step *s = &g_ts.step[g_ts.at];
            g_ts.frames++; if (ms > g_ts.worst) g_ts.worst = ms;
            if (now-g_ts.since < s->ms) return 0;
            ts_check(s,now);
            ts_say_step(" done: ",s,1);
        }
        g_ts.since = now; g_ts.frames = 0; g_ts.worst = 0;
        if (++g_ts.at >= g_ts.n) {
            ts_restore();
            g_ts.state = TS_SHOW;
            sbuf b = SBUF(120);
            sb_s(&b,"dui: self-test: finished, steps "); sb_i(&b,g_ts.n); sb_s(&b,", problems "); sb_i(&b,g_ts.problems);
            sb_log(&b);
            return 0;
        }
        ts_say_step(": ",&g_ts.step[g_ts.at],0);
        g_ts.faults = g_fault_ours; g_ts.plates = g_lr_n[LR_PLATES];
        return ts_enter(&g_ts.step[g_ts.at],from,n);
    case TS_SHOW: if (now-g_ts.since > TS_SHOW_MS) g_ts.state = TS_IDLE; return 0;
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
    if (!ctx || !g_ts.drawer || (g_ts.state != TS_RUN && g_ts.state != TS_SHOW) || !(g_ts.scale > 0 && g_ts.scale <= 16)) return;
    pf_load_once();
    const float *screen = (const float *)(root+0x14);
    pdraw d = {g_ts.drawer,ctx,g_ts.scale,0,0};
    const pf_size *f = pf_pick(14*d.s);
    for (int again = 0; again < 2; again++) {
        float y = snap(90*d.s), middle = (screen[0]+screen[2])/2;
        g_pb_n = 0;
        sbuf b = SBUF(160);
        if (g_ts.state == TS_RUN) {
            if (g_ts.at < 0 || g_ts.at >= g_ts.n) return;
            sb_s(&b,"SELF-TEST "); sb_i(&b,g_ts.at+1); sb_s(&b,"/"); sb_i(&b,g_ts.n); sb_s(&b,"   "); ts_name(&b,&g_ts.step[g_ts.at]);
            ts_line(&d,f,b.b,middle,&y,PL_TEXT);
            ts_line(&d,f,"Hands off the keyboard. Escape and the options page stop it.",middle,&y,PL_MUTE);
        } else {
            if (g_ts.problems) { sb_s(&b,"SELF-TEST FINISHED: PROBLEMS "); sb_i(&b,g_ts.problems); } else sb_s(&b,"SELF-TEST FINISHED: NO PROBLEMS FOUND");
            ts_line(&d,f,b.b,middle,&y,g_ts.problems ? PL_BAD : PL_TEXT);
            for (int i = 0; i < g_ts.problems && i < 3; i++) ts_line(&d,f,g_ts.said[i],middle,&y,PL_BAD);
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

/* The button: ready to start once the menu is closed, or not after all. */
static void ts_arm(void)
{
    if (g_ts.state == TS_ARMED) { g_ts.state = TS_IDLE; return; }
    ts_stop("started again");
    if (g_st_battle) { g_ts.state = TS_ARMED; g_ts.since = GetTickCount(); }
}
#endif
