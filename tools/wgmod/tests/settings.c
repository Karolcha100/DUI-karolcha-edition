/* Host render and tests of the options page (src/settings_layout.h), no game needed: the steps each row takes, what a
 * click changes, that the page stays on screen, and build/settings.ppm.
 * Usage: tests/run-settings.sh */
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

#define W 1280
#define H 1600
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
static int g_los_true_colours = 1;
static u32 g_los_weapons_width = 100, g_los_armor_width = 100, g_los_optics_width = 100, g_los_stealth_width = 100, g_los_mark_width = 100, g_los_name_size = 100, g_los_name_scaling, g_orders_target_width = 100;
static u32 g_salvo_text_size = 100, g_salvo_text_scaling = 100, g_bomb_text_size = 100, g_bomb_text_scaling = 100, g_menu_scale = 150, g_orders_always_opacity = 100;
static int g_panel_batch = 1;
#define PANEL_NO_GAME
static int g_panel_detail_always;
static u32 g_panel_scale = 100;
#define PB_SPILL(d) 0

#define WG_HOST_NOGUARD   /* guards run their body once: the asm is i386 (tests/crash-log.c covers it) */
#include "../src/fault_guard.h"
#include "../src/panel.h"
#include "../src/event_queue.h"
#include "../src/colors.h"
#include "../src/line_style.h"
static char g_dir[260] = "C:\\Game\\";
static u32 GetTickCount(void) { return 1; }
static u32 slen(const char *s) { return (u32)strlen(s); }
static u32 GetSystemDirectoryA(char *o, u32 n) { (void)o; (void)n; return 0; }
static u32 GetFileAttributesA(const char *p) { (void)p; return 0x20; }
static HANDLE LoadLibraryA(const char *n) { (void)n; return 0; }
#include "../src/event_sound.h"
#include "../src/sound_choice.h"
#include "../src/dev_state.h"
static int g_sync_log, g_los_profile;
static int g_rail_wide = 1;
#include "../src/los_controls.h"
#include "../src/rail_layout.h"
static int g_rail_redraw = 1, g_rail_timer = 1, g_los_overlay = 1, g_los_alt_double_tap = 1;
static u32 g_los_overlay_opacity = 100, g_los_overlay_grid_metres = 100, g_los_overlay_cells = 512, g_los_overlay_budget = 3000;
static u32 g_watch_pause_ms = 10000, g_banner_ms[3] = {6000,6000,6000}; static int g_bell_once, g_eyes_once, g_watch_bell = 1, g_watch_eyes = 1, g_rail_ruler = 1, g_los_several = 1, g_los_end_ring = 1; enum { LOS_EXACT, LOS_GRID, LOS_SMOOTH }; enum { LOS_LOW, LOS_MEDIUM, LOS_HIGH }; static u32 g_los_precision = LOS_HIGH; static const char *const g_los_precision_ini[] = {"low","medium","high"}; static u32 g_los_pictures = 100, g_los_mode = LOS_SMOOTH, g_los_range_m = 3500; static const char *const g_los_mode_ini[] = {"exact","grid","smooth"}; static u32 g_los_spots_width = 100, g_los_threads = 2, g_los_mark_size = 100, g_los_mark_scaling = 50; static int g_los_mark_unit = 1;
static u32 g_label_tile_scale = 100, g_label_tile_name_ms = 500;
static int g_orders_queued_routes = 1, g_orders_targets = 1, g_orders_incoming = 1, g_start_airport = 1, g_start_groups, g_start_3d, g_selection = 1, g_minimap_compass = 1, g_income_decimals = 1, g_countdown = 1, g_weapon_icons, g_orders = 1, g_artillery = 1, g_orders_always, g_air_bombs = 1, g_air_path = 1, g_air_heli_path = 1, g_air_alert = 1;
static int g_label_redesign = 1, g_label_tiles = 1, g_label_lock_tile = 1, g_label_crit_line = 1, g_label_stun_stripes = 1, g_label_morale_ring = 1;
static int g_events_enabled = 1, g_events_offscreen = 1, g_events_match_start, g_events_match_end, g_events_score_margin = 1;
static u32 g_events_merge_ms = 15000, g_events_sound_ms = 1500, g_events_damage_min = 2, g_events_suppression_min = 200, g_events_hit_ms = 6000;
#include "../src/settings_layout.h"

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

static u32 at(const char *section, const char *key)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (!strcmp(g_st_rows[i].key, key) && !strcmp(g_st_rows[i].section, section)) return i;
    printf("no row %s\n", key); exit(1);
}
static const st_row *find(const char *key)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (!strcmp(g_st_rows[i].key, key)) return &g_st_rows[i];
    printf("no row %s\n", key); exit(1);
}

/* A press and a release at the middle of r, as the page's input does it. */
static int click(const st_layout *l, const float *r)
{
    static int pressed;
    float x = (r[0]+r[2])/2, y = (r[1]+r[3])/2;
    int hit = st_hit(l, x, y);
    rh_click(&pressed, hit, 1, 0);
    return rh_click(&pressed, hit, 2, 0);
}

static void steps(void)
{
    const st_row *scale = find("scale"), *opacity = find("opacity"), *grid = find("grid_m"), *cells = find("cells");
    CHECK(st_next(scale, 125, 1) == 130 && st_next(scale, 125, -1) == 120);
    CHECK(st_next(scale, 200, 1) == 200 && st_next(scale, 75, -1) == 75);
    CHECK(st_next(scale, 127, 1) == 130 && st_next(scale, 127, -1) == 125);
    CHECK(st_next(opacity, 5, 1) == 10 && st_next(opacity, 5, -1) == 10 && st_next(opacity, 100, 1) == 100);
    CHECK(st_next(grid, 0, -1) == 0 && st_next(grid, 0, 1) == 25 && st_next(grid, 100, 1) == 200 && st_next(grid, 70, -1) == 50);
    CHECK(st_next(grid, 1000, 1) == 1000 && st_next(cells, 512, 1) == 512 && st_next(cells, 16, -1) == 16);
    {   /* what it costs: the shipped settings are in the middle; less grid is less, and the slow way the most */
        u32 grid_was = g_los_overlay_grid_metres; g_los_overlay_grid_metres = 25; 
        int top, sum = st_load_all(&top);
        CHECK(st_load_level(sum) == 2 && top >= 0 && g_st_rows[top].value == &g_los_overlay_grid_metres);
        g_los_overlay_grid_metres = 0; int less = st_load_all(&top); CHECK(less < sum); g_los_overlay_grid_metres = 25;
        g_los_mode = LOS_EXACT; CHECK(st_load_all(&top) > sum && st_load_level(st_load_all(&top)) == 3); g_los_mode = LOS_SMOOTH;
        int was = g_los_overlay; g_los_overlay = 0; CHECK(st_load_all(&top) < 3); g_los_overlay = was;
        g_los_overlay_grid_metres = grid_was; g_load_us = 1400;
        for (u32 i = 0; i < ST_ROWS; i++) for (u32 k = 0; k < 2; k++) { int c = st_load(i,k ? g_st_rows[i].hi : g_st_rows[i].lo); CHECK(c >= -1 && c <= 3); }
    }
    for (u32 i = 0; i < ST_ROWS; i++) {   /* every step can be reached, and both directions end */
        const st_row *r = &g_st_rows[i];
        if (r->kind == ST_MODES) { CHECK(st_next(r, 2, 1) == 2 && r->hi < ST_MODES_MOST && (r->value == &g_los_mode || r->value == &g_st_preset)); continue; }
        if (r->kind == ST_ARROW || r->kind == ST_CELLS) { CHECK(st_next(r, 2, 1) == 2 && r->sub == ST_ARROWS); continue; }
        if (r->kind == ST_BUTTON || r->kind == ST_INFO) { CHECK(st_next(r, 0, 1) == 0 && !r->section[0]); continue; }
        if (r->kind == ST_TOGGLE) { CHECK(st_next(r, 0, 1) == 1 && st_next(r, 1, 1) == 0); continue; }
        if (r->kind == ST_SOUND) {
            u32 k = (u32)(r->value-g_sd_choice);
            CHECK(k < EQ_KINDS && !strcmp(r->key, eq_keys[k]) && sd_count(k) >= SD_BUILT && st_next(r, 3, 1) == 3);
            continue;
        }
        if (r->kind == ST_COLOR && !st_is_arrow(r)) { u32 k = (u32)(r->value-g_co); CHECK(k < CO_COUNT && !strcmp(r->key, g_co_keys[k]) && st_next(r, 1, 1) == g_co_default[k]); continue; }
        if (r->kind == ST_COLOR) { CHECK(st_next(r, 1, 1) == st_color_default(r)); continue; }      /* ARROWS: the border's */
        u32 v = r->listed ? r->list[0] : r->lo, n = 0, next;
        while ((next = st_next(r, v, 1)) != v) { CHECK(st_rank(r, next) > st_rank(r, v) && st_next(r, next, -1) == v); v = next; if (++n > 100) break; }
        CHECK(n && n <= 100 && v == (r->listed ? r->list[r->listed-1] : r->hi));
    }
}

