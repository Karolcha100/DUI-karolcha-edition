/* Host render and tests of the selection panel (src/selection_layout.h), no game needed: where a click lands, what it
 * picks, Tab's order, and build/selection.ppm with the tabs in several states.
 * Usage: tests/run-selection.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>

typedef unsigned int u32;
typedef unsigned char u8;
#define THISCALL
typedef void (*fn_void)(void *);
typedef void *(*fn_ptr)(void *);
typedef float (*fn_float)(void *);

#define W 1240
#define H 1760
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
static u32 g_label_tile_name_ms = 500, now_ms = 5000;
static u32 GetTickCount(void) { return now_ms; }
static u32 g_panel_scale = 100;
#define PB_SPILL(d) 0

static void (*other_thread)(u32, u32);      /* unit_watch.h: what it does meanwhile */
#define UW_BETWEEN(set,id) do { if (other_thread) { void (*f)(u32, u32) = other_thread; other_thread = 0; f(set,id); } } while (0)
#define WG_HOST_NOGUARD   /* guards run their body once: the asm is i386 (tests/crash-log.c covers it) */
#include "../src/fault_guard.h"
#include "../src/panel.h"
#include "../src/label_draw.h"
#include "../src/tile_names.h"
#include "../src/selection_layout.h"
#include "../src/selection_track.h"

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


/* symbols: the texture calls mocked, drawn as a plain NATO box */
static float *texture_size(void *texture, float *out) { (void)texture; out[0] = 56; out[1] = 40; return out; }
static void texture_draw(void *drawer, void *ctx, const float *r, void *texture, const u8 *c, int layer)
{
    (void)drawer; (void)ctx; (void)texture; (void)layer;
    u32 argb = (u32)c[3] << 24 | (u32)c[2] << 16 | (u32)c[1] << 8 | c[0];
    for (int y = (int)r[1]; y < (int)r[3]; y++) for (int x = (int)r[0]; x < (int)r[2]; x++)
        if (y == (int)r[1] || y == (int)r[3]-1 || x == (int)r[0] || x == (int)r[2]-1 ||
            (int)((x-r[0])*(r[3]-r[1])/(r[2]-r[0])) == y-(int)r[1]) blend(x, y, argb);
}

static void add(sl_model *m, const char *name, int stacks, int size, float hpmax)
{
    sl_type *t = &m->type[m->types];
    snprintf(t->name, sizeof t->name, "%s", name);
    t->icon = 1; t->first = m->cards; t->cards = stacks; t->size = stacks*size; t->on = t->any = 1;
    for (int i = 0; i < stacks; i++) {
        sl_card *c = &m->card[m->cards];
        c->stack = 100+m->cards; c->type = m->types; c->size = size; c->on = 1;
        c->hp_max = hpmax; c->hp = hpmax-(m->cards*3)%(int)hpmax;
        c->status.state = m->cards%SL_STATES; c->status.ammo = 5; c->status.aim = 0.6f;
        m->cards++;
    }
    m->size += stacks*size; m->types++;
}
static void sync_types(sl_model *m)
{
    m->partial = 0;
    for (int t = 0; t < m->types; t++) { m->type[t].on = 1; m->type[t].any = 0; }
    for (int i = 0; i < m->cards; i++) {
        sl_type *t = &m->type[m->card[i].type];
        t->on &= m->card[i].on; t->any |= m->card[i].on; m->partial |= !m->card[i].on;
    }
}
static int picked(const sl_model *m) { int n = 0; for (int i = 0; i < m->cards; i++) n += m->card[i].on; return n; }

/* The tab bar as the game's buttons stand: 10 of its units in from both sides of the block, 42 high, top at y. */
#define UNIT (SL_WIDTH/426.0f)
static void arrange(sl_layout *l, float x, float y, float s, const sl_model *m)
{
    const float bar[4] = {x+10*UNIT*s, y, x+(SL_WIDTH-10*UNIT)*s, y+42*UNIT*s};
    sl_arrange(l, x, bar, s, m);
}

