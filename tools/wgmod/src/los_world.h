/* A copy of what sight depends on: the ground's height, the kind of zone everywhere, and the smoke.
 *
 * With it the whole circle around an eye can be worked out without asking the game anything, so on a thread of our own
 * (los_smooth.h). Heights and zones do not change during a match and are read once, for the whole of the
 * game's own map of zones, which goes on far past the playable part, or a window of it if it is larger than any seen. Heights: in slices on the thread that may
 * ask the game. Zones: the game keeps triangles; they are copied in one go and drawn into our cells on our thread. Should
 * that not agree with the game, every cell is asked for instead. Smoke is a short list, read anew for every job.
 * Notes: tools/re/los-notes.md, "A copy of the world". */
#ifndef WGMOD_LOS_WORLD_H
#define WGMOD_LOS_WORLD_H
IMPORT HANDLE WINAPI CreateThread(void *, u32, u32 (WINAPI *)(void *), void *, u32, u32 *);
IMPORT HANDLE WINAPI CreateEventA(void *, BOOL, BOOL, const char *);
IMPORT BOOL WINAPI SetEvent(HANDLE);
IMPORT u32 WINAPI WaitForSingleObject(HANDLE, u32);
IMPORT BOOL WINAPI VirtualFree(void *, u32, u32);
#define LOS_WORLD_STEP    1024.0f       /* 13.8 m between heights: as the 512-cell lattice, which agrees with the game */
#define LOS_WORLD_FINE    4             /* zone cells per height step: 3.4 m */
#define LOS_WORLD_CELL    (LOS_WORLD_STEP/LOS_WORLD_FINE)
#ifndef LOS_WORLD_MOST                  /* tests/fan.c has a smaller one */
#define LOS_WORLD_MOST    (1300u*1940)  /* heights: a map of 17.7 x 26.5 km, either way round; 10 MB, and 40 MB of zones */
#endif
#define LOS_WORLD_LEAST   (1280u*1280)  /* when there is no room for that */
#define LOS_WORLD_US      1000          /* of the game's thread per callback, until the copy is whole */
#define LOS_WORLD_KINDS   128
#define LOS_WORLD_NONE    2e9f          /* no ground there */
#define LOS_WORLD_SMOKES  256
#define LOS_WORLD_ZONES   128           /* stretches per spoke */
#define LOS_WORLD_SPOKES  4096          /* half of them up to LOS_WORLD_NEAR */
#define LOS_WORLD_NEAR    (262*LOS_WORLD_STEP)   /* 3600 m: what the window must hold around an eye, too */
#define LOS_WORLD_RUNG    512           /* heights per spoke */
#define LOS_WORLD_WATCH   8             /* zone cells asked for again per callback: does the map really stay as it is? */
#define LOS_WORLD_VERIFY  2000          /* cells compared before the copy is used */

typedef u32 *(THISCALL *fn_los_zone_at)(void *, u32 *, const float *, u32);     /* slot 4: the type at a point */
typedef u8 (__attribute__((cdecl)) *fn_los_zone_rank)(u32);      /* of the zones over a point the highest rank counts */
static fn_los_zone_rank g_los_zone_rank = (fn_los_zone_rank)0xF6CA10;
static int g_los_world_ok;              /* install_los */
enum { LOS_ZONES_NONE, LOS_ZONES_ASKED, LOS_ZONES_DONE, LOS_ZONES_BY_POINT };
static struct {
    const void *battle, *map; float units;
    int ready, failed;
    int first[2];                       /* the window's corner, in steps of the world */
    float low[2], box[4];               /* the same in units; the game's own bounds */
    u32 w, h, fw, fh;
    u32 slices, longest, seed, watched, changed, at, cell, us_heights, us_zones, started, holes, away;
    u32 kinds, type[LOS_WORLD_KINDS];
    u32 triangles, corners, mask; u8 *raw;    /* corner indices, types, corners' XY, as copied; the types that count */
} g_world;
static float *g_world_height; static u8 *g_world_zone;
static u32 g_world_most;                /* heights there is room for */
static volatile u32 g_world_zones;      /* LOS_ZONES_*: ASKED is the thread's to work on */
static volatile u32 g_world_lock;       /* the thread reads the copy, or the game's thread starts it again */