static int on_tab(int sub, u32 row) { for (int k = 0, i; (i = st_row_of(sub, k)) >= 0; k++) if ((u32)i == row) return 1; return 0; }

static u32 sound_row(u32 kind);
/* What is not as shipped is known, and the button to undo it is there but for COLORS and SOUNDS, which have their own. */
static void defaults(void)
{
    float screen[4] = {0, 0, 1920, 1080}, page[4] = {710, 300, 1210, 780};
    st_layout o;
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].kind != ST_SOUND) CHECK(!st_changed(i) && st_default(i) == *st_value(i));
    u32 grid = at("los","grid_m"), plane = sound_row(EQ_ENEMY_AIRCRAFT), was = g_los_overlay_grid_metres;
    g_los_overlay_grid_metres = was == 50 ? 100 : 50; CHECK(st_changed(grid)); g_los_overlay_grid_metres = was; CHECK(!st_changed(grid));
    /* the shipped sound's file: without it there is nothing to go back to */
    g_sd_files = 0; sd_refresh(); CHECK(g_sd_default[EQ_ENEMY_AIRCRAFT] == ~0u && !st_changed(plane) && g_sd_default[EQ_BEACON] == 6);
    u32 pool = g_es_pool_used;
    CHECK(sd_add("air-alarm.wav")); sd_refresh(); CHECK(g_es_pool_used == pool && g_sd_default[EQ_ENEMY_AIRCRAFT] == SD_BUILT && !st_changed(plane));
    u32 chosen = g_sd_choice[EQ_ENEMY_AIRCRAFT]; g_sd_choice[EQ_ENEMY_AIRCRAFT] = 1; CHECK(st_changed(plane)); g_sd_choice[EQ_ENEMY_AIRCRAFT] = chosen;
    g_sd_files = 0; sd_refresh();
    for (int sub = 0; sub < ST_SUBS; sub++) {
        CHECK(st_arrange(&o, page, screen, 1, 1, sub, 0) && (o.defaults[2] > 0) == st_resets(sub));
        if (st_resets(sub)) CHECK(click(&o, o.defaults) == ST_DEFAULTS && o.defaults[0] > o.body[0]+150);
    }
    /* each alert's sound stands under its banner on ALERTS */
    for (int k = 0, i; (i = st_row_of(ST_ALERTS, k)) >= 0; k++) for (u32 b = 0; b < 3; b++) if (g_st_rows[i].value == &g_banner_ms[b])
        CHECK(st_row_of(ST_ALERTS, k+1) == (int)sound_row(b == 0 ? EQ_ENEMY_AIRCRAFT : b == 1 ? EQ_UNDER_ATTACK : EQ_CONTACT));
}

static void clicks(void)
{
    float screen[4] = {0, 0, 1920, 1080}, page[4] = {710, 300, 1210, 780};
    st_layout l, o;
    u32 seen = 0;
    CHECK(st_arrange(&l, page, screen, 1, 0, 0, 0));
    for (int sub = 0; sub < ST_SUBS; sub++) {
        CHECK(st_arrange(&o, page, screen, 1, 1, sub, 0));
        CHECK(!memcmp(l.tab, o.tab, sizeof l.tab));      /* the tab stays under the mouse */
        CHECK(l.tab[3] <= page[1] && click(&l, l.tab) == ST_TAB && click(&o, o.tab) == ST_TAB);
        CHECK(!st_over(&l, 960, 500) && st_over(&o, 960, 500));
        CHECK(o.defaults[3] <= o.sub[0][1] && o.defaults[2] <= o.body[2]);
        for (int k = 0; k < ST_SUBS; k++) {
            CHECK(click(&o, o.sub[k]) == ST_SUB0+k && click(&l, o.sub[k]) == ST_NONE && st_apply(ST_SUB0+k) == -1);
            CHECK(o.sub[k][0] >= o.body[0] && o.sub[k][2] <= o.body[2] && (!k || o.sub[k][1] >= o.sub[k-1][3]) && o.sub[k][3] <= o.body[3]-ST_FOOT);
        }
        const float *before_row = 0;
        for (u32 i = 0; i < ST_ROWS; i++) {
            const st_row *r = &g_st_rows[i];
            if (r->sub != sub && on_tab(sub, i)) continue;
            if (r->sub == sub && (st_hidden(i) || r->kind == ST_MODES)) { seen++; continue; }      /* modes() */
            if (r->sub == sub && sub == ST_ARROWS) { seen++; continue; }      /* arrows() */
            if (r->sub == sub && (r->kind == ST_BUTTON || r->kind == ST_INFO)) { seen++; continue; }      /* dev() */
            if (r->sub != sub) { CHECK(o.row[i][2] == 0 && o.up[i][2] == 0 && o.down[i][2] == 0); continue; }
            if (!o.row[i][2]) {      /* longer than the screen: scrolled to */
                int k = 0; while (st_row_of(sub, k) != (int)i) k++;
                CHECK(o.scrolls && st_arrange(&o, page, screen, 1, 1, sub, k)); before_row = 0;
            }
            seen++;
            u32 *value = st_value(i), before = *value, running = *r->value;
            CHECK(click(&l, o.up[i]) == ST_NONE);        /* nothing of the page is live while it is closed */
            CHECK(!!o.track[i][2] == (st_slides(r) || r->kind == ST_COLOR || r->kind == ST_SOUND));
            if (r->kind == ST_COLOR) *value = before = running = 0x010203;      /* RESET has something to do */
            CHECK(o.row[i][3] <= o.body[3]-ST_FOOT && o.row[i][0] >= o.body[0] && o.up[i][2] <= o.body[2]);
            CHECK(o.row[i][1] >= (before_row ? before_row[3] : o.sub[0][1]));
            before_row = o.row[i];
            CHECK(st_row_at(&o, o.row[i][0]+1, o.row[i][1]+1) == (int)i);
            if (r->kind == ST_SOUND) { int h = click(&o, o.up[i]); CHECK(h == ST_UP0+(int)i && st_opens(h) == (int)(r->value-g_sd_choice) && st_apply(h) == -1); continue; }
            CHECK(st_opens(ST_UP0+(int)i) == -1);
            int hit = click(&o, r->kind == ST_TOGGLE || r->kind == ST_COLOR || st_next(r, before, 1) != before ? o.up[i] : o.down[i]);
            CHECK(st_apply(hit) == (int)i && *value != before);
            CHECK((*r->value == running) == (r->when == ST_HOOKED));      /* live.h moves those */
            if (r->kind == ST_COLOR) before = g_co_default[r->value-g_co];
            *value = before;
        }
    }
    CHECK(seen == ST_ROWS);
    /* START has the main switches first; their names lead to their tabs, their buttons work there as on those */
    CHECK(st_arrange(&o, page, screen, 1, 1, ST_START, 0));
    for (int k = 0; k < ST_MAINS; k++) {
        u32 i = (u32)st_row_of(ST_START, k+1);
        CHECK(st_is_main(i) && g_st_rows[i].kind == ST_TOGGLE && g_st_rows[i].sub != ST_START);
        if (o.row[i][2] > 0) CHECK(st_hit(&o, o.row[i][0]+3, o.row[i][1]+3) == ST_SUB0+g_st_rows[i].sub && click(&o, o.up[i]) == ST_UP0+(int)i);
    }
    CHECK(st_apply(ST_NONE) == -1 && st_apply(ST_TAB) == -1 && st_apply(ST_HITS) == -1);
    u32 i = at("panel","scale"), was = g_panel_scale;
    g_panel_scale = 200; CHECK(st_apply(ST_UP0+(int)i) == -1 && g_panel_scale == 200); g_panel_scale = was;   /* at the end: no write */
}

