/* ------------------------------------------------------------------------------------------------ */
/* Selected-unit panel redesign: the vanilla buttons, moved onto the new panel                       */
/*
 * The redraw skips the vanilla children's Draw, but their buttons still take clicks at their old places. Instead
 * of reimplementing what they do, every frame after Update this moves them onto the cells the new panel drew, so
 * the game's own hit test and click handlers keep doing the work (the weapon toggle's network action and its
 * instant icon, the unit info window):
 *   UnitInfoButton (the name strip)              -> the identity cell (unit name)
 *   ToggableWeaponButton [W+0xD0] of each WeaponInfoComponent W = [P+0x124][k] -> the column of W's weapons
 *   TransportableButton of unit i [[P+0x110] + 4 * (3 - i)] -> the passenger line of its chip
 *   supply vehicles: the toggles of the first three WeaponInfoComponents (ammo, fuel, repair; see
 *   pm_supply_toggles) -> the supply toggle cells
 *
 * Weapon toggles are matched by weapon, not by position: Update (0x11E10C3..0x11E125B) groups the first unit's
 * weapons by salvo stock index (UI weapon +0x1C, < 0 skipped) and hands the k-th non-empty group's (turret, weapon)
 * pairs to component k (0x11DEA30; pairs at W+0xF4, count W+0xF8), while our columns are the weapon's column index
 * (+0x20). The two orders usually agree but needn't, so each component goes to the column of its own weapons
 * (pm_model.wcol), one by one.
 *
 * Input: moving them in Draw is not enough. A GenericList invalidates itself whenever a child's size changes
 * (vt[14] 0x10D4730 -> 0x10C11A0), and the input pass (0x10C5290 for P and the containers, 0x1169D00 for buttons)
 * lays out anything dirty right before hit testing, which puts the buttons back at vanilla's places. Every other
 * vanilla child (unit cells, the WeaponInfoComponents' own hover rectangles +0x110 / +0x120, 0x11E4AD0) also kept
 * taking input where nothing is drawn any more. So P's input (vtable slot 3, 0x10C5290) is replaced: while the new
 * panel is drawn it hands the event only to the buttons placed on the last frame, putting each back on its cell
 * right before (after the layout that would have moved it), the way 0x10C5290 hands an event to one child; the
 * new panel's frame then takes the event so it doesn't fall through to the map.
 * WeaponInfoComponent::Draw (0x11E43D2..0x11E4456) also enables the toggle for the owning player and applies its
 * enemy lock. Since that Draw is skipped, these state updates must run explicitly, including after changing
 * selection from an enemy to an own unit. Relocating a disabled button alone cannot restore clicks.
 *
 * Widget tree: a container's children are an intrusive list, sentinel node at W+0x54, first node [W+0x5C], next
 * [node+8], child = node - 8 (DrawChildren 0x10C4B90, which draws a child when +0x26 bit 0 is set and +0x27 bit 0
 * is clear; input walks the other way and wants +0x26 bit 1). Containers have vt[10] = 0x10C4DC0, leaf widgets
 * 0x10C4DF0. A widget's screen rectangle is W+0x14; buttons (base layout 0x116A020) copy it to their hit rectangle
 * at W+0x98 (= the clickable at +0x74, rect +0x24, tested by 0x10C1200), which is what this writes too.
 * Classes by vtable: TUIWargame2InGameHUDSelectedCompanyInfoPanel... UnitInfoButton 0x1A00EE8 (0x1A00EE0 is its
 * secondary vtable, never at +0), WeaponInfoComponent 0x1A011B4 (its click listener 0x11DCF00 sends the weapon
 * toggle), ToggableWeaponButton 0x1A01998 (+0xF8 checked), TransportableButton 0x1A0107C (+0x104 has a passenger).
 *
 * With [panel] dump=1 the tree is logged whenever its shape or the selection changes.
 */

#define WB_VT_KIDS      0x010C4DC0
#define WB_VT_INFO      0x01A00EE8
#define WB_VT_WEAPON    0x01A011B4
#define WB_VT_TOGGLE    0x01A01998
#define WB_VT_TRANSPORT 0x01A0107C
#define WB_RECT         0x14
#define WB_HIT          0x98
#define WB_MAX          256
#define WB_DEPTH        10
#define WB_SPOTS        12
typedef void(THISCALL *fn_wb_input)(void *w, void *in, u8 *event);
#ifndef WB_TEST
#define WbLayout        ((fn_void)0x010C4250) /* Layout(w): parent first if dirty, own rect, children; sets +0x26 bit 3 */
#define WbAfterInput    ((fn_void)0x010C4300) /* after a child's input: visibility change bookkeeping */
#define WbFlushDeferred ((fn_void)0x010C0B00) /* end of a container's input: deferred child list changes */
#define WbChildrenInput ((fn_wb_input)0x010C5290)
#define WbEnable        ((fn_void_int)0x01169360)
#define WbEnemyLock     ((fn_void_int)0x011F6F40)
#endif