typedef struct { float at[2], radius; u32 kind; } los_world_smoke;
typedef struct {
    float eye[3], range, minimum, radius;
    int relief;
    u32 spokes, kinds, smokes;
    los_fan_kind kind[LOS_WORLD_KINDS];
    los_world_smoke smoke[LOS_WORLD_SMOKES];
} los_world_job;
typedef struct {
    u32 zones; los_fan_zone zone[LOS_WORLD_ZONES];
    float profile[LOS_WORLD_RUNG+1], horizon[LOS_WORLD_RUNG+1];
} los_world_spoke;
static los_world_spoke *g_world_spoke;

static u32 los_world_kind(u32 type)
{
    for (u32 i = 0; i < g_world.kinds; i++) if (g_world.type[i] == type) return i;
    if (g_world.kinds == LOS_WORLD_KINDS) return LOS_WORLD_KINDS;
    g_world.type[g_world.kinds] = type;
    return g_world.kinds++;
}

/* The zone layer the game takes for a mask (0xF6C020). */
static const u8 *los_world_layer(const u8 *map, u32 mask)
{
    if (!mapped_ptr(map,0x24)) return 0;
    const u8 *layers = (const u8 *)*(const u32 *)(map+0x1C);
    u32 n = *(const u32 *)(map+0x20);
    if (!n || n > 64 || !mapped_ptr(layers,n*0x6C)) return 0;
    for (u32 i = 0; i < n; i++) if (!(~*(const u32 *)(layers+i*0x6C) & mask)) return layers+i*0x6C+4;
    return layers+(n-1)*0x6C+4;
}

static u32 los_world_mask(void) { return *(const u32 *)((const u8 *)*g_los_types_manager+2*4+0xC4); }

static void los_world_give_up(const char *why)
{
    sbuf b = SBUF(160);
    sb_s(&b,"dui: LOS world copy: not made ("); sb_s(&b,why); sb_s(&b,")"); sb_log(&b);
    g_world.failed = 1;
}

static int los_world_floor(float v) { int i = (int)v; return i-((float)i > v); }

/* Copies the layer's triangles; 0 when they do not look as expected. */
static int los_world_take(const u8 *layer)
{
    u32 n = *(const u32 *)(layer+0x1C), types = *(const u32 *)(layer+0x2C), corners = *(const u32 *)(layer+0x3C);
    const u8 *index = (const u8 *)*(const u32 *)(layer+0x18), *type = (const u8 *)*(const u32 *)(layer+0x28), *corner = (const u8 *)*(const u32 *)(layer+0x38);
    if (!n || n > 3000000 || types < n || !corners || corners > 3000000) return 0;
    if (!mapped_ptr(index,n*12) || !mapped_ptr(type,n*4) || !mapped_ptr(corner,corners*8)) return 0;
    u8 *raw = VirtualAlloc(0,n*16+corners*8,0x3000,4);
    if (!raw) return 0;
    memcpy(raw,index,n*12); memcpy(raw+n*12,type,n*4); memcpy(raw+n*16,corner,corners*8);
    g_world.mask = los_world_mask();       /* the thread must not ask: the match may be over by then */
    g_world.raw = raw; g_world.triangles = n; g_world.corners = corners;
    return 1;
}

/* Room for `most` heights and their zones. All of it, for any match: other threads read the heights, so it is never given back. */
static int los_world_room(u32 most)
{
    float *height = VirtualAlloc(0,most*(u32)sizeof(float),0x3000,4);
    u8 *zone = height ? VirtualAlloc(0,most*LOS_WORLD_FINE*LOS_WORLD_FINE,0x3000,4) : 0;
    if (height && !zone) VirtualFree(height,0,0x8000);
    if (!zone) return 0;
    g_world_height = height; g_world_zone = zone; g_world_most = most;
    return 1;
}
/* How much of a map of full[0] x full[1] heights is copied: all of it, or else its shorter side whole when that can be. */
static void los_world_size(const u32 *full, u32 most, u32 *side)
{
    u32 k = full[1] < full[0], root = (u32)wg_sqrt((float)most);      /* k: the shorter side */
    while (root*root > most) root--;
    side[k] = full[k] < root ? full[k] : root;
    side[!k] = full[!k] < most/side[k] ? full[!k] : most/side[k];
}

