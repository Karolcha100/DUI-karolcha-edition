/* ------------------------------------------------------------------------------------------------ */
/* Battlefield label redesign: pure drawing helpers (no game memory)                                */
/*
 * Everything here only queues shapes on a pdraw (panel.h), so the host test (tests/label-tile.c) renders it with the
 * same code the game runs. labels.h reads the label and calls these.
 */

static float lr_unit(float plate_h)   /* mockup pixels -> screen pixels: the mockup plate is 34 px at 1x */
{
    float u = plate_h / 34.0f;
    return u < 0.5f ? 0.5f : u > 4 ? 4 : u;
}
static float lr_px(float v) { float r = snap(v); return r < 1 ? 1 : r; }
static u32 lr_fade(u32 rgba, float f) { return (rgba & ~0xFFu) | (u32)((rgba & 0xFF) * f + 0.5f); }

/* The plate rectangle on the pixel grid. Labels sit at fractional screen positions, so each edge of the plate (and
 * of the morale ring drawn on it) rounds to its own pixel: as a unit moves, the plate and ring grow and shrink by a
 * pixel on alternate sides. Here the size is whole pixels and each corner lands a quarter pixel past a pixel
 * boundary, clear of the pixel centres whether the rasteriser puts them at n or at n + 0.5, so every edge covers the
 * same pixels each frame and the plate moves in whole-pixel steps. The corner moves by at most half a pixel. */
static float lr_floor(float v) { float i = (float)(int)v; return i > v ? i - 1 : i; }
static void lr_plate_snap(const float *r, float *o)
{
    float x = lr_floor(r[0] + 0.25f) + 0.25f, y = lr_floor(r[1] + 0.25f) + 0.25f;
    float w = (float)(int)(r[2] - r[0] + 0.5f), h = (float)(int)(r[3] - r[1] + 0.5f);
    o[0] = x; o[1] = y; o[2] = x + w; o[3] = y + h;
}

/* A trapezoid: x0..x1 along the bottom (y1), the top corners shifted by t0 / t1. Batched only; the FillRect path draws
 * the bottom rectangle. */
static void lr_quad(pdraw *d, float x0, float y0, float x1, float y1, float t0, float t1, u32 rgba)
{
    if (!g_panel_batch || (t0 == 0 && t1 == 0)) { pd_rect(d, x0, y0, x1, y1, rgba); return; }
    if (!(rgba & 0xFF) || y1 <= y0 || x1 < x0 || x1 + t1 < x0 + t0 || (x1 <= x0 && x1 + t1 <= x0 + t0)) return;
    if (g_pb_n >= PB_MAX && !PB_SPILL(d)) { g_pb_dropped++; return; }
    pb_quad *q = &g_pb[g_pb_n++];
    q->x0 = x0; q->y0 = y0; q->x1 = x1; q->y1 = y1; q->t0 = t0; q->t1 = t1;
    q->argb = (rgba >> 8) | (rgba << 24);
    d->rects++;
}

/* Vertical clip for the shapes below (the lock-on tile's refill draws it in two bands). */
static float g_lr_clip0 = -1e30f, g_lr_clip1 = 1e30f;

static void lr_rect(pdraw *d, float x0, float y0, float x1, float y1, u32 rgba)
{
    if (y0 < g_lr_clip0) y0 = g_lr_clip0;
    if (y1 > g_lr_clip1) y1 = g_lr_clip1;
    pd_rect(d, x0, y0, x1, y1, rgba);
}