static void colors(void)
{
    float screen[4] = {0, 0, 1920, 1080}, page[4] = {710, 300, 1210, 780};
    for (int size = 1; size <= 3; size++) for (u32 i = 0; i < ST_ROWS; i++) {
        const st_row *r = &g_st_rows[i];
        if (r->kind != ST_COLOR) continue;
        st_layout l;
        int k = 0;
        g_ln_open = st_is_arrow(r);
        while (st_row_of(r->sub, k) != (int)i) k++;
        CHECK(st_arrange(&l, page, screen, (float)size*.75f, 1, r->sub, k));
        const float *t = l.track[i];
        if (!(t[2] > 0)) { CHECK(st_arrange(&l, page, screen, (float)size*.75f, 1, r->sub, 99)); }
        float w = (t[2]-t[0])/CO_COLUMNS, h = (t[3]-t[1])/CO_SHADES;
        CHECK(w == (float)(int)w && h == (float)(int)h && w >= 5 && h >= 4 && t[2] < l.up[i][0] && t[1] >= l.row[i][1] && t[3] <= l.row[i][3]);
        for (u32 c = 0; c < CO_CELLS; c++) {
            float x = t[0]+w*((float)(c%CO_COLUMNS)+.5f), y = t[1]+h*((float)(c/CO_COLUMNS)+.5f);
            CHECK(st_hit(&l, x, y) == ST_TRACK0+(int)i && st_cell_at(&l, i, x, y) == c);
            int changed = st_slide(i, st_cell_at(&l, i, x, y));
            CHECK((changed == (int)i || changed < 0) && *r->value == g_co_cells[c]);
            sbuf b = SBUF(24); st_ini_text(&b, i); CHECK(co_parse(b.b, 1) == g_co_cells[c]);
        }
        CHECK(st_cell_at(&l, i, -50, -50) == 0 && st_cell_at(&l, i, 9000, 9000) == CO_CELLS-1);
        CHECK(st_apply(ST_UP0+(int)i) == (int)i && *r->value == st_color_default(r) && st_apply(ST_UP0+(int)i) == -1);
    }
    g_ln_open = 0;
    for (u32 a = 0; a < CO_CELLS; a++) for (u32 b = 0; b < a; b++) CHECK(g_co_cells[a] != g_co_cells[b]);
    CHECK(co_parse("#1e8cFF", 7) == 0x1E8CFF && co_parse(" 1E8CFF ; blue", 7) == 0x1E8CFF);
    CHECK(co_parse("", 7) == 7 && co_parse("red", 7) == 7 && co_parse("12345", 7) == 7 && co_parse("1234567", 7) == 7 && co_parse("12345G", 7) == 7);
    CHECK(co_shade(0x6480C8, -255) == 0 && co_shade(0x6480C8, 255) == 0xFFFFFF && co_shade(0x6480C8, 0) == 0x6480C8);
}

static int hint_is(u32 row, int unsaved, const char *part)
{
    sbuf b = SBUF(160);
    st_hint(&b, (int)row, unsaved);
    if (strstr(b.b, part)) return 1;
    printf("hint: %s\n", b.b); return 0;
}
static int ini_is(u32 row, const char *text) { sbuf b = SBUF(64); st_ini_text(&b, row); return !strcmp(b.b, text); }
static int shows(u32 row, const char *text) { sbuf b = SBUF(24); st_value_text(&b, row); return !strcmp(b.b, text); }