static void show(float x, float bottom, float s, const sl_model *m, int hover)
{
    sl_layout l;
    pdraw d = {(void *)1, (void *)2, s, 0, (void *)3};
    arrange(&l, x, bottom-44*s, s, m);
    g_pb_n = 0;
    sl_draw(&d, &l, m, hover);
    printf("selection: tab %d, %d stacks: %u rectangles, %u symbols\n", m->tab, m->cards, g_pb_n, g_pi_n);
    CHECK(g_pb_n < PB_MAX);
    flush();
    pi_flush(&d);
}

static void rules(void)
{
    static sl_model m;
    sl_layout l;
    memset(&m, 0, sizeof m); m.airport = 1;
    add(&m, "LEOPARD 2A4", 3, 2, 10); add(&m, "MARDER 2", 2, 4, 10); add(&m, "ROLAND 2", 1, 1, 8);
    for (int k = 0; k < 3; k++) {
        float s = k == 0 ? 0.75f : k == 1 ? 1 : 1.6f;
        for (int i = 0; i < m.cards; i++) m.card[i].on = i == 1;
        sync_types(&m);
        arrange(&l, 0, 900, s, &m);
        CHECK(m.partial && l.all[2] > l.all[0] && l.all[3] < l.body[1] && l.body[3] < l.tabs[0][1]);
        /* the tabs share the game's row: equal, apart, flush with both ends */
        CHECK(l.tabs[0][0] == snap(10*UNIT*s) && l.tabs[2][2] == snap((SL_WIDTH-10*UNIT)*s) && l.tabs[0][1] == 900);
        for (int t = 0; t < 2; t++) CHECK(l.tabs[t][2] < l.tabs[t+1][0]);
        CHECK(fabsf((l.tabs[0][2]-l.tabs[0][0])-(l.tabs[2][2]-l.tabs[2][0])) <= 2);
        /* as many rows as stacks, and no more height than they take */
        CHECK(l.rows == m.cards && fabsf(l.body[3]-l.body[1]-(2*8+32*6+3*5)*s) <= 8);
        for (int i = 0; i < m.cards; i++) {
            float x = (l.card[i][0]+l.card[i][2])/2, y = (l.card[i][1]+l.card[i][3])/2;
            CHECK(sl_hit(&l, &m, x, y) == SL_CARD0+i);
            if (i) CHECK(l.card[i][1] > l.card[i-1][3]);
            CHECK(l.card[i][3] <= l.body[3] && l.card[i][2] < l.body[2]);
            const float *t = l.type[m.card[i].type];
            CHECK(sl_hit(&l, &m, (t[0]+t[2])/2, y) == SL_TYPE0+m.card[i].type);
        }
        CHECK(l.type[0][1] == l.card[0][1] && l.type[0][3] == l.card[2][3]);
        CHECK(sl_hit(&l, &m, l.all[0]+5, l.all[1]+5) == SL_ALL);
        for (int t = 0; t < SL_TABS; t++) CHECK(sl_hit(&l, &m, l.tabs[t][0]+5, l.tabs[t][1]+5) == SL_TAB0+t);
        CHECK(!sl_over(&l, l.body[2]+5, l.body[1]+5) && sl_over(&l, l.body[0]+1, l.body[1]+1));
        /* the 3D button: between UNITS and GROUPS, as high as they are, less than half as wide */
        CHECK(l.button[0] > l.tabs[0][2] && l.button[2] < l.tabs[1][0] && l.button[1] == 900 && l.button[3] == l.tabs[0][3]);
        CHECK(2*(l.button[2]-l.button[0]) < l.tabs[0][2]-l.tabs[0][0]);
        CHECK(sl_hit(&l, &m, l.button[0]+5, l.button[1]+5) == SL_3D && l.view[2] <= l.view[0]);
        /* the 3D view: its own size, over the airport or the tabs, as high as fits; not with the list of units, whole or
         * in part, nor with the groups */
        m.view_w = 300*s; m.view_h = 200*s;
        for (int c = 0; c < 6; c++) {
            sl_model n = m;
            if (c == 1) { for (int i = 0; i < n.cards; i++) n.card[i].on = 1; sync_types(&n); }
            if (c >= 2) n.cards = n.types = n.partial = 0;
            if (c == 3) { n.tab = SL_AIRPORT_TAB; n.airport_top = 600; }
            if (c == 4) n.view_h = 2000;
            if (c == 5) n.tab = SL_GROUPS_TAB;
            sl_layout v;
            arrange(&v, 0, 900, s, &n);
            CHECK(sl_view_room(&n) == (c >= 2 && c <= 4) && (v.view[2] > v.view[0]) == sl_view_room(&n));
            if (!sl_view_room(&n)) continue;
            float under = c == 3 ? 600 : v.tabs[0][1];
            CHECK(v.view[1] >= 0 && (c == 4 || (v.view[3] < under && v.view[3] > under-8)));
            CHECK(v.view_at[2]-v.view_at[0] == snap(n.view_w) && v.view_at[3]-v.view_at[1] == snap(n.view_h));
            CHECK(v.view_at[0] > v.view[0] && v.view_at[1] > v.view[1] && v.view_at[2] < v.view[2] && v.view_at[3] < v.view[3]);
            CHECK(sl_over(&v, v.view[0]+1, v.view[1]+1));
        }
        m.view_w = m.view_h = 0;
    }
    /* capitals and digits stand in the middle of their box, whatever the font's size */
    for (int px = PF_MIN_PX; px <= PF_MAX_PX; px++) {
        const pf_size *f = pf_pick((float)px);
        for (const char *c = "HE1"; *c; c++) {
            const pf_glyph *g = pf_glyph_for(f, *c);
            float base = sl_base(f, 100, 140), above = base+g->y-100, below = 140-(base+g->y+g->h);
            CHECK(fabsf(above-below) <= 2);
        }
    }

    m.airport = 0;
    CHECK(sl_hit(&l, &m, l.tabs[2][0]+5, l.tabs[2][1]+5) == SL_NONE);

    /* Tab walks down and wraps; Shift+Tab walks up. Several picked: it starts with the first of them. */
    CHECK(sl_next_card(&m, 1) == 2 && sl_next_card(&m, -1) == 0);
    sl_pick(&m, SL_CARD0+5, 0);
    CHECK(picked(&m) == 1 && m.card[5].on && sl_next_card(&m, 1) == 0);
    sl_pick(&m, SL_CARD0, 0);
    CHECK(sl_next_card(&m, -1) == 5);
    for (int i = 0; i < m.cards; i++) m.card[i].on = i >= 3 && i <= 4;
    CHECK(sl_next_card(&m, 1) == 3 && sl_next_card(&m, -1) == 4);
    /* a type picks its stacks; with Shift it joins, then leaves; the last picked stack stays */
    sl_pick(&m, SL_TYPE0, 0);
    CHECK(picked(&m) == 3 && m.card[0].on && m.card[2].on);
    sl_pick(&m, SL_TYPE0+1, 1);
    CHECK(picked(&m) == 5);
    sl_pick(&m, SL_CARD0+1, 1);
    CHECK(picked(&m) == 4 && !m.card[1].on);
    sl_pick(&m, SL_TYPE0, 1);
    CHECK(picked(&m) == 5 && m.card[1].on);
    sl_pick(&m, SL_TYPE0, 1);
    CHECK(picked(&m) == 2);
    sl_pick(&m, SL_TYPE0+1, 1);
    CHECK(picked(&m) == 2);

    /* nothing selected: only the tab bar */
    memset(&m, 0, sizeof m);
    arrange(&l, 0, 900, 1, &m);
    CHECK(l.body[2] <= l.body[0] && !sl_over(&l, 100, 880) && sl_over(&l, 100, 910));
    CHECK(sl_next_card(&m, 1) == -1);

    /* one stack: nothing to pick from, so only the tab bar; but it stays while it is one picked out of more */
    add(&m, "A", 1, 4, 10); sync_types(&m);
    arrange(&l, 0, 900, 1, &m);
    CHECK(l.body[2] <= l.body[0] && !l.shown && sl_hit(&l, &m, 100, 880) == SL_NONE);
    add(&m, "B", 1, 4, 10); m.card[0].on = 0; sync_types(&m);
    arrange(&l, 0, 900, 1, &m);
    CHECK(l.rows == 2 && l.shown == 2 && l.all[2] > l.all[0]);

    /* more stacks than the design's ten: thinner rows in the same height, then a last row for the rest */
    memset(&m, 0, sizeof m);
    add(&m, "A", 9, 1, 10); add(&m, "B", 6, 1, 10);
    sync_types(&m);
    arrange(&l, 0, 900, 1, &m);
    float top = l.body[1];
    CHECK(fabsf(l.body[3]-top-(2*8+32*10+3*9)) <= 2);
    CHECK(l.rows == 15 && l.shown == 15 && l.rest[2] <= l.rest[0] && l.card[14][3] <= l.body[3]-7);
    add(&m, "C", 20, 1, 10); m.more = 3;
    arrange(&l, 0, 900, 1, &m);
    CHECK(l.rows == 20 && l.shown == 19 && l.rest[2] > l.rest[0] && l.rest[1] > l.card[18][3] && l.body[1] == top);
}