/* A convex polygon (n <= 8 points, either winding) as trapezoids, one per band between its corners' heights. */
static void lr_convex(pdraw *d, const float (*p)[2], int n, u32 rgba)
{
    float ys[8];
    int m = 0;
    if (n > 8) n = 8;
    for (int i = 0; i < n; i++) {   /* the corners' distinct heights, sorted */
        float y = p[i][1];
        int j = 0, dup = 0;
        for (; j < m; j++) if (ys[j] == y) dup = 1;
        if (dup) continue;
        for (j = m++; j > 0 && ys[j - 1] > y; j--) ys[j] = ys[j - 1];
        ys[j] = y;
    }
    for (int s = 0; s + 1 < m; s++) {
        float ya = ys[s], yb = ys[s + 1], la = 1e30f, ra = -1e30f, lb = 1e30f, rb = -1e30f;
        for (int i = 0; i < n; i++) {   /* the edges spanning the band give its left and right sides */
            const float *a = p[i], *b = p[(i + 1) % n];
            if (a[1] > b[1]) { const float *t = a; a = b; b = t; }
            if (!(a[1] <= ya && b[1] >= yb && b[1] > a[1])) continue;
            float k = (b[0] - a[0]) / (b[1] - a[1]), xa = a[0] + (ya - a[1]) * k, xb = a[0] + (yb - a[1]) * k;
            if (xa + xb < la + lb) { la = xa; lb = xb; }
            if (xa + xb > ra + rb) { ra = xa; rb = xb; }
        }
        if (!(ra > -1e29f) || yb <= g_lr_clip0 || ya >= g_lr_clip1) continue;
        if (ya < g_lr_clip0 || yb > g_lr_clip1) {   /* cut the band: its sides are straight */
            float c0 = ya < g_lr_clip0 ? g_lr_clip0 : ya, c1 = yb > g_lr_clip1 ? g_lr_clip1 : yb, h = yb - ya;
            float l0 = la + (lb - la) * (c0 - ya) / h, l1 = la + (lb - la) * (c1 - ya) / h;
            float r0 = ra + (rb - ra) * (c0 - ya) / h, r1 = ra + (rb - ra) * (c1 - ya) / h;
            la = l0; lb = l1; ra = r0; rb = r1; ya = c0; yb = c1;
        }
        lr_quad(d, lb, ya, rb, yb, la - lb, ra - rb, rgba);
    }
}

/* sin and cos of t turns, t in 0..1 (no libm in the DLL): a 15-degree table turned by the rest. */
static void lr_sincos(float t, float *s, float *c)
{
    static const float tab[24][2] = {   /* {sin, cos} of 15 * k degrees */
        {0, 1}, {0.258819f, 0.965926f}, {0.5f, 0.866025f}, {0.707107f, 0.707107f}, {0.866025f, 0.5f},
        {0.965926f, 0.258819f}, {1, 0}, {0.965926f, -0.258819f}, {0.866025f, -0.5f}, {0.707107f, -0.707107f},
        {0.5f, -0.866025f}, {0.258819f, -0.965926f}, {0, -1}, {-0.258819f, -0.965926f}, {-0.5f, -0.866025f},
        {-0.707107f, -0.707107f}, {-0.866025f, -0.5f}, {-0.965926f, -0.258819f}, {-1, 0}, {-0.965926f, 0.258819f},
        {-0.866025f, 0.5f}, {-0.707107f, 0.707107f}, {-0.5f, 0.866025f}, {-0.258819f, 0.965926f}};
    float x = t * 24;
    int k = (int)x;
    if (k < 0) k = 0;
    if (k > 23) k = 23;
    float r = (x - k) * 0.2617994f, r2 = r * r, sr = r - r * r2 / 6, cr = 1 - r2 / 2 + r2 * r2 / 24;
    *s = tab[k][0] * cr + tab[k][1] * sr;
    *c = tab[k][1] * cr - tab[k][0] * sr;
}

