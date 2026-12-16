/* ------------------------------------------------------------------------------------------------ */
/* Battlefield label redesign: shared label plumbing                                                  */
/*
 * Plan and RE map: tools/re/label-notes.md. The redesign proper ([labels] redesign=1) follows below.
 *
 * Draw context. The label container X (TUIWargame2InGameCompanyLabelContainer, vtable 0x19FF3AC) draws in
 * 0x11BE7F0: it copies the rectangle of its root element [X+0x108] to X+0x164..+0x170, culls it against the
 * screen (0x11B7E60), then 0x10C48D0 draws its children. That function builds a new draw context on its stack:
 *   +0x00..+0x2F  3x4 matrix, from X+0x70..+0xAF run through [X+0xB0]->vt[0x28]
 *   +0x30 = 3     "transformed" (FillRect and pb_flush then send every vertex through 0x96DDF0's 4x4 matrix)
 *   +0x34 = 0     no clip rectangle
 *   +0x40         the caller's layer manager
 * and hands it to every child's vt[2]. The children therefore draw in label-local coordinates, and anything we
 * queue from inside a child's draw with that context lands in the label's own 3D placement.
 *
 * The label itself is a plain CompanyLabel component K (TUIWargame2InGameCompanyLabelComponent, vtable 0x19FF318,
 * draw 0x11BE510: plate, then its children with the context it got). K = [X+0x108] = [[L+0x1D8]], and every
 * element's +0xB0 is K (the icons' owner chain is 0x19FF318 -> 0x1987BC0). K+0xB0 is the label's
 * descriptor (TGfxDescriptorCompanyInfoLabel, vtable 0x1987BC0), not X.
 *
 * The plate: 0x11B7170 PlateDraw(K, ctx, rect) fills and edges it, and K's children are drawn right after it. K's
 * own draw (call at 0x11BE7C6) passes the rectangle of its full layout [K+0xB8]; the merged-label loop (call at
 * 0x11BE4C8) passes a smaller rectangle for each collapsed K (K+0x148 set), while K+0x14 keeps the full size.
 * Both calls go through a wrapper that remembers the last K and rectangle, which the icon draw that follows then
 * uses. The drawer is found the way the stack blocks find their style (0x11B6EE8): R = [[K+0xB0]+0x30],
 * style = [R+0x44] (the type the selected-unit panel keeps at P+0xC0), drawer = [[[style+4]+0xC]+0x10] (the
 * panel's FillRect drawer chain).
 *
 * The label instance L (TGfxInstanceCompanyInfoLabel, vtable 0x1987B48, update 0x9B4930, vt[5]) pushes the applied
 * fields marked dirty in L+0xC / L+0x10 through the setters into the element queue. Its crit list at L+0x1A4 is
 * {count | flags, data}, 16-byte entries (0x11CC250). Our update wrapper records K -> L (xmap below).
 */

#include "label_draw.h"

#define LP_LABEL_VT     0x01987B48u   /* TGfxInstanceCompanyInfoLabel */
#define LP_LABEL_UPDATE 0x009B4930u   /* its vt[5] */
#define LP_X_VT         0x019FF3ACu   /* TUIWargame2InGameCompanyLabelContainer */
#define LP_X_ROOT       0x108         /* X -> its root element, the label K */
#define LP_ICON_VT      0x019FF4DCu   /* CompanyLabel::TUnitIcon */
#define LP_ICON_DRAW    0x011BE8A0u   /* its vt[2] */
#define LP_PLATE_DRAW   0x011B7170u   /* (K, ctx, rect), ret 8 */
#define LP_PLATE_CALL1  0x011BE4C8u   /* merged-label loop */
#define LP_PLATE_CALL2  0x011BE7C6u   /* K's own draw */
#define LP_COMP_VT      0x019FF318u   /* TUIWargame2InGameCompanyLabelComponent: the label K */
#define LP_DESC_VT      0x01987BC0u   /* TGfxDescriptorCompanyInfoLabel */
#define LP_ELEM_K       0x0B0         /* element -> K; K -> descriptor, whose +0x30 holds the label resources R */
#define LP_RECT         0x014         /* every widget's rectangle */
#define LP_R_STYLE      0x044
#define LP_L_CRITS      0x1A4
#define LP_L_K          0x1D8         /* L -> C; [C] = K */

static void lr_plate(u8 *k, void *ctx, const float *r);
#define LR_LINE_MAX 9   /* ROUT / STUNROUT, then up to 8 crit words */
static u32 lr_line_text(const u8 *l, char text[LR_LINE_MAX][24], u32 col[LR_LINE_MAX]);
static void lr_line_draw(pdraw *d, const float *r, float u, char text[LR_LINE_MAX][24], u32 n, const u32 col[LR_LINE_MAX]);
static void lr_icon(u8 *icon, void *ctx);
static void lr_aim_forget(u8 *l);
static void lr_scan(u8 *k);
static void lr_emap_forget(u8 *k);

typedef struct { char b[1400]; u32 n; } lp_buf;
static void lp_s(lp_buf *s, const char *t) { while (*t && s->n < sizeof s->b - 2) s->b[s->n++] = *t++; s->b[s->n] = 0; }
static void lp_x(lp_buf *s, u32 v, int digits)
{
    char t[9];
    for (int i = digits - 1; i >= 0; i--, v >>= 4) t[i] = "0123456789abcdef"[v & 15];
    t[digits] = 0;
    lp_s(s, t);
}
static void lp_u(lp_buf *s, u32 v)
{
    char t[12], *q = t + 11;
    *q = 0;
    do *--q = (char)('0' + v % 10); while (v /= 10);
    lp_s(s, q);
}
static void lp_f(lp_buf *s, float v)   /* fixed, 4 decimals; enough for matrices and rectangles */
{
    if (!(v == v)) { lp_s(s, "nan"); return; }
    if (v < 0) { lp_s(s, "-"); v = -v; }
    if (v > 4e9f) { lp_s(s, "big"); return; }
    u32 i = (u32)v, f = (u32)((v - (float)i) * 10000.0f + 0.5f);
    if (f >= 10000) { i++; f -= 10000; }
    lp_u(s, i); lp_s(s, ".");
    char t[5] = {(char)('0' + f / 1000), (char)('0' + f / 100 % 10), (char)('0' + f / 10 % 10), (char)('0' + f % 10), 0};
    lp_s(s, t);
}
static void lp_end(lp_buf *s) { lp_s(s, "\n"); log_s(s->b); }

/* ---- plate and drawer ---- */

static u8 *g_lp_plate_k;       /* the last plate drawn: its K and rectangle */
static float g_lp_plate[4];

typedef void(THISCALL *fn_plate_draw)(void *k, void *ctx, const float *rect);
/* With the redesign on, vanilla's plate, the morale ring, stripes and tiles all use the snapped rectangle
 * (lr_plate_snap), so the ring stays flush with the plate edge it covers. The label's children keep their own
 * positions. */
static void THISCALL lp_plate_draw(void *k, void *ctx, const float *rect)
{
    float r[4];
    if (g_label_redesign) lr_plate_snap(rect, r);
    else memcpy(r, rect, sizeof r);
    ((fn_plate_draw)LP_PLATE_DRAW)(k, ctx, r);
    g_lp_plate_k = k;
    memcpy(g_lp_plate, r, sizeof g_lp_plate);
    if (g_label_redesign && ctx) { WG_GUARD(WF_LABELS) { lr_plate(k, ctx, r); } }
}

static void *lp_drawer(u8 *k, float *scale)
{
    u8 *desc = *(u8 **)(k + LP_ELEM_K);
    u8 *r = readable(desc, 0x34) ? *(u8 **)(desc + 0x30) : 0;
    u8 *style = readable(r, 0x48) ? *(u8 **)(r + LP_R_STYLE) : 0;
    u8 *r1 = readable(style, 8) ? *(u8 **)(style + 4) : 0;
    u8 *r2 = readable(r1, 0x10) ? *(u8 **)(r1 + 0xC) : 0;
    void *drawer = readable(r2, 0x14) ? *(void **)(r2 + 0x10) : 0;
    if (!readable(drawer, 0x10)) return 0;
    void *so = StyleObject(style);
    float s = readable(so, 4) ? ((fn_float)(**(void ***)so))(so) : 0;
    *scale = s > 0 && s <= 8 ? s : 1;
    return drawer;
}

/* K -> L: the label container's root K (what the draws get) to the label instance L, filled by the update wrapper
 * below and cleared by L's destructor hook. Open addressing keyed by K; an entry whose lbl is 0 is reusable. */
#define XMAP_SIZE 4096
static struct { void *x; void *lbl; } g_xmap[XMAP_SIZE];

static u32 id_hash(u32 id) { return (id ^ (id >> 16)) * 2654435761u; }

static void xmap_put(void *x, void *lbl)
{
    u32 h = ((u32)x >> 4) * 2654435761u, spare = XMAP_SIZE;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (XMAP_SIZE - 1);
        if (g_xmap[k].x == x) { g_xmap[k].lbl = lbl; return; }
        if (!g_xmap[k].lbl && spare == XMAP_SIZE) spare = k;
        if (!g_xmap[k].x) break;
    }
    /* Search past deleted slots before reusing one: a duplicate key could
     * survive destruction and later resurrect the freed label pointer. */
    u32 k = spare != XMAP_SIZE ? spare : h & (XMAP_SIZE - 1);
    g_xmap[k].x = x;
    g_xmap[k].lbl = lbl;
}

static u8 *xmap_get(void *x)
{
    u32 h = ((u32)x >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (XMAP_SIZE - 1);
        if (g_xmap[k].x == x) return g_xmap[k].lbl;
        if (g_xmap[k].x == 0) return 0;
    }
    return 0;
}

static void xmap_drop(void *x, void *lbl)
{
    u32 h = ((u32)x >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (XMAP_SIZE - 1);
        if (g_xmap[k].x == x) { if (g_xmap[k].lbl == lbl) g_xmap[k].lbl = 0; return; }   /* keeps the probe chain */
        if (g_xmap[k].x == 0) return;
    }
}

static void lp_update_map(void *l)
{
    u8 *c = *(u8 **)((u8 *)l + LP_L_K);
    if (heap_ptr(c) && *(void **)c) xmap_put(*(void **)c, l);
}
static void THISCALL lp_update(void *l)
{
    ((fn_void)LP_LABEL_UPDATE)(l);
    WG_GUARD(WF_LABELS) { lp_update_map(l); }
}

static void THISCALL lp_icon_draw(void *icon, void *ctx)
{
    ((fn_panel_draw)LP_ICON_DRAW)(icon, ctx);
    if (g_label_redesign && ctx) { WG_GUARD(WF_LABELS) { lr_icon(icon, ctx); } }
}

