/* ------------------------------------------------------------------------------------------------ */
/* Selected-unit panel redesign: layout ("Unit HUD: fixed frame" mockup, design "Fixed frame")       */
/*
 * Pure drawing from a pm_model, so the host test can render it. Sizes are the mockup's CSS pixels at 1x,
 * multiplied by the HUD scale. The look follows the game's own HUD (olive panels, pale green text and 1 px
 * borders, grey for a button that is off, the game's font when build.sh finds src/panel_font_game.h). The frame is
 * 600 x 82 at 1x whatever the stack size, centred on the screen:
 *   weapons row   3 equal columns drawn as buttons: name, real rounds left / max (stack sum), the current salvo
 *                 (one unit only) with the reload countdown, "REARM" when empty, a 2 px ammo line along the
 *                 bottom. A weapon that is off is a grey button. Left out when no unit in the stack has a weapon.
 *   cargo row     only when a unit of the stack carries another: the passenger's name above that unit's chip.
 *   units row     150 px identity cell (type name, xN), then one chip per unit: health segments + exact health,
 *                 morale bar in 4 bands + suppression, veterancy rank (+ progress bar with one unit; every unit,
 *                 armed or not, identified or not) and fuel. Health segments are grouped when one per point would not fit.
 *   fire panels   in combat, one per weapon column, floating above it: a row per unit with hit chance, aim bar,
 *                 salvo bar and the time to the next shot (reload or aim countdown, else the rounds left in the
 *                 salvo); "EMPTY" for a unit out of ammo, empty rows for units not firing that weapon so the rows
 *                 line up.
 * Supply vehicles show their supply in the weapons row instead of weapon columns.
 * Enemy units (not own or allied) show only what the game's panel does (panel_model.h drops the rest): each
 * weapon's full load without the rounds left, and in the fire panels the hit chance with the game's aim and
 * reload bars, no salvo and no countdowns.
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
    float reload_s;           /* seconds until reloaded (valid while reload >= 0) */
    float aim_s;              /* seconds until aimed; <= 0: unknown or aimed */
} pm_wpn;

typedef struct {
    int has_hp; float hp, hp_max;
    int has_morale;                    /* the damage module was found (it also holds hp) */
    int morale, supp, supp_max;        /* morale state 0..3; supp < 0: suppression unknown (morale feature off) */
    int rank, rank_top; float xp;      /* rank < 0: unknown */
    int has_fuel; float fuel, fuel_max;
    int has_supply; float supply, supply_max;
    char passenger[40];                /* name of the unit it carries, "" for none */
    pm_wpn w[PM_COLS];
} pm_unit;

typedef struct {
    u32 n;
    u32 id[4];
    char name[48];
    int command;              /* the name carried the game's #command tag */
    char wname[PM_COLS][32];
    pm_unit u[4];
    int enemy;                /* not own or allied: rounds left, salvo, countdowns and suppression are hidden */
    int sup_toggles;          /* identified supply vehicle: the game's ammo / fuel / repair toggles are shown */
    int sup_on[3];            /* ammo, fuel, repair: supplying (the toggle's state, so a click shows at once) */
    u8 wcol[16][16];          /* first unit: column + 1 of (turret, weapon), 0 none; matches the game's toggles */
} pm_model;

/* Unit names carry the game's text markup: "#command", "#reco2" and other "#tag" words (drawn as icons in vanilla),
 * at the start or after the name. Removes every word starting with '#' in place and returns 1 when one of them was
 * #command. */
static int pm_strip_tags(char *s)
{
    int cmd = 0, word_start = 1;
    char *w = s, *p = s;
    while (*p) {
        if (*p == '#' && word_start) {
            char *e = p + 1;
            while (*e && *e != ' ') e++;
            if (e - p == 8 && p[1] == 'c' && p[2] == 'o' && p[3] == 'm' && p[4] == 'm' && p[5] == 'a' && p[6] == 'n' &&
                p[7] == 'd')
                cmd = 1;
            while (*e == ' ') e++;
            p = e;
            continue;
        }
        word_start = *p == ' ';
        *w++ = *p++;
    }
    while (w > s && w[-1] == ' ') w--;
    *w = 0;
    return cmd;
}

