/* ------------------------------------------------------------------------------------------------ */
/* Battlefield label redesign, step 1: draw-context probe and field logger                            */
/*
 * Plan and RE map: tools/re/label-notes.md. Nothing here changes what the game shows except the probe's own
 * shapes; nothing is written to game memory.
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
 * element's +0xB0 is K (seen in game: the icons' owner chain is 0x19FF318 -> 0x1987BC0). K+0xB0 is the label's
 * descriptor (TGfxDescriptorCompanyInfoLabel, vtable 0x1987BC0), not X.
 *
 * [labels] probe=1 wraps vt[2] of CompanyLabel::TUnitIcon (vtable 0x19FF4DC, draw 0x11BE8A0) and, after the icon
 * has drawn, queues with the context the icon got:
 *   - a white bar left of the icon, the icon's height (where the aim bar will go),
 *   - an orange 2 px frame around the plate as drawn (where the morale ring will go).
 * The plate: 0x11B7170 PlateDraw(K, ctx, rect) fills and edges it, and K's children are drawn right after it. K's
 * own draw (call at 0x11BE7C6) passes the rectangle of its full layout [K+0xB8]; the merged-label loop (call at
 * 0x11BE4C8) passes a smaller rectangle for each collapsed K (K+0x148 set), while K+0x14 keeps the full size (seen
 * in game: the first probe's frame went round the full label). Both calls go through a wrapper that remembers
 * the last K and rectangle, which the icon draw that follows then uses.
 * The drawer is found the way the stack blocks find their style (0x11B6EE8): R = [[K+0xB0]+0x30], style = [R+0x44]
 * (the type the selected-unit panel keeps at P+0xC0), drawer = [[[style+4]+0xC]+0x10] (the panel's FillRect
 * drawer chain). It logs the first few contexts (matrix, rectangles, scale) and the cost every 10 s.
 *
 * [labels] dump=1 wraps vt[5] of the label instance L (TGfxInstanceCompanyInfoLabel, vtable 0x1987B48, update
 * 0x9B4930: pushes the applied fields marked dirty in L+0xC / L+0x10 through the setters into the element queue)
 * and logs L+0x50..+0x1CF: the whole block once per label, then the dwords that changed, with the dirty masks the
 * update saw, a timestamp and the unit id ([L+0x48]+8). The crit list at L+0x1A4 ({count | flags, data}, 16-byte
 * entries; 0x11CC250) is printed entry by entry. Rate limited; a skipped change shows up in the next line.
 */

#define LP_LABEL_VT     0x01987B48u   /* TGfxInstanceCompanyInfoLabel */
#define LP_LABEL_UPDATE 0x009B4930u   /* its vt[5] */
#define LP_X_VT         0x019FF3ACu   /* TUIWargame2InGameCompanyLabelContainer */
#define LP_X_ROOT       0x108         /* X -> its root element, the label K */
#define LP_XAGG_VT      0x019FF444u   /* TUIWargame2InGameCompanyLabelAggregateContainer */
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
#define LP_L_DIRTY0     0x00C
#define LP_L_DIRTY1     0x010
#define LP_L_SELPROXY   0x048
#define LP_L_CRITS      0x1A4
#define LP_L_K          0x1D8         /* L -> C; [C] = K */
#define LP_DUMP_FROM    0x050
#define LP_DUMP_WORDS   96            /* 0x50..0x1CF */

static void lr_plate(u8 *k, void *ctx, const float *r);
static void lr_icon(u8 *icon, void *ctx);
static void lr_scan(u8 *k);
static void lr_emap_unmark(u8 *k);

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

static float lp_seconds(void)
{
    static long long t0;
    long long t;
    QueryPerformanceCounter(&t);
    if (!t0) t0 = t;
    return g_pd_freq ? (float)((double)(t - t0) / (double)g_pd_freq) : 0;
}

/* ---- draw-context probe ---- */

static u32 g_lp_logged, g_lp_fail_logged, g_lp_other, g_lp_busy;
static u32 g_lp_draws, g_lp_us_sum, g_lp_us_max, g_lp_period;
static void *g_lp_seen[8];
static u8 *g_lp_plate_k;
static float g_lp_plate[4];
static u32 g_lp_no_plate;