/* A new match, another map or scale, or a place outside the window: the copy starts again. The lock is held. */
static void los_world_begin(const u8 *map, float units, const float *around)
{
    if (g_world.raw) VirtualFree(g_world.raw,0,0x8000);
    memset(&g_world,0,sizeof g_world);
    g_world_zones = LOS_ZONES_NONE;
    g_world.battle = g_los_battle; g_world.map = map; g_world.units = units;
    if (!g_world_height && !los_world_room(LOS_WORLD_MOST)) los_world_room(LOS_WORLD_LEAST);
    if (!g_world_spoke) g_world_spoke = VirtualAlloc(0,LOS_WORLD_SPOKES*(u32)sizeof(los_world_spoke),0x3000,4);
    if (!g_world_height || !g_world_zone || !g_world_spoke) { los_world_give_up("no memory"); return; }
    const u8 *layer = los_world_layer(map,los_world_mask());
    if (!layer) { los_world_give_up("no zone layer"); return; }
    memcpy(g_world.box,layer,sizeof g_world.box);
    u32 side[2], full[2]; int from[2];
    for (u32 i = 0; i < 2; i++) {
        float low = g_world.box[i], high = g_world.box[i+2];
        if (!los_finite(low) || !los_finite(high) || !(high-low > 4*LOS_WORLD_STEP) || !(low > -1e8f && high < 1e8f)) { los_world_give_up("bounds"); return; }
        from[i] = los_world_floor(low/LOS_WORLD_STEP); full[i] = (u32)(los_world_floor(high/LOS_WORLD_STEP)+2-from[i]);
    }
    los_world_size(full,g_world_most,side);
    for (u32 i = 0; i < 2; i++) {
        int at = los_world_floor(around[i]/LOS_WORLD_STEP)-(int)side[i]/2, last = from[i]+(int)(full[i]-side[i]);
        if (at > last) at = last;
        if (at < from[i]) at = from[i];
        g_world.first[i] = at; g_world.low[i] = (float)at*LOS_WORLD_STEP;
    }
    g_world.w = side[0]; g_world.h = side[1];
    g_world.fw = (g_world.w-1)*LOS_WORLD_FINE; g_world.fh = (g_world.h-1)*LOS_WORLD_FINE;
    los_world_kind(0); los_world_kind(1);      /* kinds 0 and 1 are the open (los_fan_runs) */
    g_world.started = GetTickCount(); g_world.seed = 1;
    if (los_world_take(layer)) { __sync_synchronize(); g_world_zones = LOS_ZONES_ASKED; }
    else { g_world_zones = LOS_ZONES_BY_POINT; log_s("dui: LOS world copy: the game's zone triangles look different; asking for every cell\n"); }
}

/* Whether a circle lies in the window, as far as the game's map goes. */
static int los_world_covers(const float *at, float radius)
{
    u32 side[2] = {g_world.w,g_world.h};
    for (u32 i = 0; i < 2; i++) {
        float low = g_world.low[i], high = low+(float)(side[i]-1)*LOS_WORLD_STEP;
        if ((at[i]-radius < low && low > g_world.box[i]) || (at[i]+radius > high && high < g_world.box[i+2])) return 0;
    }
    return 1;
}

static u32 los_world_ask(u32 cell)
{
    float at[2] = {g_world.low[0]+((float)(cell%g_world.fw)+.5f)*LOS_WORLD_CELL,g_world.low[1]+((float)(cell/g_world.fw)+.5f)*LOS_WORLD_CELL};
    u32 type = 1;
    void *map = *g_los_zone_map;
    ((fn_los_zone_at)(*(void ***)map)[4])(map,&type,at,los_world_mask());
    return type;
}