/* palette, 0xRRGGBBAA: the game HUD's olive panels, pale green text and borders (sampled from screenshots) */
#define PL_BG        0x343D24D8u
#define PL_HEAD      0x1C1D1AA0u     /* darker strip, like the game's section headers */
#define PL_EDGE      0x9DCE97B0u
#define PL_LINE      0x9DCE9748u
#define PL_TEXT      0xA6D9A0FFu
#define PL_MUTE      0x7A9873FFu
#define PL_BTN       0x4A5632C8u     /* button fill and border */
#define PL_BTN_EDGE  0x9DCE97A0u
#define PL_OFF       0x76776FE0u     /* a button that is off: grey, dark border and text */
#define PL_OFF_EDGE  0x1E1E1CFFu
#define PL_HP        0x93D483FFu
#define PL_HP_EMPTY  0x262D1CFFu
#define PL_HP_CHIP   0xB0584EFFu
#define PL_VET       0xC9D7B0FFu
#define PL_AIM       0x8FDCF0FFu
#define PL_SALVO     0xE6CC88FFu
#define PL_SALVO_LOW 0xF6803CFFu
#define PL_WARN      0xEDA44FFFu
#define PL_BAD       0xEC5E5EFFu
static const u32 pl_band[4] = {0x93D483FFu, 0xD9D36DFFu, 0xEEA153FFu, 0xF26464FFu};
static const char *const pl_band_word[4] = {"CALM", "WORRIED", "SHAKEN", "PANICKED"};
static const char *const pl_rank[5] = {"RKI", "TRD", "HRD", "VET", "ELI"};

static u32 pl_alpha(u32 rgba, float a)   /* scales the alpha */
{
    u32 al = (u32)((rgba & 0xFF) * a + 0.5f);
    return (rgba & 0xFFFFFF00u) | (al > 255 ? 255 : al);
}

static u32 pl_dim(u32 rgba, int off)     /* on a weapon button that is off: dark grey, like the game's */
{
    if (!off) return rgba;
    u32 r = rgba >> 24, g = (rgba >> 16) & 0xFF, b = (rgba >> 8) & 0xFF;
    u32 y = 24 + (((r * 77 + g * 150 + b * 29) >> 8) * 40 >> 8);
    return (y << 24) | (y << 16) | (y << 8) | (rgba & 0xFF);
}

/* Upper-case copy, as the game's HUD writes names and labels. */
static const char *pl_up(char *dst, u32 cap, const char *s)
{
    u32 n = 0;
    for (; s[n] && n + 1 < cap; n++) dst[n] = s[n] >= 'a' && s[n] <= 'z' ? (char)(s[n] - 32) : s[n];
    dst[n] = 0;
    return dst;
}

/* A game-style button: fill and 1 px border; grey when off. */
static void pl_button(pdraw *d, float x0, float y0, float x1, float y1, float t, int off)
{
    pd_rect(d, x0 + t, y0 + t, x1 - t, y1 - t, off ? PL_OFF : PL_BTN);
    pd_frame(d, x0, y0, x1, y1, t, off ? PL_OFF_EDGE : PL_BTN_EDGE);
}

/* The mouse over a clickable control: a light wash and a bright border, drawn over the control. Shared by the
 * selected-unit panel and the right-side rail so every button reacts the same way. */
#define PL_HOVER_WASH 0xE8F5E030u
static void pl_hover(pdraw *d, float x0, float y0, float x1, float y1, float t)
{
    pd_rect(d, x0 + t, y0 + t, x1 - t, y1 - t, PL_HOVER_WASH);
    pd_frame(d, x0, y0, x1, y1, t, PL_TEXT);
}

/* The mouse in UI coordinates, recorded from the in-game root's input (rail.h); ok = 0 when unknown or a modal
 * window has it. Only used for hover highlights. */
static float g_ui_mouse[2];
static int g_ui_mouse_ok;

static void sb_secs(sbuf *s, float v);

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