/* ---- the whole against the game's selection ---- */
static u32 g_dead[8], g_dead_n, g_group[8], g_group_n;
static int alive(const void *g, u32 id) { (void)g; return !sl_has(g_dead,g_dead_n,id); }
static int group(const void *g, const u32 *id, u32 n) { (void)g; return sl_same(id,n,g_group,g_group_n); }
#define FOLLOW(tick, ...) (n = sizeof((u32[]){__VA_ARGS__})/4, memcpy(now,(u32[]){__VA_ARGS__},n*4), \
                           sl_track_follow(&t,now,n,alive,group,0,tick))
static int on(const sl_track *t) { int k = 0; for (u32 i = 0; i < t->n; i++) k += t->unit[i].on; return k; }

static void tracking(void)
{
    static sl_track t;
    u32 now[SL_UNITS], n;
    CHECK(FOLLOW(0,1,2,3,4) == SL_NEW && t.n == 4 && on(&t) == 4);
    CHECK(FOLLOW(10,1,2,3,4) == SL_KEPT);
    /* pick 2; the game takes a moment, and the whole stays meanwhile and after */
    for (u32 i = 0; i < 4; i++) t.unit[i].on = t.unit[i].id == 2;
    CHECK(sl_track_send(&t,now,n,20) && t.sent_n == 1 && t.sent[0] == 2);
    CHECK(FOLLOW(30,1,2,3,4) == SL_KEPT && on(&t) == 1);
    CHECK(FOLLOW(40,2) == SL_KEPT && t.n == 4 && on(&t) == 1 && !t.wait);
    /* Shift adds 9 on the battlefield: it joins, 2 and 9 picked */
    CHECK(FOLLOW(50,2,9) == SL_CHANGED && t.n == 5 && on(&t) == 2);
    /* a control group that holds the picked ones and more is a new whole */
    g_group[0] = 2; g_group[1] = 7; g_group[2] = 9; g_group_n = 3;
    CHECK(FOLLOW(60,2,7,9) == SL_NEW && t.n == 3 && on(&t) == 3);
    /* one dies: it leaves; one of the living is deselected: a new whole */
    g_dead[0] = 7; g_dead_n = 1;
    CHECK(FOLLOW(70,2,9) == SL_CHANGED && t.n == 2 && on(&t) == 2);
    CHECK(FOLLOW(80,9) == SL_NEW && t.n == 1);
    /* every picked unit dies: the rest stays, none picked; the next selection replaces it */
    CHECK(FOLLOW(90,1,2,3) == SL_NEW);
    for (u32 i = 0; i < 3; i++) t.unit[i].on = i == 0;
    CHECK(sl_track_send(&t,now,n,95)); CHECK(FOLLOW(100,1) == SL_KEPT);
    g_dead[1] = 1; g_dead_n = 2;
    n = 0;
    CHECK(sl_track_follow(&t,now,0,alive,group,0,110) == SL_CHANGED && t.n == 2 && on(&t) == 0 && !t.sent_n);
    CHECK(!sl_track_send(&t,now,0,111));
    CHECK(FOLLOW(120,4) == SL_NEW && t.n == 1 && on(&t) == 1);
    /* deselecting clears it */
    CHECK(sl_track_follow(&t,now,0,alive,group,0,130) == SL_NEW && t.n == 0);
    /* a hand over the game never takes is given up: its own selection counts again */
    CHECK(FOLLOW(140,3,4) == SL_NEW);
    t.unit[0].on = 0;
    CHECK(sl_track_send(&t,now,n,150)); CHECK(FOLLOW(160,3,4) == SL_KEPT && on(&t) == 1);
    CHECK(FOLLOW(1200,3,4) == SL_CHANGED && t.n == 2 && on(&t) == 2);
}