/* ------------------------------------------------------------------------------------------------ */
/* Redesign ([labels] redesign=1)                                                                    */
/*
 * The user's design (label-notes.md "Redesign"): the vanilla plate, icon, stack blocks and name stay; these change.
 *
 *  - Status squares (TFeedbackIcons F, draw replaced): drawn as packed half-height tiles right of the plate, from F's
 *    own list ({index, blink byte, refill byte, padding} x8 at F+0xB0, count F+0xF0), so they show exactly when vanilla's squares would
 *    (below 25 %, or being refilled; own and allied labels only). Top row shells, missiles, bullets; bottom row
 *    repair, fuel, supply. Black/white tile = low, yellow = being refilled. The panic square (2) is dropped: the
 *    morale ring says the same. The loaded-passenger square (7, the passenger's own texture) stays vanilla's, drawn
 *    by vanilla right of the plate, and the tiles move right of it.
 *  - Aiming icon (TAimingIcon, draw replaced by nothing): the lock-on tile left of the plate (merged labels: centred
 *    above it, where vanilla's merged aiming icon sits), drawn from the unit
 *    icon's draw (label_draw.h). It reads the aiming icon's own state: shown while both its textures are set (+0x74,
 *    +0x78, set by event 0x19 at 0x11BA5C7, cleared by 0x1B), ring filled to 1 - [+0x7C] (the event value is
 *    1 - progress, 0x11CC0CC). So it follows vanilla exactly, including "full until a new target". Locked: the first
 *    shot flashes it for 0.4 s, continued fire blinks 0.4 s flash / 0.4 s dim, and between shots it is dimmed (the salvo
 *    reload is not shown). Shots come from the sim: hooks on 0xBFDF20 / 0xC017C0 (the label's per-tick ammo / aim
 *    record) read the turret the label shows (its target, aim clock and the rounds in its weapons' stocks); a drop in
 *    L's ammo fractions (L+0xF8) also counts as a shot.
 *  - Crit list (TMinorCritsList, draw replaced by nothing): one line of short words above the plate, drawn from
 *    the plate wrapper while the full label ([K+0xB8], which holds the crit list) is visible, so it shows even with
 *    no crits (vanilla may hide an empty list). Words come from L's crit list (L+0x1A4, {key, text handle, time,
 *    timed}). The key is the crit effect's [+0x20] (0xC59B96); the sim-side hook on 0xC59AB0 records key -> effect
 *    class from the active effects, and each class has one word (two named crits get another class's word, by
 *    their Token). Words for crits that only hamper the unit (SLOW, -STAB, -ID, -FUEL, LEAK, -AMMO, -HANDL) are
 *    orange, the rest red. Without stun stripes, a routed label leads with
 *    ROUT (STUNROUT when also stunned). A plane being evacuated (L+0x1B4 = 1..4) shows only its reason in white instead: BINGO, WINCHESTER,
 *    CRIT, EVAC.
 *  - Status slot ([K+0xDC], a TTextElement shared by STUNNED / ROUT / STUNROUT, kind 0xC, and the evacuation
 *    reason, kind 0xE; events 0xD / 0xF): with the crit line on, hidden except STUNNED while stun stripes are off.
 *    Other kind-0xC text elements are hidden while stun stripes are on.
 *  - Plate (the plate-draw wrapper): stun stripes, then the morale ring over the plate edge (worried 1 px green,
 *    shaken 2 px orange, panicked 3 px red, morale state L+0x9C, every relation).
 *  - Stun stripes: white diagonal stripes over the plate, width = stun time left. Routed labels (ROUT and STUNROUT)
 *    get them in red at full width for the whole rout. The sim-side hook on 0xCA0620 (the
 *    damage module's per-tick regen and unstun check) records, per unit id, the stun start [+0x1CC], the duration
 *    (worked out the same way as 0xCA070F) and the sim clock. Without a record the stripes are full.
 *
 * Each part has its own [labels] switch (tiles, lock_tile, crit_line, morale_ring, stun_stripes); a part that is off
 * leaves vanilla's element alone and installs nothing of its own. Stun stripes need the crit line. With the morale
 * ring off, the tiles leave the panic square (2) to vanilla, like the loaded-passenger square.
 *
 * K -> L comes from the update hook (xmap); L's destructor drops the entry.
 */

#define LR_FEEDBACK_VT   0x019FF5BCu   /* CompanyLabel::TFeedbackIcons */
#define LR_FEEDBACK_DRAW 0x011BD570u
#define LR_AIM_VT        0x019FF6F4u   /* CompanyLabel::TAimingIcon */
#define LR_AIM_DRAW      0x011BCC30u
#define LR_CRITS_VT      0x019FF654u   /* CompanyLabel::TMinorCritsList */
#define LR_CRITS_DRAW    0x010D3A00u
#define LR_TEXT_VT       0x019FF608u   /* CompanyLabel::TTextElement */
#define LR_TEXT_DRAW     0x011BD870u
#define LR_LABEL_DTOR    0x009B2DB0u   /* L vt[0] (L, flags), ret 4 */
#define LR_STUN_TICK     0x00CA0620u   /* damage module regen + unstun (module, tick), ret 4 */
#define LR_CRIT_BUILD    0x00C59AB0u   /* crit module -> active crits map (module, out), ret 4 */
#define LR_DMG_UNIT      0x00BFE080u   /* one unit's damage into the label's record (cdecl) */
#define LR_DMG_LABEL     0x00C01980u   /* the record into L's pending fields (label module, rec), ret 4 */
#define LR_GAMEPLAY      0x02026C0Cu   /* global gameplay constants G */
#define LR_STUN_DEFAULT  0x0193E048u   /* 10.0f */

#define LR_K_AIM         0x0D4         /* K -> TAimingIcon; a second one at K+0xF0 gets the same values */
#define LR_K_AIM2        0x0F0
#define LR_K_ICON2       0x0E8         /* K -> the merged (compact) label's TUnitIcon */
#define LR_CRITICON_VT   0x019FF6ACu   /* CompanyLabel::TCriticalIcon: merged labels' K+0xF4 (kind 0xC) and K+0xF8 */
#define LR_CRITICON_DRAW 0x011BCF30u
#define LR_CRITICON_KIND 0x074         /* 0xC: stun / rout, centred above the plate (event 0xD); 0xD: minor crit, below */
#define LR_CRITICON_STUN 0x0C
#define LR_AIM_TEX0      0x074
#define LR_AIM_TEX1      0x078
#define LR_AIM_LEFT      0x07C         /* 1 - aim progress */
#define LR_L_AMMO        0x0F8         /* missile / shell / bullet fractions, -1 = no such weapon */
#define LR_L_AIM         0x10C         /* aim progress 0..100 (+0x110 is the reload; the game's ring is their min) */
#define LR_WPN_UNIT      0x00BFDF20u   /* one unit's weapons into the label's ammo / aim record (cdecl) */
#define LR_WPN_LABEL     0x00C017C0u   /* that record into L's pending fields (label module, rec), ret 4 */
#define LR_T_UI          0x1B4         /* T's UI copy: +0x4 active weapon index (-1 none), +0x14 flags (bit 7 engaged) */
#define LR_T_STATE       0x084         /* turret state: 0/1 idle, 2 aiming, 3..6 aimed */
#define LR_T_AIM_T1      0x028         /* aim end (sim time) */
#define LR_T_AIM_T0      0x02C         /* aim start */
#define LR_T_TARGET      0x120         /* target entity handle, -1 none */
#define LR_T_WEAPONS     0x020         /* weapons, inline, LR_W_SIZE each; count at +4 */
#define LR_W_SIZE        0x070
#define LR_FB_LIST       0x0B0
#define LR_FB_COUNT      0x0F0         /* live entries; +0x114 counts vanilla's cached image widgets */
#define LR_FB_REFILL     5             /* entry +4 is blink, +5 selects the refill texture */
#define LR_FB_CACHE      0x0F4         /* vanilla's cached image widgets, one per list entry */
#define LR_FB_NCACHE     0x114
#define LR_FB_DIRTY      0x13C         /* byte: rebuild the cache from the list on the next draw */
#define LR_FB_LOADED     7             /* loaded-passenger square, drawn by vanilla */
#define LR_FB_PANIC      2             /* panic square: dropped for the morale ring, else drawn by vanilla */
#define LR_TEXT_KIND     0x0B4
#define LR_TEXT_STATUS   0x0C
#define LR_L_MORALE      0x09C
#define LR_L_STUNNED     0x0A8
#define LR_L_ROUTED      0x0A9
#define LR_L_EVAC        0x1B4         /* evacuation reason: 1 bingo, 2 winchester, 3 crit, 4 order (0x11B6650) */
#define LR_TEXT_EVAC     0x0E
#define LR_K_FULL        0x0B8         /* K -> the full label's container (plate, crit list, status slot) */
#define LR_K_STATUS      0x0DC         /* K -> the status slot text element */
#define LR_VISIBLE       0x026         /* element flags byte: bit 0 visible (0x10C4BD9) */
#define LR_DMG_STUN_T0   0x1CC
#define LR_DMG_STUNNED   0x1C7

typedef int(THISCALL *lr_fn_int)(void *);
typedef void(THISCALL *lr_fn_2)(void *, void *);
typedef void *(THISCALL *lr_fn_dtor)(void *, int);

static volatile float g_lr_rate = 1;   /* sim seconds per real second (stun timer) */
static u32 g_lr_fail;
/* Counters for the 10 s diagnostic line: what each part found. */
enum { LR_PLATES, LR_NOL, LR_RING, LR_STUN, LR_TIMER, LR_TILES, LR_TILE_MISS, LR_AIM, LR_SHOTS, LR_CRITS, LR_CRIT_MISS,
       LR_STATUS_HIDDEN, LR_N };
static u32 g_lr_n[LR_N], g_lr_period;
static void lr_diag(void)
{
    u32 t = GetTickCount();
    if (!g_lr_period) g_lr_period = t;
    if (t - g_lr_period < 10000) return;
    static const char *const nm[LR_N] = {"plates", "no-label", "rings", "stunned", "timed", "tile-draws", "tile-miss",
                                         "lock-tiles", "shots", "crit-lines", "crit-miss", "stunned-text-hidden"};
    lp_buf b = {{0}, 0};
    lp_s(&b, "wgmod: label redesign over 10 s:");
    for (int i = 0; i < LR_N; i++) { lp_s(&b, " "); lp_s(&b, nm[i]); lp_s(&b, "="); lp_u(&b, g_lr_n[i]); g_lr_n[i] = 0; }
    lp_s(&b, " rate="); lp_f(&b, g_lr_rate);
    lp_end(&b);
    g_lr_period = t;
}

/* element -> its label K: up the +0xB0 owner chain to the CompanyLabel component whose +0xB0 is the descriptor */
static u8 *lp_owner(void *elem)
{
    u8 *e = elem;
    for (int i = 0; i < 3; i++) {
        u8 *o = readable(e + LP_ELEM_K, 4) ? *(u8 **)(e + LP_ELEM_K) : 0;
        if (!readable(o, LP_ELEM_K + 4)) return 0;
        if (*(u32 *)o == LP_COMP_VT) {
            u8 *desc = *(u8 **)(o + LP_ELEM_K);
            if (readable(desc, 4) && *(u32 *)desc == LP_DESC_VT) return o;
        }
        if (*(u32 *)o == LP_X_VT && readable(o + LP_X_ROOT, 4)) {   /* built for the container X: its root is K */
            u8 *k = *(u8 **)(o + LP_X_ROOT);
            u8 *desc = readable(k, LP_ELEM_K + 4) && *(u32 *)k == LP_COMP_VT ? *(u8 **)(k + LP_ELEM_K) : 0;
            if (readable(desc, 4) && *(u32 *)desc == LP_DESC_VT) return k;
        }
        e = o;
    }
    return 0;
}

/* First few owner misses: the vtables up the +0xB0 chain, for the log. */
static u32 g_lr_miss_logs;
static void lr_log_miss(const char *what, void *elem, u8 *k)
{
    if (g_lr_miss_logs >= 8) return;
    g_lr_miss_logs++;
    lp_buf b = {{0}, 0};
    lp_s(&b, "wgmod: label redesign: "); lp_s(&b, what); lp_s(&b, " owner ");
    lp_s(&b, k ? "found" : "not found:");
    u8 *e = elem;
    for (int i = 0; i < 4 && !k; i++) {
        u8 *o = readable(e + LP_ELEM_K, 4) ? *(u8 **)(e + LP_ELEM_K) : 0;
        lp_s(&b, " -> "); lp_x(&b, readable(o, 4) ? *(u32 *)o : 0, 8);
        if (!readable(o, LP_ELEM_K + 4)) break;
        e = o;
    }
    lp_end(&b);
}

static u8 *lr_label(u8 *k)
{
    u8 *l = xmap_get(k);
    if (!heap_ptr(l) || *(u32 *)l != LP_LABEL_VT) return 0;
    u8 *c = *(u8 **)(l + LP_L_K);
    return heap_ptr(c) && *(u8 **)c == k ? l : 0;
}

static void lr_label_forget(void *l)
{
    u8 *c = *(u8 **)((u8 *)l + LP_L_K);
    if (heap_ptr(c)) { xmap_drop(*(void **)c, l); lr_emap_forget(*(u8 **)c); }
    if (g_label_lock_tile) lr_aim_forget(l);
}
static void *THISCALL lr_label_dtor(void *l, int flags)
{
    WG_GUARD(WF_LABELS) { lr_label_forget(l); }
    return ((lr_fn_dtor)LR_LABEL_DTOR)(l, flags);
}