static void sb_secs(sbuf *s, float v)   /* countdown: 4.3s, 12s, 1:05 */
{
    if (v < 0) v = 0;
    if (v < 10) { sb_1(s, v); sb_s(s, "s"); return; }
    int t = (int)(v + 0.5f);
    if (t < 60) { sb_i(s, t); sb_s(s, "s"); return; }
    sb_i(s, t / 60); sb_s(s, t % 60 < 10 ? ":0" : ":"); sb_i(s, t % 60);
}

/* Time to the next shot: the longer of the reload and the aim countdowns; *aiming says which. 0: none. */
static float pl_next(const pm_wpn *w, int *aiming)
{
    float r = w->reload >= 0 ? w->reload_s : 0, a = w->aim < 1 && w->aim_s > 0 ? w->aim_s : 0;
    *aiming = a > r;
    return a > r ? a : r;
}

/* ---- pieces ---- */

typedef struct { float s, t; const pf_size *f12, *f11, *f10, *f9, *f13; } pl_ctx;

static float pl_px(const pl_ctx *c, float v) { return snap(v * c->s); }

/* Salvo bar: rounds left of n, the part the ammo pool can't cover hatched, or a reload timer. */
static void pl_salvo_bar(pdraw *d, float x0, float y0, float x1, float y1, int left, int n, int cap, float reload,
                         u32 col, int off)
{
    pd_rect(d, x0, y0, x1, y1, pl_dim(pl_alpha(PL_SALVO, 0.16f), off));
    float w = x1 - x0;
    if (reload >= 0) {     /* also an enemy's bar, which has no salvo count */
        pd_rect(d, x0, y0, snap(x0 + w * reload), y1, pl_dim(pl_alpha(col, 0.6f), off));
        return;
    }
    if (n <= 0) return;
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
    int rounds = 0, cap = 0, known = 1, on = 0, any = 0, engaged = 0, empty = 0, load = 0;
    for (u32 i = 0; i < m->n; i++) {
        const pm_wpn *w = &m->u[i].w[col];
        if (!w->valid) continue;
        any++;
        on |= w->on;
        engaged |= w->engaged && w->on;
        load += w->cap;
        if (w->rounds < 0) known = 0;
        else { rounds += w->rounds; cap += w->cap; empty += w->rounds == 0; }
    }
    if (!any) return;
    int off = !on;
    float t = c->t, g = pl_px(c, 2);
    x0 += g; y0 += g; x1 -= g; y1 -= g;
    pl_button(d, x0, y0, x1, y1, t, off);

    float pad = pl_px(c, 6), base = snap(y0 + (y1 - y0) / 2 + c->f13->ascent / 2 - 1);
    float right = x1 - pad;

    /* right to left: Rearm, or the salvo (one unit, not in a fire panel) with its reload countdown, or how many
     * units of a stack are empty; then the ammo count */
    sbuf b = {{0}, 0};
    if (known && rounds == 0) {
        right = pd_text_r(d, c->f11, right, base, "REARM", pl_dim(PL_BAD, off)) - pl_px(c, 5);
    } else if (known && m->n == 1 && !engaged && m->u[0].w[col].salvo_n > 0) {
        const pm_wpn *w = &m->u[0].w[col];
        int n = w->salvo_n, pool = w->rounds < n ? w->rounds : n, low = pl_low(w);
        u32 sc = low ? PL_SALVO_LOW : PL_SALVO;
        float bw = pl_px(c, 30), bh = pl_px(c, 6), by = snap(base - c->f13->ascent / 2 - bh / 2 + pl_px(c, 1));
        if (w->reload >= 0) {
            sb_secs(&b, w->reload_s);
            right = pd_text_r(d, c->f11, right, base, b.b, pl_dim(sc, off)) - pl_px(c, 4);
            b.n = 0; b.b[0] = 0;
        }
        pl_salvo_bar(d, right - bw, by, right, by + bh, w->salvo_left, n, pool, w->reload, sc, off);
        right -= bw + pl_px(c, 4);
        if (w->reload < 0) {
            sb_i(&b, w->salvo_left);
            right = pd_text_r(d, c->f11, right, base, b.b, pl_dim(sc, off));
            b.n = 0; b.b[0] = 0;
        }
        right -= pl_px(c, 5);
    } else if (known && empty) {
        sb_i(&b, empty); sb_s(&b, " EMPTY");
        right = pd_text_r(d, c->f10, right, base, b.b, pl_dim(PL_BAD, off)) - pl_px(c, 5);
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
        /* rounds left unknown (an enemy's, as the game's panel) or the sim weapon not found: the full load alone */
        if (load > 0) {
            sb_s(&b, "/"); sb_i(&b, load);
            right = pd_text_r(d, c->f12, right, base, b.b, pl_dim(PL_MUTE, off));
            b.n = 0; b.b[0] = 0;
        }
        right = pd_text_r(d, c->f13, right, base, "-", pl_dim(PL_MUTE, off));
    }

    char nm[32];
    pl_text_fit(d, c->f12, x0 + pad, base, pl_up(nm, sizeof nm, m->wname[col]), right - pl_px(c, 5) - (x0 + pad),
                pl_dim(PL_TEXT, off));

    /* ammo line */
    float lh = pl_px(c, 2) < 1 ? 1 : pl_px(c, 2);
    float ly1 = y1 - t, ly0 = ly1 - lh, lx0 = x0 + t, lx1 = x1 - t;
    pd_rect(d, lx0, ly0, lx1, ly1, pl_dim(0x0000003Cu, off));
    if (known && cap > 0)
        pd_rect(d, lx0, ly0, snap(lx0 + (lx1 - lx0) * rounds / cap), ly1,
                pl_dim(rounds * 10 < cap * 3 ? PL_WARN : PL_MUTE, off));
}