/* The movement glyphs' two strokes meet in one point: the tip is filled up to its miter, with no notch above or below
 * the middle. build/selection-glyphs.ppm has them all at three sizes, four times enlarged. */
static void glyphs(void)
{
    static const int states[] = {SL_SMOKE,SL_HUNT,SL_FAST,SL_LANDING,SL_MOVE,SL_REVERSE,SL_HOVER,SL_LANDED};
    static const int sizes[] = {22,28,34};
    fill(0, 0, W, H, 0);
    for (int s = 0; s < 3; s++) for (int i = 0; i < 8; i++) {
        sl_status st; memset(&st, 0, sizeof st); st.state = states[i];
        pdraw d; memset(&d, 0, sizeof d);
        sl_status_tile(&d, 2+i*38, 2+s*38, sizes[s], &st, 1, 1);
        flush();
    }
    for (int s = 0; s < 3; s++) {   /* SL_MOVE: every row near its tip is one unbroken run, each no shorter than the last */
        int sz = sizes[s], x0 = 2+4*38, y0 = 2+s*38, last = 0;
        for (int y = y0+sz/4; y < y0+sz/2; y++) {
            int right = 0;
            for (int x = x0+2; x < x0+sz-2; x++) if (fb[y][x][1] > 0.6f) right = x;
            CHECK(right > last); last = right;
        }
        float g = sz*0.8f/20, tip = x0+sz*0.1f+13*g+lr_px(2.2f*g)*0.7071f;
        CHECK(last >= tip-2 && last <= tip);
    }
    FILE *f = fopen("build/selection-glyphs.ppm", "wb");
    fprintf(f, "P6\n%d %d\n255\n", 306*4, 116*4);
    for (int y = 0; y < 116*4; y++) for (int x = 0; x < 306*4; x++) for (int k = 0; k < 3; k++)
        fputc((int)(fb[y/4][x/4][k]*255+0.5f), f);
    fclose(f);
}

