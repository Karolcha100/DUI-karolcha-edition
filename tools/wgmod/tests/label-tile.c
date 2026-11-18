/* Host render of the label lock-on tile (src/label_draw.h) in each state, no game needed.
 *
 * The queued quads go through pb_write (the code that fills the game's vertex batch) and are rasterised triangle by
 * triangle at pixel centres, beside a stand-in label plate. Checks the ring's sweep, the locked colours and the halo,
 * then writes build/label-tile.ppm (1x and 2x rows).
 * Usage: tests/run-label-tile.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef unsigned int u32;
typedef unsigned char u8;
#define THISCALL
typedef void (*fn_void)(void *);
typedef void *(*fn_ptr)(void *);
typedef float (*fn_float)(void *);

#define W 1140
#define H 160
static float fb[H][W][3];

static void blend(int x, int y, u32 argb)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    float a = (argb >> 24) / 255.0f;
    float c[3] = {((argb >> 16) & 255) / 255.0f, ((argb >> 8) & 255) / 255.0f, (argb & 255) / 255.0f};
    for (int k = 0; k < 3; k++) fb[y][x][k] = fb[y][x][k] * (1 - a) + c[k] * a;
}
static void host_fill(void *drawer, void *ctx, const float *r, const u8 *c, int layer)
{
    (void)drawer; (void)ctx; (void)r; (void)c; (void)layer;
}
#define FillRect host_fill
static float snap(float v) { return (float)(int)(v + 0.5f); }
static int heap_ptr(const void *p) { return p != 0; }
#define IMAGE_LO 0x00400000u
#define IMAGE_HI 0x02268000u
static void log_s(const char *s) { fputs(s, stdout); }
static int bytes_match(u32 a, const u8 *e, u32 n) { (void)a; (void)e; (void)n; return 1; }
static void *hook(u32 a, const u8 *e, u32 n, void *to) { (void)a; (void)e; (void)n; (void)to; return 0; }
static void QueryPerformanceCounter(long long *t) { *t = 0; }
static void QueryPerformanceFrequency(long long *t) { *t = 1; }
#define WINAPI
typedef void *HANDLE;
static HANDLE GetModuleHandleA(const char *n) { (void)n; return 0; }
static void *GetProcAddress(HANDLE h, const char *n) { (void)h; (void)n; return 0; }
static int g_panel_redraw = 1;
static int g_panel_batch = 1;
#define PANEL_NO_GAME
static int g_panel_detail_always;
static u32 g_panel_scale = 100;
#define PB_SPILL(d) 0

#include "../src/panel.h"
#include "../src/label_draw.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static float edge(const float *a, const float *b, float px, float py)
{
    return (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]);
}
static void tri(const float *a, const float *b, const float *c, u32 argb, int closed)
{
    float x0 = a[0], x1 = a[0], y0 = a[1], y1 = a[1];
    const float *p[2] = {b, c};
    for (int i = 0; i < 2; i++) {
        if (p[i][0] < x0) x0 = p[i][0];
        if (p[i][0] > x1) x1 = p[i][0];
        if (p[i][1] < y0) y0 = p[i][1];
        if (p[i][1] > y1) y1 = p[i][1];
    }
    for (int y = (int)y0; y <= (int)y1; y++)
        for (int x = (int)x0; x <= (int)x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float e0 = edge(a, b, px, py), e1 = edge(b, c, px, py), e2 = edge(c, a, px, py);
            /* a pixel centre on a quad's diagonal belongs to its first triangle only */
            if (closed ? (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0)
                       : (e0 > 0 && e1 > 0 && e2 > 0) || (e0 < 0 && e1 < 0 && e2 < 0))
                blend(x, y, argb);
        }
}
static void flush(void)
{
    u32 n = g_pb_n;
    float *v = malloc(16 * 4 * n + 16);
    u32 *idx = malloc(4 * 6 * n + 4);
    pb_write(g_pb, n, v, idx, 0, 0, 0);
    for (u32 k = 0; k < n; k++) {
        const u32 *t = idx + 6 * k;
        u32 argb = ((u32 *)(v + 4 * t[0]))[3];
        tri(v + 4 * t[0], v + 4 * t[1], v + 4 * t[2], argb, 1);
        tri(v + 4 * t[3], v + 4 * t[4], v + 4 * t[5], argb, 0);
    }
    free(v); free(idx);
    g_pb_n = 0;
}