/* One cell at random asked of the game again; 0 when it differed (and is put right). */
static int los_world_watch(void)
{
    g_world.seed = g_world.seed*1664525u+1013904223u;
    u32 cell = (u32)((unsigned long long)g_world.seed*(g_world.fw*g_world.fh) >> 32), kind = los_world_kind(los_world_ask(cell));
    if (kind == g_world_zone[cell] || kind == LOS_WORLD_KINDS) return 1;
    g_world_zone[cell] = (u8)kind;
    return 0;
}

static void los_world_finished(u32 wrong)
{
    sbuf b = SBUF(640);
    g_world.ready = 1;
    sb_s(&b,"dui: LOS world copy: the game's zones span "); sb_f(&b,(g_world.box[2]-g_world.box[0])/g_world.units,0); sb_s(&b," x "); sb_f(&b,(g_world.box[3]-g_world.box[1])/g_world.units,0);
    sb_s(&b," m, copied "); sb_f(&b,(float)(g_world.w-1)*LOS_WORLD_STEP/g_world.units,0); sb_s(&b," x "); sb_f(&b,(float)(g_world.h-1)*LOS_WORLD_STEP/g_world.units,0);
    sb_s(&b," m; heights "); sb_u(&b,g_world.w*g_world.h); sb_s(&b," ("); sb_u(&b,g_world.holes); sb_s(&b," without ground) in ms "); sb_u(&b,g_world.us_heights/1000);
    sb_s(&b,"; zones of "); sb_u(&b,g_world.triangles); sb_s(&b," triangles"); if (g_world_zones == LOS_ZONES_BY_POINT) sb_s(&b,", asked one by one,"); sb_s(&b," in ms "); sb_u(&b,g_world.us_zones/1000);
    sb_s(&b,", "); sb_u(&b,wrong); sb_s(&b," of "); sb_u(&b,LOS_WORLD_VERIFY); sb_s(&b," cells differ; kinds "); sb_u(&b,g_world.kinds);
    sb_s(&b,"; took s "); sb_f(&b,(float)(GetTickCount()-g_world.started)/1000,1); sb_s(&b," in "); sb_u(&b,g_world.slices);
    sb_s(&b," slices, the longest us "); sb_u(&b,g_world.longest);
    sb_log(&b);
}

static int los_smooth_thread(void);     /* los_smooth.h: starts it, 0 when it cannot be */
static HANDLE g_smooth_event;
static void los_smooth_wake(void);
static float g_world_wanted[3]; static u32 g_world_wants;   /* an eye the window does not hold, and when it was last asked for; 0 never */

