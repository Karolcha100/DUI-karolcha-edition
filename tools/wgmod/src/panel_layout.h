/* ------------------------------------------------------------------------------------------------ */
/* Selected-unit panel redesign: layout ("Unit HUD: fixed frame" mockup, design "Fixed frame")       */
/*
 * Pure drawing from a pm_model, so the host test can render it. Sizes are the mockup's CSS pixels at 1x,
 * multiplied by the HUD scale. The frame is 600 x 82 at 1x whatever the stack size:
 *   weapons row   3 equal columns: name, real rounds left / max (stack sum), the current salvo (one unit only),
 *                 "Rearm" when empty, a 2 px ammo line along the bottom. A weapon that is off is dimmed.
 *   units row     150 px identity cell (type name, xN), then one chip per unit: health segments + exact health,
 *                 morale bar in 4 bands + suppression, veterancy rank (+ progress bar with one unit) and fuel.
 *   fire panels   in combat, one per weapon column, floating above it: a row per unit with hit chance, aim bar,
 *                 salvo bar (reload timer while reloading) and rounds left in the salvo; empty rows for units
 *                 not firing that weapon so the rows line up.
 * Supply vehicles show their supply in the weapons row instead of weapon columns.
 * Weapon icons are left out: the game's icons are textures we can't draw.
 */

#define PM_COLS 3

typedef struct {
    int valid, on, engaged;
    int rounds, cap;          /* real rounds left / full load; rounds < 0: the sim weapon was not found */
    int salvo_left, salvo_n;  /* rounds left in the current salvo / per full salvo */
    float reload;             /* < 0 not reloading, else salvo reload progress 0..1 */
    int hit;                  /* % */
    float aim;                /* 0..1 */
} pm_wpn;

typedef struct {
    int has_hp; float hp, hp_max;
    int has_morale;                    /* units the player does not own carry no damage module: no hp, no morale */
    int morale, supp, supp_max;        /* morale state 0..3; supp < 0: suppression unknown (morale feature off) */
    int rank, rank_top; float xp;      /* rank < 0: unknown */
    int has_fuel; float fuel, fuel_max;
    int has_supply; float supply, supply_max;
    pm_wpn w[PM_COLS];
} pm_unit;

typedef struct {
    u32 n;
    u32 id[4];
    char name[48];
    int command;              /* the name carried the game's #command tag */
    char wname[PM_COLS][32];
    pm_unit u[4];
} pm_model;

/* Unit names carry the game's text markup: leading "#command " (drawn as an icon in vanilla). Strips leading
 * "#tag " tokens in place and returns 1 when one of them was #command. */
static int pm_strip_tags(char *s)
{
    int cmd = 0;
    char *p = s;
    while (*p == '#') {
        char *e = p + 1;
        while (*e && *e != ' ') e++;
        if (e - p == 8 && p[1] == 'c' && p[2] == 'o' && p[3] == 'm' && p[4] == 'm' && p[5] == 'a' && p[6] == 'n' && p[7] == 'd')
            cmd = 1;
        while (*e == ' ') e++;
        p = e;
    }
    if (p != s) { char *q = s; while ((*q++ = *p++) != 0) ; }
    return cmd;
}

/* palette, 0xRRGGBBAA */
#define PL_BG        0x1B211FE6u
#define PL_EDGE      0x56615AFFu
#define PL_LINE      0x96A6963Du
#define PL_TEXT      0xD5DDCDFFu
#define PL_MUTE      0x8D998AFFu
#define PL_HP        0x58D6E4FFu
#define PL_HP_EMPTY  0x39464AFFu
#define PL_HP_CHIP   0x8C4B47FFu
#define PL_VET       0xC6D0B9FFu
#define PL_SALVO     0xE6CC88FFu
#define PL_SALVO_LOW 0xF6803CFFu
#define PL_WARN      0xEDA44FFFu
#define PL_BAD       0xEC5E5EFFu
static const u32 pl_band[4] = {0x74DCEFFFu, 0xD9D36DFFu, 0xEEA153FFu, 0xF26464FFu};
static const char *const pl_band_word[4] = {"Calm", "Worried", "Shaken", "Panicked"};
static const char *const pl_rank[5] = {"RKI", "TRD", "HRD", "VET", "ELI"};