static int lr_begin(u8 *k, void *ctx, pdraw *d)
{
    if (!ctx || g_pb_n || !readable(ctx, 0x44)) return 0;
    float s = 1;
    void *drawer = lp_drawer(k, &s);
    if (!drawer) return 0;
    d->drawer = drawer; d->ctx = ctx; d->s = s; d->rects = 0; d->texture_drawer = 0;
    return 1;
}
static void lr_end(pdraw *d)
{
    int fail = g_panel_batch ? pb_flush(d) : 0;
    g_pb_n = 0;
    if (fail && !g_lr_fail++) {
        lp_buf b = {{0}, 0};
        lp_s(&b, "wgmod: label redesign: batch check "); lp_u(&b, (u32)fail); lp_s(&b, " failed");
        lp_end(&b);
    }
}

/* ---- stun timer (sim side writes, UI reads) ---- */

#define LR_STUN_SLOTS 4096
typedef struct { volatile u32 key, seq; volatile float start, dur, now; volatile long long qpc; } lr_stun_slot;
static lr_stun_slot g_lr_stun[LR_STUN_SLOTS];   /* key = the label L */
static float g_lr_last_now, g_lr_now0;
static long long g_lr_q0;
#define LR_BARRIER() __asm__ volatile("" ::: "memory")

static float lr_stun_duration(u8 *m)   /* as 0xCA0637 / 0xCA070F */
{
    float dur = *(float *)LR_STUN_DEFAULT;
    u8 *g = *(u8 **)LR_GAMEPLAY, *e = *(u8 **)(m + 0x244);
    if (!obj_ptr(g) || !obj_ptr(e)) return dur;
    int v = *(int *)(e + 0x10) - *(int *)(e + 0x14), hi = *(int *)(g + 0x1C), lo = *(int *)(g + 0x20);
    if (v > hi) v = hi; else if (v < lo) v = lo;
    u8 **tab = *(u8 ***)(g + 0x2C);
    if (!obj_ptr(tab)) return dur;
    u8 *p = tab[*(int *)(g + 0x18) + v];
    void *unit = ((fn_ptr)0x00C52DE0)(m);
    int kind = unit ? ((lr_fn_int)0x00A72D10)(unit) : 0;
    if (!obj_ptr(p)) return dur;
    if (kind == 1) dur = (float)*(int *)(p + 0x48);
    else if (kind == 3 || kind == 4) dur = (float)*(int *)(p + 0x34);
    return dur;
}

/* A record nobody can still be reading usefully: its stun ended over 5 s of sim time ago, or it was written in an
 * earlier match (the sim clock went backwards). Keys are never cleared, so lookups that stop at an empty slot stay
 * valid; finished slots are reused instead, which keeps the table from filling up over a long session. */
static int lr_stun_dead(const lr_stun_slot *t, float now)
{
    return now < t->now || now - t->start > t->dur + 5;
}

static void lr_stun_put(u32 key, float start, float dur, float now)
{
    u32 h = id_hash(key >> 3);
    lr_stun_slot *s = 0, *spare = 0;
    for (u32 i = 0; i < 32; i++) {
        lr_stun_slot *t = &g_lr_stun[(h + i) & (LR_STUN_SLOTS - 1)];
        if (t->key == key) { s = t; break; }
        if (t->key == 0) { if (!spare) spare = t; break; }
        if (!spare && lr_stun_dead(t, now)) spare = t;
    }
    if (!s) s = spare;
    if (!s) return;
    long long q;
    QueryPerformanceCounter(&q);
    s->seq++; LR_BARRIER();
    s->key = key; s->start = start; s->dur = dur; s->now = now; s->qpc = q;
    LR_BARRIER(); s->seq++;
}

/* Fraction of the stun left on label L (key), or -1 without a record. */
static float lr_stun_left(u32 key)
{
    u32 h = id_hash(key >> 3);
    lr_stun_slot *s = 0;
    for (u32 i = 0; i < 32; i++) {
        lr_stun_slot *t = &g_lr_stun[(h + i) & (LR_STUN_SLOTS - 1)];
        if (t->key == key) { s = t; break; }
        if (t->key == 0) return -1;
    }
    if (!s) return -1;
    float start = 0, dur = 0, now = 0;
    long long q = 0;
    for (int tries = 0; tries < 4; tries++) {
        u32 a = s->seq;
        if (a & 1) continue;
        LR_BARRIER();
        start = s->start; dur = s->dur; now = s->now; q = s->qpc;
        LR_BARRIER();
        if (s->seq == a) break;
        dur = 0;
    }
    if (s->key != key) return -1;   /* the slot was handed to another label meanwhile */
    if (!(dur > 0) || !g_pd_freq) return -1;
    long long t;
    QueryPerformanceCounter(&t);
    float real = (float)((double)(t - q) / (double)g_pd_freq);
    if (real < 0) real = 0;
    if (real > 0.5f) real = 0.5f;   /* paused or no tick since: stop at the last known value + half a second */
    float f = (dur - (now - start) - real * g_lr_rate) / dur;
    return f < 0 ? 0 : f > 1 ? 1 : f;
}

static lr_fn_2 orig_stun_tick;
static void THISCALL lr_stun_tick(void *mod, void *tick)
{
    orig_stun_tick(mod, tick);
    u8 *m = mod;
    if (!tick) return;
    float now = ((float *)tick)[2];
    if (now != g_lr_last_now && g_pd_freq) {   /* sim clock rate, measured over a second or more */
        long long q;
        QueryPerformanceCounter(&q);
        if (!g_lr_q0 || now < g_lr_last_now) { g_lr_q0 = q; g_lr_now0 = now; }
        else if (q - g_lr_q0 >= g_pd_freq) {
            float r = (float)((now - g_lr_now0) / ((double)(q - g_lr_q0) / (double)g_pd_freq));
            if (r > 0.05f && r < 20) g_lr_rate = r;
            g_lr_q0 = q; g_lr_now0 = now;
        }
        g_lr_last_now = now;
    }
    (void)m;
}

/* The label's damage record: 0xC02C20 calls 0xBFE080(units, &id, rec, ...) once per unit of the label (it ORs the
 * stun flag into rec+0x18), then 0xC01980(label module, rec) copies rec into L's pending fields ([module+0x10] = L).
 * We keep the longest stun left among those units and store it under L. Sim thread only. */
static struct { void *rec; float now, start, dur, left; } g_lr_acc;
typedef void(__attribute__((cdecl)) *lr_fn_unit)(void *, void *, void *, void *, void *);
static lr_fn_unit orig_dmg_unit;
static void lr_dmg_unit_note(void *units, void *id, void *rec)
{
    u32 *map = units;   /* the lookup at 0xBFE084 */
    if (!map || !map[0] || !id) return;
    u32 i = *(unsigned short *)id;
    u8 *m = i < map[2] ? ((u8 **)map[1])[i] : 0;
    if (!m && i < map[4]) m = ((u8 **)map[3])[i];
    if (!heap_ptr(m) || !m[LR_DMG_STUNNED]) return;
    float start = *(float *)(m + LR_DMG_STUN_T0), dur = lr_stun_duration(m), left = dur - (g_lr_last_now - start);
    if (g_lr_acc.rec != rec || g_lr_acc.now != g_lr_last_now || left > g_lr_acc.left) {
        g_lr_acc.rec = rec; g_lr_acc.now = g_lr_last_now; g_lr_acc.start = start; g_lr_acc.dur = dur; g_lr_acc.left = left;
    }
}
static void __attribute__((cdecl)) lr_dmg_unit(void *units, void *id, void *rec, void *a, void *b)
{
    orig_dmg_unit(units, id, rec, a, b);
    WG_GUARD(WF_LABELS) { lr_dmg_unit_note(units, id, rec); }
}
static lr_fn_2 orig_dmg_label;
static void lr_dmg_label_note(void *mod, void *rec)
{
    if (g_lr_acc.rec != rec || g_lr_acc.now != g_lr_last_now) return;
    u8 *l = *(u8 **)((u8 *)mod + 0x10);
    if (heap_ptr(l)) lr_stun_put((u32)l, g_lr_acc.start, g_lr_acc.dur, g_lr_acc.now);
    g_lr_acc.rec = 0;
}
static void THISCALL lr_dmg_label(void *mod, void *rec)
{
    orig_dmg_label(mod, rec);
    WG_GUARD(WF_LABELS) { lr_dmg_label_note(mod, rec); }
}

/* ---- lock-on tile: the label's turret (sim side writes, UI reads) ---- */

/* What the tile needs from the turret the game's label shows, per label L, written every sim tick. */
typedef struct {
    u32 target, turret;       /* target handle T+0x120 (LR_NO_TARGET: nothing engaged), the turret T */
    int tstate, rounds;       /* T+0x84; rounds in its weapons' stocks (reserve + loaded), -1 unknown */
    float aim_start, aim_end; /* T+0x2C / T+0x28 */
} lr_wpn_data;
typedef struct { lr_wpn_data d; float written; } lr_wpn_rec;

#define LR_WPN_SLOTS 4096
typedef struct { volatile u32 key, seq; volatile float written; lr_wpn_data d; } lr_wpn_slot;
static lr_wpn_slot g_lr_wpn[LR_WPN_SLOTS];   /* key = the label L */

static float lr_sim_clock(void)   /* sim thread: the sim time, as 0xBB04D0 */
{
    const u8 *c = *(const u8 *const *)SIM_CLOCK;
    return heap_ptr(c) ? (float)*(const int *)(c + 0xD0) * 0.2f : -1;
}

static void lr_wpn_put(u32 key, const lr_wpn_data *d, float now)
{
    u32 h = id_hash(key >> 3);
    lr_wpn_slot *s = 0, *spare = 0;
    for (u32 i = 0; i < 32; i++) {
        lr_wpn_slot *t = &g_lr_wpn[(h + i) & (LR_WPN_SLOTS - 1)];
        if (t->key == key) { s = t; break; }
        if (t->key == 0) { if (!spare) spare = t; break; }
        if (!spare && (now < t->written || now - t->written > 10)) spare = t;   /* dead label or an older match */
    }
    if (!s) s = spare;
    if (!s) return;
    s->seq++; LR_BARRIER();
    s->key = key; s->written = now; s->d = *d;
    LR_BARRIER(); s->seq++;
}

/* UI thread: label L's record; 0 without one. */
static int lr_wpn_get(u32 key, lr_wpn_rec *r)
{
    u32 h = id_hash(key >> 3);
    lr_wpn_slot *s = 0;
    for (u32 i = 0; i < 32; i++) {
        lr_wpn_slot *t = &g_lr_wpn[(h + i) & (LR_WPN_SLOTS - 1)];
        if (t->key == key) { s = t; break; }
        if (t->key == 0) return 0;
    }
    if (!s) return 0;
    for (int tries = 0; tries < 4; tries++) {
        u32 a = s->seq;
        if (a & 1) continue;
        LR_BARRIER();
        r->d = s->d; r->written = s->written;
        LR_BARRIER();
        if (s->seq == a) return s->key == key;
    }
    return 0;
}

/* 0xC02C20 resets a flag, calls 0xBFDF20(units, &id, rec, &flag) for each unit of the label, then 0xC017C0(label
 * module, rec). 0xBFDF20 fills rec's aim fields from the first turret that is engaged ([T+0x1B4+0x14] bit 7, which
 * 0xD9014F copies from T+0x88, the target / weapon eligibility; no stock gate, so a reloading turret stays engaged)
 * with an active weapon ([T+0x1B4+4] != -1), and sets the flag. From that turret: its target T+0x120 (an entity
 * handle, -1 none, 0xD891F1), its state and aim clock (T+0x84, T+0x2C start, T+0x28 end, set at 0xD8DD5D), and its
 * weapons (T+0x20, 0x70 bytes each, count T+0x24; [T+0x80] is the active one). Weapon W: W+0x30 its last shot
 * (0xCD75DA, max(last, now)), stock S = [W+0x6C] (panel_model.h): S+0x00 reserve, S+0x08 rounds left in the
 * salvo. Sim thread only. */