/* On the thread that may ask the game, every callback. at: where the player is at work. */
static void los_world_step(const float *at)
{
    if (!g_los_smooth || !g_los_world_ok || !g_los_battle || !*g_los_zone_map || !*g_los_terrain_manager || !*g_los_types_manager) return;
    float units = los_units_per_metre();
    if (!(units > 0) || !los_smooth_thread()) return;
    int other = g_world.battle != g_los_battle || g_world.map != *g_los_zone_map || g_world.units != units;
    /* Another window only after a second of wanting it: a glance with the mouse does not start the copy again. */
    u32 tick = GetTickCount();       /* two hooks come here, and not both of them ask for a sight each time */
    if (!g_world_wants || (int)(tick-g_world_wants) > 300 || !g_world.ready) g_world.away = 0;
    else if (!g_world.away) g_world.away = tick | 1;
    int away = g_world.away && (int)(tick-g_world.away) > 1000;
    if (other || away) {
        /* First the middle of the map, which holds all of most; for another window around the eye that is out of this one. */
        float middle[2] = {at ? at[0] : 0,at ? at[1] : 0};
        const u8 *layer = los_world_layer(*g_los_zone_map,los_world_mask());
        for (u32 i = 0; i < 2 && layer; i++) {
            float low = ((const float *)layer)[i], high = ((const float *)layer)[i+2];
            if (los_finite(low) && los_finite(high)) middle[i] = (low+high)*.5f;
        }
        const float *around = away && !other ? g_world_wanted : middle;
        if (!los_finite(around[0]) || !los_finite(around[1]) || g_world_zones == LOS_ZONES_ASKED) return;
        /* The thread ends its round first. Meanwhile the copy of another match is no good, but this one's stays: without it
         * nobody would ask for the other window any more. */
        if (other) g_world.ready = 0;
        if (!__sync_bool_compare_and_swap(&g_world_lock,0,GetCurrentThreadId())) return;
        g_world.ready = 0;
        los_world_begin(*g_los_zone_map,units,around);
        g_world_wants = 0;
        __sync_lock_release(&g_world_lock);
        if (g_world_zones == LOS_ZONES_ASKED) los_smooth_wake();
    }
    if (g_world.failed) return;
    if (g_world.ready) {
        for (u32 i = 0; i < LOS_WORLD_WATCH; i++) { g_world.watched++; if (!los_world_watch()) g_world.changed++; }
        return;
    }
    long long start, now;
    QueryPerformanceCounter(&start);
    u32 points = g_world.w*g_world.h, cells = g_world.fw*g_world.fh, spent = 0;
    int heights = g_world.at < points;
    /* The thread is still at it, or, when their number has just been changed, another one has to be. */
    if (!heights && g_world_zones == LOS_ZONES_ASKED) { los_smooth_wake(); return; }
    while (spent < LOS_WORLD_US && (heights ? g_world.at < points : g_world_zones == LOS_ZONES_BY_POINT && g_world.cell < cells)) {
        for (u32 i = 0; i < 64; i++) {
            if (heights) {
                if (g_world.at == points) break;
                u32 x = g_world.at%g_world.w, y = g_world.at/g_world.w;
                float *z = &g_world_height[g_world.at++];
                if (!los_ground_height((float)(g_world.first[0]+(int)x)*LOS_WORLD_STEP,(float)(g_world.first[1]+(int)y)*LOS_WORLD_STEP,z)) { *z = LOS_WORLD_NONE; g_world.holes++; }
            } else {
                if (g_world.cell == cells) break;
                u32 kind = los_world_kind(los_world_ask(g_world.cell));
                if (kind == LOS_WORLD_KINDS) { los_world_give_up("too many kinds of zone"); return; }
                g_world_zone[g_world.cell++] = (u8)kind;
            }
        }
        QueryPerformanceCounter(&now);
        spent = los_elapsed_us(start,now);
    }
    if (heights) g_world.us_heights += spent; else g_world.us_zones += spent;
    g_world.slices++;
    if (spent > g_world.longest) g_world.longest = spent;
    if (g_world.at < points || (g_world_zones == LOS_ZONES_BY_POINT && g_world.cell < cells) || g_world_zones == LOS_ZONES_ASKED) return;
    u32 wrong = 0;
    for (u32 i = 0; i < LOS_WORLD_VERIFY; i++) wrong += !los_world_watch();
    if (g_world_zones == LOS_ZONES_DONE && wrong > LOS_WORLD_VERIFY/50) {
        sbuf b = SBUF(160);
        sb_s(&b,"dui: LOS world copy: "); sb_u(&b,wrong); sb_s(&b," of "); sb_u(&b,LOS_WORLD_VERIFY); sb_s(&b," cells differ from the game; asking for every cell"); sb_log(&b);
        g_world.cell = g_world.us_zones = 0; g_world_zones = LOS_ZONES_BY_POINT;
        return;
    }
    los_world_finished(wrong);
}

/* ---- The thread's part: nothing below asks the game anything, until los_world_fill. ---- */

/* The copied triangles into cells, as the game decides for a point (0xF6E940): in the triangles' order, each replaces what is
 * there unless that ranks higher. Only triangles turned the game's way count (0xF6DAF0). */