static u32 pl_alpha(u32 rgba, float a)   /* scales the alpha */
{
    u32 al = (u32)((rgba & 0xFF) * a + 0.5f);
    return (rgba & 0xFFFFFF00u) | (al > 255 ? 255 : al);
}

static u32 pl_dim(u32 rgba, int off)     /* a weapon that is off: grey at 30 % */
{
    if (!off) return rgba;
    u32 r = rgba >> 24, g = (rgba >> 16) & 0xFF, b = (rgba >> 8) & 0xFF;
    u32 y = (r * 77 + g * 150 + b * 29) >> 8;
    return pl_alpha((y << 24) | (y << 16) | (y << 8) | (rgba & 0xFF), 0.3f);
}

static float pl_text_w(const pf_size *f, const char *s)
{
    float w = 0;
    for (; *s; s++) w += pf_glyph_for(f, *s)->adv16 / 16.0f;
    return w;
}

/* Text cut to max_w with "..." when it doesn't fit. */
static float pl_text_fit(pdraw *d, const pf_size *f, float x, float y, const char *s, float max_w, u32 rgba)
{
    if (pl_text_w(f, s) <= max_w) return pd_text(d, f, x, y, s, rgba);
    char b[64];
    float dots = pl_text_w(f, "..."), w = 0;
    u32 n = 0;
    for (; s[n] && n < sizeof b - 4; n++) {
        float a = pf_glyph_for(f, s[n])->adv16 / 16.0f;
        if (w + a + dots > max_w) break;
        w += a;
        b[n] = s[n];
    }
    while (n && b[n - 1] == ' ') n--;
    b[n] = '.'; b[n + 1] = '.'; b[n + 2] = '.'; b[n + 3] = 0;
    return pd_text(d, f, x, y, b, rgba);
}

static float pd_text_r(pdraw *d, const pf_size *f, float right, float y, const char *s, u32 rgba)
{
    float x = right - pl_text_w(f, s);
    pd_text(d, f, x, y, s, rgba);
    return x;
}

static void sb_1(sbuf *s, float v)   /* one decimal */
{
    int t = (int)(v * 10 + 0.5f);
    sb_i(s, t / 10); sb_s(s, "."); sb_i(s, t % 10);
}

/* ---- pieces ---- */

typedef struct { float s, t; const pf_size *f12, *f11, *f10, *f9, *f13; } pl_ctx;

static float pl_px(const pl_ctx *c, float v) { return snap(v * c->s); }

/* Salvo bar: rounds left of n, the part the ammo pool can't cover hatched, or a reload timer. */
static void pl_salvo_bar(pdraw *d, float x0, float y0, float x1, float y1, int left, int n, int cap, float reload,
                         u32 col, int off)
{
    pd_rect(d, x0, y0, x1, y1, pl_dim(pl_alpha(PL_SALVO, 0.16f), off));
    if (n <= 0) return;
    float w = x1 - x0;
    if (reload >= 0) {
        pd_rect(d, x0, y0, snap(x0 + w * reload), y1, pl_dim(pl_alpha(col, 0.6f), off));
        return;
    }
    if (cap < n) {
        float hx = snap(x0 + w * (float)cap / n);
        for (float x = hx; x < x1; x += 3)   /* hatching: 1 px stripes, 3 px apart */
            pd_rect(d, x, y0, x + 1 < x1 ? x + 1 : x1, y1, pl_dim(pl_alpha(PL_BAD, 0.75f), off));
    }
    pd_rect(d, x0, y0, snap(x0 + w * (float)left / n), y1, pl_dim(col, off));
}