/* The part of a ring (radii ri..ro) from a to b turns, clockwise from 12 o'clock. */
#define LR_ARC_STEPS 24
static void lr_arc(pdraw *d, float cx, float cy, float ri, float ro, float a, float b, u32 rgba)
{
    if (!(b > a)) return;
    int n = (int)((b - a) * LR_ARC_STEPS + 0.999f);
    if (n < 1) n = 1;
    float s0, c0;
    lr_sincos(a, &s0, &c0);
    for (int i = 1; i <= n; i++) {
        float s1, c1;
        lr_sincos(a + (b - a) * i / n, &s1, &c1);
        float q[4][2] = {{cx + ro * s0, cy - ro * c0}, {cx + ro * s1, cy - ro * c1},
                         {cx + ri * s1, cy - ri * c1}, {cx + ri * s0, cy - ri * c0}};
        lr_convex(d, q, 4, rgba);
        s0 = s1; c0 = c1;
    }
}

/* ---- lock-on tile ---- */

/* The user's "Lock-on tile" design (label-notes.md "Redesign"). Timing: one phase is 0.4 s (picked on the design's
 * test bench). A shot flashes for one phase; continuous fire blinks flash / dim one phase each. */
#define LR_PHASE_MS     400
#define LR_FIRING_MS    (2 * LR_PHASE_MS)   /* a shot keeps the unit "firing" for one blink period */
#define LR_HELD_OPACITY 0.45f

/* The design's createFirePulse: while firing, flash for a phase, dim for a phase, repeat, starting with a flash. The
 * wave runs on its own clock, not the shots'. When firing stops, a flash in progress finishes and no new one starts. */
typedef struct { u32 start, flash_end; u8 on; } lr_pulse;
static int lr_pulse_update(lr_pulse *p, u32 now_ms, int firing)
{
    if (!firing) { p->on = 0; return (int)(p->flash_end - now_ms) > 0; }
    if (!p->on) { p->on = 1; p->start = now_ms; }
    u32 phase = (now_ms - p->start) / LR_PHASE_MS;
    if (phase & 1) return 0;
    p->flash_end = p->start + (phase + 1) * LR_PHASE_MS;
    return 1;
}

/* One layer of the tile at opacity op, clipped to the current vertical clip. The glyph is the design's 24-unit SVG
 * (ring r 7 / stroke 2.4, four ticks, dot r 2), 13.5 of the tile's 17. Mockup colours map to the palette:
 * #141618 -> GP_BLOCK_10, border #A3B7C0 -> GP_TEXT_4, white -> GP_BLOCK_2 / GP_LINE_1, track white 28 % ->
 * GP_BLOCK_21. */
static void lr_tile_layer(pdraw *d, float x0, float y0, float sz, float p, float op)
{
    int locked = p >= 1;
    float x1 = x0 + sz, y1 = y0 + sz;
    u32 ink = lr_fade(locked ? GP_BLOCK_10 : GP_LINE_1, op), edge = lr_fade(locked ? GP_BLOCK_2 : GP_TEXT_4, op);
    lr_rect(d, x0, y0, x1, y0 + 1, edge);
    lr_rect(d, x0, y1 - 1, x1, y1, edge);
    lr_rect(d, x0, y0 + 1, x0 + 1, y1 - 1, edge);
    lr_rect(d, x1 - 1, y0 + 1, x1, y1 - 1, edge);
    lr_rect(d, x0 + 1, y0 + 1, x1 - 1, y1 - 1, lr_fade(locked ? GP_BLOCK_2 : GP_BLOCK_10, op));

    float g = sz * 13.5f / 17 / 24, cx = x0 + sz / 2, cy = y0 + sz / 2;   /* g: screen px per glyph unit */
    float ro = 8.2f * g, ri = 5.8f * g;
    if (!locked) lr_arc(d, cx, cy, ri, ro, p, 1, lr_fade(GP_BLOCK_21, op));
    lr_arc(d, cx, cy, ri, ro, 0, p, ink);

    /* Ticks: M12 1.5V5 M12 19V22.5 M1.5 12H5 M19 12H22.5, stroke 1.8, on whole pixels. */
    float w = lr_px(1.8f * g), a = snap(cx - w / 2), b = snap(cy - w / 2);
    float n0 = snap(cy - 10.5f * g), n1 = snap(cy - 7 * g), f0 = snap(cy + 7 * g), f1 = snap(cy + 10.5f * g);
    float e0 = snap(cx - 10.5f * g), e1 = snap(cx - 7 * g), r0 = snap(cx + 7 * g), r1 = snap(cx + 10.5f * g);
    if (n1 <= n0) n1 = n0 + 1;
    if (f1 <= f0) f1 = f0 + 1;
    if (e1 <= e0) e1 = e0 + 1;
    if (r1 <= r0) r1 = r0 + 1;
    lr_rect(d, a, n0, a + w, n1, ink);
    lr_rect(d, a, f0, a + w, f1, ink);
    lr_rect(d, e0, b, e1, b + w, ink);
    lr_rect(d, r0, b, r1, b + w, ink);
    if (locked) {   /* centre dot, an octagon */
        float o[8][2];
        for (int i = 0; i < 8; i++) {
            lr_sincos(i / 8.0f, &o[i][0], &o[i][1]);
            o[i][0] = cx + 2 * g * o[i][0]; o[i][1] = cy - 2 * g * o[i][1];
        }
        lr_convex(d, o, 8, ink);
    }
}