/* The airport tab against the game's own panel, and what is open at the start. */
static void airport_start(void)
{
    int tab = SL_UNITS_TAB;
    CHECK(sl_airport_follow(&tab,0,0,0,1) == 0 && tab == SL_UNITS_TAB);                            /* no planes yet */
    CHECK(sl_airport_follow(&tab,1,1,0,1) == 0 && tab == SL_AIRPORT_TAB);                          /* the game opened it */
    tab = SL_GROUPS_TAB; CHECK(sl_airport_follow(&tab,0,1,1,1) == 1 && tab == SL_GROUPS_TAB);      /* it did not: we do */
    CHECK(sl_airport_follow(&tab,1,1,1,0) == 0 && tab == SL_AIRPORT_TAB);
    CHECK(sl_airport_follow(&tab,0,1,1,0) == 0 && tab == SL_UNITS_TAB);                            /* closed by the player */
    tab = SL_GROUPS_TAB; CHECK(sl_airport_follow(&tab,1,1,0,0) == -1 && tab == SL_GROUPS_TAB);     /* start_airport off */
}

/* A tile's name: after the set time, not sooner, gone with the mouse, and one of two overlapping tiles. */
static void tile_names(void)
{
    const float r[4] = {100,100,120,120}, over[4] = {110,100,130,120};
#define STEP(ms, x) (now_ms += (ms), g_ui_mouse[0] = (x), g_ui_mouse[1] = 110, tn_tile(1,"LOW FUEL",r,0), tn_tile(2,"LOW SHELLS",over,0), tn_due())
    g_ui_mouse_field = 1; g_ui_mouse_ok = 1;
    CHECK(!STEP(0,105));
    for (int t = 0; t < 480; t += 16) CHECK(!STEP(16,105+t%8));
    const char *s = STEP(20,115);
    CHECK(s && !strcmp(s,"LOW FUEL"));
    CHECK(!strcmp(STEP(16,115),"LOW FUEL"));       /* the other tile under the mouse too: no flicker */
    CHECK(!STEP(16+TN_FRESH_MS,125));              /* moved on: the next tile counts from the start */
    for (int t = 0; t < 520; t += 16) s = STEP(16,125);
    CHECK(s && !strcmp(s,"LOW SHELLS"));
    CHECK(!STEP(TN_FRESH_MS+1,300) && !STEP(16,300));
    g_ui_mouse_field = 0; for (int t = 0; t < 800; t += 16) CHECK(!STEP(16,105));   /* over the HUD */
    g_ui_mouse_field = 1; g_label_tile_name_ms = 0; for (int t = 0; t < 800; t += 16) CHECK(!STEP(16,105));
    g_label_tile_name_ms = 500;
#undef STEP
    for (int st = SL_IDLE+1; st < SL_STATES; st++) { sl_status q; memset(&q,0,sizeof q); q.state = st; q.ammo = 3+st%3; CHECK(sl_status_name(&q)); }
    for (u32 i = 0; i < 8; i++) CHECK(tn_supply_name(i,0) && tn_supply_name(i,1));
    fill(0,0,360,150,0x5B6650);
    pdraw d; memset(&d,0,sizeof d);
    lr_tile(&d,40,60,22,5,0); lr_lock_tile(&d,200,60,34,0.6f,0,0,2);
    g_ui_mouse[0] = 50; g_ui_mouse[1] = 70; tn_draw(&d,tn_supply_name(5,0),1.25f,360);
    g_ui_mouse[0] = 330; g_ui_mouse[1] = 120; tn_draw(&d,tn_lock_name(1),1.25f,360);     /* kept on the screen */
    g_ui_mouse[0] = 200; g_ui_mouse[1] = 5; tn_draw(&d,tn_supply_name(1,1),1.25f,360);
    flush();
    FILE *f = fopen("build/tile-names.ppm","wb");
    fprintf(f,"P6\n720 300\n255\n");
    for (int y = 0; y < 300; y++) for (int x = 0; x < 720; x++) for (int k = 0; k < 3; k++) fputc((int)(fb[y/2][x/2][k]*255+0.5f),f);
    fclose(f);
}