typedef void(THISCALL *fn_plate_draw)(void *k, void *ctx, const float *rect);
static void THISCALL lp_plate_draw(void *k, void *ctx, const float *rect)
{
    ((fn_plate_draw)LP_PLATE_DRAW)(k, ctx, rect);
    g_lp_plate_k = k;
    memcpy(g_lp_plate, rect, sizeof g_lp_plate);
    if (g_label_redesign && ctx) lr_plate(k, ctx, rect);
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

static void lp_log_context(u8 *icon, u8 *k, u8 *ctx, void *drawer, float s)
{
    for (u32 i = 0; i < g_lp_logged; i++) if (g_lp_seen[i] == k) return;
    if (g_lp_logged >= sizeof g_lp_seen / sizeof g_lp_seen[0]) return;
    g_lp_seen[g_lp_logged++] = k;
    const float *m = (const float *)ctx, *ir = (const float *)(icon + LP_RECT), *kr = (const float *)(k + LP_RECT);
    lp_buf b = {{0}, 0};
    lp_s(&b, "wgmod: label probe: K "); lp_x(&b, (u32)k, 8);
    lp_s(&b, " ctx+30 "); lp_x(&b, *(u32 *)(ctx + 0x30), 8);
    lp_s(&b, " clip "); lp_x(&b, *(u32 *)(ctx + 0x34), 8);
    lp_s(&b, " scale "); lp_f(&b, s);
    lp_s(&b, " drawer "); lp_x(&b, (u32)drawer, 8);
    lp_s(&b, "\n  matrix");
    for (int i = 0; i < 12; i++) { lp_s(&b, i % 4 ? " " : " | "); lp_f(&b, m[i]); }
    lp_s(&b, "\n  icon rect"); for (int i = 0; i < 4; i++) { lp_s(&b, " "); lp_f(&b, ir[i]); }
    lp_s(&b, "  K rect"); for (int i = 0; i < 4; i++) { lp_s(&b, " "); lp_f(&b, kr[i]); }
    if (g_lp_plate_k == k) { lp_s(&b, "  plate"); for (int i = 0; i < 4; i++) { lp_s(&b, " "); lp_f(&b, g_lp_plate[i]); } }
    else lp_s(&b, "  plate unknown");
    lp_end(&b);
}

static void lp_probe(u8 *icon, u8 *ctx)
{
    long long t0, t1;
    QueryPerformanceCounter(&t0);
    u8 *k = readable(icon + LP_ELEM_K, 4) ? *(u8 **)(icon + LP_ELEM_K) : 0;
    u32 kvt = readable(k, LP_ELEM_K + 4) ? *(u32 *)k : 0;
    u8 *desc = kvt == LP_COMP_VT ? *(u8 **)(k + LP_ELEM_K) : 0;
    u32 dvt = readable(desc, 4) ? *(u32 *)desc : 0;
    if (kvt != LP_COMP_VT || dvt != LP_DESC_VT) {
        if (g_lp_other++ < 4) {
            lp_buf b = {{0}, 0};
            lp_s(&b, "wgmod: label probe: unexpected icon owner "); lp_x(&b, kvt, 8);
            lp_s(&b, " -> "); lp_x(&b, dvt, 8);
            lp_end(&b);
        }
        return;
    }
    if (!readable(ctx, 0x44)) return;
    float s = 1;
    void *drawer = lp_drawer(k, &s);
    if (!drawer) {
        if (!g_lp_fail_logged++) log_s("wgmod: label probe: no drawer behind K+0xB0 -> +0x30 -> +0x44 (style chain)\n");
        return;
    }
    if (g_pb_n) { g_lp_busy++; return; }   /* someone else's quads are queued: never mix them */
    lp_log_context(icon, k, ctx, drawer, s);

    const float *ir = (const float *)(icon + LP_RECT), *kr = g_lp_plate;
    if (g_lp_plate_k != k) { g_lp_no_plate++; kr = (const float *)(k + LP_RECT); }
    pdraw d = {drawer, ctx, s, 0};
    float gap = 2 * s, w = 3 * s, t = 2 * s;
    pd_rect(&d, ir[0] - gap - w, ir[1], ir[0] - gap, ir[3], GP_LINE_1);                  /* white */
    pd_frame(&d, kr[0] - t, kr[1] - t, kr[2] + t, kr[3] + t, t, GP_TEXT_3);               /* orange */
    int fail = g_panel_batch ? pb_flush(&d) : 0;
    g_pb_n = 0;
    if (fail) {
        lp_buf b = {{0}, 0};
        lp_s(&b, "wgmod: label probe: batch check "); lp_u(&b, (u32)fail); lp_s(&b, " failed; probe off");
        lp_end(&b);
        g_label_probe = 0;
    }
    QueryPerformanceCounter(&t1);
    u32 us = g_pd_freq ? (u32)((double)(t1 - t0) * 1000000.0 / (double)g_pd_freq) : 0;
    g_lp_draws++; g_lp_us_sum += us;
    if (us > g_lp_us_max) g_lp_us_max = us;
    /* every 10 s; the cost includes the pointer checks (IsBadReadPtr) the real feature won't repeat per frame */
    u32 tick = GetTickCount();
    if (!g_lp_period) g_lp_period = tick;
    if (tick - g_lp_period >= 10000) {
        lp_buf b = {{0}, 0};
        lp_s(&b, "wgmod: label probe over 10 s: "); lp_u(&b, g_lp_draws); lp_s(&b, " label draws, ");
        lp_u(&b, g_lp_us_sum); lp_s(&b, " us total, max "); lp_u(&b, g_lp_us_max); lp_s(&b, " us for one label");
        if (g_lp_busy) { lp_s(&b, ", "); lp_u(&b, g_lp_busy); lp_s(&b, " skipped (queue busy)"); }
        if (g_lp_no_plate) { lp_s(&b, ", "); lp_u(&b, g_lp_no_plate); lp_s(&b, " without a plate rectangle"); }
        lp_end(&b);
        g_lp_draws = g_lp_us_sum = g_lp_us_max = g_lp_busy = g_lp_no_plate = 0;
        g_lp_period = tick;
    }
}

static void THISCALL lp_icon_draw(void *icon, void *ctx)
{
    ((fn_panel_draw)LP_ICON_DRAW)(icon, ctx);
    if (g_label_probe && ctx) lp_probe(icon, ctx);
    if (g_label_redesign && ctx) lr_icon(icon, ctx);
}

/* ---- field logger ---- */

#define LP_SLOTS 1024
typedef struct { void *l; u32 n, seen; u32 w[LP_DUMP_WORDS]; } lp_slot;
static lp_slot g_lp_slot[LP_SLOTS];
static u32 g_lp_labels, g_lp_sec, g_lp_lines, g_lp_skipped, g_lp_full;

static int lp_budget(void)   /* at most 60 lines a second */
{
    u32 now = GetTickCount();
    if (now - g_lp_sec >= 1000) {
        if (g_lp_skipped) {
            lp_buf b = {{0}, 0};
            lp_s(&b, "wgmod: label dump: "); lp_u(&b, g_lp_skipped); lp_s(&b, " changes held back (rate limit)");
            lp_end(&b);
        }
        g_lp_sec = now; g_lp_lines = 0; g_lp_skipped = 0;
    }
    if (g_lp_lines >= 60) { g_lp_skipped++; return 0; }
    g_lp_lines++;
    return 1;
}

static lp_slot *lp_find(void *l)
{
    u32 h = ((u32)l >> 4) * 2654435761u;
    for (u32 i = 0; i < 32; i++) {
        lp_slot *s = &g_lp_slot[(h + i) & (LP_SLOTS - 1)];
        if (s->l == l) return s;
        if (!s->l) { s->l = l; s->n = ++g_lp_labels; return s; }
    }
    if (!g_lp_full++) log_s("wgmod: label dump: table full, some labels not logged\n");
    return 0;
}

static void lp_head(lp_buf *b, u8 *l, lp_slot *s, u32 d0, u32 d1)
{
    lp_s(b, "wgmod: label "); lp_u(b, s->n); lp_s(b, " t="); lp_f(b, lp_seconds());
    u8 *sel = *(u8 **)(l + LP_L_SELPROXY);
    lp_s(b, " id="); if (readable(sel, 12)) lp_x(b, *(u32 *)(sel + 8), 8); else lp_s(b, "-");
    lp_s(b, " dirty="); lp_x(b, d0, 8); lp_s(b, "/"); lp_x(b, d1, 8);
}

static void lp_crits(lp_buf *b, u8 *l)
{
    u32 n = *(u32 *)(l + LP_L_CRITS) & 0x7FFFFFF;
    const u32 *e = *(const u32 **)(l + LP_L_CRITS + 4);
    lp_s(b, " crits="); lp_u(b, n);
    if (!n || n > 32 || !readable(e, 16 * n)) return;
    for (u32 i = 0; i < n && i < 6; i++, e += 4) {
        lp_s(b, i ? " " : " [");
        for (int j = 0; j < 4; j++) { if (j) lp_s(b, ","); lp_x(b, e[j], 8); }
    }
    lp_s(b, "]");
}

static void lp_dump(u8 *l, u32 d0, u32 d1)
{
    lp_slot *s = lp_find(l);
    if (!s) return;
    const u32 *w = (const u32 *)(l + LP_DUMP_FROM);
    int fresh = !s->seen;
    u32 changed = fresh;
    for (u32 i = 0; i < LP_DUMP_WORDS; i++) changed += w[i] != s->w[i];
    if (!changed) return;
    if (!lp_budget()) return;   /* the snapshot stays old, so the next line shows the change */

    lp_buf b = {{0}, 0};
    lp_head(&b, l, s, d0, d1);
    if (fresh) {
        u8 *c = *(u8 **)(l + LP_L_K);
        u8 *k = readable(c, 4) ? *(u8 **)c : 0;
        lp_s(&b, " new K="); lp_x(&b, (u32)k, 8);
        if (readable(k, 4) && *(u32 *)k != LP_COMP_VT) { lp_s(&b, " (vtable "); lp_x(&b, *(u32 *)k, 8); lp_s(&b, ")"); }
        for (u32 i = 0; i < LP_DUMP_WORDS; i++) {
            if (i % 8 == 0) { lp_s(&b, "\n  +"); lp_x(&b, LP_DUMP_FROM + 4 * i, 3); lp_s(&b, ":"); }
            lp_s(&b, " "); lp_x(&b, w[i], 8);
        }
        lp_s(&b, "\n ");
    } else {
        u32 shown = 0;
        for (u32 i = 0; i < LP_DUMP_WORDS && shown < 40; i++) {
            if (w[i] == s->w[i]) continue;
            shown++;
            lp_s(&b, " +"); lp_x(&b, LP_DUMP_FROM + 4 * i, 3); lp_s(&b, ":");
            lp_x(&b, s->w[i], 8); lp_s(&b, ">"); lp_x(&b, w[i], 8);
        }
    }
    u32 ci = (LP_L_CRITS - LP_DUMP_FROM) / 4;
    if (fresh || w[ci] != s->w[ci] || w[ci + 1] != s->w[ci + 1]) lp_crits(&b, l);
    lp_end(&b);
    memcpy(s->w, w, sizeof s->w);
    s->seen = 1;
}

static void THISCALL lp_update(void *l)
{
    u32 d0 = *(u32 *)((u8 *)l + LP_L_DIRTY0), d1 = *(u32 *)((u8 *)l + LP_L_DIRTY1);
    ((fn_void)LP_LABEL_UPDATE)(l);   /* also runs the morale-colour hook when that is on */
    if (g_label_redesign) {          /* K -> L for the redesign's draws (the morale-colour hook does the same) */
        u8 *c = *(u8 **)((u8 *)l + LP_L_K);
        if (heap_ptr(c) && *(void **)c) xmap_put(*(void **)c, l);
    }
    if (g_label_dump) lp_dump(l, d0, d1);
}

/* ------------------------------------------------------------------------------------------------ */
/* Redesign ([labels] redesign=1)                                                                    */
/*
 * The user's design (label-notes.md "Redesign"): the vanilla plate, icon, stack blocks and name stay; these change.
 *
 *  - Status squares (TFeedbackIcons F, draw replaced): drawn as packed half-height tiles right of the plate, from F's
 *    own list ({index, refill byte} x8 at F+0xB0, count F+0x114), so they show exactly when vanilla's squares would
 *    (below 25 %, or being refilled; own and allied labels only). Top row shells, missiles, bullets; bottom row
 *    repair, fuel, supply. Light tile = low, green = being refilled. The panic square (2) and the minor-crit square (7)
 *    are dropped: the morale ring and the crit line say the same.
 *  - Aiming icon (TAimingIcon, draw replaced by nothing): a slim bar left of the unit icon, drawn from the icon's draw.
 *    It reads the aiming icon's own state: shown while both its textures are set (+0x74, +0x78, set by event 0x19 at
 *    0x11BA5C7, cleared by 0x1B), filled to 1 - [+0x7C] (the event value is 1 - progress, 0x11CC0CC). So it follows
 *    vanilla exactly, including "full until a new target".
 *  - Crit list (TMinorCritsList, draw replaced): one red line of short words above the plate, from L's crit list
 *    (L+0x1A4, {key, text handle, time, timed}). The key is the crit effect's [+0x20] (0xC59B96); the sim-side hook on
 *    0xC59AB0 records key -> effect class from the active effects, and each class has one word.
 *  - STUNNED text (TTextElement kind 0xC, draw wrapped): hidden while the label is stunned and not routed; ROUT and
 *    STUNROUT still show.
 *  - Plate (the plate-draw wrapper): stun stripes, then the morale ring over the plate edge (shaken 2 px orange,
 *    panicked 3 px red, morale state L+0x9C, every relation).
 *  - Stun stripes: white diagonal stripes over the plate, width = stun time left. The sim-side hook on 0xCA0620 (the
 *    damage module's per-tick regen and unstun check) records, per unit id, the stun start [+0x1CC], the duration
 *    (worked out the same way as 0xCA070F) and the sim clock. Without a record the stripes are full.
 *
 * K -> L comes from the update hook (xmap, also used by the morale colour feature); L's destructor drops the entry.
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
#define LR_AIM_TEX0      0x074
#define LR_AIM_TEX1      0x078
#define LR_AIM_LEFT      0x07C         /* 1 - aim progress */
#define LR_FB_LIST       0x0B0
#define LR_FB_COUNT      0x114
#define LR_TEXT_KIND     0x0B4
#define LR_TEXT_STATUS   0x0C
#define LR_L_MORALE      0x09C
#define LR_L_STUNNED     0x0A8
#define LR_L_ROUTED      0x0A9
#define LR_DMG_STUN_T0   0x1CC
#define LR_DMG_STUNNED   0x1C7

typedef int(THISCALL *lr_fn_int)(void *);
typedef void(THISCALL *lr_fn_2)(void *, void *);
typedef void *(THISCALL *lr_fn_dtor)(void *, int);

static volatile float g_lr_rate = 1;   /* sim seconds per real second (stun timer) */
static u32 g_lr_fail, g_lr_logs;
/* Counters for the 10 s diagnostic line: what each part found. */
enum { LR_PLATES, LR_NOL, LR_RING, LR_STUN, LR_TIMER, LR_TILES, LR_TILE_MISS, LR_AIM, LR_CRITS, LR_CRIT_MISS,
       LR_STATUS_HIDDEN, LR_N };
static u32 g_lr_n[LR_N], g_lr_period;
static void lr_diag(void)
{
    u32 t = GetTickCount();
    if (!g_lr_period) g_lr_period = t;
    if (t - g_lr_period < 10000) return;
    static const char *const nm[LR_N] = {"plates", "no-label", "rings", "stunned", "timed", "tile-draws", "tile-miss",
                                         "aim-bars", "crit-lines", "crit-miss", "stunned-text-hidden"};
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

static void xmap_drop(void *x, void *lbl)
{
    u32 h = ((u32)x >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (XMAP_SIZE - 1);
        if (g_xmap[k].x == x) { if (g_xmap[k].lbl == lbl) g_xmap[k].lbl = 0; return; }   /* keeps the probe chain */
        if (g_xmap[k].x == 0) return;
    }
}

static u8 *lr_label(u8 *k)
{
    u8 *l = xmap_get(k);
    if (!heap_ptr(l) || *(u32 *)l != LP_LABEL_VT) return 0;
    u8 *c = *(u8 **)(l + LP_L_K);
    return heap_ptr(c) && *(u8 **)c == k ? l : 0;
}

static void *THISCALL lr_label_dtor(void *l, int flags)
{
    u8 *c = *(u8 **)((u8 *)l + LP_L_K);
    if (heap_ptr(c)) { xmap_drop(*(void **)c, l); lr_emap_unmark(*(u8 **)c); }
    return ((lr_fn_dtor)LR_LABEL_DTOR)(l, flags);
}

static float lr_unit(float plate_h)   /* mockup pixels -> screen pixels: the mockup plate is 34 px at 1x */
{
    float u = plate_h / 34.0f;
    return u < 0.5f ? 0.5f : u > 4 ? 4 : u;
}
static float lr_px(float v) { float r = snap(v); return r < 1 ? 1 : r; }

static int lr_begin(u8 *k, void *ctx, pdraw *d)
{
    if (!ctx || g_pb_n || !readable(ctx, 0x44)) return 0;
    float s = 1;
    void *drawer = lp_drawer(k, &s);
    if (!drawer) return 0;
    d->drawer = drawer; d->ctx = ctx; d->s = s; d->rects = 0;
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

/* A trapezoid: x0..x1 along the bottom (y1), the top corners shifted by t0 / t1. Batched only; the FillRect path draws
 * the bottom rectangle. */
static void lr_quad(pdraw *d, float x0, float y0, float x1, float y1, float t0, float t1, u32 rgba)
{
    if (!g_panel_batch || (t0 == 0 && t1 == 0)) { pd_rect(d, x0, y0, x1, y1, rgba); return; }
    if (!(rgba & 0xFF) || y1 <= y0 || x1 < x0 || x1 + t1 < x0 + t0 || (x1 <= x0 && x1 + t1 <= x0 + t0)) return;
    if (g_pb_n >= PB_MAX) { g_pb_dropped++; return; }
    pb_quad *q = &g_pb[g_pb_n++];
    q->x0 = x0; q->y0 = y0; q->x1 = x1; q->y1 = y1; q->t0 = t0; q->t1 = t1;
    q->argb = (rgba >> 8) | (rgba << 24);
    d->rects++;
}

/* ---- stun timer (sim side writes, UI reads) ---- */

#define LR_STUN_SLOTS 4096
typedef struct { volatile u32 key, seq; volatile float start, dur, now; volatile long long qpc; } lr_stun_slot;
static lr_stun_slot g_lr_stun[LR_STUN_SLOTS];   /* key = the label L */
static float g_lr_last_now, g_lr_now0;
static long long g_lr_q0;
static u32 g_lr_stun_logs, g_lr_crit_logs;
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

static void lr_stun_put(u32 key, float start, float dur, float now)
{
    u32 h = mstate_hash(key >> 3);
    lr_stun_slot *s = 0;
    for (u32 i = 0; i < 32 && !s; i++) {
        lr_stun_slot *t = &g_lr_stun[(h + i) & (LR_STUN_SLOTS - 1)];
        if (t->key == key || t->key == 0) s = t;
    }
    if (!s) return;
    long long q;
    QueryPerformanceCounter(&q);
    int fresh = s->key != key || s->start != start;
    s->seq++; LR_BARRIER();
    s->start = start; s->dur = dur; s->now = now; s->qpc = q;
    LR_BARRIER(); s->seq++;
    if (s->key != key) s->key = key;
    if (fresh && g_label_dump && g_lr_stun_logs < 40) {
        g_lr_stun_logs++;
        lp_buf b = {{0}, 0};
        lp_s(&b, "wgmod: label stun: label "); lp_x(&b, key, 8); lp_s(&b, " start "); lp_f(&b, start);
        lp_s(&b, " duration "); lp_f(&b, dur); lp_s(&b, " now "); lp_f(&b, now); lp_s(&b, " rate "); lp_f(&b, g_lr_rate);
        lp_end(&b);
    }
}

/* Fraction of the stun left on label L (key), or -1 without a record. */
static float lr_stun_left(u32 key)
{
    u32 h = mstate_hash(key >> 3);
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
static void __attribute__((cdecl)) lr_dmg_unit(void *units, void *id, void *rec, void *a, void *b)
{
    orig_dmg_unit(units, id, rec, a, b);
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
static lr_fn_2 orig_dmg_label;
static void THISCALL lr_dmg_label(void *mod, void *rec)
{
    orig_dmg_label(mod, rec);
    if (g_lr_acc.rec != rec || g_lr_acc.now != g_lr_last_now) return;
    u8 *l = *(u8 **)((u8 *)mod + 0x10);
    if (heap_ptr(l)) lr_stun_put((u32)l, g_lr_acc.start, g_lr_acc.dur, g_lr_acc.now);
    g_lr_acc.rec = 0;
}

/* ---- crit words ---- */

/* Effect classes by complete-object vtable, and the spec's word for each (label-notes.md "Redesign"). */
static const u32 lr_crit_vt[16] = {0, 0x019B25D0, 0x019B2780, 0x019B2660, 0x019B2858, 0x019B2738, 0x019B26F0,
                                   0x019B2978, 0x019B2618, 0x019B27C8, 0x019B26A8, 0x019B28A0, 0x019B28E8,
                                   0x019B2810, 0x019B29C0, 0x019B2930};
static const u32 lr_crit_vt0[16] = {0, 0xC4C530, 0xC4C4B0, 0xC4C2B0, 0xC4C230, 0xC4BFB0, 0xC4C030, 0xC4C1B0, 0xC4C330,
                                    0xC4C5B0, 0xC4C430, 0xC4C3B0, 0xC4C0B0, 0xC4BEB0, 0xC4C130, 0xC4BF30};
static const char *const lr_crit_word[16] = {
    "CRIT",      /* not seen by the hook yet */
    "SLOWED",    /* TCriticalEffect_ReduceSpeed */
    "TURRET",    /* ReduceRotation */
    "OPTICS",    /* LimitVision */
    "AIM",       /* LimitPrecision */
    "JAMMED",    /* DisableShoot */
    "STATIC",    /* DisableShootInMotion */
    "THIRSTY",   /* IncreaseFuelConsumption */
    "LEAK",      /* LoseFuel */
    "AMMO",      /* RemoveAmmo */
    "COMMS",     /* ReduceIdentification */
    "HANDLING",  /* ReduceHelicoManiability */
    "DISRUPTED", /* Disrupt */
    "DAMAGE",    /* AddDamages (not in the spec) */
    0,           /* EvacuateAirplane: the evacuation text already says it */
    "DOWN",      /* DieDieDie (not in the spec) */
};
#define LR_CRIT_KEYS 1024
static volatile u8 g_lr_crit_kind[LR_CRIT_KEYS];

static lr_fn_2 orig_crit_build;
static void THISCALL lr_crit_build(void *mod, void *out)
{
    orig_crit_build(mod, out);
    u8 *m = mod, *v = *(u8 **)(m + 0x7C);
    u32 n = *(u32 *)(m + 0x80);
    if (!n || n > 64 || !heap_ptr(v)) return;
    for (u32 i = 0; i < n; i++) {
        u8 *e = *(u8 **)(v + 8 * i + 4);   /* {expiry, effect} */
        if (!heap_ptr(e)) continue;
        u32 key = *(u32 *)(e + 0x20), vt = *(u32 *)e, kind = 0;
        if (key >= LR_CRIT_KEYS) continue;
        for (u32 j = 1; j < 16; j++) if (lr_crit_vt[j] == vt) { kind = j; break; }
        if (!kind || g_lr_crit_kind[key] == kind) continue;
        g_lr_crit_kind[key] = (u8)kind;
        if (g_label_dump && g_lr_crit_logs < 40) {
            g_lr_crit_logs++;
            lp_buf b = {{0}, 0};
            lp_s(&b, "wgmod: label crit: key "); lp_x(&b, key, 4); lp_s(&b, " -> ");
            lp_s(&b, lr_crit_word[kind] ? lr_crit_word[kind] : "EVAC"); lp_s(&b, " (vtable "); lp_x(&b, vt, 8); lp_s(&b, ")");
            lp_end(&b);
        }
    }
}

/* ---- plate: stun stripes and morale ring ---- */

/* White stripes at 135 degrees ("/") over x0..x1, cut at the time left; stripes crossing an edge go in 2 px bands. */
static void lr_hatch(pdraw *d, float x0, float y0, float x1, float y1, float f, float u)
{
    if (f > 1) f = 1;
    float cx1 = snap(x0 + (x1 - x0) * f), h = y1 - y0;
    if (cx1 - x0 < 1 || h < 2) return;
    if (!g_panel_batch) { pd_rect(d, x0, y0, cx1, y1, GP_BLOCK_21); return; }
    float w = 4 * u, per = 9 * u;   /* Stun artboard B: 4.8 px on / 6 px off at 1.7x, measured across the stripe */
    if (w < 2) w = 2;
    if (per < w + 2) per = w + 2;
    int nb = (int)(h / (2 * u)) + 1;
    if (nb > 16) nb = 16;
    for (float bx = x0 - h - w; bx < cx1; bx += per) {
        if (bx >= x0 && bx + w + h <= cx1) { lr_quad(d, bx, y0, bx + w, y1, h, h, GP_BLOCK_21); continue; }
        for (int i = 0; i < nb; i++) {
            float ya = y0 + h * i / nb, yb = y0 + h * (i + 1) / nb;
            float la = bx + (y1 - ya), lb = bx + (y1 - yb), ra = la + w, rb = lb + w;
            la = la < x0 ? x0 : la > cx1 ? cx1 : la;  ra = ra < x0 ? x0 : ra > cx1 ? cx1 : ra;
            lb = lb < x0 ? x0 : lb > cx1 ? cx1 : lb;  rb = rb < x0 ? x0 : rb > cx1 ? cx1 : rb;
            if (ra <= la && rb <= lb) continue;
            lr_quad(d, lb, ya, rb, yb, la - lb, ra - rb, GP_BLOCK_21);
        }
    }
}

static void lr_plate(u8 *k, void *ctx, const float *r)
{
    lr_scan(k);
    u8 *l = lr_label(k);
    g_lr_n[LR_PLATES]++;
    lr_diag();
    if (!l) { g_lr_n[LR_NOL]++; return; }
    int morale = *(int *)(l + LR_L_MORALE), stunned = l[LR_L_STUNNED];
    if (!stunned && morale != 2 && morale != 3) return;
    if (stunned) g_lr_n[LR_STUN]++;
    if (morale == 2 || morale == 3) g_lr_n[LR_RING]++;
    pdraw d;
    if (!lr_begin(k, ctx, &d)) return;
    float u = lr_unit(r[3] - r[1]);
    if (stunned) {
        float f = lr_stun_left((u32)l);
        if (f >= 0) g_lr_n[LR_TIMER]++;
        lr_hatch(&d, r[0] + 1, r[1] + 1, r[2] - 1, r[3] - 1, f < 0 ? 1 : f, u);
    }
    if (morale == 2 || morale == 3)
        pd_frame(&d, r[0], r[1], r[2], r[3], lr_px((morale == 3 ? 3 : 2) * u), morale == 3 ? GP_TEXT_6 : GP_TEXT_3);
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
    u32 h = ((u32)e >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 j = (h + i) & (LR_EMAP - 1);
        if (g_lr_emap[j].e == e || !g_lr_emap[j].e || !g_lr_emap[j].k) { g_lr_emap[j].e = e; g_lr_emap[j].k = k; return; }
    }
    g_lr_emap[h & (LR_EMAP - 1)].e = e;
    g_lr_emap[h & (LR_EMAP - 1)].k = k;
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
static void lr_emap_unmark(u8 *k)
{
    u32 h = ((u32)k >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 j = (h + i) & (LR_EMAP - 1);
        if (g_lr_emap[j].e == k) { g_lr_emap[j].k = 0; return; }
        if (!g_lr_emap[j].e) return;
    }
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
    {0, {{0}}},                                                                                     /* 2 panic: dropped */
    {6, {{5, 9, 8.5f, 20, 0, 0}, {5, 7, 8.5f, 9, 1, -1}, {10.2f, 9, 13.7f, 20, 0, 0},               /* 3 bullets */
         {10.2f, 7, 13.7f, 9, 1, -1}, {15.4f, 9, 18.9f, 20, 0, 0}, {15.4f, 7, 18.9f, 9, 1, -1}}},
    {3, {{10.5f, 3, 13.5f, 7, 1.5f, -1.5f}, {10.5f, 7, 13.5f, 18, 0, 0}, {7, 15, 17, 20, 3.5f, -3.5f}}}, /* 4 missile */
    {2, {{9, 4, 15, 10, 3, -3}, {9, 10, 15, 21, 0, 0}}},                                            /* 5 shell */
    {2, {{4, 6, 20, 9, 0, 0}, {5, 10, 19, 20, 0, 0}}},                                              /* 6 supply: crate */
};

static void lr_tile(pdraw *d, float x, float y, float sz, u32 index, int refill)
{
    pd_rect(d, x, y, x + sz, y + sz, GP_BLOCK_33);
    pd_rect(d, x + 1, y + 1, x + sz - 1, y + sz - 1, refill ? GP_TEXT_12 : GP_TEXT_8);
    const lr_glyph *g = &lr_glyphs[index];
    float gs = sz * 0.7f / 24, gx = x + (sz - 24 * gs) / 2, gy = y + (sz - 24 * gs) / 2;
    for (u32 i = 0; i < g->n; i++) {
        const lr_part *p = &g->p[i];
        lr_quad(d, gx + p->x0 * gs, gy + p->y0 * gs, gx + p->x1 * gs, gy + p->y1 * gs, p->t0 * gs, p->t1 * gs, GP_BLOCK_33);
    }
}

static void THISCALL lr_feedback_draw(void *f, void *ctx)
{
    if (!g_label_redesign) { ((fn_panel_draw)LR_FEEDBACK_DRAW)(f, ctx); return; }
    u8 *k = lr_elem_k(f), *fb = f;
    if (!k) { g_lr_n[LR_TILE_MISS]++; lr_log_miss("tiles", f, 0); return; }
    u32 n = *(u32 *)(fb + LR_FB_COUNT);
    if (!n || n > 8) return;
    int have[8] = {0}, refill[8] = {0};
    for (u32 i = 0; i < n; i++) {
        u32 idx = *(u32 *)(fb + LR_FB_LIST + 8 * i);
        if (idx < 8) { have[idx] = 1; refill[idx] = fb[LR_FB_LIST + 8 * i + 4] != 0; }
    }
    static const u32 row[2][3] = {{5, 4, 3}, {1, 0, 6}};   /* shells, missiles, bullets / repair, fuel, supply */
    int any = 0;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 3; i++) any |= have[row[j][i]];
    if (!any) return;
    g_lr_n[LR_TILES]++;
    pdraw d;
    if (!lr_begin(k, ctx, &d)) return;
    const float *r = lr_plate_rect(k);
    float h = r[3] - r[1], u = lr_unit(h), gap = lr_px(u), sz = snap((h - gap) / 2);
    float x0 = snap(r[2] + 2 * u), ytop = snap((r[1] + r[3]) / 2 - gap / 2 - sz);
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

/* ---- aim bar (from the unit icon's draw) ---- */

static void lr_icon(u8 *icon, void *ctx)
{
    u8 *k = lp_owner(icon), *a = 0;
    if (!k) return;
    for (int i = 0; i < 2 && !a; i++) {
        u8 *t = *(u8 **)(k + (i ? LR_K_AIM2 : LR_K_AIM));
        if (readable(t, LR_AIM_LEFT + 4) && *(u32 *)t == LR_AIM_VT) a = t;
    }
    if (!a || !*(u32 *)(a + LR_AIM_TEX0) || !*(u32 *)(a + LR_AIM_TEX1)) return;
    g_lr_n[LR_AIM]++;
    float p = 1 - *(float *)(a + LR_AIM_LEFT);
    if (!(p >= 0)) p = 0;
    if (p > 1) p = 1;
    pdraw d;
    if (!lr_begin(k, ctx, &d)) return;
    const float *ir = (const float *)(icon + LP_RECT);
    float u = k == g_lp_plate_k ? lr_unit(g_lp_plate[3] - g_lp_plate[1]) : lr_unit((ir[3] - ir[1]) * 34 / 23);
    float x1 = snap(ir[0] - lr_px(u)), x0 = x1 - lr_px(4 * u), y0 = snap(ir[1]), y1 = snap(ir[3]);
    pd_frame(&d, x0, y0, x1, y1, 1, GP_TEXT_4);
    pd_rect(&d, x0 + 1, y0 + 1, x1 - 1, y1 - 1, GP_BLOCK_10);
    float fy = snap(y1 - 1 - (y1 - y0 - 2) * p);
    pd_rect(&d, x0 + 1, fy, x1 - 1, y1 - 1, GP_LINE_1);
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

static void THISCALL lr_crits_draw(void *list, void *ctx)
{
    if (!g_label_redesign) { ((fn_panel_draw)LR_CRITS_DRAW)(list, ctx); return; }
    u8 *k = lr_elem_k(list), *l = k ? lr_label(k) : 0;
    if (!l) { g_lr_n[LR_CRIT_MISS]++; if (!k) lr_log_miss("crit line", list, 0); return; }
    u32 n = *(u32 *)(l + LP_L_CRITS) & 0x7FFFFFF;
    const u32 *e = *(const u32 **)(l + LP_L_CRITS + 4);
    if (!n || n > 32 || !readable(e, 16 * n)) return;
    const char *word[8];
    u32 nw = 0;
    for (u32 i = 0; i < n && nw < 8; i++, e += 4) {
        const char *w = lr_crit_word[e[0] < LR_CRIT_KEYS ? g_lr_crit_kind[e[0]] : 0];
        int dup = !w;
        for (u32 j = 0; j < nw && !dup; j++) dup = word[j] == w;
        if (!dup) word[nw++] = w;
    }
    if (!nw) return;
    g_lr_n[LR_CRITS]++;
    pdraw d;
    if (!lr_begin(k, ctx, &d)) return;
    const float *r = lr_plate_rect(k);
    float u = lr_unit(r[3] - r[1]);
    const pf_size *f = pf_pick(11 * u);
    float dot = lr_px(2 * u), sp = lr_px(3 * u), total = 0;
    for (u32 i = 0; i < nw; i++) total += lr_text_w(f, word[i]) + (i ? 2 * sp + dot : 0);
    float left = snap((r[0] + r[2]) / 2 - total / 2), base = snap(r[1] - 3 * u - f->descent);
    float dy = snap(base - f->ascent * 0.35f - dot / 2);
    for (int pass = 0; pass < 2; pass++) {   /* shadow, then the text */
        float o = pass ? 0 : 1, x = left + o;
        u32 col = pass ? GP_TEXT_6 : GP_BLOCK_29;
        for (u32 i = 0; i < nw; i++) {
            if (i) { pd_rect(&d, x + sp, dy + o, x + sp + dot, dy + o + dot, col); x += 2 * sp + dot; }
            x = pd_text(&d, f, x, base + o, word[i], col);
        }
    }
    lr_end(&d);
}

/* ---- STUNNED text ---- */

static void THISCALL lr_text_draw(void *t, void *ctx)
{
    if (g_label_redesign && *(u32 *)((u8 *)t + LR_TEXT_KIND) == LR_TEXT_STATUS) {
        u8 *k = lp_owner(t), *l = k ? lr_label(k) : 0;
        if (l && l[LR_L_STUNNED] && !l[LR_L_ROUTED]) { g_lr_n[LR_STATUS_HIDDEN]++; return; }   /* the stripes say it */
    }
    ((fn_panel_draw)LR_TEXT_DRAW)(t, ctx);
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
    static const u8 c_aimdraw[22] = {0x83, 0x7E, 0x74, 0x00, 0x0F, 0x84, 0x06, 0x01, 0x00, 0x00, 0x83, 0x7E, 0x78, 0x00, 0x0F, 0x84, 0xFC, 0x00, 0x00, 0x00, 0x8B, 0xCE};  /* 0x11BCC65 */
    static const u8 c_aimset[27] = {0x8B, 0x0F, 0x8B, 0x47, 0x0C, 0x89, 0x4D, 0x94, 0x8B, 0x89, 0xD4, 0x00, 0x00, 0x00, 0x8B, 0x40, 0x48, 0x89, 0x45, 0x98, 0x39, 0x41, 0x78, 0x74, 0x0D, 0x6A, 0x00};  /* 0x11BA5C7: K+0xD4 */
    static const u8 c_aimval[29] = {0x8B, 0x0F, 0xF3, 0x0F, 0x11, 0x47, 0x14, 0x8B, 0x81, 0xD4, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x11, 0x40, 0x7C, 0x8B, 0x81, 0xF0, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x11, 0x40, 0x7C};  /* 0x11BA656: +0x7C */
    static const u8 c_kind[6] = {0xFF, 0xB6, 0xB4, 0x00, 0x00, 0x00};   /* 0x11BD8A6: text draw pushes its kind */
    static const u8 c_unit[56] = {0x0F, 0x84, 0xF0, 0x00, 0x00, 0x00, 0x8B, 0x44, 0x24, 0x08, 0x0F, 0xB7, 0x10, 0x3B, 0x51, 0x08, 0x0F, 0x83, 0xE0, 0x00, 0x00, 0x00, 0x8B, 0x41, 0x04, 0x56, 0x8B, 0x34, 0x90, 0x85, 0xF6, 0x75, 0x17, 0x3B, 0x51, 0x10, 0x0F, 0x83, 0xCB, 0x00, 0x00, 0x00, 0x8B, 0x41, 0x0C, 0x8B, 0x34, 0x90, 0x85, 0xF6, 0x0F, 0x84, 0xBD, 0x00, 0x00, 0x00};  /* 0xBFE087: unit lookup */
    static const u8 c_ustun[13] = {0x80, 0xBE, 0xC7, 0x01, 0x00, 0x00, 0x00, 0x74, 0x04, 0xC6, 0x47, 0x18, 0x01};  /* 0xBFE161: stun flag into rec+0x18 */
    static const u8 c_lrec[8] = {0x8B, 0x06, 0x3B, 0x81, 0xAC, 0x00, 0x00, 0x00};  /* 0xC01993: rec vs L+0xAC */
    static const u8 c_xroot[6] = {0x8B, 0x8E, 0x08, 0x01, 0x00, 0x00};  /* 0x11BE80E: X draw reads its root [X+0x108] */
    if (!bytes_match(0xCA0637, c_regen, 64) || !bytes_match(0xCA070F, c_unstun, 92) ||
        !bytes_match(0xC59AC4, c_crit1, 35) || !bytes_match(0xC59B78, c_crit2, 33) ||
        !bytes_match(LR_LABEL_DTOR, c_dtor, 10) || !bytes_match(0x11BD58B, c_fb, 37) ||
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


static void install_label_probe(void)
{
    if (!g_label_probe && !g_label_dump && !g_label_redesign) return;
    /* Function heads, the vtable slots we replace, and the offsets the probe relies on, checked in the game's code. */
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
    /* With [labels] morale_colour=1 the colour feature has already checked 0x9B4930's head and replaced it with a
     * jmp to its hook; calling 0x9B4930 then still runs the original through that hook. */
    int update_ok = orig_label_update || bytes_match(LP_LABEL_UPDATE, c_update, 5);
    if (!bytes_match(LP_ICON_DRAW, c_icon, 10) || !update_ok ||
        !bytes_match(0x11BE863, c_xrect, 6) || !bytes_match(0x11BE80E, c_xroot, 6) ||
        !bytes_match(0x11BE884, c_child, 5) || !bytes_match(0x10C49A1, c_ctx, 14) ||
        !bytes_match(0x11B6EE8, c_style, 21) ||
        !bytes_match(0x9B4E5C, c_crits, 6) || !bytes_match(0x11CC29B, c_critsz, 6) ||
        !bytes_match(LP_PLATE_CALL1, c_call1, 5) || !bytes_match(LP_PLATE_CALL2, c_call2, 5) ||
        !bytes_match(LP_PLATE_DRAW, c_plate, 7) ||
        *(u32 *)(LP_ICON_VT + 8) != LP_ICON_DRAW || *(u32 *)(LP_LABEL_VT + 0x14) != LP_LABEL_UPDATE) {
        log_s("wgmod: label probe disabled (expected WarGame3.exe build 131544)\n");
        return;
    }
    if (!g_pd_freq) QueryPerformanceFrequency(&g_pd_freq);
    if (g_label_redesign && !lr_checks()) {
        log_s("wgmod: label redesign disabled (expected WarGame3.exe build 131544)\n");
        g_label_redesign = 0;
    }
    if (g_label_probe || g_label_redesign) {
        patch_u32(LP_PLATE_CALL1 + 1, (u32)lp_plate_draw - (LP_PLATE_CALL1 + 5));
        patch_u32(LP_PLATE_CALL2 + 1, (u32)lp_plate_draw - (LP_PLATE_CALL2 + 5));
        patch_u32(LP_ICON_VT + 8, (u32)lp_icon_draw);
    }
    if (g_label_probe)
        log_s(g_panel_batch ? "wgmod: label probe enabled (batched)\n" : "wgmod: label probe enabled (FillRect each)\n");
    if (g_label_dump || g_label_redesign) patch_u32(LP_LABEL_VT + 0x14, (u32)lp_update);
    if (g_label_dump) log_s("wgmod: label dump enabled\n");
    if (g_label_redesign) {
        patch_u32(LP_LABEL_VT, (u32)lr_label_dtor);
        patch_u32(LR_FEEDBACK_VT + 8, (u32)lr_feedback_draw);
        patch_u32(LR_AIM_VT + 8, (u32)lr_aim_draw);
        patch_u32(LR_CRITS_VT + 8, (u32)lr_crits_draw);
        patch_u32(LR_TEXT_VT + 8, (u32)lr_text_draw);
        static const u8 h_tick[6] = {0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1};   /* sub esp,8; push esi; mov esi,ecx */
        static const u8 h_crit[5] = {0x83, 0xEC, 0x34, 0x53, 0x55};         /* sub esp,0x34; push ebx; push ebp */
        orig_stun_tick = (lr_fn_2)hook(LR_STUN_TICK, h_tick, 6, (void *)lr_stun_tick);
        orig_crit_build = (lr_fn_2)hook(LR_CRIT_BUILD, h_crit, 5, (void *)lr_crit_build);
        static const u8 h_unit[7] = {0x8B, 0x4C, 0x24, 0x04, 0x83, 0x39, 0x00};   /* mov ecx,[esp+4]; cmp dword [ecx],0 */
        static const u8 h_lbl[6] = {0x57, 0x8B, 0xF9, 0x8B, 0x4F, 0x10};          /* push edi; mov edi,ecx; mov ecx,[edi+0x10] */
        if (orig_stun_tick) {
            orig_dmg_unit = (lr_fn_unit)hook(LR_DMG_UNIT, h_unit, 7, (void *)lr_dmg_unit);
            if (orig_dmg_unit) orig_dmg_label = (lr_fn_2)hook(LR_DMG_LABEL, h_lbl, 6, (void *)lr_dmg_label);
        }
        log_s(orig_dmg_label ? "wgmod: label redesign: stun timer on\n" : "wgmod: label redesign: stun timer off (full stripes)\n");
        log_s(orig_crit_build ? "wgmod: label redesign: crit words on\n" : "wgmod: label redesign: crit words off\n");
        log_s(g_panel_batch ? "wgmod: label redesign enabled\n" : "wgmod: label redesign enabled (FillRect: no stripes or glyph slants)\n");
    }
}