static u32 sound_row(u32 kind)
{
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].value == &g_sd_choice[kind]) return i;
    exit(1);
}
static void sounds(void)
{
    /* as events_config leaves them: the shipped values, a list, a file of the folder */
    for (u32 k = 0; k < EQ_KINDS; k++) CHECK(es_parse(&g_events_sound[k], k, eq_default_sounds[k], g_dir));
    CHECK(es_parse(&g_events_sound[EQ_UNDER_ATTACK], EQ_UNDER_ATTACK, "1", g_dir));
    CHECK(es_parse(&g_events_sound[EQ_CONTACT], EQ_CONTACT, "sounds/a.wav|D:\\x\\b.wav", g_dir));
    CHECK(es_parse(&g_events_sound[EQ_ENEMY_AIRCRAFT], EQ_ENEMY_AIRCRAFT, "Sounds\\siren.WAV", g_dir));
    static es_sound red; CHECK(es_parse(&red, EQ_DESTROYED, "sounds/red.wav", g_dir)); g_events_sound[EQ_DESTROYED].red = &red;
    sd_refresh();
    CHECK(shows(sound_row(EQ_CONTACT), "SEVERAL, FROM DUI.INI") && ini_is(sound_row(EQ_CONTACT), "sounds/a.wav|D:\\x\\b.wav"));
    CHECK(shows(sound_row(EQ_ENEMY_AIRCRAFT), "FROM DUI.INI") && shows(sound_row(EQ_UNDER_ATTACK), "ALARM") && shows(sound_row(EQ_FOB_CAPTURED), "OFF"));
    CHECK(shows(sound_row(EQ_BEACON), "BEACON") && shows(sound_row(EQ_OBJECTIVE_CONTESTED), "ZONE LOST") && shows(sound_row(EQ_DESTROYED), "ALARM"));
    /* the folder is read: in order, and its file is no longer "from dui.ini" */
    CHECK(sd_add("siren.wav") && sd_add("Bell.wav") && sd_add("my horn.WAV") && g_sd_files == 3);
    CHECK(!sd_add("bell.WAV") && !sd_add("x.mp3") && !sd_add("?.wav") && !sd_add(".wav") && !sd_add("a|b.wav") && g_sd_files == 3);
    sd_refresh();
    u32 plane = sound_row(EQ_ENEMY_AIRCRAFT), eyes = sound_row(EQ_CONTACT), bell = sound_row(EQ_UNDER_ATTACK);
    CHECK(shows(plane, "siren") && ini_is(plane, "sounds/siren.wav") && sd_count(EQ_ENEMY_AIRCRAFT) == SD_BUILT+3);
    CHECK(shows(eyes, "SEVERAL, FROM DUI.INI") && sd_count(EQ_CONTACT) == SD_BUILT+4);
    /* every choice of the list: what is saved is what plays, and reading it back gives the same place */
    for (u32 k = 0; k < EQ_KINDS; k++) {
        u32 row = sound_row(k), n = sd_count(k);
        for (u32 c = 0; c < n; c++) {
            g_sd_choice[k] = c; sd_take(k);
            es_sound back;
            CHECK(es_parse(&back, k, sd_ini(k), g_dir) && back.cue == g_events_sound[k].cue && back.files == g_events_sound[k].files);
            CHECK(back.cue != ES_WAV || es_equal(back.path, g_events_sound[k].path));
            CHECK(sd_find(&g_events_sound[k]) == (c < SD_BUILT+3 ? c : ~0u));
            sbuf b = SBUF(120); st_value_text(&b, row); CHECK(b.n);
        }
    }
    CHECK(g_events_sound[EQ_DESTROYED].red == &red && hint_is(sound_row(EQ_DESTROYED), 0, "another one for PACT"));
    /* clicking through them for hours does not fill the store of paths */
    u32 used = 0;
    for (u32 i = 0; i < 5000; i++) { g_sd_choice[EQ_UNDER_ATTACK] = SD_BUILT+i%3; u32 before = g_es_pool_used; g_sd_choice[EQ_UNDER_ATTACK] = SD_BUILT+i%3; sd_take(EQ_UNDER_ATTACK); if (i == 3) used = before; }
    CHECK(used && g_es_pool_used == used);
    /* the folder changes: the chosen file keeps being chosen, a deleted one stays playable as before */
    g_sd_choice[EQ_UNDER_ATTACK] = SD_BUILT+1; sd_take(EQ_UNDER_ATTACK);      /* my horn */
    g_sd_files = 0; sd_add("my horn.wav"); sd_add("aaa.wav"); sd_add("zzz.wav"); sd_refresh();
    CHECK(shows(bell, "my horn") && g_sd_choice[EQ_UNDER_ATTACK] == SD_BUILT+1);
    g_sd_files = 0; sd_refresh(); CHECK(shows(bell, "FROM DUI.INI") && ini_is(bell, "sounds/my horn.WAV"));
    g_sd_files = 0; sd_add("radar ping.wav"); sd_add("bell.wav"); sd_add("a very long name of a sound file that does not fit.wav"); sd_refresh();
    for (u32 k = 0; k < EQ_KINDS; k++) { g_sd_choice[k] = k%(SD_BUILT+3); sd_take(k); }
    g_sd_choice[EQ_ENEMY_AIRCRAFT] = SD_BUILT+2; g_sd_choice[EQ_UNDER_ATTACK] = SD_BUILT+1; g_sd_choice[EQ_CONTACT] = SD_BUILT; g_sd_choice[EQ_BEACON] = 6;
    for (u32 i = 0; i < ST_ROWS; i++) {
        st_layout l; float screen[4] = {0,0,1920,1080}, page[4] = {710,300,1210,780};
        if (g_st_rows[i].kind != ST_SOUND) { CHECK(!st_plays(ST_TRACK0+(int)i)); continue; }
        int k = 0; while (st_row_of(ST_SOUNDS, k) != (int)i) k++;
        CHECK(st_arrange(&l, page, screen, 1, 1, ST_SOUNDS, k));
        if (!l.row[i][2]) continue;
        CHECK(!l.down[i][2] && l.up[i][2]-l.up[i][0] > 100 && l.up[i][2] < l.track[i][0] && l.track[i][2] <= l.row[i][2] && l.up[i][0] > l.row[i][0]+150);
        int hit = st_hit(&l, (l.track[i][0]+l.track[i][2])/2, (l.track[i][1]+l.track[i][3])/2);
        CHECK(hit == ST_TRACK0+(int)i && st_plays(hit) && st_apply(hit) == -1);
    }
    /* the grid: every sound has one cell, on the page and apart from the others; all can be reached; BACK and the tabs still work */
    for (int many = 0; many < 3; many++) {
        char name[40];
        if (many) for (int i = 0; i < (many == 1 ? 7 : 200); i++) { snprintf(name, sizeof name, "file %03d.wav", i); sd_add(name); }
        u32 n = sd_count(EQ_BEACON);
        CHECK(n <= SD_MOST && (many < 2 || g_sd_files == SD_FILES));
        for (int size = 0; size < 3; size++) {
            st_layout l; float seen2[4] = {25,25,802,627}, whole2[4] = {0,0,827,652};
            static u8 met[SD_MOST]; memset(met, 0, sizeof met);
            int last = 0;
            for (int at = 0; at <= last; at++) {
                CHECK(st_arrange(&l, whole2, seen2, .8f+.3f*(float)size, 1, ST_SOUNDS, 0) && l.pick == -1);
                st_arrange_grid(&l, EQ_BEACON, at); last = l.scrolls;
                CHECK(l.scroll == at && l.pick == EQ_BEACON);
                CHECK(st_hit(&l, (l.back[0]+l.back[2])/2, (l.back[1]+l.back[3])/2) == ST_BACK && st_hit(&l, l.sub[2][0]+2, l.sub[2][1]+2) == ST_SUB0+2);
                for (u32 c = 0; c < SD_MOST; c++) {
                    const float *q = l.cell[c];
                    if (!(q[2] > 0)) continue;
                    met[c] = 1;
                    CHECK(c < n && q[0] >= l.body[0] && q[2] <= (last ? l.bar[0] : l.body[2]) && q[1] >= l.back[3] && q[3] <= l.body[3]-ST_FOOT*l.s+1);
                    CHECK(st_hit(&l, q[0]+1, q[1]+1) == ST_CELL0+(int)c && st_hit(&l, q[2]-1, q[3]-1) == ST_CELL0+(int)c && st_apply(ST_CELL0+(int)c) == -1);
                }
                if (last) CHECK(st_scroll_at(&l, (l.thumb[1]+l.thumb[3])/2) == at);
            }
            for (u32 c = 0; c < n; c++) CHECK(met[c]);
            st_arrange_grid(&l, EQ_BEACON, 999); CHECK(l.scroll == last); st_arrange_grid(&l, EQ_BEACON, -3); CHECK(!l.scroll);
        }
    }
    g_sd_files = 0; sd_add("radar ping.wav"); sd_add("bell.wav"); sd_add("a very long name of a sound file that does not fit.wav"); sd_add("spotted.wav"); sd_refresh();
    g_sd_choice[EQ_ENEMY_AIRCRAFT] = SD_BUILT+2; g_sd_choice[EQ_UNDER_ATTACK] = SD_BUILT+1; g_sd_choice[EQ_CONTACT] = SD_BUILT; g_sd_choice[EQ_BEACON] = 6;
    CHECK(!st_plays(ST_SCROLL) && !st_plays(ST_NONE) && !st_plays(ST_TAB));
}

static void words(void)
{
    u32 los = at("los","enabled"), tap = at("los","alt_double_tap"), orders = at("orders","enabled"), rail = at("rail","redraw");
    u32 log = at("events","enabled"), hits = at("events","offscreen_only"), font = at("panel","font"), names = at("objectives","names");
    CHECK(hint_is((u32)-1, 0, "Changes show at once") && hint_is((u32)-1, 1, "could not") && hint_is(tap, 0, "Double-tap again"));
    /* switched off: what needs it says so, whether it has hooks of its own or not */
    g_st_want[los] = 0; g_los_overlay = 0;
    CHECK(st_blocker(tap, 1) == (int)los && st_blocker(orders, 0) == (int)los && hint_is(orders, 0, "without \"Line of sight tool\""));
    CHECK(hint_is(tap, 0, "without \"Line of sight tool\"") && hint_is(los, 0, "Hold left Alt"));
    /* on in dui.ini, switched off by a failed install or a fault guard */
    g_st_want[los] = 1;
    CHECK(hint_is(los, 0, "because of a problem") && hint_is(orders, 0, "The current order"));
    g_los_overlay = 1;
    /* two levels up */
    g_rail_redraw = 0; CHECK(st_blocker(hits, 1) == (int)rail && st_blocker(log, 0) < 0); g_rail_redraw = 1;
    g_st_font = 0; CHECK(ini_is(font, "") && shows(font, "BUILT-IN"));
    g_st_font = 1; CHECK(ini_is(font, "BOMBARD_.ttf") && shows(font, "BOMBARDIER"));
    CHECK(ini_is(names, "0")); g_st_objectives = 1; CHECK(ini_is(names, "blue")); g_st_objectives = 2; CHECK(ini_is(names, "red"));
    st_remember("own.ttf", 1); CHECK(ini_is(font, "own.ttf") && ini_is(names, "red"));
    st_remember("", -1); CHECK(ini_is(font, "") && ini_is(names, "0"));
    g_st_font = 1; CHECK(ini_is(font, "own.ttf"));
    memcpy(g_st_font_file, "BOMBARD_.ttf", 13); st_remember("BOMBARD_.ttf", -1);
    CHECK(shows(at("events","merge_ms"), "15 s") && shows(at("events","sound_cooldown_ms"), "1.5 s") && shows(at("los","budget_us"), "3 ms"));
    u32 keep = g_events_merge_ms; g_events_merge_ms = 0; CHECK(shows(at("events","merge_ms"), "OFF")); g_events_merge_ms = keep;
}