static struct { void *rec; float now; lr_wpn_data d; } g_lr_wacc;
typedef void(__attribute__((cdecl)) *lr_fn_wunit)(void *, void *, void *, void *);
static lr_fn_wunit orig_wpn_unit;
static void lr_wpn_turret(u8 *T, lr_wpn_data *d)
{
    d->target = *(u32 *)(T + LR_T_TARGET);
    d->turret = (u32)T;
    d->tstate = *(int *)(T + LR_T_STATE);
    d->aim_start = *(float *)(T + LR_T_AIM_T0);
    d->aim_end = *(float *)(T + LR_T_AIM_T1);
    d->rounds = -1;
    u8 *ws = *(u8 **)(T + LR_T_WEAPONS);
    u32 nw = *(u32 *)(T + LR_T_WEAPONS + 4);
    if (!heap_ptr(ws) || nw > 16) return;
    int rounds = 0;
    for (u32 i = 0; i < nw; i++) {
        u8 *S = *(u8 **)(ws + i * LR_W_SIZE + 0x6C);
        if (heap_ptr(S)) rounds += *(int *)S + *(int *)(S + 8);
    }
    d->rounds = rounds;
}
static void lr_wpn_unit_note(void *units, void *id, void *rec, void *flag, u8 before)
{
    if (before || !flag || !*(u8 *)flag) return;   /* this unit gave the label its turret */
    u32 *map = units;   /* the lookup at 0xBFDF24, as 0xBFE080's */
    if (!map || !map[0] || !id) return;
    u32 i = *(unsigned short *)id;
    u8 *m = i < map[2] ? ((u8 **)map[1])[i] : 0;
    if (!m && i < map[4]) m = ((u8 **)map[3])[i];
    if (!heap_ptr(m)) return;
    u8 **tur = *(u8 ***)(m + 0x20);
    u32 nt = *(u32 *)(m + 0x24);
    if (!heap_ptr(tur) || nt > 16) return;
    for (u32 t = 0; t < nt; t++) {
        u8 *T = tur[t];
        if (!heap_ptr(T)) continue;
        u8 *ui = T + LR_T_UI;
        if (*(int *)(ui + 4) == -1 || (signed char)ui[0x14] >= 0) continue;
        float now = lr_sim_clock();
        lr_wpn_turret(T, &g_lr_wacc.d);
        g_lr_wacc.rec = rec; g_lr_wacc.now = now;
        return;
    }
}
static void __attribute__((cdecl)) lr_wpn_unit(void *units, void *id, void *rec, void *flag)
{
    u8 before = flag ? *(u8 *)flag : 1;
    orig_wpn_unit(units, id, rec, flag);
    WG_GUARD(WF_LABELS) { lr_wpn_unit_note(units, id, rec, flag, before); }
}
static lr_fn_2 orig_wpn_label;
static void lr_wpn_label_note(void *mod, void *rec)
{
    u8 *l = *(u8 **)((u8 *)mod + 0x10);
    float now = lr_sim_clock();
    if (!heap_ptr(l) || now < 0) { g_lr_wacc.rec = 0; return; }
    if (g_lr_wacc.rec == rec && g_lr_wacc.now == now) {
        lr_wpn_put((u32)l, &g_lr_wacc.d, now);
    } else {
        static const lr_wpn_data none = {LR_NO_TARGET, 0, 0, -1, 0, 0};   /* nothing engaged */
        lr_wpn_put((u32)l, &none, now);
    }
    g_lr_wacc.rec = 0;   /* rec is the writer's stack local, the same for every label */
}
static void THISCALL lr_wpn_label(void *mod, void *rec)
{
    orig_wpn_label(mod, rec);
    WG_GUARD(WF_LABELS) { lr_wpn_label_note(mod, rec); }
}

/* ---- crit words ---- */

/* Effect classes by complete-object vtable, and the spec's word for each (label-notes.md "Redesign"). */
static const u32 lr_crit_vt[16] = {0, 0x019B25D0, 0x019B2780, 0x019B2660, 0x019B2858, 0x019B2738, 0x019B26F0,
                                   0x019B2978, 0x019B2618, 0x019B27C8, 0x019B26A8, 0x019B28A0, 0x019B28E8,
                                   0x019B2810, 0x019B29C0, 0x019B2930};
static const u32 lr_crit_vt0[16] = {0, 0xC4C530, 0xC4C4B0, 0xC4C2B0, 0xC4C230, 0xC4BFB0, 0xC4C030, 0xC4C1B0, 0xC4C330,
                                    0xC4C5B0, 0xC4C430, 0xC4C3B0, 0xC4C0B0, 0xC4BEB0, 0xC4C130, 0xC4BF30};
/* Kind 16: a ReduceSpeed whose Multiplier (+0x2C) is 0, the NDF default when unset (ctor 0xC53F90). Those
 * crits stop the vehicle (Stuck in the mud, Detracked, Lost track, Engine stall), so they read IMMOB, not SLOW. */
#define LR_CRIT_IMMOB 16
/* Kind 17: a LimitPrecision named in lr_crit_token whose Limitation (+0x2C) caps accuracy at 5%. The hit roll
 * (0xC8F783) takes min(weapon accuracy, cap), so these at least halve any weapon above 10%: --ACC. */
#define LR_CRIT_ACC2 17
#define LR_CRIT_KINDS 18
static const char *const lr_crit_word[LR_CRIT_KINDS] = {
    "CRIT",      /* not seen by the hook yet */
    "SLOW",      /* TCriticalEffect_ReduceSpeed */
    "TURRET",    /* ReduceRotation */
    "BLIND",     /* LimitVision */
    "-ACC",      /* LimitPrecision */
    "JAM",       /* DisableShoot */
    "-STAB",     /* DisableShootInMotion */
    "-FUEL",     /* IncreaseFuelConsumption */
    "LEAK",      /* LoseFuel */
    "-AMMO",     /* RemoveAmmo */
    "-ID",       /* ReduceIdentification */
    "-HANDL",    /* ReduceHelicoManiability */
    "DSBLD",     /* Disrupt */
    "+DMG",      /* AddDamages */
    0,           /* EvacuateAirplane: the evacuation text already says it */
    "DEAD",      /* DieDieDie */
    "IMMOB",     /* ReduceSpeed with Multiplier 0 */
    "--ACC",     /* LimitPrecision capping accuracy at 5% */
};
/* Orange for the crits that only hamper the unit, red for the rest (and for CRIT / ROUT / STUNROUT). */
static const u32 lr_crit_col[LR_CRIT_KINDS] = {
    GP_TEXT_6, GP_TEXT_3, GP_TEXT_6, GP_TEXT_6, GP_TEXT_6, GP_TEXT_6, GP_TEXT_3, GP_TEXT_3, GP_TEXT_3,
    GP_TEXT_3, GP_TEXT_3, GP_TEXT_3, GP_TEXT_6, GP_TEXT_6, GP_TEXT_6, GP_TEXT_6, GP_TEXT_6, GP_TEXT_6,
};
/* Named crits that read as another class's word, by the effect's Token (+0x18: the NDF LocalisationHash, its 8 file
 * bytes, 0 for an unnamed effect, which 0xC59B7C leaves off the list). Both are a tracked, wheeled and all-terrain
 * crit paired with an unnamed effect that therefore never shows: Optical failure (ReduceIdentification + LimitVision)
 * reads BLIND, Track / transaxial hit (ReduceSpeed x0.5 + ReduceRotation) reads TURRET. The helicopter's
 * "Transaxial hit" has its own token and stays SLOW. The LimitPrecision crits that cap accuracy at 5% read --ACC;
 * Weapon officer down (0x46D14CDEC4350000) caps at 15% and stays -ACC. Each of these tokens names only LimitPrecision
 * effects in everything.ndfbin. */
#define LR_CRIT_TOKENS 7
static const struct { u32 lo, hi, kind; } lr_crit_token[LR_CRIT_TOKENS] = {
    {0x13793342u, 0xD7u, 3},               /* 0x42337913D7000000 Optical failure */
    {0x13793346u, 0xD7u, 2},               /* 0x46337913D7000000 Track / transaxial hit */
    {0x13793344u, 0xD7u, LR_CRIT_ACC2},    /* 0x44337913D7000000 Firing computer reset */
    {0xDE4CD148u, 0x35C4u, LR_CRIT_ACC2},  /* 0x48D14CDEC4350000 Weapon operator injured */
    {0xDE4CD182u, 0x35C4u, LR_CRIT_ACC2},  /* 0x82D14CDEC4350000 Turret crew injured */
    {0xDE4CD084u, 0x35C4u, LR_CRIT_ACC2},  /* 0x84D04CDEC4350000 Targeting system hit */
    {0xDE4CD102u, 0x35C4u, LR_CRIT_ACC2},  /* 0x02D14CDEC4350000 HUD failure */
};
#define LR_CRIT_KEYS 1024
static volatile u8 g_lr_crit_kind[LR_CRIT_KEYS];

static lr_fn_2 orig_crit_build;
static void lr_crit_build_note(void *mod)
{
    u8 *m = mod, *v = *(u8 **)(m + 0x7C);
    u32 n = *(u32 *)(m + 0x80);
    if (!n || n > 64 || !heap_ptr(v)) return;
    for (u32 i = 0; i < n; i++) {
        u8 *e = *(u8 **)(v + 8 * i + 4);   /* {expiry, effect} */
        if (!heap_ptr(e)) continue;
        u32 key = *(u32 *)(e + 0x20), vt = *(u32 *)e, kind = 0;
        if (key >= LR_CRIT_KEYS) continue;
        for (u32 j = 1; j < 16; j++) if (lr_crit_vt[j] == vt) { kind = j; break; }
        if (kind == 1 && *(float *)(e + 0x2C) == 0) kind = LR_CRIT_IMMOB;
        for (u32 j = 0; kind && j < LR_CRIT_TOKENS; j++)
            if (*(u32 *)(e + 0x18) == lr_crit_token[j].lo && *(u32 *)(e + 0x1C) == lr_crit_token[j].hi)
                kind = lr_crit_token[j].kind;
        if (!kind || g_lr_crit_kind[key] == kind) continue;
        g_lr_crit_kind[key] = (u8)kind;
    }
}
static void THISCALL lr_crit_build(void *mod, void *out)
{
    orig_crit_build(mod, out);
    WG_GUARD(WF_LABELS) { lr_crit_build_note(mod); }
}

/* ---- plate: stun stripes and morale ring ---- */

/* White stripes at 135 degrees ("/") over x0..x1, cut at the time left; stripes crossing an edge go in 2 px bands. */
static void lr_hatch(pdraw *d, float x0, float y0, float x1, float y1, float f, float u, u32 col)
{
    if (f > 1) f = 1;
    float cx1 = snap(x0 + (x1 - x0) * f), h = y1 - y0;
    if (cx1 - x0 < 1 || h < 2) return;
    if (!g_panel_batch) { pd_rect(d, x0, y0, cx1, y1, col); return; }
    float w = 4 * u, per = 9 * u;   /* Stun artboard B: 4.8 px on / 6 px off at 1.7x, measured across the stripe */
    if (w < 2) w = 2;
    if (per < w + 2) per = w + 2;
    int nb = (int)(h / (2 * u)) + 1;
    if (nb > 16) nb = 16;
    for (float bx = x0 - h - w; bx < cx1; bx += per) {
        if (bx >= x0 && bx + w + h <= cx1) { lr_quad(d, bx, y0, bx + w, y1, h, h, col); continue; }
        for (int i = 0; i < nb; i++) {
            float ya = y0 + h * i / nb, yb = y0 + h * (i + 1) / nb;
            float la = bx + (y1 - ya), lb = bx + (y1 - yb), ra = la + w, rb = lb + w;
            la = la < x0 ? x0 : la > cx1 ? cx1 : la;  ra = ra < x0 ? x0 : ra > cx1 ? cx1 : ra;
            lb = lb < x0 ? x0 : lb > cx1 ? cx1 : lb;  rb = rb < x0 ? x0 : rb > cx1 ? cx1 : rb;
            if (ra <= la && rb <= lb) continue;
            lr_quad(d, lb, ya, rb, yb, la - lb, ra - rb, col);
        }
    }
}

/* Rout stripes: the palette's panicked red at the white stripes' own alpha. */
#define LR_ROUT_STRIPES ((GP_TEXT_6 & 0xFFFFFF00u) | (GP_BLOCK_21 & 0xFFu))

/* The plate's stripes for L: 0 for none, else 1 with the fraction to cover and the colour. Stunned: white, width =
 * stun time left (full without a record). Routed (ROUT or STUNROUT): red, full width for as long as the rout lasts;
 * rout has no timer (it ends on a behaviour-state transition, 0xBE5200 / 0xBE6200 -> 0xC584E0(0)). */