/* The tile, side sz, at x0,y0. p = aim progress 0..1 (1 = locked: white tile, dark glyph, centre dot).
 * flashing: full opacity and a halo 2 design px outside the tile (white 55 % -> GP_LINE_8); it overrides the rest.
 * refill >= 0 (locked only): the dimmed tile filling from the bottom, the lower refill fraction at full opacity
 * with a hard edge. Otherwise dimmed (locked only): 45 % opacity. */
static void lr_lock_tile(pdraw *d, float x0, float y0, float sz, float p, int flashing, int dimmed, float refill,
                         float u)
{
    if (!(p >= 0)) p = 0;
    if (p > 1) p = 1;
    int locked = p >= 1;
    if (flashing && locked) {
        float h = lr_px(2 * u);
        pd_frame(d, x0 - h, y0 - h, x0 + sz + h, y0 + sz + h, h, GP_LINE_8);
        lr_tile_layer(d, x0, y0, sz, p, 1);
        return;
    }
    if (!locked || !(refill >= 0)) {
        lr_tile_layer(d, x0, y0, sz, p, locked && dimmed ? LR_HELD_OPACITY : 1);
        return;
    }
    float cut = snap(y0 + sz - sz * (refill > 1 ? 1 : refill));
    g_lr_clip1 = cut;
    lr_tile_layer(d, x0, y0, sz, p, LR_HELD_OPACITY);
    g_lr_clip0 = cut; g_lr_clip1 = 1e30f;
    lr_tile_layer(d, x0, y0, sz, p, 1);
    g_lr_clip0 = -1e30f;
}

/* ---- lock-on tile state (pure: labels.h fills the input from the label and its sim record) ---- */

#define LR_NO_TARGET 0xFFFFFFFFu

/* One frame of one label. With a sim record (rec), everything comes from the turret the game's label shows (the first
 * engaged one): its target handle, its aim clock, the rounds left in its weapons' stocks and the latest-fired
 * weapon's salvo reload. Without one, only the game's own aim value and the label's ammo fractions. */
typedef struct {
    float now;              /* sim time (sim_now), < 0 unknown */
    u32 ms;                 /* real time */
    int rec;                /* a fresh sim record with an engaged turret */
    u32 target, turret;     /* rec: the turret's target handle (T+0x120) and the turret itself */
    int tstate;             /* rec: turret state T+0x84: 0/1 idle, 2 aiming, 3..6 aimed */
    float aim_start, aim_end;   /* rec: the aim clock T+0x2C / T+0x28 */
    float aim_base;         /* rec: the active weapon's aim time (TempsDeVisee), the estimate for an aim not started */
    int rounds;             /* rec: rounds in the turret's stocks (reserve + loaded), < 0 unknown */
    float rl_start, rl_ready;   /* rec: salvo reload, start < ready while one runs */
    float aim;              /* no rec: the game's aim progress 0..1 */
    int ammo_drop;          /* no rec: one of the label's ammo fractions went down */
    int ident;              /* the unit is identified (unidentified: no reload, nor its end) */
} lr_aim_in;