static void pl_supply(pdraw *d, const pl_ctx *c, const pm_model *m, float x0, float y0, float x1, float y1)
{
    float sup = 0, max = 0;
    for (u32 i = 0; i < m->n; i++) if (m->u[i].has_supply) { sup += m->u[i].supply; max += m->u[i].supply_max; }
    float pad = pl_px(c, 7), base = snap(y0 + (y1 - y0) / 2 + c->f13->ascent / 2 - 1);
    float x = pd_text(d, c->f12, x0 + pad, base, "SUPPLY", PL_MUTE) + pl_px(c, 8);
    sbuf b = {{0}, 0};
    sb_i(&b, (int)(sup + 0.5f));
    x = pd_text(d, c->f13, x, base, b.b, sup < max * 0.3f ? PL_WARN : PL_TEXT);
    b.n = 0; b.b[0] = 0;
    sb_s(&b, "/"); sb_i(&b, (int)(max + 0.5f));
    x = pd_text(d, c->f12, x, base, b.b, PL_MUTE) + pl_px(c, 10);
    float bh = pl_px(c, 7), by = snap(base - c->f13->ascent / 2 - bh / 2 + pl_px(c, 1));
    if (x1 - pad > x) pl_seg_bar(d, x, by, x1 - pad, by + bh, sup, max, 1, 0, PL_SALVO, pl_alpha(PL_SALVO, 0.16f), 0);
}

/* One of the supply vehicle's toggles (what it hands out): a button like a weapon's, grey while switched off. */
static void pl_supply_toggle(pdraw *d, const pl_ctx *c, const char *label, int on, float x0, float y0, float x1,
                             float y1)
{
    float t = c->t, g = pl_px(c, 2);
    x0 += g; y0 += g; x1 -= g; y1 -= g;
    pl_button(d, x0, y0, x1, y1, t, !on);
    float base = snap(y0 + (y1 - y0) / 2 + c->f12->ascent / 2 - 1), w = pl_text_w(c->f12, label);
    pd_text(d, c->f12, snap(x0 + (x1 - x0 - w) / 2), base, label, pl_dim(PL_TEXT, !on));
}

/* ---- fire panels ---- */

static int pl_firing(const pm_wpn *w) { return w->valid && w->on && w->engaged && w->rounds != 0; }