static int lr_stripes(const u8 *l, float stun_left, float *f, u32 *col)
{
    if (!g_label_stun_stripes || (!l[LR_L_STUNNED] && !l[LR_L_ROUTED])) return 0;
    *f = !l[LR_L_ROUTED] && stun_left >= 0 ? stun_left : 1;
    *col = l[LR_L_ROUTED] ? LR_ROUT_STRIPES : GP_BLOCK_21;
    return 1;
}

static void lr_plate(u8 *k, void *ctx, const float *r)
{
    lr_scan(k);
    u8 *l = lr_label(k);
    g_lr_n[LR_PLATES]++;
    lr_diag();
    if (!l) { g_lr_n[LR_NOL]++; return; }
    int morale = *(int *)(l + LR_L_MORALE);
    float stun_f = 1;
    u32 stripe_col = 0;
    int stunned = lr_stripes(l, l[LR_L_STUNNED] ? lr_stun_left((u32)l) : -1, &stun_f, &stripe_col);
    int ring = g_label_morale_ring && morale >= 1 && morale <= 3;
    /* The crit line belongs to the full label; merged labels hide [K+0xB8] (0x11BE757) and show no crits. */
    u8 *full = *(u8 **)(k + LR_K_FULL);
    char text[LR_LINE_MAX][24];
    u32 col[LR_LINE_MAX], words = g_label_crit_line && readable(full, LR_VISIBLE + 1) && (full[LR_VISIBLE] & 1)
                             ? lr_line_text(l, text, col) : 0;
    if (!stunned && !ring && !words) return;
    if (stunned) g_lr_n[LR_STUN]++;
    if (ring) g_lr_n[LR_RING]++;
    if (words) g_lr_n[LR_CRITS]++;
    pdraw d;
    if (!lr_begin(k, ctx, &d)) return;
    float u = lr_unit(r[3] - r[1]);
    if (stunned) {
        if (stun_f < 1) g_lr_n[LR_TIMER]++;
        lr_hatch(&d, r[0] + 1, r[1] + 1, r[2] - 1, r[3] - 1, stun_f, u, stripe_col);
    }
    if (ring)
        pd_frame(&d, r[0], r[1], r[2], r[3], lr_px(morale * u),
                 morale == 3 ? GP_TEXT_6 : morale == 2 ? GP_TEXT_3 : GP_TEXT_12);
    if (words) lr_line_draw(&d, r, u, text, words, col);
    lr_end(&d);
}

/* Element -> K for the elements that keep no owner at +0xB0 (seen in game: TFeedbackIcons has 0 there,
 * TMinorCritsList a code address). The first plate draw of each K scans K's fields for them; an entry K -> K marks
 * K as scanned, and L's destructor clears that mark. */
#define LR_EMAP 4096
static struct { void *e; u8 *k; } g_lr_emap[LR_EMAP];
static u32 g_lr_scan_logs;
static void lr_emap_put(void *e, u8 *k)
{
    u32 h = ((u32)e >> 4) * 2654435761u, spare = LR_EMAP;
    for (u32 i = 0; i < 16; i++) {
        u32 j = (h + i) & (LR_EMAP - 1);
        if (g_lr_emap[j].e == e) { g_lr_emap[j].k = k; return; }
        if (!g_lr_emap[j].k && spare == LR_EMAP) spare = j;
        if (!g_lr_emap[j].e) break;
    }
    u32 j = spare != LR_EMAP ? spare : h & (LR_EMAP - 1);
    g_lr_emap[j].e = e;
    g_lr_emap[j].k = k;
}
static u8 *lr_emap_get(void *e)
{
    u32 h = ((u32)e >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 j = (h + i) & (LR_EMAP - 1);
        if (g_lr_emap[j].e == e) return g_lr_emap[j].k;
        if (!g_lr_emap[j].e) return 0;
    }
    return 0;
}
/* L is going: drop K's scanned mark and every element mapped to K, so an element allocated later at a dead one's
 * address can't resolve to the freed K. Entries keep their key (lookups stop only at an empty slot) and are reused
 * by lr_emap_put. Compares pointers only, never dereferences K. */
static void lr_emap_forget(u8 *k)
{
    if (!k) return;
    for (u32 j = 0; j < LR_EMAP; j++) if (g_lr_emap[j].k == k) g_lr_emap[j].k = 0;
}
#define LR_SCAN_FROM 0x0B4
#define LR_SCAN_TO   0x160
static void lr_scan(u8 *k)
{
    if (lr_emap_get(k) == k) return;
    int found = 0;
    lp_buf b = {{0}, 0};
    lp_s(&b, "wgmod: label redesign: K fields with label vtables:");
    for (u32 off = LR_SCAN_FROM; off < LR_SCAN_TO; off += 4) {
        u8 *v = *(u8 **)(k + off);
        if ((u32)v & 3) continue;   /* the children are aligned objects; K+0x11C holds a number that once hit a guard page */
        if (!heap_ptr(v) || !readable(v, 4)) continue;
        u32 vt = *(u32 *)v;
        if (vt == LR_FEEDBACK_VT || vt == LR_CRITS_VT) { lr_emap_put(v, k); found++; }
        if (vt >= 0x019FF300u && vt < 0x019FF800u) { lp_s(&b, " +"); lp_x(&b, off, 3); lp_s(&b, "="); lp_x(&b, vt, 8); }
    }
    lr_emap_put(k, k);
    if (found < 2 && g_lr_scan_logs < 4) { g_lr_scan_logs++; lp_end(&b); }
}
static u8 *lr_elem_k(void *e)
{
    u8 *k = lr_emap_get(e);
    return k && k != e ? k : lp_owner(e);
}

/* The plate as drawn when K's plate was the last one (merged labels draw a smaller one), else K's own rectangle. */
static const float *lr_plate_rect(u8 *k) { return k == g_lp_plate_k ? g_lp_plate : (const float *)(k + LP_RECT); }

/* ---- status tiles ---- */

typedef struct { float x0, y0, x1, y1, t0, t1; } lr_part;   /* 24-unit glyph grid, as the spec's SVGs */
typedef struct { u32 n; lr_part p[6]; } lr_glyph;
static const lr_glyph lr_glyphs[7] = {
    {3, {{5, 13, 19, 21, 0, 0}, {5, 8, 19, 13, 0, -5}, {7, 4, 12, 6.6f, 0, 0}}},                    /* 0 fuel: jerrycan */
    {2, {{10, 3.5f, 14, 20.5f, 0, 0}, {3.5f, 10, 20.5f, 14, 0, 0}}},                                /* 1 repair: plus */
    {0, {{0}}},                                                                                     /* 2 panic: never a tile */
    {6, {{5, 9, 8.5f, 20, 0, 0}, {5, 7, 8.5f, 9, 1, -1}, {10.2f, 9, 13.7f, 20, 0, 0},               /* 3 bullets */
         {10.2f, 7, 13.7f, 9, 1, -1}, {15.4f, 9, 18.9f, 20, 0, 0}, {15.4f, 7, 18.9f, 9, 1, -1}}},
    {3, {{10.5f, 3, 13.5f, 7, 1.5f, -1.5f}, {10.5f, 7, 13.5f, 18, 0, 0}, {7, 15, 17, 20, 3.5f, -3.5f}}}, /* 4 missile */
    {2, {{9, 4, 15, 10, 3, -3}, {9, 10, 15, 21, 0, 0}}},                                            /* 5 shell */
    {2, {{4, 6, 20, 9, 0, 0}, {5, 10, 19, 20, 0, 0}}},                                              /* 6 supply: crate */
};

static void lr_tile(pdraw *d, float x, float y, float sz, u32 index, int refill)
{
    pd_rect(d, x, y, x + sz, y + sz, GP_BLOCK_22);
    pd_rect(d, x + 1, y + 1, x + sz - 1, y + sz - 1, refill ? GP_BLOCK_30 : GP_TEXT_8);
    const lr_glyph *g = &lr_glyphs[index];
    float gs = sz * 0.7f / 24, gx = x + (sz - 24 * gs) / 2, gy = y + (sz - 24 * gs) / 2;
    for (u32 i = 0; i < g->n; i++) {
        const lr_part *p = &g->p[i];
        lr_quad(d, gx + p->x0 * gs, gy + p->y0 * gs, gx + p->x1 * gs, gy + p->y1 * gs, p->t0 * gs, p->t1 * gs, GP_BLOCK_22);
    }
}

static void lr_feedback_state(const u8 *fb, int have[8], int refill[8])
{
    u32 n = *(const u32 *)(fb + LR_FB_COUNT);
    if (!n || n > 8) return;
    for (u32 i = 0; i < n; i++) {
        u32 idx = *(const u32 *)(fb + LR_FB_LIST + 8 * i);
        if (idx < 8) { have[idx] = 1; refill[idx] = fb[LR_FB_LIST + 8 * i + LR_FB_REFILL] != 0; }
    }
}

/* The entries of F's list (n of them, at list) whose index is in keep, in list order, copied to out; returns how many. */
static u32 lr_keep_entries(const u8 *list, u32 n, u32 keep, u8 *out)
{
    u32 m = 0;
    for (u32 i = 0; i < n && i < 8; i++) {
        u32 idx = *(const u32 *)(list + 8 * i);
        if (idx < 8 && (keep >> idx & 1)) memcpy(out + 8 * m++, list + 8 * i, 8);
    }
    return m;
}

/* Squares vanilla still draws (bit per index in keep). Square 7 is the loaded-passenger square (label-notes.md
 * "Loaded transports"): the texture is the last passenger's TransportedTexture (LabelIcons/Transport_*.png), which
 * the untextured batch can't draw. Square 2 (panic) is kept when the morale ring is off. For the call F's list holds
 * only the kept entries (restored after). Vanilla rebuilds its image widgets (F+0xF4, count F+0x114) from the list
 * only when F+0x13C is set (0x11B5A5A); every rebuild with the redesign on goes through here, and the kept subset only
 * changes when the full list does (which sets that flag), so a cache of the kept count is the kept one, and anything
 * else is marked for a rebuild. Returns the right edge of the last square, or 0 when none is drawn or it can't be
 * read. */
static float lr_vanilla_squares(u8 *f, void *ctx, const float *plate, u32 keep)
{
    u32 n = *(u32 *)(f + LR_FB_COUNT);
    if (!n || n > 8) return 0;
    u8 saved[8 * 8];
    memcpy(saved, f + LR_FB_LIST, sizeof saved);
    u32 m = lr_keep_entries(saved, n, keep, f + LR_FB_LIST);
    if (!m) return 0;
    *(u32 *)(f + LR_FB_COUNT) = m;
    if (*(u32 *)(f + LR_FB_NCACHE) != m) f[LR_FB_DIRTY] = 1;
    ((fn_panel_draw)LR_FEEDBACK_DRAW)(f, ctx);
    memcpy(f + LR_FB_LIST, saved, sizeof saved);
    *(u32 *)(f + LR_FB_COUNT) = n;
    if (*(u32 *)(f + LR_FB_NCACHE) != m) return 0;
    float h = plate[3] - plate[1], x1 = 0;
    for (u32 i = 0; i < m; i++) {
        u8 *w = *(u8 **)(f + LR_FB_CACHE + 4 * i);
        if (!readable(w, LP_RECT + 16)) return 0;
        const float *wr = (const float *)(w + LP_RECT);
        /* Same screen space as the plate, just right of it; otherwise don't trust it. */
        if (!(wr[2] > wr[0]) || !(wr[0] >= plate[2] - h) || !(wr[2] <= plate[2] + 4 * m * h)) return 0;
        if (wr[2] > x1) x1 = wr[2];
    }
    return x1;
}

static void lr_feedback_redesigned(void *f, void *ctx)
{
    u8 *k = lr_elem_k(f);
    if (!k) { g_lr_n[LR_TILE_MISS]++; lr_log_miss("tiles", f, 0); return; }
    int have[8] = {0}, refill[8] = {0};
    lr_feedback_state(f, have, refill);
    const float *r = lr_plate_rect(k);
    u32 keep = 1u << LR_FB_LOADED | (g_label_morale_ring ? 0 : 1u << LR_FB_PANIC);
    float vanilla_x1 = lr_vanilla_squares(f, ctx, r, keep);
    static const u32 row[2][3] = {{5, 4, 3}, {1, 0, 6}};   /* shells, missiles, bullets / repair, fuel, supply */
    int any = 0;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 3; i++) any |= have[row[j][i]];
    if (!any) return;
    g_lr_n[LR_TILES]++;
    pdraw d;
    if (!lr_begin(k, ctx, &d)) return;
    float h = r[3] - r[1], u = lr_unit(h), gap = lr_px(u), sz = snap((h - gap) / 2);
    float x0 = snap(r[2] + 2 * u), ytop = snap((r[1] + r[3]) / 2 - gap / 2 - sz);
    if (vanilla_x1 + gap > x0) x0 = snap(vanilla_x1 + gap);   /* tiles continue right of vanilla's squares */
    for (int j = 0; j < 2; j++) {
        float x = x0, y = ytop + j * (sz + gap);
        for (int i = 0; i < 3; i++) {
            u32 idx = row[j][i];
            if (!have[idx]) continue;
            lr_tile(&d, x, y, sz, idx, refill[idx]);
            x += sz + gap;
        }
    }
    lr_end(&d);
}