static void los_world_draw_zones(void)
{
    long long start, end;
    QueryPerformanceCounter(&start);
    const u32 *index = (const u32 *)g_world.raw, *type = index+g_world.triangles*3;
    const float *corner = (const float *)(type+g_world.triangles);
    u32 mask = g_world.mask, last = 0, kind = LOS_WORLD_KINDS;
    u8 rank[LOS_WORLD_KINDS];
    rank[0] = g_los_zone_rank(0); rank[1] = g_los_zone_rank(1);
    memset(g_world_zone,1,g_world.fw*g_world.fh);
    for (u32 t = 0; t < g_world.triangles; t++) {
        const u32 *v = index+t*3;
        if (!(type[t] & mask) || v[0] >= g_world.corners || v[1] >= g_world.corners || v[2] >= g_world.corners) continue;
        if (kind == LOS_WORLD_KINDS || type[t] != last) {
            last = type[t]; kind = los_world_kind(last);
            if (kind == LOS_WORLD_KINDS) continue;
            rank[kind] = g_los_zone_rank(last);
        }
        float x[3], y[3], x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (u32 i = 0; i < 3; i++) {        /* in cells, whose middles are the whole numbers */
            x[i] = (corner[v[i]*2]-g_world.low[0])/LOS_WORLD_CELL-.5f; y[i] = (corner[v[i]*2+1]-g_world.low[1])/LOS_WORLD_CELL-.5f;
            if (x[i] < x0) x0 = x[i];
            if (x[i] > x1) x1 = x[i];
            if (y[i] < y0) y0 = y[i];
            if (y[i] > y1) y1 = y[i];
        }
        if (!(x1 >= 0 && y1 >= 0 && x0 < (float)g_world.fw && y0 < (float)g_world.fh)) continue;
        int i0 = x0 > 0 ? (int)x0 : 0, j0 = y0 > 0 ? (int)y0 : 0;
        int i1 = x1 < (float)(g_world.fw-1) ? (int)x1 : (int)g_world.fw-1, j1 = y1 < (float)(g_world.fh-1) ? (int)y1 : (int)g_world.fh-1;
        for (int j = j0; j <= j1; j++) {
            /* where the row is inside all three sides */
            float from = (float)i0, to = (float)i1;
            int none = 0;
            for (u32 i = 0; i < 3; i++) {
                u32 n = (i+1)%3;
                float ex = x[n]-x[i], ey = y[n]-y[i], rest = ex*((float)j-y[i]);      /* inside: (px-x)*ey > rest */
                if (ey == 0) { if (!(0 > rest)) none = 1; continue; }
                float at = x[i]+rest/ey;
                if (ey > 0) { if (at > from) from = at; } else if (at < to) to = at;
            }
            if (none || from > to) continue;
            u8 *row = g_world_zone+(u32)j*g_world.fw;
            int i = (int)from; if ((float)i < from) i++;
            for (; (float)i <= to; i++) if (rank[kind] >= rank[row[i]]) row[i] = (u8)kind;
        }
    }
    VirtualFree(g_world.raw,0,0x8000); g_world.raw = 0;
    QueryPerformanceCounter(&end);
    g_world.us_zones = los_elapsed_us(start,end);
}

static float los_world_height(float x, float y)
{
    /* The renderer comes here too (los_mark.h), also while the copy starts again: what it finds then is wrong, never outside. */
    int w = (int)g_world.w, h = (int)g_world.h;       /* signed: floats turn into these, and back, in one instruction */
    float u = (x-g_world.low[0])/LOS_WORLD_STEP, v = (y-g_world.low[1])/LOS_WORLD_STEP;
    if (w < 2 || h < 2 || w > 0xFFFF || h > 0xFFFF || (u32)w*(u32)h > g_world_most || !(u >= 0 && v >= 0 && u < (float)(w-1) && v < (float)(h-1))) return LOS_WORLD_NONE;
    int i = (int)u, j = (int)v;
    const float *p = &g_world_height[j*w+i], *q = p+w;
    u -= (float)i; v -= (float)j;
    if (p[0] >= LOS_WORLD_NONE || p[1] >= LOS_WORLD_NONE || q[0] >= LOS_WORLD_NONE || q[1] >= LOS_WORLD_NONE) return LOS_WORLD_NONE;
    return (p[0]*(1-u)+p[1]*u)*(1-v)+(q[0]*(1-u)+q[1]*u)*v;
}