/* Segmented bar of v out of max, filled from the left. */
static void pl_seg_bar(pdraw *d, float x0, float y0, float x1, float y1, float v, float max, int segs, float gap,
                       u32 fill, u32 empty, u32 part)
{
    if (segs < 1) segs = 1;
    float seg = (x1 - x0 - (segs - 1) * gap) / segs, per = max / segs;
    for (int i = 0; i < segs; i++) {
        float sx = snap(x0 + i * (seg + gap)), ex = i == segs - 1 ? x1 : snap(x0 + i * (seg + gap) + seg);
        float f = per > 0 ? v / per - i : 0;
        if (f < 0) f = 0;
        if (f > 1) f = 1;
        pd_rect(d, sx, y0, ex, y1, f > 0 && f < 1 && part ? part : empty);
        if (f > 0) pd_rect(d, sx, y0, snap(sx + (ex - sx) * f), y1, fill);
    }
}

static int pl_low(const pm_wpn *w) { return w->reload < 0 && w->salvo_n > 0 && w->salvo_left * 4 <= w->salvo_n; }

/* ---- weapons row ---- */

static void pl_weapon(pdraw *d, const pl_ctx *c, const pm_model *m, u32 col, float x0, float y0, float x1, float y1)
{
    int rounds = 0, cap = 0, known = 1, on = 0, any = 0, engaged = 0;
    for (u32 i = 0; i < m->n; i++) {
        const pm_wpn *w = &m->u[i].w[col];
        if (!w->valid) continue;
        any = 1;
        on |= w->on;
        engaged |= w->engaged && w->on;
        if (w->rounds < 0) known = 0;
        else { rounds += w->rounds; cap += w->cap; }
    }
    if (!any) return;
    int off = !on;
    if (off) pd_rect(d, x0, y0, x1, y1, 0x0000004Du);

    float pad = pl_px(c, 7), base = y0 + pl_px(c, 6) + c->f13->ascent;
    float right = x1 - pad;

    /* right to left: salvo (one unit, not in a fire panel) or Rearm, then the ammo count */
    sbuf b = {{0}, 0};
    if (known && rounds == 0) {
        right = pd_text_r(d, c->f11, right, base, "Rearm", pl_dim(PL_BAD, off)) - pl_px(c, 5);
    } else if (known && m->n == 1 && !engaged && m->u[0].w[col].salvo_n > 0) {
        const pm_wpn *w = &m->u[0].w[col];
        int n = w->salvo_n, pool = w->rounds < n ? w->rounds : n, low = pl_low(w);
        u32 sc = low ? PL_SALVO_LOW : PL_SALVO;
        float bw = pl_px(c, 34), bh = pl_px(c, 7), by = base - c->f13->ascent / 2 - bh / 2 + pl_px(c, 1);
        pl_salvo_bar(d, right - bw, by, right, by + bh, w->salvo_left, n, pool, w->reload, sc, off);
        right -= bw + pl_px(c, 4);
        sb_i(&b, w->reload >= 0 ? pool : w->salvo_left);
        right = pd_text_r(d, c->f11, right, base, b.b, pl_dim(w->reload >= 0 ? pl_alpha(sc, 0.55f) : sc, off));
        right -= pl_px(c, 5);
        b.n = 0; b.b[0] = 0;
    }
    if (known) {
        sb_s(&b, "/"); sb_i(&b, cap);
        right = pd_text_r(d, c->f12, right, base, b.b, pl_dim(PL_MUTE, off));
        b.n = 0; b.b[0] = 0;
        sb_i(&b, rounds);
        u32 ac = rounds == 0 ? PL_BAD : rounds * 10 < cap * 3 ? PL_WARN : PL_TEXT;
        right = pd_text_r(d, c->f13, right, base, b.b, pl_dim(ac, off));
    } else {
        right = pd_text_r(d, c->f13, right, base, "-", pl_dim(PL_MUTE, off));
    }

    pl_text_fit(d, c->f12, x0 + pad, base, m->wname[col], right - pl_px(c, 5) - (x0 + pad), pl_dim(PL_TEXT, off));

    /* ammo line */
    float lh = pl_px(c, 2) < 1 ? 1 : pl_px(c, 2);
    pd_rect(d, x0, y1 - lh, x1, y1, pl_dim(0xFFFFFF12u, off));
    if (known && cap > 0)
        pd_rect(d, x0, y1 - lh, snap(x0 + (x1 - x0) * rounds / cap), y1,
                pl_dim(rounds * 10 < cap * 3 ? PL_WARN : PL_MUTE, off));
}

