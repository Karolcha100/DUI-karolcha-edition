/* Host-side render of the panel redraw test pattern, no game needed.
 *
 * FillRect path: FillRect is replaced by an alpha-blending software rasteriser.
 * Batched path:  the queued rectangles go through pb_write (the code that fills the game's vertex batch) into a
 *                vertex and index buffer, which is then rasterised triangle by triangle.
 * Both renders must be pixel-identical; the result is written as PPM so the font and layout can be looked at.
 * Usage: tests/run-panel.sh  ->  build/panel-s100.ppm, build/panel-s150.ppm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int u32;
typedef unsigned char u8;
#define THISCALL
typedef void (*fn_void)(void *);
typedef void *(*fn_ptr)(void *);
typedef float (*fn_float)(void *);

#define W 700
#define H 200
static float fb[H][W][3];
static long rect_calls;

static void blend(int x, int y, u32 argb)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    float a = (argb >> 24) / 255.0f;
    float c[3] = {((argb >> 16) & 255) / 255.0f, ((argb >> 8) & 255) / 255.0f, (argb & 255) / 255.0f};
    for (int k = 0; k < 3; k++) fb[y][x][k] = fb[y][x][k] * (1 - a) + c[k] * a;
}

static void host_fill(void *drawer, void *ctx, const float *r, const u8 *c, int layer)   /* c is B,G,R,A */
{
    (void)drawer; (void)ctx; (void)layer;
    rect_calls++;
    u32 argb = (u32)c[0] | (u32)c[1] << 8 | (u32)c[2] << 16 | (u32)c[3] << 24;
    for (int y = (int)r[1]; y < (int)r[3]; y++)
        for (int x = (int)r[0]; x < (int)r[2]; x++) blend(x, y, argb);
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
static int g_panel_redraw = 1;
static int g_panel_batch;
#define PANEL_NO_DUMP
static int g_panel_dump;

#include "../src/panel.h"

static int fails;

static int inside(const float *a, const float *b, const float *c, float px, float py)
{
    float e0 = (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]);
    float e1 = (c[0] - b[0]) * (py - b[1]) - (c[1] - b[1]) * (px - b[0]);
    float e2 = (a[0] - c[0]) * (py - c[1]) - (a[1] - c[1]) * (px - c[0]);
    return (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
}

/* Rasterises a vertex/index buffer written by pb_write: each quad's two triangles must cover exactly its rectangle. */
static void raster_batch(const float *v, const void *idx, int idx16, u32 base, u32 n)
{
    for (u32 k = 0; k < n; k++) {
        u32 t[6];
        for (int j = 0; j < 6; j++)
            t[j] = (idx16 ? ((const unsigned short *)idx)[6 * k + j] : ((const u32 *)idx)[6 * k + j]) - base;
        for (int j = 0; j < 6; j++)
            if (t[j] < 4 * k || t[j] >= 4 * k + 4) { printf("FAIL: quad %u uses vertex %u\n", k, t[j]); fails++; return; }
        const float *p[6];
        for (int j = 0; j < 6; j++) p[j] = v + 4 * t[j];
        u32 argb = ((const u32 *)p[0])[3];
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (int j = 0; j < 6; j++) {
            if (((const u32 *)p[j])[3] != argb) { printf("FAIL: quad %u mixed colours\n", k); fails++; }
            if (p[j][2] != 1.0f) { printf("FAIL: quad %u z != 1\n", k); fails++; }
            if (p[j][0] < x0) x0 = p[j][0];
            if (p[j][0] > x1) x1 = p[j][0];
            if (p[j][1] < y0) y0 = p[j][1];
            if (p[j][1] > y1) y1 = p[j][1];
        }
        for (int y = (int)y0; y < (int)y1; y++)
            for (int x = (int)x0; x < (int)x1; x++) {
                float px = x + 0.5f, py = y + 0.5f;
                if (inside(p[0], p[1], p[2], px, py) || inside(p[3], p[4], p[5], px, py)) blend(x, y, argb);
                else { printf("FAIL: quad %u leaves pixel %d,%d uncovered\n", k, x, y); fails++; return; }
            }
    }
}

static void backdrop(void)
{
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        fb[y][x][0] = 0.23f + 0.04f * ((x / 23 + y / 17) & 1); fb[y][x][1] = 0.26f; fb[y][x][2] = 0.20f;
    }
}

static void render(float s, const char *path)
{
    static float ref[H][W][3];
    float r[4] = {20, 200 - 20 - 87 * s, 20 + 426 * s, 200 - 20};

    /* FillRect path */
    g_panel_batch = 0;
    backdrop();
    pdraw d = {0, 0, s, 0};
    rect_calls = 0;
    pd_test_pattern(&d, r);
    memcpy(ref, fb, sizeof fb);

    /* batched path, both index widths */
    for (int idx16 = 0; idx16 < 2; idx16++) {
        g_panel_batch = 1;
        backdrop();
        g_pb_n = 0;
        pdraw e = {0, 0, s, 0};
        pd_test_pattern(&e, r);
        u32 n = g_pb_n, base = 1000;
        float *v = malloc(16 * 4 * n);
        void *idx = malloc((idx16 ? 2 : 4) * 6 * n);
        pb_write(g_pb, n, v, idx, idx16, base, 0);
        raster_batch(v, idx, idx16, base, n);
        free(v); free(idx);
        if (n != e.rects) { printf("FAIL: %u quads queued, %u rectangles drawn\n", n, e.rects); fails++; }
        /* the label differs between the paths ("step 1" / "step 1b"), so compare everything below the title line */
        int y0 = (int)(r[1] + snap(7 * s) + pf_pick(13 * s)->ascent + 4);
        for (int y = y0; y < H; y++)
            if (memcmp(ref[y], fb[y], sizeof fb[y])) {
                printf("FAIL: batched render (%s indices) differs from FillRect render at row %d\n",
                       idx16 ? "16-bit" : "32-bit", y);
                fails++;
                break;
            }
    }
    printf("%s: scale %.2f, %ld rects, batched render identical: %s\n", path, s, rect_calls, fails ? "no" : "yes");

    FILE *f = fopen(path, "wb");
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        for (int k = 0; k < 3; k++) fputc((int)(fb[y][x][k] * 255 + 0.5f), f);
    fclose(f);
}

int main(void)
{
    /* The context transform: an identity matrix must leave the vertices unchanged. */
    static const float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    pb_quad q = {3, 4, 10, 20, 0x80112233};
    float a[16], b[16];
    u32 ia[6], ib[6];
    pb_write(&q, 1, a, ia, 0, 0, 0);
    pb_write(&q, 1, b, ib, 0, 0, id);
    if (memcmp(a, b, sizeof a)) { printf("FAIL: identity transform changed the vertices\n"); fails++; }

    render(1.0f, "build/panel-s100.ppm");
    render(1.5f, "build/panel-s150.ppm");
    return fails ? 1 : 0;
}