static void los_world_direction(u32 spokes, u32 spoke, float *x, float *y)
{
    const u32 per = spokes/4, side = spoke/per;
    float u = ((float)(spoke%per)+.5f)*(2.0f/(float)per)-1, l = wg_sqrt(1+u*u), a = (side & 1 ? -1 : 1)/l;
    if (side < 2) { *x = a; *y = u/l; } else { *x = u/l; *y = a; }
}
static u32 los_world_spoke_at(u32 spokes, float x, float y)
{
    const int per = (int)(spokes/4);
    float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, u;
    int side;
    if (ax >= ay) { side = x < 0; u = ax > 0 ? y/ax : 0; } else { side = y < 0 ? 3 : 2; u = x/ay; }
    int i = (int)((u+1)*((float)per*.5f));
    return (u32)(side*per+(i < per ? i : per-1));
}

static void los_world_spoke_make(const los_world_job *job, u32 index)
{
    los_world_spoke *s = &g_world_spoke[index];
    float dx, dy, highest = -1e30f;
    los_world_direction(job->spokes,index,&dx,&dy);
    int last = (int)(job->radius/LOS_WORLD_STEP)+4;       /* no point of the circle asks for more */
    if (last > LOS_WORLD_RUNG) last = LOS_WORLD_RUNG;
    for (int i = 0; i <= last; i++) {
        float at = (float)i*LOS_WORLD_STEP, z = at > job->radius+2*LOS_WORLD_STEP ? LOS_WORLD_NONE : los_world_height(job->eye[0]+dx*at,job->eye[1]+dy*at);
        if (z >= LOS_WORLD_NONE) s->profile[i] = i ? s->profile[i-1] : job->eye[2];
        else {
            s->profile[i] = z;
            float slope = i ? (z-job->eye[2])/at : highest;
            if (slope > highest) highest = slope;
        }
        s->horizon[i] = highest;
    }
    /* Smoke in the way: where the spoke enters and leaves each circle. */
    struct { float from, to; u32 kind; } cloud[16];
    u32 clouds = 0;
    for (u32 i = 0; i < job->smokes && clouds < 16; i++) {
        const los_world_smoke *c = &job->smoke[i];
        float x = c->at[0]-job->eye[0], y = c->at[1]-job->eye[1], along = x*dx+y*dy, aside = x*dy-y*dx, rest = c->radius*c->radius-aside*aside;
        if (!(rest > 0)) continue;
        float half = wg_sqrt(rest);
        if (along+half <= 0 || along-half >= job->radius) continue;
        cloud[clouds].from = along-half; cloud[clouds].to = along+half; cloud[clouds++].kind = c->kind;
    }
    const float cell = LOS_WORLD_CELL;
    /* In values of its own: what is written to the spoke could be g_world for all the compiler knows. */
    const u8 *zones = g_world_zone; const int wide = (int)g_world.fw; const float right = (float)wide, top = (float)(int)g_world.fh;
    u32 n = 0, kind = 0; int steps = (int)(job->radius/cell)+1;
    float u = (job->eye[0]-g_world.low[0])/cell+dx*.5f, v = (job->eye[1]-g_world.low[1])/cell+dy*.5f;
    /* A spoke whose both ends are well inside stays inside. */
    float u1 = u+dx*(float)steps, v1 = v+dy*(float)steps;
    int inside = u > 2 && v > 2 && u1 > 2 && v1 > 2 && u < right-2 && v < top-2 && u1 < right-2 && v1 < top-2;
    for (int i = 0; i < steps; i++, u += dx, v += dy) {
        u32 now = inside || (u >= 0 && v >= 0 && u < right && v < top) ? zones[(int)v*wide+(int)u] : 0;
        if (clouds) { float at = ((float)i+.5f)*cell; for (u32 k = 0; k < clouds; k++) if (at > cloud[k].from && at < cloud[k].to) now = cloud[k].kind; }
        if (now == kind) continue;
        if (i && n < LOS_WORLD_ZONES-1) { s->zone[n].end = (float)i*cell; s->zone[n++].kind = kind; }
        kind = now;
    }
    s->zone[n].end = (float)steps*cell; s->zone[n++].kind = kind;
    s->zones = n;
}