static void pl_fire(pdraw *d, const pl_ctx *c, const pm_model *m, u32 col, float x0, float x1, float bottom)
{
    int any = 0;
    for (u32 i = 0; i < m->n; i++) any |= pl_firing(&m->u[i].w[col]);
    if (!any) return;
    int one = m->n == 1;
    float rh = pl_px(c, one ? 20 : 16), t = c->t;
    const pf_size *f = one ? pf_pick(11.5f * c->s) : c->f10;
    float top = bottom - m->n * rh - (m->n - 1) * t - t;
    pd_rect(d, x0, top, x1, bottom, PL_BG);
    pd_frame(d, x0, top, x1, bottom + t, t, PL_EDGE);

    float pad = pl_px(c, 6), hitw = pl_px(c, 24), numw = m->enemy ? 0 : pl_text_w(f, "00.0s"), gap = pl_px(c, 5);
    for (u32 i = 0; i < m->n; i++) {
        float ry = top + t + i * (rh + t);
        if (i) pd_rect(d, x0 + t, ry - t, x1 - t, ry, PL_LINE);
        const pm_wpn *w = &m->u[i].w[col];
        float base = snap(ry + rh / 2 + f->ascent / 2 - 1);
        if (!pl_firing(w)) {
            pd_rect(d, x0 + t, ry, x1 - t, ry + rh, 0x0000002Eu);
            if (w->valid && w->on && w->rounds == 0)
                pd_text(d, f, x0 + pad, base, "EMPTY", PL_BAD);
            else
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
        pd_rect(d, bx0, by, snap(bx0 + (bx1 - bx0) * w->aim), by + ah, w->aim < 1 ? PL_AIM : 0xE3ECD9FFu);
        pl_salvo_bar(d, bx0, by + ah + g2, bx1, by + ah + g2 + sh, w->salvo_left, n, pool, w->reload, sc, 0);

        /* the time to the next shot while reloading or aiming, else the rounds left in the salvo */
        if (m->enemy) continue;
        b.n = 0; b.b[0] = 0;
        int aiming;
        float next = pl_next(w, &aiming);
        if (next > 0) {
            sb_secs(&b, next);
            pd_text_r(d, f, x1 - pad, base, b.b, aiming ? PL_AIM : sc);
        } else {
            sb_i(&b, w->reload >= 0 ? pool : w->salvo_left);
            pd_text_r(d, f, x1 - pad, base, b.b, sc);
        }
    }
}

/* ---- unit chips ---- */

/* Health segments: one per point while they stay at least 3 px wide, else one per 2, 5, 10, 20, 50... points. */
static int pl_hp_segs(float max, float w)
{
    static const int step[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};
    int pts = (int)(max + 0.5f);
    if (pts < 1) return 1;
    for (u32 k = 0; k < sizeof step / sizeof step[0]; k++) {
        int n = (pts + step[k] - 1) / step[k];
        if (n * 3 <= w) return n;
    }
    return 1;
}

static void pl_chip(pdraw *d, const pl_ctx *c, const pm_unit *u, int one, float x0, float y0, float x1,
                    float y1)
{
    float padx = pl_px(c, 7), x = x0 + padx, r = x1 - padx, y = y0 + pl_px(c, 5);
    const pf_size *f = c->f11;
    char hp[16], mo[24], fu[24];
    sbuf b = {{0}, 0};
    int rank = u->rank;     /* every unit, armed or not, identified or not: the game's panel shows it too */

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
        int segs = pl_hp_segs(u->hp_max, bar_r - x);
        float gap = segs > 10 ? (c->t) : pl_px(c, 2);
        if (segs * (gap + 2) > bar_r - x) gap = 0;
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
    if (rank >= 0) {
        const char *rk = rank < 5 ? pl_rank[rank] : "?";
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
        float fx = rank >= 0 ? split : x;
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
#define PL_CH  16     /* cargo row */

/* Where the last drawn panel put its clickable parts (screen rectangles x0, y0, x1, y1), for the click hook. */
typedef struct {
    int shown;
    float frame[4], name[4];
    int col_shown[PM_COLS];
    float col[PM_COLS][4];
    int cargo_shown[4];
    float cargo[4][4];        /* the passenger cell above unit i */
    int sup_shown;
    float sup[3][4];          /* the supply toggles: ammo, fuel, repair */
} pl_hits;
static pl_hits g_pl_hits;

/* Which of those parts the game's own buttons were moved onto on the last frame (panel_buttons.h), i.e. which
 * really take a click; only these get a hover highlight. */
typedef struct { int name, col[PM_COLS], sup[3], cargo[4]; } pl_clicks;
static pl_clicks g_pl_click;

static const char *const pl_sup_label[3] = {"AMMO", "FUEL", "REPAIR"};

static void pl_set(float *r, float x0, float y0, float x1, float y1) { r[0] = x0; r[1] = y0; r[2] = x1; r[3] = y1; }
static int pl_in(const float *r, float x, float y) { return x >= r[0] && x < r[2] && y >= r[1] && y < r[3]; }

static int pl_armed(const pm_unit *u)
{
    for (u32 k = 0; k < PM_COLS; k++) if (u->w[k].valid) return 1;
    return 0;
}

/* Draws the panel centred on cx with its bottom at y = bottom. */
static void pd_panel(pdraw *d, float cx, float bottom, const pm_model *m)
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
    float x0 = snap(cx - pl_px(&c, PL_W) / 2), x1 = x0 + pl_px(&c, PL_W), y1 = snap(bottom);

    /* the weapons row: weapon columns, or supply for supply vehicles, or nothing for unarmed units */
    int armed = 0, supply = 0;
    for (u32 i = 0; i < m->n; i++) { armed |= pl_armed(&m->u[i]); supply |= m->u[i].has_supply; }
    int supply_only = !armed && supply, cargo = 0;
    for (u32 i = 0; i < m->n; i++) cargo |= m->u[i].passenger[0] != 0;
    float uy = y1 - t - pl_px(&c, PL_UH);
    float cy = cargo ? uy - t - pl_px(&c, PL_CH) : uy;    /* top of the cargo row */
    float wy = cy - t - pl_px(&c, PL_WH), y0 = armed || supply ? wy - t : cy - t;

    memset(&g_pl_hits, 0, sizeof g_pl_hits);
    g_pl_hits.shown = 1;
    pl_set(g_pl_hits.frame, x0, y0, x1, y1);

    pd_rect(d, x0, y0, x1, y1, PL_BG);
    pd_frame(d, x0, y0, x1, y1, t, PL_EDGE);
    float ix0 = x0 + t, ix1 = x1 - t;

    if (supply_only) {
        /* the supply readout, then (own vehicles) the game's ammo / fuel / repair toggles on the right */
        float tx0 = m->sup_toggles ? snap(ix1 - 3 * pl_px(&c, 92)) : ix1;
        pl_supply(d, &c, m, ix0, wy, tx0, cy - t);
        if (m->sup_toggles) {
            g_pl_hits.sup_shown = 1;
            float tw = (ix1 - tx0) / 3;
            for (u32 k = 0; k < 3; k++) {
                float bx0 = snap(tx0 + k * tw), bx1 = k == 2 ? ix1 : snap(tx0 + (k + 1) * tw);
                pl_supply_toggle(d, &c, pl_sup_label[k], m->sup_on[k], bx0, wy, bx1, cy - t);
                pl_set(g_pl_hits.sup[k], bx0, wy, bx1, cy - t);
            }
        }
        pd_rect(d, ix0, cy - t, ix1, cy, PL_LINE);
    } else if (armed) {
        float cw = (ix1 - ix0) / PM_COLS;
        for (u32 k = 0; k < PM_COLS; k++) {
            float cx0 = snap(ix0 + k * cw), cx1 = k == PM_COLS - 1 ? ix1 : snap(ix0 + (k + 1) * cw);
            pl_weapon(d, &c, m, k, cx0, wy, cx1, cy - t);
            for (u32 i = 0; i < m->n; i++) g_pl_hits.col_shown[k] |= m->u[i].w[k].valid;
            pl_set(g_pl_hits.col[k], cx0, wy, cx1, cy - t);
        }
        pd_rect(d, ix0, cy - t, ix1, cy, PL_LINE);
    }

    float idx1 = ix0 + pl_px(&c, PL_ID);

    /* cargo row: each passenger above the unit carrying it */
    if (cargo) {
        float base = snap(cy + (uy - t - cy) / 2 + c.f10->ascent / 2 - 1), pad = pl_px(&c, 7);
        pd_rect(d, ix0, cy, idx1, uy - t, PL_HEAD);
        pd_text(d, c.f9, ix0 + pad, base, "CARRYING", PL_MUTE);
        float cw = (ix1 - idx1) / m->n;
        for (u32 i = 0; i < m->n; i++) {
            float cx0 = snap(idx1 + i * cw), cx1 = i == m->n - 1 ? ix1 : snap(idx1 + (i + 1) * cw);
            pd_rect(d, cx0, cy, cx0 + t, uy - t, PL_LINE);
            if (!m->u[i].passenger[0]) continue;
            char nm[40];
            float px0 = cx0 + t + pad, mk = pl_px(&c, 5);
            pd_rect(d, px0, snap(base - c.f10->ascent / 2 - mk / 2), px0 + mk,
                    snap(base - c.f10->ascent / 2 - mk / 2) + mk, PL_SALVO);   /* marker, like vanilla's icon */
            pl_text_fit(d, c.f10, px0 + mk + pl_px(&c, 5), base, pl_up(nm, sizeof nm, m->u[i].passenger),
                        cx1 - pad - (px0 + mk + pl_px(&c, 5)), PL_TEXT);
            g_pl_hits.cargo_shown[i] = 1;
            pl_set(g_pl_hits.cargo[i], cx0 + t, cy, cx1, uy - t);
        }
        pd_rect(d, ix0, uy - t, ix1, uy, PL_LINE);
    }

    /* identity cell */
    pd_rect(d, ix0, uy, idx1, y1 - t, PL_HEAD);
    pl_set(g_pl_hits.name, ix0, uy, idx1, y1 - t);
    {
        float pad = pl_px(&c, 7), base = snap(uy + (y1 - t - uy) / 2 + c.f13->ascent / 2 - 1);
        char xn[8] = {0}, nm[48];
        if (m->n > 1) { xn[0] = 'x'; xn[1] = (char)('0' + m->n); }
        float xw = m->n > 1 ? pl_text_w(c.f12, xn) + pl_px(&c, 2) : 0;
        float nx0 = ix0 + pad;
        if (m->command) nx0 = pd_text(d, c.f9, nx0, base, "CMD", PL_SALVO) + pl_px(&c, 4);
        float nx = pl_text_fit(d, c.f13, nx0, base, m->name[0] ? pl_up(nm, sizeof nm, m->name) : "-",
                               idx1 - pad - xw - nx0, PL_TEXT);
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

    /* hover: whichever clickable part the mouse is over (buttons are drawn 2 px inside their cell) */
    if (g_ui_mouse_ok) {
        float mx = g_ui_mouse[0], my = g_ui_mouse[1], g = pl_px(&c, 2);
        const float *h = 0;
        float in = 0;
        for (u32 k = 0; k < PM_COLS && !h; k++)
            if (g_pl_click.col[k] && g_pl_hits.col_shown[k] && !supply_only && pl_in(g_pl_hits.col[k], mx, my))
                h = g_pl_hits.col[k], in = g;
        for (u32 k = 0; k < 3 && !h; k++)
            if (g_pl_click.sup[k] && g_pl_hits.sup_shown && pl_in(g_pl_hits.sup[k], mx, my)) h = g_pl_hits.sup[k], in = g;
        for (u32 i = 0; i < 4 && !h; i++)
            if (g_pl_click.cargo[i] && g_pl_hits.cargo_shown[i] && pl_in(g_pl_hits.cargo[i], mx, my)) h = g_pl_hits.cargo[i];
        if (!h && g_pl_click.name && pl_in(g_pl_hits.name, mx, my)) h = g_pl_hits.name;
        if (h) pl_hover(d, h[0] + in, h[1] + in, h[2] - in, h[3] - in, t);
    }

    /* fire panels above the weapon columns */
    if (armed) {
        float cw = (ix1 - ix0) / PM_COLS;
        for (u32 k = 0; k < PM_COLS; k++) {
            float cx0 = snap(ix0 + k * cw), cx1 = k == PM_COLS - 1 ? ix1 : snap(ix0 + (k + 1) * cw);
            pl_fire(d, &c, m, k, cx0 - t, cx1 + (k == PM_COLS - 1 ? t : 0), y0);
        }
    }
}