static void fill(float x0, float y0, float x1, float y1, u32 rgb)
{
    for (int y = (int)y0; y < (int)y1; y++) for (int x = (int)x0; x < (int)x1; x++) blend(x, y, 0xFF000000u | rgb);
}

/* A stand-in plate (34 design px tall) with the tile slot left of it, as labels.h places it. */
static void label(float px, float py, float u, float p, int firing, int dimmed, float refill, float *tile)
{
    float h = snap(34 * u), w = snap(40 * u);
    fill(px, py, px + w, py + h, 0x6A7A88);
    fill(px + 1, py + 1, px + w - 1, py + h - 1, 0x28364A);
    float sz = lr_px(17 * u), x1 = snap(px - 4 * u), y0 = snap(py + (h - sz) / 2);
    tile[0] = x1 - sz; tile[1] = y0; tile[2] = sz;
    if (p < 0) return;
    pdraw d = {0, 0, 1, 0, 0};
    lr_lock_tile(&d, x1 - sz, y0, sz, p, firing, dimmed, refill, u);
    flush();
}

/* ---- lock-on tile state: a turret replayed the way the sim runs it ----
 * Sim ticks every 0.2 s; the UI draws every 16 ms and sees the record of the last tick, its clock running on between
 * ticks (sim_now). The turret: idle (1) -> aiming (2, clock start..end) -> aimed (3) once now + 0.18 > end, and it
 * fires on that tick (0xD8DD8D, 0xD8DF29). */
typedef struct {
    u32 target;
    int state, rounds, ident, rec;
    float aim0, aim1, rl0, rl1, aim_base;
} sim_tur;

static lr_aim_mem g_m;
static lr_aim_out g_o;
static sim_tur g_t;
static float g_t_ms;   /* frame clock, ms */

/* Draw frames until sim time `until` (s). */
static void frames(float until)
{
    for (; g_t_ms < until * 1000; g_t_ms += 16) {
        lr_aim_in in;
        memset(&in, 0, sizeof in);
        in.now = g_t_ms / 1000;
        in.ms = (u32)g_t_ms;
        in.rec = g_t.rec;
        in.target = g_t.target; in.turret = 0x1000; in.tstate = g_t.state; in.rounds = g_t.rounds;
        in.aim_start = g_t.aim0; in.aim_end = g_t.aim1; in.rl_start = g_t.rl0; in.rl_ready = g_t.rl1;
        in.aim_base = g_t.aim_base;
        in.ident = g_t.ident;
        g_o = lr_aim_step(&g_m, &in);
    }
}
static int near(float a, float b, float e) { return fabsf(a - b) <= e; }

