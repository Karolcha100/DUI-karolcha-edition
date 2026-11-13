/* ------------------------------------------------------------------------------------------------ */
/* Selected-unit panel redesign: the vanilla buttons, moved onto the new panel                       */
/*
 * The redraw skips the vanilla children's Draw, but their buttons still take clicks at their old places. Instead
 * of reimplementing what they do, every frame after Update this moves them onto the cells the new panel drew, so
 * the game's own hit test and click handlers keep doing the work (the weapon toggle's network action and its
 * instant icon, the unit info window):
 *   UnitInfoButton (the looking glass)          -> the identity cell (unit name)
 *   ToggableWeaponButton, one per weapon slot    -> the weapon columns, left to right, when the counts match
 *   TransportableButton of unit i [[P+0x110] + 4 * (3 - i)] -> the passenger's cell in the cargo row
 * When the toggle count doesn't match the weapon columns (supply vehicles show three pseudo-weapons for repair,
 * refuel and rearm), the toggles stay where vanilla put them.
 *
 * Widget tree: a container's children are an intrusive list, sentinel node at W+0x54, first node [W+0x5C], next
 * [node+8], child = node - 8 (DrawChildren 0x10C4B90, which draws a child when +0x26 bit 0 is set and +0x27 bit 0
 * is clear). Containers have vt[10] = 0x10C4DC0, leaf widgets 0x10C4DF0. A widget's screen rectangle is W+0x14;
 * buttons (base layout 0x116A020) copy it to their hit rectangle at W+0x98, which is what this writes too.
 * Classes by vtable: TUIWargame2InGameHUDSelectedCompanyInfoPanel... UnitInfoButton 0x1A00EE0,
 * WeaponInfoComponent 0x1A011B4 (its click listener 0x11DCF00 sends the weapon toggle), ToggableWeaponButton
 * 0x1A01998 (+0xF8 checked), TransportableButton 0x1A0107C (+0x104 has a passenger).
 *
 * With [panel] dump=1 the tree is logged whenever its shape or the selection changes.
 */

#define WB_VT_KIDS      0x010C4DC0
#define WB_VT_INFO      0x01A00EE0
#define WB_VT_WEAPON    0x01A011B4
#define WB_VT_TOGGLE    0x01A01998
#define WB_VT_TRANSPORT 0x01A0107C
#define WB_RECT         0x14
#define WB_HIT          0x98
#define WB_MAX          96

typedef struct { u8 *w; u8 *parent; u32 vt, depth; int shown; } wb_node;
static wb_node g_wb[WB_MAX];
static u32 g_wb_n;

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
    if (depth >= 5 || !wb_container(w)) return;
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

/* Called after the new panel is drawn (g_pl_hits holds where its cells are). */
static void wb_relocate(u8 *panel)
{
    g_wb_n = 0;
    wb_walk(panel, 0, 0, 1);
    if (g_panel_dump) wb_dump(panel);
    if (!g_pl_hits.shown) return;

    u8 *tog[8];
    u32 nt = 0, info = 0;
    for (u32 i = 0; i < g_wb_n; i++) {
        wb_node *n = &g_wb[i];
        if (n->vt == WB_VT_INFO && n->shown && !info) { wb_put(n->w, g_pl_hits.name); info = 1; }
        else if (n->vt == WB_VT_TOGGLE && n->shown && nt < 8) tog[nt++] = n->w;
    }

    /* toggles left to right (by where they are now: the vanilla order on the first frame, ours after) */
    for (u32 i = 1; i < nt; i++)
        for (u32 j = i; j && *(float *)(tog[j - 1] + WB_RECT) > *(float *)(tog[j] + WB_RECT); j--) {
            u8 *t = tog[j]; tog[j] = tog[j - 1]; tog[j - 1] = t;
        }
    u32 cols[PM_COLS], nc = 0;
    for (u32 k = 0; k < PM_COLS; k++) if (g_pl_hits.col_shown[k]) cols[nc++] = k;
    if (nc == nt)
        for (u32 i = 0; i < nt; i++) wb_put(tog[i], g_pl_hits.col[cols[i]]);

    /* transport buttons, one per selected unit */
    u8 **tb = *(u8 ***)(panel + 0x110);
    if (readable(tb, 16))
        for (u32 i = 0; i < 4; i++) {
            u8 *b = tb[3 - i];
            if (readable(b, 0x108) && *(const u32 *)b == WB_VT_TRANSPORT && b[0x104] && g_pl_hits.cargo_shown[i])
                wb_put(b, g_pl_hits.cargo[i]);
        }
}