static void pl_supply(pdraw *d, const pl_ctx *c, const pm_model *m, float x0, float y0, float x1, float y1)
{
    float sup = 0, max = 0;
    for (u32 i = 0; i < m->n; i++) if (m->u[i].has_supply) { sup += m->u[i].supply; max += m->u[i].supply_max; }
    float pad = pl_px(c, 7), base = y0 + pl_px(c, 6) + c->f13->ascent;
    float x = pd_text(d, c->f12, x0 + pad, base, "Supply", PL_MUTE) + pl_px(c, 8);
    sbuf b = {{0}, 0};
    sb_i(&b, (int)(sup + 0.5f));
    x = pd_text(d, c->f13, x, base, b.b, sup < max * 0.3f ? PL_WARN : PL_TEXT);
    b.n = 0; b.b[0] = 0;
    sb_s(&b, "/"); sb_i(&b, (int)(max + 0.5f));
    x = pd_text(d, c->f12, x, base, b.b, PL_MUTE) + pl_px(c, 10);
    float bh = pl_px(c, 7), by = base - c->f13->ascent / 2 - bh / 2 + pl_px(c, 1);
    if (x1 - pad > x) pl_seg_bar(d, x, by, x1 - pad, by + bh, sup, max, 1, 0, PL_SALVO, pl_alpha(PL_SALVO, 0.16f), 0);
    (void)y1;
}

/* ---- fire panels ---- */

static void pl_fire(pdraw *d, const pl_ctx *c, const pm_model *m, u32 col, float x0, float x1, float bottom)
{
    int any = 0;
    for (u32 i = 0; i < m->n; i++) {
        const pm_wpn *w = &m->u[i].w[col];
        any |= w->valid && w->on && w->engaged && w->rounds != 0;
    }
    if (!any) return;
    int one = m->n == 1;
    float rh = pl_px(c, one ? 20 : 16), t = c->t;
    const pf_size *f = one ? pf_pick(11.5f * c->s) : c->f10;
    float top = bottom - m->n * rh - (m->n - 1) * t - t;
    pd_rect(d, x0, top, x1, bottom, PL_BG);
    pd_frame(d, x0, top, x1, bottom + t, t, PL_EDGE);

    float pad = pl_px(c, 6), hitw = pl_px(c, 24), numw = pl_text_w(f, "000"), gap = pl_px(c, 5);
    for (u32 i = 0; i < m->n; i++) {
        float ry = top + t + i * (rh + t);
        if (i) pd_rect(d, x0 + t, ry - t, x1 - t, ry, PL_LINE);
        const pm_wpn *w = &m->u[i].w[col];
        float base = snap(ry + rh / 2 + f->ascent / 2 - 1);
        if (!(w->valid && w->on && w->engaged && w->rounds != 0)) {
            pd_rect(d, x0 + t, ry, x1 - t, ry + rh, 0x0000002Eu);
            pd_text_r(d, f, x0 + pad + hitw, base, "-", pl_alpha(PL_MUTE, 0.5f));
            continue;
        }
        sbuf b = {{0}, 0};
        if (w->hit > 0) {     /* artillery and indirect fire report 0 */
            sb_i(&b, w->hit); sb_s(&b, "%");
            pd_text_r(d, f, x0 + pad + hitw, base, b.b, PL_TEXT);
        } else {
            pd_text_r(d, f, x0 + pad + hitw, base, "-", PL_MUTE);
        }

        int n = w->salvo_n, pool = w->rounds < n ? w->rounds : n, low = pl_low(w);
        u32 sc = low ? PL_SALVO_LOW : PL_SALVO;
        float bx0 = x0 + pad + hitw + gap, bx1 = x1 - pad - numw - gap;
        float ah = pl_px(c, one ? 4 : 3), sh = pl_px(c, one ? 6 : 4), g2 = pl_px(c, 2);
        float by = snap(ry + (rh - ah - g2 - sh) / 2);
        pd_rect(d, bx0, by, bx1, by + ah, 0xDFE8D624u);
        pd_rect(d, bx0, by, snap(bx0 + (bx1 - bx0) * w->aim), by + ah, w->aim < 1 ? 0x8FDCF0FFu : 0xE3ECD9FFu);
        pl_salvo_bar(d, bx0, by + ah + g2, bx1, by + ah + g2 + sh, w->salvo_left, n, pool, w->reload, sc, 0);

        b.n = 0; b.b[0] = 0;
        sb_i(&b, w->reload >= 0 ? pool : w->salvo_left);
        pd_text_r(d, f, x1 - pad, base, b.b, w->reload >= 0 ? pl_alpha(sc, 0.55f) : sc);
    }
}