static void state_tests(void)
{
    /* Bug 1: a 0.95 s aim from t = 0. The sim calls it done on the 0.8 s tick (0.98 > 0.95) and fires right away;
     * the ring keeps running smoothly to 0.95 s and the shot's flash waits for it. */
    memset(&g_m, 0, sizeof g_m); g_t_ms = 0;
    g_t = (sim_tur){7, 2, 30, 1, 1, 0, 0.95f, 0, 0, 0};
    frames(0.5f);
    CHECK(near(g_o.p, 0.5f / 0.95f, 0.03f) && !g_o.flashing);
    frames(0.8f);
    g_t.state = 3; g_t.rounds = 29;                      /* aimed and fired on the 0.8 s tick */
    frames(0.9f);
    CHECK(g_o.p < 1 && g_o.p > 0.9f && !g_o.flashing);   /* still aiming on screen */
    frames(0.97f);
    CHECK(g_o.p == 1 && g_o.flashing);                    /* ring done: locked, the held shot flashes */

    /* Bug 2: the first shot flashes for a phase, then the tile is dimmed until the next shot (3-round salvo, 1.5 s
     * between shots, the turret stays aimed). */
    frames(1.30f);
    CHECK(g_o.p == 1 && g_o.flashing);
    frames(1.45f);
    CHECK(!g_o.flashing && g_o.dimmed && g_o.refill < 0);
    frames(2.3f);
    CHECK(!g_o.flashing && g_o.dimmed);
    g_t.rounds = 28;                                      /* second shot */
    frames(2.35f);
    CHECK(g_o.flashing);
    frames(3.8f);
    g_t.rounds = 27;                                      /* third: the salvo is spent, 5 s salvo reload */
    g_t.rl0 = 3.8f; g_t.rl1 = 8.8f;
    /* Bug 3: the turret drops to state 1 and re-aims the same target, and the game's own ring dips meanwhile. The
     * dimmed tile fills from the bottom over the reload, then is full white until the next shot. */
    g_t.state = 1;
    frames(4.2f);
    CHECK(g_o.p == 1 && g_o.flashing);                    /* the last shot's flash finishes first */
    g_t.state = 2; g_t.aim0 = 4.2f; g_t.aim1 = 5.2f;
    frames(6.3f);
    CHECK(g_o.p == 1 && !g_o.flashing && g_o.dimmed && near(g_o.refill, 2.5f / 5, 0.03f));
    g_t.state = 3;
    frames(8.0f);
    CHECK(g_o.p == 1 && near(g_o.refill, 4.2f / 5, 0.03f));
    frames(8.8f);
    g_t.rl0 = g_t.rl1 = 0;                                /* reloaded */
    frames(9.2f);
    CHECK(g_o.p == 1 && !g_o.flashing && !g_o.dimmed && g_o.refill < 0);
    g_t.rounds = 26;
    frames(9.25f);
    CHECK(g_o.flashing);

    /* The reload's start recomputed as "now" every tick (the fallback when no last shot is known): the first one
     * seen is kept, so the fill still runs. */
    frames(10.0f);
    g_t.rounds = 25; g_t.rl1 = 15.0f;
    for (float t = 10.0f; t < 12.5f; t += 0.2f) { g_t.rl0 = t; frames(t + 0.2f); }
    CHECK(near(g_o.refill, 2.5f / 5, 0.05f));

    /* A new target starts over: the ring follows the new aim. */
    g_t.target = 8; g_t.state = 2; g_t.aim0 = 12.6f; g_t.aim1 = 13.6f; g_t.rl0 = g_t.rl1 = 0;
    frames(13.1f);
    CHECK(near(g_o.p, 0.5f, 0.03f) && !g_o.flashing && !g_o.dimmed);
    /* Nothing engaged, then the same handle again: also a new aim. */
    g_t.rec = 0;
    frames(13.3f);
    g_t.rec = 1; g_t.aim0 = 13.3f; g_t.aim1 = 14.3f;
    frames(13.8f);
    CHECK(near(g_o.p, 0.5f, 0.03f));

    /* Follow-up salvo where the re-aim outlasts the reload: a 1 s reload, the turret idle for a tick, then a 1.5 s
     * aim. The fill runs to the aim's end without stepping back, and the shot (fired 0.18 s early) waits for it. */
    memset(&g_m, 0, sizeof g_m); g_t_ms = 0;
    g_t = (sim_tur){11, 3, 6, 1, 1, -5, -4, 0, 0, 1.5f};
    frames(1.0f);
    g_t.rounds = 5; g_t.state = 1; g_t.rl0 = 1.0f; g_t.rl1 = 2.0f;   /* last shot of the salvo */
    frames(1.2f);
    float f1 = g_o.refill;
    CHECK(f1 >= 0 && f1 < 0.15f);
    g_t.state = 2; g_t.aim0 = 1.2f; g_t.aim1 = 2.7f;
    frames(1.21f);
    CHECK(g_o.refill >= f1 - 1e-4f);                                  /* no step back when the end moves */
    frames(1.95f);
    float f2 = g_o.refill;
    CHECK(near(f2, (0.75f / 1.5f) * (1 - f1) + f1, 0.05f));
    frames(2.0f);
    g_t.rl0 = g_t.rl1 = 0;                                            /* reloaded, still aiming */
    frames(2.4f);
    CHECK(g_o.refill > f2 && g_o.refill < 1 && !g_o.flashing && g_o.dimmed);
    frames(2.6f);
    g_t.state = 3; g_t.rounds = 4;                                    /* aimed on the 2.6 s tick, fired */
    frames(2.65f);
    CHECK(!g_o.flashing && g_o.refill < 1 && g_o.refill > 0.9f);      /* the fill finishes first */
    frames(2.75f);
    CHECK(g_o.flashing && g_o.p == 1);
    /* A reload longer than the aim: the fill is the reload alone (as in the salvo above). Aim done, reload done, no
     * shot yet: full white. */
    frames(3.0f);
    g_t.rounds = 3; g_t.state = 1; g_t.rl0 = 3.0f; g_t.rl1 = 6.0f;
    frames(3.2f);
    g_t.state = 2; g_t.aim0 = 3.2f; g_t.aim1 = 4.7f;
    frames(4.5f);
    CHECK(near(g_o.refill, 1.5f / 3, 0.05f));
    g_t.state = 3;
    frames(6.0f);
    g_t.rl0 = g_t.rl1 = 0;
    frames(6.1f);
    CHECK(g_o.refill < 0 && !g_o.dimmed && !g_o.flashing);

    /* Unidentified: shots flash and dim, but no reload and no end of it: dimmed throughout. */
    memset(&g_m, 0, sizeof g_m); g_t_ms = 0;
    g_t = (sim_tur){9, 3, 10, 0, 1, -5, -4, 0, 0, 0};
    frames(0.1f);
    CHECK(g_o.p == 1 && !g_o.dimmed);
    g_t.rounds = 9; g_t.rl0 = 0.2f; g_t.rl1 = 3;
    frames(1.5f);
    CHECK(g_o.dimmed && g_o.refill < 0);
    g_t.rl0 = g_t.rl1 = 0;
    frames(4);
    CHECK(g_o.dimmed && !g_o.flashing);

    /* Without a sim record: the game's aim value, as before (only used if the hooks are off). */
    memset(&g_m, 0, sizeof g_m);
    lr_aim_in in;
    memset(&in, 0, sizeof in);
    in.aim = 0.4f; in.ident = 1;
    g_o = lr_aim_step(&g_m, &in);
    CHECK(near(g_o.p, 0.4f, 1e-6f));
    in.aim = 1; in.ms = 100; in.ammo_drop = 1;
    g_o = lr_aim_step(&g_m, &in);
    CHECK(g_o.p == 1 && g_o.flashing);
}