static void patch_u32(u32 at, u32 value);

/* The buttons placed on the last drawn frame, for the input hook. */
typedef struct { u8 *w; u32 vt; float r[4]; } wb_spot;
static wb_spot g_wb_spot[WB_SPOTS];
static u32 g_wb_nspot, g_wb_tick;
static u8 *g_wb_panel;

static int wb_orders_blocked(void)
{
    const u8 *game = *(const u8 *const *)0x0201AC70;
    return !readable(game, 0x5C) || *(const u32 *)(game + 0x58) != 0;
}

typedef struct { u8 *w; u8 *parent; u32 vt, depth; int shown; } wb_node;
static wb_node g_wb[WB_MAX];
static u32 g_wb_n;

/* The state-setting part of the skipped component Draw. Leave its revision flag alone: other native readers
 * still own it. Return whether this toggle can act, for hover highlights. */
static int wb_refresh_toggle(u8 *W, u8 *b, int blocked)
{
    if (!readable(W, 0x108) || !W[0xFE] || !readable(b, WB_HIT + 0x10) ||
        *(const u32 *)b != WB_VT_TOGGLE) return 0;
    int enabled = W[0x104] && !blocked;
    WbEnable(b, enabled);
    WbEnemyLock(b, !W[0x105]);
    return enabled;
}

static int wb_container(const u8 *w)
{
    const u32 *vt = *(const u32 *const *)w;
    return vt_ptr(vt) && readable(vt + 10, 4) && vt[10] == WB_VT_KIDS;
}

static void wb_walk(u8 *w, u8 *parent, u32 depth, int shown)
{
    if (g_wb_n >= WB_MAX || !readable(w, 0x60)) return;
    u32 vt = *(const u32 *)w;
    if (!vt_ptr((const void *)(__SIZE_TYPE__)vt)) return;
    wb_node *n = &g_wb[g_wb_n++];
    n->w = w; n->parent = parent; n->vt = vt; n->depth = depth; n->shown = shown;
    if (depth >= WB_DEPTH || !wb_container(w)) return;
    u8 *end = w + 0x54, *node = *(u8 **)(w + 0x5C);
    for (u32 k = 0; node != end && k < 64 && readable(node, 0xC); k++) {
        u8 *c = node - 8;
        int vis = readable(c, 0x28) && (c[0x26] & 1) && !(c[0x27] & 1);
        wb_walk(c, w, depth + 1, shown && vis);
        node = *(u8 **)(node + 8);
    }
}

static void wb_put(u8 *w, const float *r)
{
    if (!readable(w, WB_HIT + 0x10)) return;
    memcpy(w + WB_RECT, r, 16);
    memcpy(w + WB_HIT, r, 16);
}

static u32 g_wb_sig;
static void wb_dump(const u8 *panel)
{
    u32 sig = 2166136261u;
    for (u32 i = 0; i < g_wb_n; i++) sig = (sig ^ (g_wb[i].vt + g_wb[i].depth * 7 + (u32)g_wb[i].shown)) * 16777619u;
    sig ^= *(const u32 *)(panel + PM_SEL_COUNT) * 31 + (u32)g_pm.id[0];
    if (sig == g_wb_sig || !dump_budget()) return;
    g_wb_sig = sig;
    for (u32 i = 0; i < g_wb_n; i++) {
        const wb_node *n = &g_wb[i];
        const float *r = (const float *)(n->w + WB_RECT);
        sbuf b = {{0}, 0};
        sb_s(&b, "wgmod: panel widget ");
        for (u32 d = 0; d < n->depth; d++) sb_s(&b, "  ");
        sb_s(&b, n->vt == WB_VT_INFO ? "info" : n->vt == WB_VT_WEAPON ? "weapon" : n->vt == WB_VT_TOGGLE ? "toggle"
                 : n->vt == WB_VT_TRANSPORT ? "transport" : "vt");
        sb_s(&b, " "); sb_val(&b, n->vt);
        sb_s(&b, n->shown ? " shown " : " hidden ");
        sb_f2(&b, r[0]); sb_s(&b, ","); sb_f2(&b, r[1]); sb_s(&b, " "); sb_f2(&b, r[2] - r[0]); sb_s(&b, "x");
        sb_f2(&b, r[3] - r[1]);
        if (n->vt == WB_VT_TOGGLE) { sb_s(&b, " checked "); sb_i(&b, n->w[0xF8]); }
        if (n->vt == WB_VT_TRANSPORT) { sb_s(&b, " passenger "); sb_i(&b, n->w[0x104]); }
        sb_s(&b, "\n");
        log_s(b.b);
    }
}