static void sliders(void)
{
    g_dev_tab = 1;       /* with it every step can be had; without it: limits() */
    float screen[4] = {0, 0, 1920, 1080}, page[4] = {710, 300, 1210, 780};
    for (u32 i = 0; i < ST_ROWS; i++) {
        const st_row *r = &g_st_rows[i];
        if (!st_slides(r)) continue;
        g_los_mode = LOS_SMOOTH; if (st_hidden(i)) g_los_mode = LOS_GRID;
        g_ln_open = g_st_rows[i].sub == ST_ARROWS;
        st_layout l;
        CHECK(st_arrange(&l, page, screen, 1, 1, r->sub, 0));
        u32 n = st_steps(r), *value = st_value(i), before = *value;
        CHECK(n > 1 && st_step_at(&l, i, -100) == 0 && st_step_at(&l, i, 5000) == n-1);
        for (u32 k = 0; k < n; k++) {
            float knob[4];
            st_knob(&l, i, k, knob);
            CHECK(knob[0] >= l.track[i][0] && knob[2] <= l.track[i][2]+1);
            CHECK(st_step_near(r, st_step(r, k)) == k);
            CHECK(n > 40 || st_step_at(&l, i, (knob[0]+knob[2])/2) == k);       /* the knob is where dragging it puts it */
            *value = before;
            CHECK(st_slide(i, k) == (st_step(r, k) == before ? -1 : (int)i) && *value == st_step(r, k));
        }
        CHECK(st_step(r, 0) == (r->listed ? r->list[0] : r->lo) && st_step(r, n-1) == (r->listed ? r->list[r->listed-1] : r->hi));
        *value = before;
    }
    CHECK(st_step_near(find("scale"), 127) == 10 && st_step_near(find("grid_m"), 0) == 0);
    g_ln_open = 0;
    g_dev_tab = 0;
}

/* The drawing range under 3500 m and more than one thread: only with the DEV tab, and then the row is red. */
static int red_row(const st_layout *l, u32 i, int drag, u32 step)
{
    fill(0, 0, W, H, 0x5B6650);
    pdraw d = {0, 0, l->s, 0, 0}; g_pb_n = g_pb_dropped = 0;
    st_draw(&d, l, ST_NONE, -1, 0, drag, step); flush();
    const float *p = fb[(int)l->row[i][1]+4][(int)l->row[i][0]-1];
    return p[0] > .45f && p[1] < .2f && p[2] < .2f;
}
static void save(const char *path);
static void limits(void)
{
    const float screen[4] = {0, 0, 1240, 1000}, page[4] = {200, 150, 900, 850};
    u32 range = at("los","range_m"), threads = at("los","threads"), keep[2] = {g_los_range_m, g_los_threads};
    g_los_mode = LOS_SMOOTH; g_los_range_m = 3500; g_los_threads = 1;
    st_layout l; CHECK(st_arrange(&l, page, screen, 1, 1, ST_SIGHT, 0) && l.row[range][2] > 0 && l.row[threads][2] > 0);
    g_dev_tab = 0;
    CHECK(st_apply(ST_DOWN0+(int)range) == -1 && st_slide(range, 0) == -1 && g_los_range_m == 3500);
    CHECK(st_step_at(&l, range, l.track[range][0]) == 3 && st_step_at(&l, threads, l.track[threads][2]) == 0);
    CHECK(st_apply(ST_UP0+(int)threads) == -1 && st_slide(threads, 3) == -1 && g_los_threads == 1);
    CHECK(st_apply(ST_UP0+(int)range) == (int)range && g_los_range_m == 4500 && st_slide(range, 1) == (int)range && g_los_range_m == 3500);
    /* SPOTS is the last step, after 7000 m, and there for everyone */
    CHECK(st_slide(range, 7) == (int)range && !g_los_range_m && shows(range, "SPOTS") && st_step_near(&g_st_rows[range], 0) == 7 && !red_row(&l, range, 0, 0) && st_apply(ST_UP0+(int)range) == -1);
    CHECK(st_apply(ST_DOWN0+(int)range) == (int)range && g_los_range_m == 7000 && st_apply(ST_UP0+(int)range) == (int)range && !g_los_range_m);
    dv_limit(&g_los_range_m, &g_los_threads); CHECK(!g_los_range_m); g_los_range_m = 3500;
    CHECK(hint_is(range, 0, "needs the Developer tab") && hint_is(threads, 0, "needs the Developer tab") && !red_row(&l, range, 0, 0) && !red_row(&l, threads, 0, 0));
    g_dev_tab = 1;
    CHECK(st_apply(ST_DOWN0+(int)range) == (int)range && g_los_range_m == 3000 && st_slide(range, 0) == (int)range && g_los_range_m == 2000);
    CHECK(st_apply(ST_UP0+(int)threads) == (int)threads && g_los_threads == 2 && hint_is(range, 0, "Red") && hint_is(threads, 0, "Red"));
    CHECK(red_row(&l, range, 0, 0) && red_row(&l, threads, 0, 0)); save("build/settings-limits.ppm");
    CHECK(!red_row(&l, range, ST_TRACK0+(int)range, 4) && !red_row(&l, range, ST_TRACK0+(int)range, 7));       /* as it is being dragged */
    g_dev_tab = 0; dv_limit(&g_los_range_m, &g_los_threads); CHECK(g_los_range_m == 3500 && g_los_threads == 1);
    g_los_range_m = 7000; dv_limit(&g_los_range_m, &g_los_threads); CHECK(g_los_range_m == 7000);
    for (u32 p = 0; p < ST_PRESETS; p++) for (u32 k = 0; k < ST_PRESET_PARTS; k++) for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].value == g_st_presets[k].value) CHECK(st_within(&g_st_rows[i], g_st_presets[k].set[p]) == g_st_presets[k].set[p]);
    g_los_range_m = keep[0]; g_los_threads = keep[1];
}

static void texts(void)     /* at the page's least width: two lines hold every hint, and a row its name and mark */
{
    static const float sizes[] = {0.75f, 1, 1.35f, 2, 3};
    for (u32 k = 0; k < sizeof sizes/sizeof sizes[0]; k++) {
        float s = sizes[k];
        const pf_size *small = pf_pick(11*s), *text = pf_pick(12*s);
        for (u32 i = 0; i < ST_ROWS; i++) {
            const st_row *r = &g_st_rows[i];
            sbuf b = SBUF(160);
            float width = (ST_WIDTH-2*ST_PAD)*s;
            st_hint(&b, (int)i, 0);
            u32 cut = st_break(small, b.b, width);
            if (pl_text_w(small, b.b+(cut ? cut+1 : 0)) > width) { printf("%s at %.2f: ", b.b, s); CHECK(!"the hint fits two lines"); }
            float room = width-ST_SIDE*s-(r->kind == ST_COLOR || r->kind == ST_SOUND ? ST_VALUE : 0)*s-(ST_CONTROL+ST_PAD+20+(st_slides(r) ? ST_VALUE : 0))*s;
            float name = pl_text_w(text, r->label);
            if (name > room) { printf("%s at %.2f (%.0f of %.0f): ", r->label, s, name, room); CHECK(!"the name fits"); }
        }
    }
}