/* ---- unit chips ---- */

static void pl_chip(pdraw *d, const pl_ctx *c, const pm_unit *u, int one, float x0, float y0, float x1, float y1)
{
    float padx = pl_px(c, 7), x = x0 + padx, r = x1 - padx, y = y0 + pl_px(c, 5);
    const pf_size *f = c->f11;
    char hp[16], mo[24], fu[24];
    sbuf b = {{0}, 0};

    /* right column texts, measured first so the bars get the rest */
    if (u->has_hp) { sb_1(&b, u->hp); if (one) { sb_s(&b, "/"); sb_i(&b, (int)(u->hp_max + 0.5f)); } }
    memcpy(hp, b.b, b.n + 1); b.n = 0; b.b[0] = 0;
    if (u->supp >= 0) {
        int v = u->supp;
        if (g_mode == MODE_PERCENT && u->supp_max > 0) v = (v * 100 + u->supp_max - 1) / u->supp_max;
        sb_i(&b, v);
        if (one) sb_s(&b, " ");
    }
    if (u->has_morale && (one || u->supp < 0)) sb_s(&b, pl_band_word[u->morale & 3]);
    memcpy(mo, b.b, b.n + 1); b.n = 0; b.b[0] = 0;
    if (u->has_fuel) { sb_i(&b, (int)(u->fuel + 0.5f)); if (one) { sb_s(&b, "/"); sb_i(&b, (int)(u->fuel_max + 0.5f)); } }
    memcpy(fu, b.b, b.n + 1);
    float tw = pl_text_w(f, hp), w2 = pl_text_w(f, mo), w3 = pl_text_w(f, fu);
    if (w2 > tw) tw = w2;
    if (w3 > tw) tw = w3;
    float maxtw = (r - x) * 0.55f;
    if (tw > maxtw) tw = maxtw;
    float bar_r = snap(r - tw - pl_px(c, 6)), tx = bar_r + pl_px(c, 6);

    /* health: 13 px line, 8 px segments */
    float l1 = pl_px(c, 13), base1 = snap(y + l1 / 2 + f->ascent / 2 - 1);
    if (u->has_hp) {
        int segs = (int)(u->hp_max + 0.5f);
        float gap = segs > 10 ? (c->t) : pl_px(c, 2);
        float bh = pl_px(c, 8), by = snap(y + (l1 - bh) / 2);
        pl_seg_bar(d, x, by, bar_r, by + bh, u->hp, u->hp_max, segs, gap, PL_HP, PL_HP_EMPTY, PL_HP_CHIP);
        char cur[12];
        u32 k = 0;
        while (hp[k] && hp[k] != '/') { cur[k] = hp[k]; k++; }
        cur[k] = 0;
        float nx = pd_text(d, f, tx, base1, cur, PL_TEXT);
        if (hp[k]) pd_text(d, f, nx, base1, hp + k, PL_MUTE);
    }
    y += l1 + pl_px(c, 3);

    /* morale: 10 px line, 4 px bar in 4 bands */
    float l2 = pl_px(c, 10), bh2 = pl_px(c, 4), by2 = snap(y + (l2 - bh2) / 2);
    float base2 = snap(y + l2 / 2 + f->ascent / 2 - 1);
    u32 mc = pl_band[u->morale & 3];
    if (!u->has_morale)
        ;
    else if (u->supp >= 0 && u->supp_max > 0)
        pl_seg_bar(d, x, by2, bar_r, by2 + bh2, (float)u->supp, (float)u->supp_max, 4, pl_px(c, 2), mc, PL_HP_EMPTY, 0);
    else
        pl_seg_bar(d, x, by2, bar_r, by2 + bh2, (float)(u->morale + 1), 4, 4, pl_px(c, 2), mc, PL_HP_EMPTY, 0);
    if (u->has_morale) pl_text_fit(d, f, tx, base2, mo, r - tx, mc);
    y += l2 + pl_px(c, 3);

    /* veterancy | fuel bar, fuel text */
    float l3 = pl_px(c, 10), bh3 = pl_px(c, 4), by3 = snap(y + (l3 - bh3) / 2);
    float base3 = snap(y + l3 / 2 + c->f9->ascent / 2 - 1);
    float split = snap(x + (bar_r - x) / 3);
    if (u->rank >= 0) {
        const char *rk = u->rank < 5 ? pl_rank[u->rank] : "?";
        float vx = pd_text(d, c->f9, x, base3, rk, PL_VET) + pl_px(c, 3);
        if (one && split - pl_px(c, 6) > vx + 2) {
            pd_rect(d, vx, by3, split - pl_px(c, 6), by3 + bh3, PL_HP_EMPTY);
            float p = u->rank_top ? 1 : u->xp;
            pd_rect(d, vx, by3, snap(vx + (split - pl_px(c, 6) - vx) * p), by3 + bh3, PL_VET);
        }
    }
    if (u->has_fuel) {
        float p = u->fuel_max > 0 ? u->fuel / u->fuel_max : 0;
        int band = p <= 0 ? 3 : p <= 0.33f ? 2 : p <= 0.66f ? 1 : 0;
        float fx = u->rank >= 0 ? split : x;
        pd_rect(d, fx, by3, bar_r, by3 + bh3, PL_HP_EMPTY);
        pd_rect(d, fx, by3, snap(fx + (bar_r - fx) * p), by3 + bh3, pl_band[band]);
        float base3t = snap(y + l3 / 2 + f->ascent / 2 - 1);
        char cur[12];
        u32 k = 0;
        while (fu[k] && fu[k] != '/') { cur[k] = fu[k]; k++; }
        cur[k] = 0;
        float nx = pd_text(d, f, tx, base3t, cur, pl_band[band]);
        if (fu[k]) pd_text(d, f, nx, base3t, fu + k, PL_MUTE);
    }
    (void)y1;
}