/* SUPPLY stays for three seconds after the last load handed out, whatever millisecond that was. */
static void supply(void)
{
    for (u32 t = 1000; t < 1002; t++) {
        sl_load l = {-1,0,0};
        CHECK(!sl_handing_out(&l,500,2,t));
        CHECK(!sl_handing_out(&l,500,2,t));
        for (u32 i = 0; i < 20; i++) CHECK(sl_handing_out(&l,490-(float)i,2,t+i));
        CHECK(sl_handing_out(&l,471,2,t+19+SL_SUPPLY_MS-1) && !sl_handing_out(&l,471,2,t+19+SL_SUPPLY_MS));
        CHECK(!sl_handing_out(&l,300,1,t+9000));       /* a truck less, not a load */
    }
}

/* The bell and the binoculars: the game's thread drops a dead unit while the player's click frees the same slot. */
static void both_remove(u32 set, u32 id) { uw_remove(set,id); }
static void both_reuse(u32 set, u32 id) { uw_remove(set,id); uw_add(set,7); }
static void *watch_remove(void *a) { for (u32 i = 0; i < 200000; i++) { uw_remove(UW_BELL,5+i%3); uw_hit(5+i%2,i); } return a; }
static void watched(void)
{
    uw_clear(); uw_add(UW_BELL,5); uw_add(UW_BELL,6);
    other_thread = both_remove; uw_remove(UW_BELL,5);
    CHECK(g_uw[UW_BELL].count == 1 && uw_find(UW_BELL,6) && !uw_find(UW_BELL,5));
    uw_add(UW_BELL,5); other_thread = both_reuse; uw_remove(UW_BELL,5);
    CHECK(g_uw[UW_BELL].count == 2 && uw_find(UW_BELL,7) && !uw_find(UW_BELL,5));
    uw_unit *w = uw_find(UW_BELL,7); uw_remove(UW_BELL,7); if (w) { uw_heard(w); CHECK(!w->known); }
    uw_clear(); CHECK(!g_uw[UW_BELL].count);
    pthread_t t; CHECK(!pthread_create(&t,0,watch_remove,0));
    for (u32 i = 0; i < 200000; i++) { uw_add(UW_BELL,5+i%3); uw_remove(UW_BELL,5+(i+1)%3); }
    pthread_join(t,0);
    u32 used = 0; for (u32 i = 0; i < UW_MAX; i++) used += g_uw[UW_BELL].unit[i].known != 0;
    CHECK(used == g_uw[UW_BELL].count); uw_clear(); CHECK(!g_uw[UW_BELL].count);
}

