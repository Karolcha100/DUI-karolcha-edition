/* The name of a status tile once the mouse has rested on it ([labels] tile_name_ms): what the symbols beside a unit's label
 * and on the selection panel's cards mean. Whoever draws a tile offers its rectangle on the screen (tn_tile), the rail
 * draws the box last, over everything else. UI thread only. Requires panel_layout.h (g_ui_mouse). */
#ifndef WGMOD_TILE_NAMES_H
#define WGMOD_TILE_NAMES_H

#define TN_FRESH_MS 100      /* a tile not offered for this long is gone, or the mouse has left it */
static int g_ui_mouse_field;   /* the mouse is over the battlefield, not over the HUD (rail.h) */
static struct { u32 key, since, seen; const char *text; } g_tn;

/* A tile was drawn at r. key: which one, whatever its state; hud: it is on the HUD, not on the battlefield. */
static void tn_tile(u32 key, const char *text, const float *r, int hud)
{
    if (!g_label_tile_name_ms || !text || !(hud ? g_ui_mouse_ok : g_ui_mouse_field)) return;
    if (!(g_ui_mouse[0] >= r[0] && g_ui_mouse[0] < r[2] && g_ui_mouse[1] >= r[1] && g_ui_mouse[1] < r[3])) return;
    u32 now = GetTickCount();
    int live = g_tn.key && now-g_tn.seen <= TN_FRESH_MS;
    if (live && g_tn.key != key) return;   /* tiles on top of each other: the first keeps it while it lasts */
    if (!live) { g_tn.key = key; g_tn.since = now; }
    g_tn.seen = now; g_tn.text = text;
}

/* What to show now, or 0. */
static const char *tn_due(void)
{
    u32 now = GetTickCount();
    return g_label_tile_name_ms && g_tn.key && now-g_tn.seen <= TN_FRESH_MS && now-g_tn.since >= g_label_tile_name_ms ? g_tn.text : 0;
}

/* The box above and right of the mouse, inside a screen w wide. s: the HUD's scale. */
static void tn_draw(pdraw *d, const char *text, float s, float w)
{
    const pf_size *f = pf_pick(12*s);
    float t = snap(s) < 1 ? 1 : snap(s), wide = snap(pl_text_w(f,text)+16*s), high = snap(22*s);
    float x = snap(g_ui_mouse[0]+12*s), y = snap(g_ui_mouse[1]-high-6*s);
    if (x+wide > w) x = snap(w-wide);
    if (x < 0) x = 0;
    if (y < 0) y = snap(g_ui_mouse[1]+22*s);
    pd_rect(d,x,y,x+wide,y+high,GP_BLOCK_10);
    pd_frame(d,x,y,x+wide,y+high,t,PL_EDGE);
    pd_text(d,f,x+8*s,pl_base(f,y,y+high),text,PL_TEXT);
}

/* The label tiles by lr_glyphs' numbers, low or being refilled. */
static const char *tn_supply_name(u32 index, int refill)
{
    static const char *const low[8] = {"LOW FUEL","DAMAGED, NEEDS REPAIR","PANICKED","LOW MACHINE GUN AMMO","LOW MISSILES",
                                       "LOW SHELLS","LOW SUPPLIES","CARRIES TROOPS"};
    static const char *const more[8] = {"REFUELING","BEING REPAIRED","PANICKED","REARMING MACHINE GUNS","REARMING MISSILES",
                                        "REARMING SHELLS","TAKING ON SUPPLIES","CARRIES TROOPS"};
    return index < 8 ? (refill ? more : low)[index] : 0;
}
static const char *tn_lock_name(float p) { return p >= 1 ? "LOCKED ON TARGET" : "AIMING"; }
#endif