static void bounds(void)   /* odd windows and native rectangles: always on screen, or refused */
{
    static const float screens[][2] = {{800,600},{1024,768},{1280,720},{1920,1080},{2560,1440},{3840,2160},{5120,1440}};
    for (u32 k = 0; k < sizeof screens/sizeof screens[0]; k++) for (int s4 = 3; s4 <= 12; s4++) for (int p = 0; p < 5; p++) for (int sub = 0; sub < ST_SUBS; sub++) {
        float w = screens[k][0], h = screens[k][1], s = s4/4.0f, screen[4] = {0, 0, w, h};
        const float pages[5][4] = {{w/2-250,h/4,w/2+250,h*3/4}, {0,0,w,h}, {w/2-250,10,w/2+250,h-10},
                                   {w-120,h/3,w+300,h/2}, {-400,h-20,-10,h+300}};
        st_layout l;
        if (!st_arrange(&l, pages[p], screen, s, 1, sub, 0)) { CHECK(w < 1024); continue; }
        CHECK(l.s == s || l.s*ST_WIDTH > w-1 || l.s*500 > h-ST_FOOT*l.s*4);     /* smaller than asked only if it must be */
        u32 all = 0;
        for (u32 i = 0; i < ST_ROWS; i++) all += (u32)on_tab(sub, i);
        int last = l.scrolls;
        for (int at = 0; at <= last; at++) {
            CHECK(st_arrange(&l, pages[p], screen, s, 1, sub, at) && l.scroll == at && l.scrolls == last);
            CHECK(l.tab[0] >= 0 && l.tab[1] >= 0 && l.tab[2] <= w && l.tab[3] <= h);
            CHECK(l.body[0] >= 0 && l.body[1] >= l.tab[3] && l.body[2] <= w+.5f && l.body[3] <= h+.5f);
            u32 shown = 0;
            for (u32 i = 0; i < ST_ROWS; i++) if (l.row[i][2] > 0) {
                CHECK(on_tab(sub, i));
                CHECK(l.row[i][3] <= l.body[3]-(float)(int)(ST_FOOT*l.s) && l.row[i][1] >= l.body[1]+ST_HEAD*l.s-1 && l.row[i][0] >= l.sub[0][2] && l.row[i][2] <= l.body[2]);
                if (l.scrolls) CHECK(l.row[i][2] <= l.bar[0]);
                shown++;
            }
            CHECK(shown >= 3 && (last || shown == all));
            if (last) {
                CHECK(l.bar[2] <= l.body[2] && l.thumb[1] >= l.bar[1] && l.thumb[3] <= l.bar[3]+1 && l.thumb[3]-l.thumb[1] >= 10);
                CHECK(st_scroll_at(&l, (l.thumb[1]+l.thumb[3])/2) == at);       /* the thumb is where dragging it puts it */
            } else CHECK(!l.bar[2]);
            if (at == last) {
                int end = -1;
                for (int k = 0, i; (i = st_row_of(sub, k)) >= 0; k++) end = i;
                CHECK(l.row[end][2] > 0);                                       /* the end can be reached */
            }
        }
        CHECK(st_arrange(&l, pages[p], screen, s, 1, sub, 99) && l.scroll == last);
        CHECK(st_arrange(&l, pages[p], screen, s, 1, sub, -5) && !l.scroll);
        CHECK(l.sub[ST_SUBS-1][3] <= l.body[3]-(float)(int)(ST_FOOT*l.s));
    }
}

static int show_scroll, show_drag; static u32 show_step;
static void show(const float *page, float s, int open, int sub, int hover, int row, int unsaved)
{
    static float screen[4] = {0, 0, W, H};
    st_layout l;
    CHECK(st_arrange(&l, page, screen, s, open, sub, show_scroll));
    pdraw d = {0, 0, l.s, 0, 0};
    g_pb_n = g_pb_dropped = 0;
    if (!open) fill(page[0], page[1], page[2], page[3], 0x303828);
    st_draw(&d, &l, hover, row, unsaved, show_drag, show_step);
    CHECK(!g_pb_dropped);
    flush();
}

static void save(const char *path)
{
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int k = 0; k < 3; k++) fputc((int)(fb[y][x][k]*255+0.5f), f);
    fclose(f);
}

/* START's ready-made settings: every part is a row with that step, the first is what ships, and each one costs less. */
static void presets(void)
{
    const float page[4] = {500, 200, 1100, 800}, screen[4] = {0, 0, 1600, 1200};
    u32 keep[ST_PRESET_PARTS]; int cost[ST_PRESETS], top; st_layout l;
    for (u32 k = 0; k < ST_PRESET_PARTS; k++) keep[k] = *g_st_presets[k].value;
    for (u32 p = ST_PRESETS; p-- > 0;) {
        for (u32 k = 0; k < ST_PRESET_PARTS; k++) {
            u32 i = 0; while (i < ST_ROWS && g_st_rows[i].value != g_st_presets[k].value) i++;
            CHECK(i < ST_ROWS && g_st_rows[i].when == ST_LIVE);
            if (i < ST_ROWS && st_slides(&g_st_rows[i])) CHECK(st_step(&g_st_rows[i], st_step_near(&g_st_rows[i], g_st_presets[k].set[p])) == g_st_presets[k].set[p]);
            *g_st_presets[k].value = g_st_presets[k].set[p];
        }
        st_preset_now(); CHECK(g_st_preset == p); cost[p] = st_load_all(&top);
        CHECK(st_arrange(&l, page, screen, 1, 1, ST_START, 0) && l.cell[p][2] > 0 && click(&l, l.cell[p]) == ST_CELL0+(int)p);
    }
    CHECK(cost[0] > cost[1] && cost[1] > cost[2] && st_load_level(cost[0]) == 2 && st_load_level(cost[2]) == 1);
    g_los_pictures = 45; st_preset_now(); CHECK(g_st_preset == ST_PRESETS);
    for (u32 k = 0; k < ST_PRESET_PARTS; k++) *g_st_presets[k].value = keep[k];
}

/* SIGHT shows a mode's own settings with it, and its cells pick the mode. */
static void modes(void)
{
    const float page[4] = {500, 200, 1100, 800}, screen[4] = {0, 0, 1600, 1200};
    u32 row = at("los","mode"), threads = at("los","threads"), cells = at("los","cells"), ring = at("los","end_ring"), budget = at("los","budget_us"), range = at("los","range_m");
    st_layout l;
    for (u32 m = 0; m < 3; m++) {
        g_los_mode = (m+1)%3;
        CHECK(st_arrange(&l, page, screen, 1, 1, ST_SIGHT, 0) && l.row[row][2] > 0 && l.cell[2][2] <= l.row[row][2] && l.cell[1][0] > l.cell[0][2] && !l.cell[3][2]);
        int hit = click(&l, l.cell[m]);
        CHECK(hit == ST_CELL0+(int)m && st_apply(hit) == -1 && st_mode(ST_SIGHT,m) == (int)row && g_los_mode == m && st_mode(ST_SIGHT,m) == -1 && st_mode(ST_SIGHT,3) == -1);
        int smooth = m == LOS_SMOOTH;
        CHECK(on_tab(ST_SIGHT, threads) == smooth && on_tab(ST_SIGHT, ring) == smooth && on_tab(ST_SIGHT, cells) == !smooth && on_tab(ST_SIGHT, budget) == !smooth && on_tab(ST_SIGHT, range));
        sbuf b = SBUF(24); st_ini_text(&b, row); CHECK(!strcmp(b.b, g_los_mode_ini[m]));
    }
}