static void THISCALL lr_feedback_draw(void *f, void *ctx)
{
    if (g_label_redesign) { WG_GUARD(WF_LABELS) { lr_feedback_redesigned(f, ctx); return; } }
    ((fn_panel_draw)LR_FEEDBACK_DRAW)(f, ctx);   /* off, or the redesign faulted: vanilla's squares this frame */
}

/* ---- lock-on tile (from the unit icon's draw) ---- */

/* Per label L: what the tile remembers between frames. Small open table; a lost entry restarts its state. */
#define LR_AIM_SLOTS 1024
typedef struct {
    u8 *l;
    float ammo[3];       /* L's ammo fractions last frame */
    lr_aim_mem m;
} lr_aim_slot;
static lr_aim_slot g_lr_aim[LR_AIM_SLOTS];

static lr_aim_slot *lr_aim_slot_of(u8 *l, int add)
{
    u32 h = ((u32)l >> 4) * 2654435761u, spare = LR_AIM_SLOTS;
    for (u32 i = 0; i < 8; i++) {
        u32 k = (h + i) & (LR_AIM_SLOTS - 1);
        if (g_lr_aim[k].l == l) return &g_lr_aim[k];
        if (!g_lr_aim[k].l && spare == LR_AIM_SLOTS) spare = k;
    }
    if (!add) return 0;
    lr_aim_slot *s = &g_lr_aim[spare != LR_AIM_SLOTS ? spare : h & (LR_AIM_SLOTS - 1)];
    memset(s, 0, sizeof *s);
    s->l = l;
    memcpy(s->ammo, l + LR_L_AMMO, sizeof s->ammo);
    return s;
}

static void lr_aim_forget(u8 *l)
{
    lr_aim_slot *s = lr_aim_slot_of(l, 0);
    if (s) s->l = 0;
}

/* The game hid its aiming icon (nothing engaged): the next aim starts over. */
static void lr_aim_idle(u8 *l)
{
    lr_aim_slot *s = l ? lr_aim_slot_of(l, 0) : 0;
    if (s) s->m.init = 0;
}

/* The tile's state for label L (lr_aim_step). aim: the game's own aim progress, used without a sim record. */
static lr_aim_out lr_aim_state(u8 *l, float aim)
{
    lr_aim_out o = {aim >= 1 ? 1 : aim, 0, 0, 0};
    lr_aim_slot *s = l ? lr_aim_slot_of(l, 1) : 0;
    if (!s) return o;
    lr_aim_in in;
    memset(&in, 0, sizeof in);
    in.now = sim_now();
    in.ms = GetTickCount();
    in.aim = aim;
    const float *a = (const float *)(l + LR_L_AMMO);
    for (int i = 0; i < 3; i++) {
        if (a[i] >= 0 && s->ammo[i] >= 0 && a[i] < s->ammo[i]) in.ammo_drop = 1;
        s->ammo[i] = a[i];
    }
    lr_wpn_rec w;
    if (lr_wpn_get((u32)l, &w) && in.now >= 0 && in.now - w.written < 2 && in.now + 1 >= w.written &&
        w.d.target != LR_NO_TARGET) {
        in.rec = 1;
        in.target = w.d.target; in.turret = w.d.turret; in.tstate = w.d.tstate; in.rounds = w.d.rounds;
        in.aim_start = w.d.aim_start; in.aim_end = w.d.aim_end;
    }
    o = lr_aim_step(&s->m, &in);
    if (o.shot) g_lr_n[LR_SHOTS]++;
    return o;
}

static void lr_icon(u8 *icon, void *ctx)
{
    u8 *k = lp_owner(icon), *a = 0;
    if (!k) return;
    for (int i = 0; i < 2 && !a; i++) {
        u8 *t = *(u8 **)(k + (i ? LR_K_AIM2 : LR_K_AIM));
        if (readable(t, LR_AIM_LEFT + 4) && *(u32 *)t == LR_AIM_VT) a = t;
    }
    if (!a || !*(u32 *)(a + LR_AIM_TEX0) || !*(u32 *)(a + LR_AIM_TEX1)) { lr_aim_idle(lr_label(k)); return; }
    g_lr_n[LR_AIM]++;
    /* The game's ring is min(aim, reload) (setter 0x11CC07C); the aim alone is L+0x10C, 0..100. */
    u8 *l = lr_label(k);
    float aim = l ? (float)*(const int *)(l + LR_L_AIM) * 0.01f : 1 - *(float *)(a + LR_AIM_LEFT);
    if (!(aim >= 0)) aim = 0;
    if (aim > 0.999f) aim = 1;
    lr_aim_out st = lr_aim_state(l, aim);
    pdraw d;
    if (!lr_begin(k, ctx, &d)) return;
    /* Design slot: 17 px wide, 4 px left of the plate, the tile centred on the plate's height. Merged labels sit side
     * by side, so there the tile goes where vanilla puts its merged aiming icon [K+0xF0]: centred above the plate,
     * 4 px up. The icon being drawn tells which: merged labels draw their compact icon [K+0xE8]. */
    const float *r = lr_plate_rect(k);
    float u = lr_unit(r[3] - r[1]), sz = lr_px(17 * u), x0, y0;
    if (*(u8 **)(k + LR_K_ICON2) == icon) {
        x0 = snap((r[0] + r[2] - sz) / 2);
        y0 = snap(r[1] - 4 * u) - sz;
    } else {
        x0 = snap(r[0] - 4 * u) - sz;
        y0 = snap((r[1] + r[3] - sz) / 2);
    }
    lr_lock_tile(&d, x0, y0, sz, st.p, st.flashing, st.dimmed, u);
    lr_end(&d);
}

static void THISCALL lr_aim_draw(void *a, void *ctx)
{
    if (!g_label_redesign) ((fn_panel_draw)LR_AIM_DRAW)(a, ctx);
}

/* ---- crit line ---- */

static float lr_text_w(const pf_size *f, const char *s)
{
    float w = 0;
    for (; *s; s++) w += pf_glyph_for(f, *s)->adv16 / 16.0f;
    return w;
}

static const char *const lr_evac_word[5] = {0, "BINGO", "WINCHESTER", "CRIT", "EVAC"};

/* The crit line's words for L, and their colours. An evacuating plane shows only its reason, in white. Otherwise
 * ROUT or STUNROUT first in red when there are no stun stripes to show it, then the crit words, each in its kind's
 * colour (lr_crit_col). Crit entries are {key, text handle, seconds left (float), timed byte};
 * the sim rebuilds them each tick as expiry - now (0xC59AB0) and the commit copies them to L unconditionally
 * (0x9B59A9). Timed crits get "WORD 23s", rounded up so the last second doesn't read 0; a word shared by several crits
 * shows the longest timer. */
static u32 lr_line_text(const u8 *l, char text[LR_LINE_MAX][24], u32 col[LR_LINE_MAX])
{
    u32 evac = *(const u32 *)(l + LR_L_EVAC), nw = 0;
    if (evac >= 1 && evac <= 4) {
        col[0] = GP_TEXT_15;
        memcpy(text[0], lr_evac_word[evac], slen(lr_evac_word[evac]) + 1);
        return 1;
    }
    if (l[LR_L_ROUTED] && !g_label_stun_stripes) {   /* with stripes, rout is red stripes on the plate */
        const char *w = l[LR_L_STUNNED] ? "STUNROUT" : "ROUT";
        col[nw] = GP_TEXT_6;
        memcpy(text[nw++], w, slen(w) + 1);
    }
    u32 n = *(const u32 *)(l + LP_L_CRITS) & 0x7FFFFFF;
    const u32 *e = *(const u32 *const *)(l + LP_L_CRITS + 4);
    if (!n || n > 32 || !readable(e, 16 * n)) return nw;
    u32 kinds[LR_LINE_MAX - 1];
    float secs[LR_LINE_MAX - 1];
    u32 nc = 0;
    for (u32 i = 0; i < n; i++, e += 4) {
        u32 k = e[0] < LR_CRIT_KEYS ? g_lr_crit_kind[e[0]] : 0;
        if (k >= LR_CRIT_KINDS || !lr_crit_word[k]) continue;
        float t = -1;   /* untimed */
        if (*(const u8 *)(e + 3) && *(const float *)(e + 2) >= 0) t = *(const float *)(e + 2);
        u32 j = 0;
        while (j < nc && kinds[j] != k) j++;
        if (j == nc) { if (nc == LR_LINE_MAX - 1) continue; kinds[nc] = k; secs[nc++] = t; }
        else if (t > secs[j]) secs[j] = t;
    }
    for (u32 i = 0; i < nc; i++) {
        sbuf b = {{0}, 0};
        sb_s(&b, lr_crit_word[kinds[i]]);
        if (secs[i] >= 0) {
            int t = (int)secs[i];
            if (t < secs[i] || t == 0) t++;
            if (t > 9999) t = 9999;
            sb_s(&b, " "); sb_i(&b, t); sb_s(&b, "s");
        }
        col[nw] = lr_crit_col[kinds[i]];
        memcpy(text[nw++], b.b, b.n + 1);   /* at most "-HANDL 9999s" */
    }
    return nw;
}

/* One line centred above the plate r, words joined by dots, with a 1 px dark shadow. */
static void lr_line_draw(pdraw *d, const float *r, float u, char text[LR_LINE_MAX][24], u32 n, const u32 col[LR_LINE_MAX])
{
    const pf_size *f = pf_num(pf_pick(11 * u));   /* tabular digits: a ticking "12s" keeps the line still */
    float dot = lr_px(2 * u), sp = lr_px(3 * u), total = 0;
    for (u32 i = 0; i < n; i++) total += lr_text_w(f, text[i]) + (i ? 2 * sp + dot : 0);
    float left = snap((r[0] + r[2]) / 2 - total / 2), base = snap(r[1] - 3 * u - f->descent);
    float dy = snap(base - f->ascent * 0.35f - dot / 2);
    for (int pass = 0; pass < 2; pass++) {   /* shadow, then the text */
        float o = pass ? 0 : 1, x = left + o;
        for (u32 i = 0; i < n; i++) {   /* a dot takes the colour of the word before it */
            if (i) { pd_rect(d, x + sp, dy + o, x + sp + dot, dy + o + dot, pass ? col[i - 1] : GP_BLOCK_29); x += 2 * sp + dot; }
            x = pd_text(d, f, x, base + o, text[i], pass ? col[i] : GP_BLOCK_29);
        }
    }
}

/* The crit list itself draws nothing: the plate wrapper draws the line, crits or not. */
static void THISCALL lr_crits_draw(void *list, void *ctx)
{
    if (!g_label_redesign) ((fn_panel_draw)LR_CRITS_DRAW)(list, ctx);
}

/* ---- status slot: STUNNED / ROUT / STUNROUT / evacuation ---- */

/* Whether a status text (kind 0xC or 0xE) is hidden. With stun stripes, STUNNED / ROUT / STUNROUT are the white /
 * red stripes, so every stun/rout text is hidden, also while its hide event is still pending after recovery. slot:
 * the full label's status slot with the crit line on; the evacuation reason is on the line, and without stripes so
 * is ROUT / STUNROUT, leaving STUNNED to show only while stunned and not routed (no stale ROUT after recovery). */
static int lr_status_hidden(u32 kind, int slot, int routed, int stunned)
{
    if (slot) return kind == LR_TEXT_EVAC || g_label_stun_stripes || routed || !stunned;
    return kind == LR_TEXT_STATUS && g_label_stun_stripes;
}