static int wb_shown(const u8 *w)
{
    for (u32 i = 0; i < g_wb_n; i++) if (g_wb[i].w == w) return g_wb[i].shown;
    return 0;
}

static void wb_place(u8 *w, const float *r)
{
    if (!readable(w, WB_HIT + 0x10)) return;
    wb_put(w, r);
    if (g_wb_nspot >= WB_SPOTS) return;
    wb_spot *s = &g_wb_spot[g_wb_nspot++];
    s->w = w; s->vt = *(const u32 *)w;
    memcpy(s->r, r, 16);
}

/* Called after the new panel is drawn (g_pl_hits holds where its cells are). Records in g_pl_click which cells
 * really got a button, for the next frame's hover highlight, and in g_wb_spot where each button went. */
static void wb_relocate(u8 *panel)
{
    memset(&g_pl_click, 0, sizeof g_pl_click);
    g_wb_nspot = 0;
    g_wb_panel = panel;
    u8 **wc = *(u8 ***)(panel + PM_WCOMPS);
    u32 nw = *(const u32 *)(panel + PM_NWCOMPS);
    if (nw > 64 || !readable(wc, 4 * nw)) nw = 0;
    /* 0xE69DC0, used by native Draw, returns game+0x58 != 0 (orders blocked). */
    int blocked = wb_orders_blocked();
    for (u32 k = 0; k < nw; k++) {
        u8 *W = wc[k];
        if (readable(W, 0x108) && *(const u32 *)W == WB_VT_WEAPON)
            wb_refresh_toggle(W, *(u8 **)(W + 0xD0), blocked);
    }
    g_wb_n = 0;
    wb_walk(panel, 0, 0, 1);
    if (g_panel_dump) wb_dump(panel);
    if (!g_pl_hits.shown) return;
    g_wb_tick = GetTickCount();

    /* Lay out whatever is dirty first, parents before children, as the skipped DrawChildren would have: a button
     * still dirty when the mouse arrives lays itself out again from its vanilla parent (0x1169D00 -> 0x10C4250),
     * which would undo the move below. */
    for (u32 i = 0; i < g_wb_n; i++)
        if (g_wb[i].shown && !(g_wb[i].w[0x26] & 8)) WbLayout(g_wb[i].w);

    for (u32 i = 0; i < g_wb_n; i++)
        if (g_wb[i].vt == WB_VT_INFO && g_wb[i].shown) { wb_place(g_wb[i].w, g_pl_hits.name); g_pl_click.name = 1; break; }

    if (g_pl_hits.sup_shown) {
        for (u32 k = 0; k < 3 && k < nw; k++) {
            u8 *b = readable(wc[k], 0xD4) ? *(u8 **)(wc[k] + 0xD0) : 0;
            if (!readable(b, WB_HIT + 0x10) || *(const u32 *)b != WB_VT_TOGGLE || !wb_shown(b)) continue;
            wb_place(b, g_pl_hits.sup[k]);
            g_pl_click.sup[k] = !blocked;
        }
        return;
    }

    /* weapon toggles: each component to the column of its weapons */
    int placed[PM_COLS] = {0};
    for (u32 k = 0; k < nw; k++) {
        u8 *W = wc[k];
        if (!readable(W, 0x108) || *(const u32 *)W != WB_VT_WEAPON || W[0xE8]) continue;
        const u32 *pr = *(const u32 *const *)(W + 0xF4);
        u32 np = *(const u32 *)(W + 0xF8);
        if (!np || np > 64 || !readable(pr, 8 * np)) continue;
        int col = -1;
        for (u32 i = 0; i < np && col < 0; i++)
            if (pr[2 * i] < 16 && pr[2 * i + 1] < 16 && g_pm.wcol[pr[2 * i]][pr[2 * i + 1]])
                col = g_pm.wcol[pr[2 * i]][pr[2 * i + 1]] - 1;
        if (col < 0 || placed[col] || !g_pl_hits.col_shown[col]) continue;
        u8 *b = *(u8 **)(W + 0xD0);
        if (!readable(b, WB_HIT + 0x10) || *(const u32 *)b != WB_VT_TOGGLE || !wb_shown(b)) continue;
        wb_place(b, g_pl_hits.col[col]);
        placed[col] = 1;
        g_pl_click.col[col] = W[0xFE] && W[0x104] && !blocked;   /* the click listener's checks: ready, own unit */
    }

    /* transport buttons, one per selected unit */
    u8 **tb = *(u8 ***)(panel + 0x110);
    if (readable(tb, 16))
        for (u32 i = 0; i < 4; i++) {
            u8 *b = tb[3 - i];
            if (readable(b, 0x108) && *(const u32 *)b == WB_VT_TRANSPORT && b[0x104] && g_pl_hits.cargo_shown[i] &&
                wb_shown(b)) {
                wb_place(b, g_pl_hits.cargo[i]);
                g_pl_click.cargo[i] = 1;
            }
        }
}