int main(void)
{
    watched();
    supply();
    tracking();
    airport_start();
    tile_names();
    glyphs();
    g_pi_size = texture_size; g_pi_draw = texture_draw;
    rules();
    fill(0, 0, W, H, 0x5B6650);
    static sl_model m;
    memset(&m, 0, sizeof m); m.airport = 1;
    add(&m, "LEOPARD 2A4", 3, 2, 10); add(&m, "MARDER 2", 2, 4, 10); add(&m, "FALLSCHIRMJAGER '90", 1, 2, 15); add(&m, "ROLAND 2", 1, 1, 8);
    show(10, 560, 1, &m, SL_CARD0+3);
    for (int i = 0; i < m.cards; i++) m.card[i].on = i < 3 || i == 5;
    sync_types(&m);
    show(400, 560, 1, &m, SL_3D);
    memset(&m, 0, sizeof m); m.airport = 1;
    add(&m, "M1A1 ABRAMS", 9, 2, 10); add(&m, "M2 BRADLEY", 6, 4, 10); add(&m, "AH-64 APACHE", 4, 2, 10);
    show(790, 560, 1, &m, SL_NONE);
    m.tab = SL_GROUPS_TAB; m.airport = 0;
    static const char *const names[7] = {"LEOPARD 2A4","MARDER 2","ROLAND 2","JAGER","GEPARD","FUCHS","LUCHS"};
    for (int g = 0; g < 5; g++) {
        static const int types[5] = {1,3,7,5,1};
        m.group[g].types = types[g]; m.group[g].active = g == 1;
        for (int t = 0; t < types[g]; t++) {
            snprintf(m.group[g].type[t].name, 64, "%s", names[t]);
            m.group[g].type[t].icon = t != 3; m.group[g].size += m.group[g].type[t].size = 2+t*3;
        }
    }
    show(10, 1160, 1, &m, SL_GROUP0+3);
    memset(&m, 0, sizeof m); m.airport = 1;
    add(&m, "LEOPARD 2A4", 1, 2, 10); m.view = 1; m.view_w = 360; m.view_h = 220;   /* one stack, 3D on */
    show(10, 1740, 1, &m, SL_NONE);
    add(&m, "MARDER 2", 2, 4, 10); m.card[1].on = m.card[2].on = 0; sync_types(&m);   /* one picked out of three */
    show(400, 1740, 1, &m, SL_NONE);
    memset(&m, 0, sizeof m); m.airport = 1;
    add(&m, "LEOPARD 2A4", 3, 2, 10); add(&m, "MARDER 2", 2, 4, 10); add(&m, "GEPARD", 7, 1, 8);
    show(790, 1100, 1.2f, &m, SL_NONE);
    FILE *f = fopen("build/selection.ppm", "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int k = 0; k < 3; k++) fputc((int)(fb[y][x][k]*255+0.5f), f);
    fclose(f);
    if (!fails) puts("selection: layout, picking and Tab order checked; render in build/selection.ppm");
    return fails ? 1 : 0;
}