/* Whether the redesign hides this status text; *hidden stays 0 when it does not know. */
static void lr_text_hide(void *t, u32 kind, int *hidden)
{
    u8 *k = lp_owner(t), *l = k ? lr_label(k) : 0;
    int slot = g_label_crit_line && k && *(void **)(k + LR_K_STATUS) == t;
    if (l && lr_status_hidden(kind, slot, l[LR_L_ROUTED], l[LR_L_STUNNED])) { g_lr_n[LR_STATUS_HIDDEN]++; *hidden = 1; }
}

static void THISCALL lr_text_draw(void *t, void *ctx)
{
    u32 kind = *(u32 *)((u8 *)t + LR_TEXT_KIND);
    if (g_label_redesign && (kind == LR_TEXT_STATUS || kind == LR_TEXT_EVAC)) {
        int hidden = 0;   /* in memory: the guarded call may be cut short, which leaves it 0 and the text drawn */
        WG_GUARD(WF_LABELS) { lr_text_hide(t, kind, &hidden); }
        if (hidden) return;
    }
    ((fn_panel_draw)LR_TEXT_DRAW)(t, ctx);
}

/* Merged labels show stun / rout as an icon above the plate (TCriticalIcon kind 0xC, [K+0xF4]); the stun stripes
 * show it on the plate instead. The minor-crit icon below (kind 0xD) stays vanilla's. */
static void THISCALL lr_criticon_draw(void *c, void *ctx)
{
    if (*(u32 *)((u8 *)c + LR_CRITICON_KIND) == LR_CRITICON_STUN) { g_lr_n[LR_STATUS_HIDDEN]++; return; }
    ((fn_panel_draw)LR_CRITICON_DRAW)(c, ctx);
}

/* ---- install ---- */

/* Code and data the redesign relies on, checked where the game itself uses them. */
static int lr_checks(void)
{
    static const u8 c_regen[64] = {0x8B, 0x86, 0x44, 0x02, 0x00, 0x00, 0x8B, 0x48, 0x10, 0x2B, 0x48, 0x14, 0xA1, 0x0C, 0x6C, 0x02, 0x02, 0x8B, 0x50, 0x1C, 0x3B, 0xCA, 0x7F, 0x0F, 0x8B, 0x40, 0x20, 0x8B, 0xD1, 0x3B, 0xC8, 0x0F, 0x4C, 0xD0, 0xA1, 0x0C, 0x6C, 0x02, 0x02, 0x8B, 0x48, 0x18, 0x0F, 0x57, 0xD2, 0x8B, 0x40, 0x2C, 0x03, 0xCA, 0xF3, 0x0F, 0x10, 0x8E, 0x90, 0x01, 0x00, 0x00, 0x0F, 0x2F, 0xCA, 0x8B, 0x04, 0x88};  /* 0xCA0637: G, table index */
    static const u8 c_unstun[92] = {0xF3, 0x0F, 0x10, 0x05, 0x48, 0xE0, 0x93, 0x01, 0x8B, 0xCE, 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x0C, 0xE8, 0xBC, 0x26, 0xFB, 0xFF, 0x8B, 0xC8, 0xE8, 0xE5, 0x25, 0xDD, 0xFF, 0x83, 0xF8, 0x01, 0x75, 0x0B, 0x8B, 0x44, 0x24, 0x08, 0x66, 0x0F, 0x6E, 0x40, 0x48, 0xEB, 0x13, 0x83, 0xF8, 0x03, 0x74, 0x05, 0x83, 0xF8, 0x04, 0x75, 0x12, 0x8B, 0x44, 0x24, 0x08, 0x66, 0x0F, 0x6E, 0x40, 0x34, 0x0F, 0x5B, 0xC0, 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x0C, 0xF3, 0x0F, 0x10, 0x47, 0x08, 0xF3, 0x0F, 0x5C, 0x86, 0xCC, 0x01, 0x00, 0x00, 0x0F, 0x2F, 0x44, 0x24, 0x0C, 0x72, 0x3B};  /* 0xCA070F: duration, start, now */
    static const u8 c_crit1[35] = {0x8B, 0x8B, 0x80, 0x00, 0x00, 0x00, 0x89, 0x4C, 0x24, 0x18, 0xD9, 0x5C, 0x24, 0x1C, 0x85, 0xC9, 0x0F, 0x84, 0xD7, 0x01, 0x00, 0x00, 0x8D, 0x2C, 0xCD, 0xF8, 0xFF, 0xFF, 0xFF, 0x0F, 0x57, 0xD2, 0x8B, 0x43, 0x7C};  /* 0xC59AC4: {expiry, effect} list */
    static const u8 c_crit2[33] = {0x8B, 0x74, 0x28, 0x04, 0x8B, 0x4E, 0x18, 0x8B, 0xC1, 0x8B, 0x56, 0x1C, 0x0B, 0xC2, 0x74, 0x04, 0xB0, 0x01, 0xEB, 0x02, 0x32, 0xC0, 0x84, 0xC0, 0x0F, 0x84, 0x0D, 0x01, 0x00, 0x00, 0x8B, 0x7E, 0x20};  /* 0xC59B78: key = effect+0x20 */
    static const u8 c_dtor[10] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0x70, 0xBB, 0x80, 0x01};  /* 0x9B2DB0 */
    static const u8 c_fb[37] = {0x8B, 0xAF, 0x14, 0x01, 0x00, 0x00, 0x85, 0xED, 0x0F, 0x84, 0xC6, 0x00, 0x00, 0x00, 0x8D, 0x9F, 0xF4, 0x00, 0x00, 0x00, 0x8D, 0xB7, 0xB4, 0x00, 0x00, 0x00, 0x66, 0x66, 0x66, 0x0F, 0x1F, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00};  /* 0x11BD58B: F list */
    static const u8 c_fbcount[9] = {0x8B, 0x87, 0xF0, 0x00, 0x00, 0x00, 0x8D, 0x8F, 0xB0};  /* 0x11B5B8C: live list count */
    static const u8 c_fbrefill[4] = {0x80, 0x78, 0x05, 0x00};  /* 0x11B5CD2: entry +5 selects refill texture */
    static const u8 c_aimdraw[22] = {0x83, 0x7E, 0x74, 0x00, 0x0F, 0x84, 0x06, 0x01, 0x00, 0x00, 0x83, 0x7E, 0x78, 0x00, 0x0F, 0x84, 0xFC, 0x00, 0x00, 0x00, 0x8B, 0xCE};  /* 0x11BCC65 */
    static const u8 c_aimset[27] = {0x8B, 0x0F, 0x8B, 0x47, 0x0C, 0x89, 0x4D, 0x94, 0x8B, 0x89, 0xD4, 0x00, 0x00, 0x00, 0x8B, 0x40, 0x48, 0x89, 0x45, 0x98, 0x39, 0x41, 0x78, 0x74, 0x0D, 0x6A, 0x00};  /* 0x11BA5C7: K+0xD4 */
    static const u8 c_aimval[29] = {0x8B, 0x0F, 0xF3, 0x0F, 0x11, 0x47, 0x14, 0x8B, 0x81, 0xD4, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x11, 0x40, 0x7C, 0x8B, 0x81, 0xF0, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x11, 0x40, 0x7C};  /* 0x11BA656: +0x7C */
    static const u8 c_kind[6] = {0xFF, 0xB6, 0xB4, 0x00, 0x00, 0x00};   /* 0x11BD8A6: text draw pushes its kind */
    static const u8 c_unit[56] = {0x0F, 0x84, 0xF0, 0x00, 0x00, 0x00, 0x8B, 0x44, 0x24, 0x08, 0x0F, 0xB7, 0x10, 0x3B, 0x51, 0x08, 0x0F, 0x83, 0xE0, 0x00, 0x00, 0x00, 0x8B, 0x41, 0x04, 0x56, 0x8B, 0x34, 0x90, 0x85, 0xF6, 0x75, 0x17, 0x3B, 0x51, 0x10, 0x0F, 0x83, 0xCB, 0x00, 0x00, 0x00, 0x8B, 0x41, 0x0C, 0x8B, 0x34, 0x90, 0x85, 0xF6, 0x0F, 0x84, 0xBD, 0x00, 0x00, 0x00};  /* 0xBFE087: unit lookup */
    static const u8 c_ustun[13] = {0x80, 0xBE, 0xC7, 0x01, 0x00, 0x00, 0x00, 0x74, 0x04, 0xC6, 0x47, 0x18, 0x01};  /* 0xBFE161: stun flag into rec+0x18 */
    static const u8 c_lrec[8] = {0x8B, 0x06, 0x3B, 0x81, 0xAC, 0x00, 0x00, 0x00};  /* 0xC01993: rec vs L+0xAC */
    static const u8 c_xroot[6] = {0x8B, 0x8E, 0x08, 0x01, 0x00, 0x00};  /* 0x11BE80E: X draw reads its root [X+0x108] */
    static const u8 c_fbdirty[35] = {0x80, 0xBF, 0x3C, 0x01, 0x00, 0x00, 0x00, 0x0F, 0x84, 0x18, 0x03, 0x00, 0x00, 0xC6, 0x87, 0x3C, 0x01, 0x00, 0x00, 0x00, 0xE8, 0xAD, 0xDC, 0xF0, 0xFF, 0xC7, 0x87, 0x14, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};  /* 0x11B5A5A: rebuild flag, cache count */
    static const u8 c_evac[6] = {0xFF, 0xB7, 0xB4, 0x01, 0x00, 0x00};   /* 0x9B4E7B: push [L+0x1B4] (evac setter) */
    static const u8 c_slot[6] = {0x89, 0x8B, 0xDC, 0x00, 0x00, 0x00};   /* 0x11B1D8F: K+0xDC = status slot */
    static const u8 c_slotk[2] = {0x6A, 0x0C};                          /* 0x11B1D64: built as kind 0xC */
    static const u8 c_evslot[6] = {0x8B, 0x88, 0xDC, 0x00, 0x00, 0x00}; /* 0x11BB183: event 0xF uses K+0xDC */
    static const u8 c_evkind[10] = {0xC7, 0x81, 0xB4, 0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x00};  /* 0x11BB1B6: kind 0xE */
    static const u8 c_full[6] = {0x8B, 0x8F, 0xB8, 0x00, 0x00, 0x00};   /* 0x11BE748: merged hides [K+0xB8] */
    static const u8 c_fullhide[4] = {0x80, 0x61, 0x26, 0xFE};           /* 0x11BE757: and [ecx+0x26],~1 */
    static const u8 c_vis[7] = {0x8A, 0x46, 0x26, 0xA8, 0x01, 0x74, 0x31};  /* 0x10C4BD9: children drawn while +0x26 bit 0 */
    static const u8 c_icon2[6] = {0x89, 0x8B, 0xE8, 0x00, 0x00, 0x00};  /* 0x11B2124: K+0xE8 = compact unit icon */
    static const u8 c_cikind[3] = {0x89, 0x47, 0x74};                   /* 0x11ADDA9: TCriticalIcon kind at +0x74 */
    static const u8 c_cistun[2] = {0x6A, 0x0C};                         /* 0x11B22DC: K+0xF4 built as kind 0xC */
    static const u8 c_ciset[6] = {0x89, 0x8B, 0xF4, 0x00, 0x00, 0x00};  /* 0x11B2307: K+0xF4 */
    static const u8 c_cishow[6] = {0x8B, 0x88, 0xF4, 0x00, 0x00, 0x00}; /* 0x11BAE0C: event 0xD (stun / rout) shows it */
    if (!bytes_match(0x11B2124, c_icon2, 6) || !bytes_match(0x11ADDA9, c_cikind, 3) ||
        !bytes_match(0x11B22DC, c_cistun, 2) || !bytes_match(0x11B2307, c_ciset, 6) ||
        !bytes_match(0x11BAE0C, c_cishow, 6) || *(u32 *)(LR_CRITICON_VT + 8) != LR_CRITICON_DRAW)
        return 0;
    if (!bytes_match(0x9B4E7B, c_evac, 6) || !bytes_match(0x11B1D8F, c_slot, 6) || !bytes_match(0x11B1D64, c_slotk, 2) ||
        !bytes_match(0x11BB183, c_evslot, 6) || !bytes_match(0x11BB1B6, c_evkind, 10) ||
        !bytes_match(0x11BE748, c_full, 6) || !bytes_match(0x11BE757, c_fullhide, 4) ||
        !bytes_match(0x10C4BD9, c_vis, 7))
        return 0;
    if (!bytes_match(0x11B5A5A, c_fbdirty, 35)) return 0;
    if (!bytes_match(0xCA0637, c_regen, 64) || !bytes_match(0xCA070F, c_unstun, 92) ||
        !bytes_match(0xC59AC4, c_crit1, 35) || !bytes_match(0xC59B78, c_crit2, 33) ||
        !bytes_match(LR_LABEL_DTOR, c_dtor, 10) || !bytes_match(0x11BD58B, c_fb, 37) ||
        !bytes_match(0x11B5B8C, c_fbcount, 9) || !bytes_match(0x11B5CD2, c_fbrefill, 4) ||
        !bytes_match(0x11BCC65, c_aimdraw, 22) || !bytes_match(0x11BA5C7, c_aimset, 27) ||
        !bytes_match(0x11BA656, c_aimval, 29) || !bytes_match(0x11BD8A6, c_kind, 6) ||
        !bytes_match(0xBFE087, c_unit, 56) || !bytes_match(0xBFE161, c_ustun, 13) ||
        !bytes_match(0xC01993, c_lrec, 8) || !bytes_match(0x11BE80E, c_xroot, 6))
        return 0;
    if (*(u32 *)LP_LABEL_VT != LR_LABEL_DTOR || *(u32 *)(LR_FEEDBACK_VT + 8) != LR_FEEDBACK_DRAW ||
        *(u32 *)(LR_AIM_VT + 8) != LR_AIM_DRAW || *(u32 *)(LR_CRITS_VT + 8) != LR_CRITS_DRAW ||
        *(u32 *)(LR_TEXT_VT + 8) != LR_TEXT_DRAW)
        return 0;
    for (u32 j = 1; j < 16; j++) if (*(u32 *)lr_crit_vt[j] != lr_crit_vt0[j]) return 0;
    return 1;
}