/* Hands the event to one placed button the way 0x10C5290 hands it to a child, after putting it back on its cell. */
static void wb_input(const wb_spot *s, void *in, u8 *event)
{
    u8 *w = s->w;
    if (!readable(w, WB_HIT + 0x10) || *(const u32 *)w != s->vt) return;
    if (!(w[0x26] & 2) || (w[0x27] & 1)) return;
    w[0x26] = (u8)((w[0x26] & 0x7F) | (event[0x2C] ? 0 : 0x80));
    if (!(w[0x26] & 8)) WbLayout(w);
    wb_put(w, s->r);
    w[0x26] |= 0x40;
    ((fn_wb_input)(*(void ***)w)[3])(w, in, event);
    w[0x26] &= (u8)~0x40;
    WbAfterInput(w);
}

static void THISCALL hk_panel_input(void *panel, void *in, u8 *event)
{
    u8 *p = panel;
    if (p != g_wb_panel || !g_pl_hits.shown || !p[P_SHOWN] || GetTickCount() - g_wb_tick > 250 ||
        !readable(event, 0x40)) {
        WbChildrenInput(panel, in, event);
        return;
    }
    if (!(p[0x26] & 8)) WbLayout(p);
    p[0x50] |= 1;
    for (u32 i = 0; i < g_wb_nspot; i++) wb_input(&g_wb_spot[i], in, event);
    p[0x50] &= (u8)~1;
    WbFlushDeferred(p);
    float x = *(const float *)(event + 0x20), y = *(const float *)(event + 0x24);
    if (!event[0x2C] && !event[0x33] && !*(const u32 *)(event + 0x34) && pl_in(g_pl_hits.frame, x, y)) {
        event[0x33] = 1;
        *(u32 *)(event + 0x34) = 0;
    }
}

static void install_panel_input(void)
{
    static const u8 c_children[10] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0xB0, 0x95, 0x80, 0x01}; /* 0x10C5290 */
    static const u8 c_after[9] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x81, 0xEC, 0x9C};          /* 0x10C4300 */
    static const u8 c_flush[10] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x18, 0x68, 0x8B, 0x01};    /* 0x10C0B00 */
    static const u8 c_button[9] = {0x53, 0x8B, 0xD9, 0xF6, 0x43, 0x26, 0x08, 0x75, 0x05};          /* 0x1169D00 */
    static const u8 c_blocked[8] = {0x83, 0x79, 0x58, 0x00, 0x0F, 0x95, 0xC0, 0xC3};            /* 0xE69DC0 */
    static const u8 c_lock[10] = {0x8A, 0x44, 0x24, 0x04, 0x88, 0x81, 0xA8, 0x03, 0x00, 0x00}; /* 0x11F6F40 */
    if (*(const u32 *)(PANEL_VTABLE + 12) != 0x010C5290 || !bytes_match(0x10C5290, c_children, 10) ||
        !bytes_match(0x10C4300, c_after, 9) || !bytes_match(0x10C0B00, c_flush, 10) ||
        !bytes_match(0x1169D00, c_button, 9) || *(const u32 *)(WB_VT_TOGGLE + 12) != 0x01169D00 ||
        *(const u32 *)(WB_VT_INFO + 12) != 0x01169D00 || *(const u32 *)(WB_VT_TRANSPORT + 12) != 0x01169D00 ||
        *(const u32 *)(WB_VT_TOGGLE + 0x40) != 0x01169360 || !bytes_match(0xE69DC0, c_blocked, 8) ||
        !bytes_match(0x11F6F40, c_lock, 10)) {
        log_s("wgmod: panel clicks disabled (expected WarGame3.exe build 131544)\n");
        return;
    }
    patch_u32(PANEL_VTABLE + 12, (u32)hk_panel_input);
    log_s("wgmod: panel clicks go to the new panel's buttons\n");
}