#define LR_SHOT_WAIT_MS 300   /* longest a shot waits for the aim ring: 0.18 s early plus a frame or two */

typedef struct {
    u8 init, locked, shot, fired, reloading, pending;
    u32 pending_ms;      /* a shot seen before the ring finished */
    u32 target, turret;
    int rounds;
    float rl_ready;      /* the salvo reload being shown (its S+0x20) */
    float f0, t0, end;   /* its fill: f0 at sim time t0, rising to 1 at end */
    u8 rebased;          /* end moved since the reload began */
    u32 shot_ms;
    lr_pulse pulse;
} lr_aim_mem;

typedef struct { float p, refill; int flashing, dimmed, shot, reload_began; } lr_aim_out;

/* Aim progress from the turret's own clock, smooth between the sim's 0.2 s ticks. The sim calls the aim done once
 * now + 0.18 s passes its end (0xD8DD8D, so it lands on a tick), up to 0.18 s early; the ring runs to the real end. */
static float lr_aim_clock(const lr_aim_in *in)
{
    if (in->tstate < 2 || in->tstate > 6) return 0;
    float a = in->aim_start, b = in->aim_end;
    if (!(b > a && b - a < 600) || in->now < 0) return 1;   /* no clock: the game shows these as done */
    float p = (in->now - a) / (b - a);
    return p < 0 ? 0 : p > 1 ? 1 : p;
}

/* When the turret's aim will be done: 0 done, -1 not started and nothing to estimate it from. An aim not started yet
 * (idle, waiting to align) is estimated as starting now. */
static float lr_aim_end(const lr_aim_in *in)
{
    if (in->tstate < 2) return in->aim_base > 0 && in->aim_base < 600 && in->now >= 0 ? in->now + in->aim_base : -1;
    if (in->tstate > 6) return 0;
    float a = in->aim_start, b = in->aim_end;
    if (!(b > a && b - a < 600)) return 0;
    return b > in->now ? b : 0;
}

static float lr_fill(const lr_aim_mem *s, float now)
{
    if (!(s->end > s->t0) || now <= s->t0) return s->f0;
    float v = s->f0 + (1 - s->f0) * (now - s->t0) / (s->end - s->t0);
    return v > 1 ? 1 : v;
}

/* The user's sequence: aiming fills the ring; locked, it is white; the first shot flashes for a phase; continued fire
 * blinks flash / dim; between shots it is dimmed; a salvo reload fills the dimmed tile from the bottom (a flash in
 * progress first finishes) until both the reload and the re-aim are done; then it is full white until the next shot. Only a new target (handle) starts over:
 * the turret re-aims the same target after every salvo (a spent salvo sends it back to state 1 at 0xD8B3E0), and the
 * game's own ring (min of aim and reload, 0x11CC07C) runs through every reload; neither is a new target. */