/* ---- the panel ---- */

#define PL_W   600
#define PL_WH  30     /* weapons row */
#define PL_UH  51     /* units row */
#define PL_ID  150

/* Draws the panel with its bottom-left corner at (x, bottom). */
static void pd_panel(pdraw *d, float x, float bottom, const pm_model *m)
{
    pl_ctx c;
    c.s = d->s;
    c.t = snap(d->s) < 1 ? 1 : snap(d->s);
    c.f13 = pf_pick(13.5f * d->s);
    c.f12 = pf_pick(12 * d->s);
    c.f11 = pf_pick(11 * d->s);
    c.f10 = pf_pick(10.5f * d->s);
    c.f9 = pf_pick(9.5f * d->s);
    float t = c.t;
    float x0 = snap(x), x1 = x0 + pl_px(&c, PL_W), y1 = snap(bottom);
    float uy = y1 - t - pl_px(&c, PL_UH), wy = uy - t - pl_px(&c, PL_WH), y0 = wy - t;

    pd_rect(d, x0, y0, x1, y1, PL_BG);
    pd_frame(d, x0, y0, x1, y1, t, PL_EDGE);
    float ix0 = x0 + t, ix1 = x1 - t;

    /* weapons row */
    int supply_only = 1;
    for (u32 i = 0; i < m->n; i++) {
        if (!m->u[i].has_supply) supply_only = 0;
        for (u32 k = 0; k < PM_COLS; k++) if (m->u[i].w[k].valid) supply_only = 0;
    }
    if (m->n && supply_only) {
        pl_supply(d, &c, m, ix0, wy, ix1, uy - t);
    } else {
        float cw = (ix1 - ix0) / PM_COLS;
        for (u32 k = 0; k < PM_COLS; k++) {
            float cx0 = snap(ix0 + k * cw), cx1 = k == PM_COLS - 1 ? ix1 : snap(ix0 + (k + 1) * cw);
            if (k) pd_rect(d, cx0 - t, wy, cx0, uy - t, PL_LINE);
            pl_weapon(d, &c, m, k, cx0, wy, k == PM_COLS - 1 ? cx1 : cx1 - t, uy - t);
        }
    }
    pd_rect(d, ix0, uy - t, ix1, uy, PL_LINE);

    /* identity cell */
    float idx1 = ix0 + pl_px(&c, PL_ID);
    pd_rect(d, ix0, uy, idx1, y1 - t, 0x0000002Eu);
    {
        float pad = pl_px(&c, 7), base = snap(uy + (y1 - t - uy) / 2 + c.f12->ascent / 2 - 1);
        char xn[8] = {0};
        if (m->n > 1) { xn[0] = 'x'; xn[1] = (char)('0' + m->n); }
        float xw = m->n > 1 ? pl_text_w(c.f12, xn) + pl_px(&c, 2) : 0;
        float nx0 = ix0 + pad;
        if (m->command) nx0 = pd_text(d, c.f9, nx0, base, "CMD", PL_SALVO) + pl_px(&c, 4);
        float nx = pl_text_fit(d, c.f12, nx0, base, m->name[0] ? m->name : "-", idx1 - pad - xw - nx0, PL_TEXT);
        if (m->n > 1) pd_text(d, c.f12, nx + pl_px(&c, 2), base, xn, PL_MUTE);
    }

    /* unit chips */
    if (m->n) {
        float cw = (ix1 - idx1) / m->n;
        for (u32 i = 0; i < m->n; i++) {
            float cx0 = snap(idx1 + i * cw), cx1 = i == m->n - 1 ? ix1 : snap(idx1 + (i + 1) * cw);
            pd_rect(d, cx0, uy, cx0 + t, y1 - t, PL_LINE);
            pl_chip(d, &c, &m->u[i], m->n == 1, cx0 + t, uy, cx1, y1 - t);
        }
    }

    /* fire panels above the weapon columns */
    if (!supply_only) {
        float cw = (ix1 - ix0) / PM_COLS;
        for (u32 k = 0; k < PM_COLS; k++) {
            float cx0 = snap(ix0 + k * cw), cx1 = k == PM_COLS - 1 ? ix1 : snap(ix0 + (k + 1) * cw);
            pl_fire(d, &c, m, k, cx0 - t, cx1 + (k == PM_COLS - 1 ? t : 0), y0);
        }
    }
}