static float lum(int x, int y) { return (fb[y][x][0] + fb[y][x][1] + fb[y][x][2]) / 3; }

int main(void)
{
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { fb[y][x][0] = .29f; fb[y][x][1] = .325f; fb[y][x][2] = .196f; }

    /* sincos against known angles */
    float s, c;
    lr_sincos(0.125f, &s, &c);  CHECK(s > 0.7070f && s < 0.7072f && c > 0.7070f && c < 0.7072f);
    lr_sincos(0.3f, &s, &c);    CHECK(s > 0.9510f && s < 0.9512f && c > -0.3091f && c < -0.3089f);   /* 108 deg */
    lr_sincos(1.0f, &s, &c);    CHECK(s > -0.0001f && s < 0.0001f && c > 0.9999f);

    /* the pulse: 0.4 s flash / 0.4 s dim while firing; a flash in progress finishes when firing stops */
    {
        lr_pulse q = {0, 0, 0};
        CHECK(!lr_pulse_update(&q, 1000, 0));
        CHECK(lr_pulse_update(&q, 1000, 1) && lr_pulse_update(&q, 1399, 1));
        CHECK(!lr_pulse_update(&q, 1400, 1) && !lr_pulse_update(&q, 1799, 1));
        CHECK(lr_pulse_update(&q, 1800, 1));
        CHECK(lr_pulse_update(&q, 2100, 0) && !lr_pulse_update(&q, 2200, 0));   /* stopped mid-flash: ends at 2200 */
        CHECK(lr_pulse_update(&q, 5000, 1) && lr_pulse_update(&q, 5000, 0));   /* a lone shot gets a whole flash */
        CHECK(lr_pulse_update(&q, 5399, 0) && !lr_pulse_update(&q, 5400, 0));
        CHECK(!lr_pulse_update(&q, 5600, 0));                                   /* stopped in a dim phase: stays dim */
    }

    state_tests();

    /* plate snapping: a plate sliding across sub-pixel positions keeps its pixel width, ring band widths and inner
     * span, with pixel centres at n + 0.5 (this rasteriser) or at n (D3D9) */
    for (int conv = 0; conv < 2; conv++) {
        float c = conv ? 0 : 0.5f;
        int w0 = -1, band0 = -1;
        for (int i = 0; i < 40; i++) {
            float raw[4] = {100.03f + i * 0.0731f, 50.11f - i * 0.047f, 181.4f + i * 0.0731f, 75.62f - i * 0.047f}, r[4];
            lr_plate_snap(raw, r);
            CHECK(fabsf(r[0] - raw[0]) <= 0.5f && fabsf(r[1] - raw[1]) <= 0.5f);
            float t = lr_px(3 * lr_unit(r[3] - r[1]));
            /* pixels whose centre lies in [a, b) */
            #define COVER(a, b) ((int)ceilf((b) - c) - (int)ceilf((a) - c))
            int w = COVER(r[0], r[2]), h = COVER(r[1], r[3]);
            int band = COVER(r[0], r[0] + t) + COVER(r[2] - t, r[2]) + COVER(r[1], r[1] + t) + COVER(r[3] - t, r[3]);
            #undef COVER
            CHECK(w == 81 && h == 26);
            if (w0 < 0) { w0 = w; band0 = band; }
            CHECK(w == w0 && band == band0);
        }
    }

    static const struct { float p; int firing, dimmed; float refill; } st[] = {
        {-1, 0, 0, -1}, {0, 0, 0, -1}, {0.35f, 0, 0, -1}, {0.8f, 0, 0, -1}, {1, 1, 0, -1}, {1, 0, 1, -1}, {1, 0, 1, 0.5f},
        {1, 0, 0, -1}};
    int n = sizeof st / sizeof *st;
    float t1[8][3], t2[8][3];
    for (int i = 0; i < n; i++) {
        label(40 + i * 135, 20, 1, st[i].p, st[i].firing, st[i].dimmed, st[i].refill, t1[i]);
        label(40 + i * 135, 80, 2, st[i].p, st[i].firing, st[i].dimmed, st[i].refill, t2[i]);
    }

    /* never aimed: nothing in the slot */
    for (int y = 0; y < (int)t1[0][2]; y++) for (int x = 0; x < (int)t1[0][2]; x++)
        CHECK(fabsf(lum((int)t1[0][0] + x, (int)t1[0][1] + y) - (.29f + .325f + .196f) / 3) < 1e-4f);
    /* 35 %: at 2x the ring is white at 3 o'clock (90 deg), dim track at 9 o'clock (270 deg) */
    {
        float *t = t2[2], cx = t[0] + t[2] / 2, cy = t[1] + t[2] / 2, r = 7 * t[2] * 13.5f / 17 / 24;
        CHECK(lum((int)(cx + r), (int)cy) > 0.95f);
        float l = lum((int)(cx - r), (int)cy);
        CHECK(l > 0.2f && l < 0.5f);
        CHECK(lum((int)(cx + 2), (int)(cy + 2)) < 0.15f);   /* no dot */
    }
    /* locked: white tile, dark dot in the centre */
    {
        float *t = t2[7], cx = t[0] + t[2] / 2, cy = t[1] + t[2] / 2;
        CHECK(lum((int)t[0] + 2, (int)t[1] + 2) > 0.98f);
        CHECK(lum((int)cx, (int)cy) < 0.25f);
        /* dimmed: same tile at 45 % over the backdrop, darker than locked */
        float *dm = t2[5];
        float ld = lum((int)dm[0] + 2, (int)dm[1] + 2);
        CHECK(ld > 0.45f && ld < 0.75f);
        /* firing: halo 2 design px (4 px at 2x) outside the tile */
        float *f = t2[4];
        CHECK(lum((int)f[0] - 2, (int)(f[1] + f[2] / 2)) > 0.5f);
        CHECK(fabsf(lum((int)f[0] - 6, (int)(f[1] + f[2] / 2)) - (.29f + .325f + .196f) / 3) < 1e-4f);
        /* refill 50 %: the lower half full white, the upper half dimmed, a hard edge in the middle */
        float *r = t2[6];
        CHECK(lum((int)r[0] + 2, (int)(r[1] + r[2] - 3)) > 0.98f);
        CHECK(fabsf(lum((int)r[0] + 2, (int)r[1] + 2) - ld) < 1e-3f);
        CHECK(lum((int)r[0] + 2, (int)(r[1] + r[2] / 2)) > 0.98f && lum((int)r[0] + 2, (int)(r[1] + r[2] / 2) - 1) < 0.8f);
    }

    FILE *o = fopen("build/label-tile.ppm", "wb");
    fprintf(o, "P6 %d %d 255\n", W, H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        for (int k = 0; k < 3; k++) fputc((int)(fb[y][x][k] * 255 + 0.5f), o);
    fclose(o);
    printf("label tile: states (full aim, first shot, salvo reload, re-aim past the reload, new target) and never / 0 / 35 %% / 80 %% / flash / held / refill 50 %% / locked at 1x and 2x -> build/label-tile.ppm: %s\n",
           fails ? "FAIL" : "pass");
    return fails != 0;
}