/* With everything about the ray's profile known here the compiler drops the divisions: this is where the time goes. */
static __attribute__((noinline)) float los_world_reach(const los_world_job *job, const los_world_spoke *s, float range, float distance, float z)
{
    /* los_fan_ground wants the heights after the eye's from `first` on, `spacing` apart. */
    const los_fan_ray ray = {s->zone,s->zones,s->profile,LOS_WORLD_STEP,LOS_WORLD_STEP,job->kind,job->eye[2],range,job->minimum,job->relief,LOS_WORLD_RUNG};
    return los_fan_reach(&ray,distance,z);
}

/* As los_fan_classify: 1 seen, 2 hidden, 0 cannot say. (x,y): from the eye; z: of the sight point. */
static u32 los_world_state(const los_world_job *job, float x, float y, float z)
{
    float flat = x*x+y*y, rise = z-job->eye[2], squared = flat+rise*rise, near = job->minimum+LOS_ENDPOINT_TOLERANCE;
    /* Past the sight's own range nobody spots, but the picture may go on ([los] range_m): what a clear line would reach, as
     * close to the range only a clear line does. */
    float range = job->range;
    if (squared > range*range && job->radius > range) range = wg_sqrt(squared);
    float reach = (range > job->minimum ? range : job->minimum)+LOS_ENDPOINT_TOLERANCE;
    if (!(squared < 1e14f)) return 0;
    if (squared <= near*near) return 1;
    if (squared > reach*reach) return 2;
    float distance = wg_sqrt(flat);
    if (!(distance > 1) || distance > job->radius*1.001f) return 0;
    const los_world_spoke *s = &g_world_spoke[los_world_spoke_at(job->spokes,x,y)];
    if (job->relief) {
        int i = (int)(distance/LOS_WORLD_STEP);
        if (i > LOS_WORLD_RUNG) i = LOS_WORLD_RUNG;
        if (s->horizon[i]*distance > rise) return 2;
    }
    reach = los_world_reach(job,s,range,distance,z)+LOS_ENDPOINT_TOLERANCE;
    return squared <= reach*reach ? 1 : 2;
}

/* The smoke the game knows of (0xDEBCD0 goes through the same list): {in use, x, y, radius} and a type each. */
static u32 los_world_smokes(los_world_smoke *out)
{
    const u8 *m = *g_los_cells_manager;
    if (!mapped_ptr(m,0x12C)) return 0;
    u32 n = *(const u32 *)(m+0x18);
    const u8 *list = (const u8 *)*(const u32 *)(m+0x14), *types = (const u8 *)*(const u32 *)(m+0x128);
    if (!n || n > 4096 || !mapped_ptr(list,n*16) || !mapped_ptr(types,n*4)) return 0;
    u32 found = 0;
    for (u32 i = 0; i < n && found < LOS_WORLD_SMOKES; i++) {
        const u8 *c = list+i*16;
        if (!*c || !(*(const float *)(c+12) > 0)) continue;
        u32 kind = los_world_kind(((const u32 *)types)[i]);
        if (kind == LOS_WORLD_KINDS) continue;
        memcpy(out[found].at,c+4,8); out[found].radius = *(const float *)(c+12); out[found++].kind = kind;
    }
    return found;
}

/* The game's thread: everything a circle needs to know, as values. */
static void los_world_fill(los_world_job *job, const los_ground_context *g, float radius)
{
    memset(job,0,sizeof *job);
    memcpy(job->eye,g->eye,sizeof job->eye);
    job->range = g->range; job->minimum = *g_los_overlay_minimum_range; job->radius = radius; job->relief = g->relief; job->spokes = radius > LOS_WORLD_NEAR ? LOS_WORLD_SPOKES : LOS_WORLD_SPOKES/2;
    job->smokes = los_world_smokes(job->smoke);
    job->kinds = g_world.kinds;
    for (u32 i = 0; i < g_world.kinds; i++) {
        u8 *d = g_los_type(*g_los_types_manager,g_world.type[i]);
        los_fan_kind *k = &job->kind[i];
        k->type = g_world.type[i]; k->height = *(const float *)(d+0x48); k->hard = d[0x56] != 0;
        k->costs = g_los_type_blocks(d,g->kind) != 0; k->cost = g_los_forest_cost(d,g->kind,0,g->forest);
    }
}
#endif