/* The DEV tab: there only when it is switched on; its buttons are no settings; the unit lines cannot be clicked. */
static void dev(void)
{
    static const float seen[4] = {25, 25, 802, 627}, whole[4] = {0, 0, 827, 652};
    st_layout l, without;
    u32 tab = at("dev","tab"), pressed = 0, told = 0;
    g_dev_tab = 0; CHECK(st_arrange(&without, whole, seen, 1.26f, 1, ST_START, 0) && !(without.sub[ST_DEV][2] > 0) && without.sub[ST_SOUNDS][2] > 0);
    for (float y = 0; y < 650; y += 5) CHECK(st_hit(&without, without.sub[0][0]+5, y) != ST_SUB0+ST_DEV);
    g_dev_tab = 1;
    for (u32 k = 0; k < DV_BUTTONS; k++) { strcpy(g_dv_say[k], k == DV_ALL ? "CLOSE THE MENU TO START" : "START"); g_dv_can[k] = 1; g_dv_lit[k] = k == DV_ALL; }
    strcpy(g_dv_say[DV_DECK], "COPY THE CODE"); strcpy(g_dv_say[DV_SYSTEM], "COLLECT IT? CLICK AGAIN");
    for (u32 k = 0; k < DK_KINDS; k++) strcpy(g_dk_say[k], k == DK_SUPPLY ? "NOT IN YOUR DECK; ON THE MAP: 0" : "IN YOUR DECK: CHALLENGER 2 MK.II +3; ON THE MAP: 1");
    int last = 0;
    for (int scroll = 0; scroll <= last; scroll++) {
        CHECK(st_arrange(&l, whole, seen, 1.26f, 1, ST_DEV, scroll)); last = l.scrolls;
        for (u32 i = 0; i < ST_ROWS; i++) if (l.row[i][2] > 0) {
            if (g_st_rows[i].kind == ST_BUTTON) { int h = click(&l, l.up[i]); CHECK(st_presses(h) == (int)(g_st_rows[i].value-g_dv_button) && st_apply(h) == -1); pressed |= 1u << st_presses(h); }
            else if (g_st_rows[i].kind == ST_INFO) { CHECK(!(l.up[i][2] > 0) && st_hit(&l, l.row[i][2]-5, l.row[i][1]+5) == ST_NONE && st_row_at(&l, l.row[i][0]+5, l.row[i][1]+5) == (int)i); told |= 1u << (g_st_rows[i].value-g_dk_row); }
            else CHECK(st_presses(ST_UP0+(int)i) == -1);
        }
        if (scroll && scroll != last) continue;
        fill(0, 0, W, H, 0x5B6650);
        pdraw d = {0, 0, l.s, 0, 0};
        g_st_battle = 1; g_pb_n = g_pb_dropped = 0;
        int row = scroll ? (int)at("dev","tab") : -1;
        for (u32 i = 0; scroll && i < ST_ROWS; i++) if (g_st_rows[i].value == &g_dv_button[DV_SYSTEM]) row = (int)i;
        st_draw(&d, &l, ST_NONE, row, 0, 0, 0); CHECK(!g_pb_dropped); flush(); save(scroll ? "build/settings-dev-end.ppm" : "build/settings-dev.ppm");
    }
    CHECK(pressed == (1u << DV_BUTTONS)-1 && told == (1u << DK_KINDS)-1);
    CHECK(!st_tab_differs(ST_DEV)); g_log_level = LOG_FULL; CHECK(st_tab_differs(ST_DEV)); g_log_level = LOG_SMALL;
    CHECK(st_apply(ST_UP0+(int)tab) == (int)tab && !g_dev_tab); g_dev_tab = 1;
    /* a choice made in the menu counts at once, without a restart */
    u32 names = at("objectives","names"); CHECK(g_st_objectives == 0 && st_apply(ST_UP0+(int)names) == (int)names && g_st_objectives == 1); g_st_objectives = 0;
    /* what the log's levels leave out; faults always go through, also past the limit */
    g_log_level = LOG_SMALL; CHECK(!log_wanted("dui: LOS smooth: threads 2; 646 pictures\n", 9) && log_wanted("dui: options page: [los] fine=0\n", 9) == 1);
    g_log_level = LOG_NORMAL; CHECK(log_wanted("dui: LOS smooth: threads 2; 646 pictures\n", 9) == 1);
    g_log_mb = 1; g_log_bytes = 1048570; CHECK(log_wanted("dui: x\n", 5) == 1 && log_wanted("dui: x\n", 7) == 2 && !log_wanted("dui: x\n", 1) && log_wanted("dui: FAULT 0x\n", 900) == 1);
    g_log_mb = 20; g_log_bytes = g_log_stopped = 0; g_log_level = LOG_SMALL;
}

