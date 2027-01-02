/* Features switched on and off while the game runs, from the options page's ST_HOOKED rows (settings_layout.h).
 *
 * At the start every feature's hooks are installed, whatever dui.ini says: live_begin() sets all their variables, an
 * installer or a fault guard clears that of a feature it cannot run, and live_end() notes what is left and then follows
 * dui.ini. Every hook looks at its variable and hands over to the game while it is 0, so a switch is that variable.
 * A feature that faulted (feature_disable) stays off until the game is started again. UI thread, but for the faults. */
#ifndef WGMOD_LIVE_H
#define WGMOD_LIVE_H

static void ts_hud(void *root, void *ctx); static void ts_find_hook(void);     /* selftest.h */
static u8 g_live_ok[ST_ROWS];       /* this row's hooks are in and have not faulted */
static int g_live_events, g_live_bell;       /* the same for the event log and the bell behind it */

static void live_apply(void)
{
    for (u32 i = 0; i < ST_ROWS; i++) {
        const st_row *r = &g_st_rows[i];
        if (r->when == ST_HOOKED && r->kind == ST_TOGGLE) *r->value = g_st_want[i] && g_live_ok[i];
    }
    /* The event log is drawn by the rail; without it the game's notifications are back. */
    int events = g_live_events && g_events_enabled && g_rail_redraw;
    if (events != g_events_active) {
        g_events_active = 0;
        events_reset();             /* nothing half told from before the break */
        g_events_active = events;
    }
    int bell = events && g_live_bell && g_watch_bell, eyes = events && g_ct_ok && g_watch_eyes && g_los_overlay;
    if (!bell) uw_clear_set(UW_BELL);
    if (!eyes) uw_clear_set(UW_EYES);
    g_uw[UW_BELL].ready = bell; g_uw[UW_EYES].ready = eyes;
    if (!g_rail_redraw || !g_los_overlay || !g_rail_ruler) g_rule_on = 0;
    if (!g_rail_redraw || !g_los_overlay || !g_rail_draw) sk_off();
    g_zone_names = (int)g_st_objectives-1;
    pf_choose(g_st_font ? g_st_font_file : "");
}

/* After dui.ini is read and remembered (st_remember), before the fault marker and the installers. */
static void live_begin(void)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].when == ST_HOOKED && g_st_rows[i].kind == ST_TOGGLE) *g_st_rows[i].value = 1;
}

static void live_end(void)
{
    sbuf b = SBUF(600);
    sb_s(&b,"dui: installed and off as in dui.ini:");
    u32 off = 0;
    for (u32 i = 0; i < ST_ROWS; i++) {
        const st_row *r = &g_st_rows[i];
        g_live_ok[i] = r->when == ST_HOOKED && r->kind == ST_TOGGLE && *r->value;
        if (g_live_ok[i] && !g_st_want[i]) { sb_s(&b,off++ ? ", [" : " ["); sb_s(&b,r->section); sb_s(&b,"] "); sb_s(&b,r->key); }
    }
    g_live_events = g_events_active; g_live_bell = g_uw[UW_BELL].ready;
    if (off) sb_log(&b);
    g_rh_also = ts_hud; g_od_round_also = ts_find_hook;
    live_apply();
}

/* A fault guard has just switched features off (feature_disable): they stay so. May run in the fault handler. */
static void live_faulted(void)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (g_live_ok[i] && g_st_want[i] && !*g_st_rows[i].value) g_live_ok[i] = 0;
}

#endif