static void install_labels(void)
{
    if (!g_label_redesign) return;
    /* Function heads, the vtable slots we replace, and the offsets the redesign relies on, checked in the game's code. */
    static const u8 c_icon[10] = {0x51, 0x56, 0x8B, 0xF1, 0x8B, 0x86, 0xB8, 0x00, 0x00, 0x00};
    static const u8 c_update[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};
    static const u8 c_xrect[6] = {0x89, 0x86, 0x64, 0x01, 0x00, 0x00};              /* mov [esi+0x164],eax */
    static const u8 c_xroot[6] = {0x8B, 0x8E, 0x08, 0x01, 0x00, 0x00};              /* mov ecx,[esi+0x108] */
    static const u8 c_child[5] = {0xE8, 0x47, 0x60, 0xF0, 0xFF};                    /* call 0x10C48D0 */
    static const u8 c_ctx[14] = {0xC7, 0x45, 0x80, 0x03, 0x00, 0x00, 0x00,          /* new ctx +0x30 = 3 */
                                 0xC7, 0x45, 0x84, 0x00, 0x00, 0x00, 0x00};         /*         +0x34 = 0 */
    static const u8 c_style[21] = {0x8B, 0x86, 0xB0, 0x00, 0x00, 0x00, 0x8B, 0x80, 0xB0, 0x00, 0x00, 0x00,
                                   0x8B, 0x48, 0x30, 0x8B, 0x41, 0x10, 0x8B, 0x49, 0x44};  /* 0x11B6EE8 style chain */
    static const u8 c_crits[6] = {0x8D, 0x87, 0xA4, 0x01, 0x00, 0x00};              /* lea eax,[edi+0x1a4] */
    static const u8 c_critsz[6] = {0x81, 0xE7, 0xFF, 0xFF, 0xFF, 0x07};             /* 0x11CC29B count mask */
    static const u8 c_call1[5] = {0xE8, 0xA3, 0x8C, 0xFF, 0xFF};                    /* call 0x11B7170 */
    static const u8 c_call2[5] = {0xE8, 0xA5, 0x89, 0xFF, 0xFF};                    /* call 0x11B7170 */
    static const u8 c_plate[7] = {0x83, 0xEC, 0x14, 0x53, 0x56, 0x8B, 0xF1};        /* PlateDraw head */
    if (!bytes_match(LP_ICON_DRAW, c_icon, 10) || !bytes_match(LP_LABEL_UPDATE, c_update, 5) ||
        !bytes_match(0x11BE863, c_xrect, 6) || !bytes_match(0x11BE80E, c_xroot, 6) ||
        !bytes_match(0x11BE884, c_child, 5) || !bytes_match(0x10C49A1, c_ctx, 14) ||
        !bytes_match(0x11B6EE8, c_style, 21) ||
        !bytes_match(0x9B4E5C, c_crits, 6) || !bytes_match(0x11CC29B, c_critsz, 6) ||
        !bytes_match(LP_PLATE_CALL1, c_call1, 5) || !bytes_match(LP_PLATE_CALL2, c_call2, 5) ||
        !bytes_match(LP_PLATE_DRAW, c_plate, 7) ||
        *(u32 *)(LP_ICON_VT + 8) != LP_ICON_DRAW || *(u32 *)(LP_LABEL_VT + 0x14) != LP_LABEL_UPDATE) {
        log_s("wgmod: label redesign disabled (expected WarGame3.exe build 131544)\n");
        g_label_redesign = 0;
        return;
    }
    if (!g_pd_freq) QueryPerformanceFrequency(&g_pd_freq);
    if (!lr_checks()) {
        log_s("wgmod: label redesign disabled (expected WarGame3.exe build 131544)\n");
        g_label_redesign = 0;
        return;
    }
    if (g_label_stun_stripes && !g_label_crit_line) {
        g_label_stun_stripes = 0;
        log_s("wgmod: label redesign: stun stripes off (they need crit_line=1)\n");
    }
    /* Shared plumbing: the plate draw also maps each label's elements (lr_scan), which the tiles and crit line use. */
    patch_u32(LP_PLATE_CALL1 + 1, (u32)lp_plate_draw - (LP_PLATE_CALL1 + 5));
    patch_u32(LP_PLATE_CALL2 + 1, (u32)lp_plate_draw - (LP_PLATE_CALL2 + 5));
    patch_u32(LP_LABEL_VT + 0x14, (u32)lp_update);
    patch_u32(LP_LABEL_VT, (u32)lr_label_dtor);
    if (g_label_tiles) patch_u32(LR_FEEDBACK_VT + 8, (u32)lr_feedback_draw);
    if (g_label_lock_tile) {
        patch_u32(LP_ICON_VT + 8, (u32)lp_icon_draw);
        patch_u32(LR_AIM_VT + 8, (u32)lr_aim_draw);
        /* The turret lookup in 0xBFDF20 (M+0x20 turrets, 0x5BA420 = T+0x1B4) and T's UI copy (0xD8FD3E). */
        static const u8 h_wunit[7] = {0x8B, 0x4C, 0x24, 0x04, 0x83, 0x39, 0x00};   /* mov ecx,[esp+4]; cmp dword [ecx],0 */
        static const u8 h_wlbl[6] = {0x55, 0x8B, 0x69, 0x10, 0x85, 0xED};          /* push ebp; mov ebp,[ecx+0x10]; test */
        static const u8 c_wtur[6] = {0x8B, 0x70, 0x20, 0x8B, 0x40, 0x24};          /* 0xBFDF5F */
        static const u8 c_wui[7] = {0x8D, 0x81, 0xB4, 0x01, 0x00, 0x00, 0xC3};     /* 0x5BA420 */
        static const u8 c_tpub[18] = {0x8B, 0xB3, 0x80, 0x00, 0x00, 0x00, 0x8B, 0xBB, 0x84, 0x00, 0x00, 0x00,
                                      0x89, 0xBB, 0xB4, 0x01, 0x00, 0x00};         /* 0xD8FD3E */
        static const u8 c_ttgt[7] = {0x83, 0xBE, 0x20, 0x01, 0x00, 0x00, 0xFF};     /* 0xD891F1 cmp [esi+0x120],-1 */
        static const u8 c_taim[18] = {0xD9, 0x5B, 0x28, 0xE8, 0x6B, 0x27, 0xE2, 0xFF, 0xD9, 0x5B, 0x2C,
                                      0xC7, 0x83, 0x84, 0x00, 0x00, 0x00, 0x02};   /* 0xD8DD5D end, start, state 2 */
        static const u8 c_twpn[16] = {0x8B, 0x53, 0x24, 0x33, 0xC0, 0x85, 0xD2, 0x74, 0x19, 0x8B, 0x4B, 0x20,
                                      0x66, 0x90, 0x3B, 0xCE};                     /* 0xD8FD62 weapons, count */
        static const u8 c_wlast[5] = {0xF3, 0x0F, 0x11, 0x46, 0x30};               /* 0xCD75DA W+0x30 = last shot */
        if (bytes_match(0xBFDF5F, c_wtur, 6) && bytes_match(0x5BA420, c_wui, 7) && bytes_match(0xD8FD3E, c_tpub, 18) &&
            bytes_match(0xD891F1, c_ttgt, 7) && bytes_match(0xD8DD5D, c_taim, 18) && bytes_match(0xD8FD62, c_twpn, 16) &&
            bytes_match(0xD8FD75, (const u8 *)"\x83\xC1\x70", 3) && bytes_match(0xCD75DA, c_wlast, 5)) {
            orig_wpn_unit = (lr_fn_wunit)hook(LR_WPN_UNIT, h_wunit, 7, (void *)lr_wpn_unit);
            if (orig_wpn_unit) orig_wpn_label = (lr_fn_2)hook(LR_WPN_LABEL, h_wlbl, 6, (void *)lr_wpn_label);
        }
        log_s(orig_wpn_label ? "wgmod: label redesign: lock tile from the turret on\n"
                             : "wgmod: label redesign: lock tile from the turret off (game aim, shots from ammo only)\n");
    }
    if (g_label_crit_line) {
        patch_u32(LR_CRITS_VT + 8, (u32)lr_crits_draw);
        patch_u32(LR_TEXT_VT + 8, (u32)lr_text_draw);   /* the status slot's text moves to the line */
        static const u8 h_crit[5] = {0x83, 0xEC, 0x34, 0x53, 0x55};         /* sub esp,0x34; push ebx; push ebp */
        orig_crit_build = (lr_fn_2)hook(LR_CRIT_BUILD, h_crit, 5, (void *)lr_crit_build);
        log_s(orig_crit_build ? "wgmod: label redesign: crit words on\n" : "wgmod: label redesign: crit words off\n");
    }
    if (g_label_stun_stripes) {
        static const u8 h_tick[6] = {0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1};   /* sub esp,8; push esi; mov esi,ecx */
        static const u8 h_unit[7] = {0x8B, 0x4C, 0x24, 0x04, 0x83, 0x39, 0x00};   /* mov ecx,[esp+4]; cmp dword [ecx],0 */
        static const u8 h_lbl[6] = {0x57, 0x8B, 0xF9, 0x8B, 0x4F, 0x10};          /* push edi; mov edi,ecx; mov ecx,[edi+0x10] */
        orig_stun_tick = (lr_fn_2)hook(LR_STUN_TICK, h_tick, 6, (void *)lr_stun_tick);
        if (orig_stun_tick) {
            orig_dmg_unit = (lr_fn_unit)hook(LR_DMG_UNIT, h_unit, 7, (void *)lr_dmg_unit);
            if (orig_dmg_unit) orig_dmg_label = (lr_fn_2)hook(LR_DMG_LABEL, h_lbl, 6, (void *)lr_dmg_label);
        }
        log_s(orig_dmg_label ? "wgmod: label redesign: stun timer on\n" : "wgmod: label redesign: stun timer off (full stripes)\n");
        patch_u32(LR_CRITICON_VT + 8, (u32)lr_criticon_draw);
    }
    lp_buf b = {{0}, 0};
    lp_s(&b, g_panel_batch ? "wgmod: label redesign enabled:" : "wgmod: label redesign enabled (FillRect: no stripes or glyph slants):");
    if (g_label_tiles) lp_s(&b, " tiles");
    if (g_label_lock_tile) lp_s(&b, " lock_tile");
    if (g_label_crit_line) lp_s(&b, " crit_line");
    if (g_label_morale_ring) lp_s(&b, " morale_ring");
    if (g_label_stun_stripes) lp_s(&b, " stun_stripes");
    lp_end(&b);
}