static lr_aim_out lr_aim_step(lr_aim_mem *s, const lr_aim_in *in)
{
    lr_aim_out o = {0, -1, 0, 0, 0, 0};
    u32 tgt = in->rec ? in->target : LR_NO_TARGET;
    if (!s->init || tgt != s->target) {
        memset(s, 0, sizeof *s);
        s->init = 1;
        s->target = tgt;
        s->turret = in->turret;
        s->rounds = in->rec ? in->rounds : -1;
    }

    int shot;
    if (in->rec) {
        /* a shot: the turret's rounds went down (a guided missile counts at launch, 0xD9AE70); another turret or a
         * resupply just moves the baseline */
        shot = in->turret == s->turret && in->rounds >= 0 && s->rounds >= 0 && in->rounds < s->rounds;
        s->turret = in->turret;
        s->rounds = in->rounds;
    } else {
        shot = in->ammo_drop;
    }

    float p;
    if (in->rec) {
        /* The sim fires on the tick it calls the aim done (0xD8DF29 right after the state machine), up to 0.18 s
         * before the aim's end: such a shot waits for the ring, at most LR_SHOT_WAIT_MS. */
        p = s->locked ? 1 : lr_aim_clock(in);
        if (!s->locked && shot) { s->pending = 1; s->pending_ms = in->ms; shot = 0; }
        if (p >= 1 || (s->pending && in->ms - s->pending_ms >= LR_SHOT_WAIT_MS)) s->locked = 1;
        if (s->locked && s->pending) { s->pending = 0; shot = 1; }
    } else {
        p = in->aim < 0 ? 0 : in->aim > 1 ? 1 : in->aim;
        s->locked = p >= 1;
        if (!s->locked) { memset(&s->pulse, 0, sizeof s->pulse); s->shot = s->fired = s->reloading = 0; }
    }
    if (s->locked) p = 1;
    o.p = p;
    if (!s->locked) return o;

    /* After a spent salvo the turret re-aims (full aim time, 0xD89CF0 state 1) while the salvo reloads, and fires
     * once both are done: the fill runs to the later of the two. A shot that comes before the fill is done (the
     * aim's 0.18 s early end) waits for it, as for the first aim. */
    float r = -1;
    if (!in->ident) {
        s->reloading = 0;   /* not even the moment it ends */
    } else {
        int rl = in->rec && in->now >= 0 && in->rl_ready > in->rl_start && in->now < in->rl_ready;
        if (rl && s->reloading && in->rl_ready != s->rl_ready) {   /* the next salvo is spent already */
            s->reloading = 0;
            if (s->pending) { s->pending = 0; shot = 1; }
        }
        int was = s->reloading;
        if (rl && !s->reloading) {   /* a new salvo reload: its start is latched when first seen */
            s->reloading = 1;
            s->rl_ready = in->rl_ready;
            s->f0 = 0;
            s->t0 = in->rl_start < in->now ? in->rl_start : in->now;
            s->end = in->rl_ready;
            s->rebased = 0;
            o.reload_began = 1;
        }
        if (s->reloading) {
            float aim = lr_aim_end(in), e = rl ? in->rl_ready : 0, cur = lr_fill(s, in->now);
            if (aim > e) e = aim;
            if (shot && was) { s->pending = 1; s->pending_ms = in->ms; shot = 0; }
            int done = aim >= 0 && e <= in->now;
            if (done || (s->pending && in->ms - s->pending_ms >= LR_SHOT_WAIT_MS)) {
                s->reloading = s->fired = s->shot = 0;   /* reloaded and aimed: full white until the next shot */
                if (s->pending) { s->pending = 0; shot = 1; }
            } else {
                if (e < in->now) e = in->now;   /* the aim hasn't started and has no estimate: hold */
                if (e != s->end) {              /* the end moved: stretch what is left */
                    s->f0 = cur; s->t0 = in->now; s->end = e; s->rebased = 1;
                } else if (rl && !s->rebased && in->rl_start < s->t0) {
                    s->t0 = in->rl_start;
                }
                r = lr_fill(s, in->now);
            }
        }
    }
    if (shot) { s->shot = 1; s->shot_ms = in->ms; o.shot = 1; }

    /* Firing: a shot this frame always starts a flash; otherwise recent shots keep the blink going, until a reload. */
    int firing = shot || (s->shot && in->ms - s->shot_ms < LR_FIRING_MS && r < 0);
    o.flashing = lr_pulse_update(&s->pulse, in->ms, firing);
    if (o.flashing) s->fired = 1;
    o.dimmed = s->fired;
    o.refill = r;
    return o;
}