int main(void)
{
    for (u32 k = 0; k < EQ_KINDS; k++) es_parse(&g_events_sound[k], k, eq_default_sounds[k], g_dir);
    sd_refresh();
    g_dev_tab = 1; st_remember("BOMBARD_.ttf", -1); st_note_defaults(); ln_defaults(g_ln); st_ln_load();
    steps(); defaults(); clicks(); colors(); sounds(); sliders(); texts(); g_dev_tab = 1; texts(); g_dev_tab = 0; words(); bounds(); modes(); presets(); limits(); dev();
    fill(0, 0, W, H, 0x5B6650);
    u32 compass = at("minimap","compass"), los = at("los","enabled"), opacity = at("los","opacity");
    g_st_want[compass] = 0; g_st_font = 0;
    show((float[4]){20, 30, 620, 700}, 1, 1, ST_START, ST_UP0+(int)compass, (int)compass, 0);
    show((float[4]){650, 30, 1250, 700}, 1, 1, ST_LABELS, ST_SUB0+ST_SIGHT, -1, 0);
    g_st_want[los] = 0; g_los_overlay = 0; g_los_overlay_grid_metres = 0;
    show((float[4]){20, 840, 620, 1500}, 1, 1, ST_SIGHT, ST_UP0+(int)opacity, (int)opacity, 0);
    show((float[4]){650, 840, 1250, 1500}, 1, 1, ST_ALERTS, ST_NONE, -1, 1);
    save("build/settings.ppm");
    /* RANGES, from the top and from the end, with the column as full as it gets */
    g_los_overlay = 1; g_st_want[los] = 1;
    for (int k = 0; k < 2; k++) {
        st_layout r; static const float seen[4] = {25, 25, 802, 627}, whole[4] = {0, 0, 827, 652};
        CHECK(st_arrange(&r, whole, seen, 1.26f, 1, ST_RANGES, k*99) && r.row[at("los",k ? "mark_width" : "weapons_width")][2] > 0);
        fill(0, 0, W, H, 0x5B6650);
        pdraw d = {0, 0, r.s, 0, 0}; g_pb_n = g_pb_dropped = 0;
        st_draw(&d, &r, ST_NONE, (int)at("colors","los_weapon_2"), 0, 0, 0); CHECK(!g_pb_dropped); flush(); save(k ? "build/settings-ranges-end.ppm" : "build/settings-ranges.ppm");
    }
    /* as in a 1600x1200 or so game: the picture of the laptop's screen is 777x602 at the HUD scale 0.9 */
    static const float seen[4] = {25, 25, 802, 627}, whole[4] = {0, 0, 827, 652};
    st_remember("BOMBARD_.ttf", -1); g_los_overlay = 1; g_st_want[los] = 1; g_los_overlay_grid_metres = 100;
    for (int k = 0; k < 2; k++) {
        fill(0, 0, W, H, 0x5B6650);
        st_layout l;
        CHECK(st_arrange(&l, whole, seen, 0.9f*(float)g_menu_scale/100, 1, k ? ST_LOG : ST_START, 0));
        CHECK(l.s > 1.3f);                                     /* readable */
        pdraw d = {0, 0, l.s, 0, 0};
        u32 merge = at("events","merge_ms");
        g_pb_n = g_pb_dropped = 0;
        st_draw(&d, &l, ST_NONE, k ? (int)merge : (int)at("panel","menu_scale"), 0, k ? ST_TRACK0+(int)merge : 0, 2);
        CHECK(!g_pb_dropped);
        flush();
        save(k ? "build/settings-events.ppm" : "build/settings-hud.ppm");
    }
    for (int k = 0; k < 2; k++) {      /* SIGHT, with what it costs */
        st_layout l;
        g_los_overlay_grid_metres = 25;
        fill(0, 0, W, H, 0x5B6650);
        CHECK(st_arrange(&l, (float[4]){0, 0, 1200, 900}, (float[4]){25, 25, 1175, 875}, 1.35f, 1, ST_SIGHT, k*99));
        pdraw d = {0, 0, l.s, 0, 0};
        g_pb_n = g_pb_dropped = 0;
        st_draw(&d, &l, ST_NONE, (int)at("los","threads"), 0, 0, 0); CHECK(!g_pb_dropped); flush();
        save(k ? "build/settings-sight-end.ppm" : "build/settings-sight.ppm");
        g_los_overlay_grid_metres = 100;
    }
    fill(0, 0, W, H, 0x5B6650);
    g_co[CO_REVERSE] = 0xFF35B5; g_co[CO_FAST] = 0x123456;
    for (int k = 0; k < 2; k++) {
        static const float seen2[4] = {25, 25, 802, 627}, whole2[4] = {0, 0, 827, 652};
        st_layout l;
        CHECK(st_arrange(&l, whole2, seen2, 0.9f*1.4f, 1, ST_COLORS, k*99));
        pdraw d = {0, 0, l.s, 0, 0};
        fill(0, 0, W, H, 0x5B6650);
        g_pb_n = g_pb_dropped = 0;
        st_draw(&d, &l, ST_NONE, (int)at("colors", k ? "ruler" : "reverse"), 0, 0, 0);
        CHECK(!g_pb_dropped);
        flush();
        save(k ? "build/settings-colors-end.ppm" : "build/settings-colors.ppm");
    }
    {
        static const float seen3[4] = {25, 25, 802, 627}, whole3[4] = {0, 0, 827, 652};
        st_layout l;
        CHECK(st_arrange(&l, whole3, seen3, 0.9f*1.4f, 1, ST_SOUNDS, 0));
        pdraw d = {0, 0, l.s, 0, 0};
        fill(0, 0, W, H, 0x5B6650);
        g_pb_n = g_pb_dropped = 0;
        st_draw(&d, &l, ST_TRACK0+(int)sound_row(EQ_CONTACT), -1, 0, 0, 0);
        {   /* the events' names are written out: light pixels well into the name's column */
            const float *q = l.row[sound_row(EQ_ENEMY_AIRCRAFT)]; u32 lit = 0;
            flush();
            for (int y = (int)q[1]; y < (int)q[3]; y++) for (int x = (int)q[0]+60; x < (int)q[0]+140; x++) lit += fb[y][x][1] > .6f;
            CHECK(lit > 40);
        }
        save("build/settings-sounds.ppm");
        g_sd_files = 0; sd_add("air-alarm.wav"); sd_add("unit-attacked.wav"); sd_add("enemy-detected.wav"); sd_refresh();
        g_banner_ms[1] = 10000; g_bell_once = !g_bell_once;
        st_layout al; CHECK(st_arrange(&al, whole3, seen3, 0.9f*1.4f, 1, ST_ALERTS, 0));
        fill(0, 0, W, H, 0x5B6650); g_pb_n = 0;
        st_draw(&d, &al, ST_DEFAULTS, -1, 0, 0, 0); flush(); save("build/settings-alerts.ppm");
        g_banner_ms[1] = 6000; g_bell_once = !g_bell_once;
        st_arrange_grid(&l, EQ_ENEMY_AIRCRAFT, 0);
        fill(0, 0, W, H, 0x5B6650); g_pb_n = 0;
        st_draw(&d, &l, ST_CELL0+2, -1, 0, 0, 0);
        flush(); save("build/settings-grid.ppm");
    }
    {
        static const float seen4[4] = {25, 25, 802, 627}, whole4[4] = {0, 0, 827, 652};
        st_layout l;
        ln_parse("dashdot 3 200 100 125 50 202020", LN_HUNT, &g_ln[LN_HUNT]); ln_parse("dotted 1 200", LN_FAST, &g_ln[LN_FAST]);
        CHECK(st_tab_differs(ST_ARROWS) && st_ln_changed(LN_HUNT) && !st_ln_changed(LN_MOVE));
        pdraw d = {0, 0, 0, 0, 0};
        u32 hunt = at("arrows","attack_move"), all = at("arrows","all"), style = at("arrows","style"), heads = at("arrows","heads"), width = at("arrows","width");
        /* the list: a row with a sample for each arrow, which opens it */
        for (int at_row = 0; at_row < 2; at_row++) {
            g_ln_open = 0; CHECK(st_arrange(&l, whole4, seen4, 0.9f*1.4f, 1, ST_ARROWS, at_row*99));
            for (u32 i = 0; i < ST_ROWS; i++) if (l.row[i][2] > 0) { CHECK(g_st_rows[i].kind == ST_ARROW && st_opens_arrow(click(&l, l.up[i])) == (i == all ? 1 : 2+st_ln_row(&g_st_rows[i])) && st_apply(ST_UP0+(int)i) == -1); }
        }
        CHECK(st_changed(hunt) && !st_changed(all) && !st_changed(at("arrows","move")));
        CHECK(st_arrange(&l, whole4, seen4, 0.9f*1.4f, 1, ST_ARROWS, 0) && !(l.back[2] > 0) && !(l.preview[2] > 0)); d.s = l.s;
        fill(0, 0, W, H, 0x5B6650); g_pb_n = g_pb_dropped = 0;
        st_draw(&d, &l, ST_NONE, (int)hunt, 0, 0, 0); CHECK(!g_pb_dropped); flush(); save("build/settings-arrows.ppm");
        /* the opened one: two rows of cells, the sliders, a sample, BACK */
        g_ln_open = 2+LN_HUNT; st_ln_load();
        CHECK(st_changed(width) && st_default(style) == LN_DASHED && st_default(heads) == 1 && g_ln_edit.heads == 3);
        CHECK(st_arrange(&l, whole4, seen4, 0.9f*1.4f, 1, ST_ARROWS, 0) && !l.scrolls && l.preview[2] > 0 && l.preview[3] <= l.body[3]-ST_FOOT*l.s+1);
        CHECK(click(&l, l.back) == ST_BACK && l.back[3] <= l.cell[0][1]);
        for (int c = 0; c < 2*ST_LINE_CELLS; c++) CHECK(click(&l, l.cell[c]) == ST_CELL0+c && l.cell[c][2] <= l.body[2] && l.cell[c][2]-l.cell[c][0] > 60);
        fill(0, 0, W, H, 0x5B6650); g_pb_n = g_pb_dropped = 0;
        st_draw(&d, &l, ST_CELL0+1, (int)style, 0, 0, 0); CHECK(!g_pb_dropped); flush(); save("build/settings-arrow.ppm");
        ln_defaults(g_ln); g_ln_open = 0; st_ln_load(); CHECK(!st_tab_differs(ST_ARROWS));
    }
    if (!fails) puts("options page: steps, clicks and bounds checked; render in build/settings.ppm");
    return fails ? 1 : 0;
}
