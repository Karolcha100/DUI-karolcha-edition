/* A copy of what sight depends on: the ground's height, the kind of zone everywhere on the map, and the smoke.
 *
 * With it the whole circle around an eye can be worked out without asking the game anything, so on a thread of our own. The
 * map's part does not change during a match. It is read once, in slices on the thread that may ask the game (los_world_step);
 * smoke is a short list and is read anew for every job. Notes: tools/re/los-notes.md, "A copy of the world".
 *
 * Nothing is drawn from it yet. It measures itself: what the copy costs, what a circle costs on the thread, and how often a
 * point differs from the game's own answer. All three go to dui.log. */
#ifndef WGMOD_LOS_WORLD_H
#define WGMOD_LOS_WORLD_H
IMPORT HANDLE WINAPI CreateThread(void *, u32, u32 (WINAPI *)(void *), void *, u32, u32 *);
IMPORT HANDLE WINAPI CreateEventA(void *, BOOL, BOOL, const char *);
IMPORT BOOL WINAPI SetEvent(HANDLE);
IMPORT u32 WINAPI WaitForSingleObject(HANDLE, u32);
#define LOS_WORLD_STEP    1024.0f       /* 13.8 m between heights: as the 512-cell lattice, which agrees with the game */
#define LOS_WORLD_FINE    4             /* zone cells per height step: 3.4 m */
#define LOS_WORLD_MOST    (1u << 21)    /* heights: a map of 20 km; its zones then take 32 MB */
#define LOS_WORLD_US      1000          /* of the game's thread per callback, until the copy is whole */
#define LOS_WORLD_KINDS   128
#define LOS_WORLD_NONE    2e9f          /* no ground there */
#define LOS_WORLD_SMOKES  256
#define LOS_WORLD_ZONES   128           /* stretches per spoke */
#define LOS_WORLD_SPOKES  2048
#define LOS_WORLD_RUNG    272           /* heights per spoke */
#define LOS_WORLD_WATCH   8             /* zone cells asked for again per callback: does the map really stay as it is? */

typedef u32 *(THISCALL *fn_los_zone_at)(void *, u32 *, const float *, u32);     /* slot 4: the type at a point */
static int g_los_world_ok;              /* install_los */
static struct {
    const void *battle, *map; float units;
    int ready, failed;
    float low[2]; u32 w, h, fw, fh;     /* heights, and zone cells: the corner at low */
    float *height; u8 *zone;
    u32 heights, zones, slices, longest, seed, watched, changed;     /* capacity: heights; progress: slices on */
    u32 at, us_heights, us_zones, started, holes;
    u32 kinds, type[LOS_WORLD_KINDS];
} g_world;

typedef struct { float at[2], radius; u32 kind; } los_world_smoke;
typedef struct {
    float eye[3], range, minimum, radius;
    int relief;
    u32 kinds, smokes;
    los_fan_kind kind[LOS_WORLD_KINDS];
    los_world_smoke smoke[LOS_WORLD_SMOKES];
} los_world_job;
typedef struct {
    u32 zones; los_fan_zone zone[LOS_WORLD_ZONES];
    float profile[LOS_WORLD_RUNG+1], horizon[LOS_WORLD_RUNG+1];
} los_world_spoke;
static los_world_job g_world_job;
static los_world_spoke g_world_spoke[LOS_WORLD_SPOKES];
static volatile u32 g_world_busy;       /* 1: the thread has the job, the spokes and the copy */
static int g_world_done;                /* the spokes belong to the job */
static u32 g_world_spokes_us, g_world_points_us, g_world_points, g_world_visible;
static struct { u32 asked, seen, hidden, jobs, spokes_us, points_us, most; } g_world_checked;

static u32 los_world_kind(u32 type)
{
    for (u32 i = 0; i < g_world.kinds; i++) if (g_world.type[i] == type) return i;
    if (g_world.kinds == LOS_WORLD_KINDS) return LOS_WORLD_KINDS;
    g_world.type[g_world.kinds] = type;
    return g_world.kinds++;
}

/* The zone layer the game takes for a mask (0xF6C020), for its bounds. */
static const u8 *los_world_layer(const u8 *map, u32 mask)
{
    const u8 *layers = (const u8 *)*(const u32 *)(map+0x1C);
    u32 n = *(const u32 *)(map+0x20);
    if (!n || n > 64 || !mapped_ptr(layers,n*0x6C)) return 0;
    for (u32 i = 0; i < n; i++) {
        if (!(~*(const u32 *)(layers+i*0x6C) & mask)) return layers+i*0x6C+4;
    }
    return layers+(n-1)*0x6C+4;
}

static u32 los_world_mask(void) { return *(const u32 *)((const u8 *)*g_los_types_manager+2*4+0xC4); }

static void los_world_give_up(const char *why)
{
    sbuf b = SBUF(160);
    sb_s(&b,"dui: LOS world copy: not made ("); sb_s(&b,why); sb_s(&b,")"); sb_log(&b);
    g_world.failed = 1;
}

/* A new match, or another map or scale: the copy starts again. */
static void los_world_begin(const u8 *map, float units)
{
    float *height = g_world.height; u8 *zone = g_world.zone; u32 held = g_world.heights;
    memset(&g_world,0,sizeof g_world);
    g_world.height = height; g_world.zone = zone; g_world.heights = held;
    g_world.battle = g_los_battle; g_world.map = map; g_world.units = units;
    g_world_done = 0;
    const u8 *layer = mapped_ptr(map,0x24) ? los_world_layer(map,los_world_mask()) : 0;
    if (!layer) { los_world_give_up("no zone layer"); return; }
    const float *box = (const float *)layer;
    for (u32 i = 0; i < 4; i++) if (!los_finite(box[i])) { los_world_give_up("bounds"); return; }
    if (!(box[2]-box[0] > LOS_WORLD_STEP && box[3]-box[1] > LOS_WORLD_STEP && box[2]-box[0] < 1e7f && box[3]-box[1] < 1e7f)) { los_world_give_up("bounds"); return; }
    g_world.low[0] = box[0]; g_world.low[1] = box[1];
    g_world.w = (u32)((box[2]-box[0])/LOS_WORLD_STEP)+2; g_world.h = (u32)((box[3]-box[1])/LOS_WORLD_STEP)+2;
    g_world.fw = (g_world.w-1)*LOS_WORLD_FINE; g_world.fh = (g_world.h-1)*LOS_WORLD_FINE;
    u32 need = g_world.w*g_world.h;
    if (need > LOS_WORLD_MOST) { los_world_give_up("the map is too large"); return; }
    if (need > held) {
        /* A larger map than before: the smaller pieces stay reserved, which happens a few times at most. */
        g_world.height = VirtualAlloc(0,need*sizeof(float),0x3000,4);
        g_world.zone = VirtualAlloc(0,need*LOS_WORLD_FINE*LOS_WORLD_FINE,0x3000,4);
        g_world.heights = g_world.height && g_world.zone ? need : 0;
        if (!g_world.heights) { los_world_give_up("no memory"); return; }
    }
    los_world_kind(0); los_world_kind(1);      /* kinds 0 and 1 are the open (los_fan_runs) */
    g_world.started = GetTickCount(); g_world.seed = 1;
}

static u32 los_world_ask(u32 cell)
{
    float at[2] = {g_world.low[0]+((float)(cell%g_world.fw)+.5f)*(LOS_WORLD_STEP/LOS_WORLD_FINE),
                   g_world.low[1]+((float)(cell/g_world.fw)+.5f)*(LOS_WORLD_STEP/LOS_WORLD_FINE)};
    u32 type = 1;
    void *map = *g_los_zone_map;
    ((fn_los_zone_at)(*(void ***)map)[4])(map,&type,at,los_world_mask());
    return type;
}

static void los_world_finished(void)
{
    sbuf b = SBUF(512);
    u32 points = g_world.w*g_world.h, cells = g_world.fw*g_world.fh;
    g_world.ready = 1;
    sb_s(&b,"dui: LOS world copy: map "); sb_f(&b,(float)g_world.w*LOS_WORLD_STEP/g_world.units,0); sb_s(&b," x "); sb_f(&b,(float)g_world.h*LOS_WORLD_STEP/g_world.units,0);
    sb_s(&b," m; heights "); sb_u(&b,points); sb_s(&b," ("); sb_u(&b,g_world.holes); sb_s(&b," without ground) in ms "); sb_u(&b,g_world.us_heights/1000);
    sb_s(&b,"; zone cells "); sb_u(&b,cells); sb_s(&b," in ms "); sb_u(&b,g_world.us_zones/1000);
    sb_s(&b,"; kinds "); sb_u(&b,g_world.kinds); sb_s(&b,", KB "); sb_u(&b,(points*(u32)sizeof(float)+cells)/1024);
    sb_s(&b,"; took s "); sb_f(&b,(float)(GetTickCount()-g_world.started)/1000,1); sb_s(&b," in "); sb_u(&b,g_world.slices);
    sb_s(&b," slices, the longest us "); sb_u(&b,g_world.longest);
    sb_log(&b);
}

/* On the thread that may ask the game, every callback. */
static void los_world_step(void)
{
    if (!g_los_world_ok || !g_los_battle || !*g_los_zone_map || !*g_los_terrain_manager || !*g_los_types_manager) return;
    if (__sync_fetch_and_add(&g_world_busy,0)) return;
    float units = los_units_per_metre();
    if (!(units > 0)) return;
    if (g_world.battle != g_los_battle || g_world.map != *g_los_zone_map || g_world.units != units) los_world_begin(*g_los_zone_map,units);
    if (g_world.failed) return;
    if (g_world.ready) {
        for (u32 i = 0; i < LOS_WORLD_WATCH; i++) {
            g_world.seed = g_world.seed*1664525u+1013904223u;
            u32 cell = (u32)((unsigned long long)g_world.seed*(g_world.fw*g_world.fh) >> 32), kind = los_world_kind(los_world_ask(cell));
            g_world.watched++;
            if (kind != g_world.zone[cell] && kind < LOS_WORLD_KINDS) { g_world.zone[cell] = (u8)kind; g_world.changed++; }
        }
        return;
    }
    long long start, now;
    QueryPerformanceCounter(&start); now = start;
    u32 points = g_world.w*g_world.h, cells = g_world.fw*g_world.fh, spent = 0;
    int heights = g_world.at < points;
    while (spent < LOS_WORLD_US && (heights ? g_world.at < points : g_world.at-points < cells)) {
        for (u32 i = 0; i < 64; i++) {
            if (heights) {
                if (g_world.at == points) break;
                float *z = &g_world.height[g_world.at];
                if (!los_ground_height(g_world.low[0]+(float)(g_world.at%g_world.w)*LOS_WORLD_STEP,g_world.low[1]+(float)(g_world.at/g_world.w)*LOS_WORLD_STEP,z)) {
                    *z = LOS_WORLD_NONE; g_world.holes++;
                }
            } else {
                u32 cell = g_world.at-points;
                if (cell == cells) break;
                u32 kind = los_world_kind(los_world_ask(cell));
                if (kind == LOS_WORLD_KINDS) { los_world_give_up("too many kinds of zone"); return; }
                g_world.zone[cell] = (u8)kind;
            }
            g_world.at++;
        }
        QueryPerformanceCounter(&now);
        spent = los_elapsed_us(start,now);
    }
    if (heights) g_world.us_heights += spent; else g_world.us_zones += spent;
    g_world.slices++;
    if (spent > g_world.longest) g_world.longest = spent;
    if (g_world.at == points+cells) los_world_finished();
}

/* ---- The thread's part: nothing below asks the game anything, until los_world_submit. ---- */

static float los_world_height(float x, float y)
{
    float u = (x-g_world.low[0])/LOS_WORLD_STEP, v = (y-g_world.low[1])/LOS_WORLD_STEP;
    if (!(u >= 0 && v >= 0 && u < (float)(g_world.w-1) && v < (float)(g_world.h-1))) return LOS_WORLD_NONE;
    u32 i = (u32)u, j = (u32)v;
    const float *p = &g_world.height[j*g_world.w+i], *q = p+g_world.w;
    u -= (float)i; v -= (float)j;
    if (p[0] >= LOS_WORLD_NONE || p[1] >= LOS_WORLD_NONE || q[0] >= LOS_WORLD_NONE || q[1] >= LOS_WORLD_NONE) return LOS_WORLD_NONE;
    return (p[0]*(1-u)+p[1]*u)*(1-v)+(q[0]*(1-u)+q[1]*u)*v;
}

static void los_world_direction(u32 spoke, float *x, float *y)
{
    const u32 per = LOS_WORLD_SPOKES/4, side = spoke/per;
    float u = ((float)(spoke%per)+.5f)*(2.0f/(float)per)-1, l = wg_sqrt(1+u*u), a = (side & 1 ? -1 : 1)/l;
    if (side < 2) { *x = a; *y = u/l; } else { *x = u/l; *y = a; }
}
static u32 los_world_spoke_at(float x, float y)
{
    const u32 per = LOS_WORLD_SPOKES/4;
    float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, u;
    u32 side;
    if (ax >= ay) { side = x < 0; u = ax > 0 ? y/ax : 0; } else { side = y < 0 ? 3 : 2; u = x/ay; }
    u32 i = (u32)((u+1)*((float)per*.5f));
    return side*per+(i < per ? i : per-1);
}

static void los_world_spoke_make(const los_world_job *job, u32 index)
{
    los_world_spoke *s = &g_world_spoke[index];
    float dx, dy, highest = -1e30f;
    los_world_direction(index,&dx,&dy);
    for (u32 i = 0; i <= LOS_WORLD_RUNG; i++) {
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
    const float cell = LOS_WORLD_STEP/LOS_WORLD_FINE;
    u32 n = 0, kind = 0, steps = (u32)(job->radius/cell)+1;
    float u = (job->eye[0]-g_world.low[0])/cell+dx*.5f, v = (job->eye[1]-g_world.low[1])/cell+dy*.5f;
    for (u32 i = 0; i < steps; i++, u += dx, v += dy) {
        u32 now = u >= 0 && v >= 0 && u < (float)g_world.fw && v < (float)g_world.fh ? g_world.zone[(u32)v*g_world.fw+(u32)u] : 0;
        if (clouds) { float at = ((float)i+.5f)*cell; for (u32 k = 0; k < clouds; k++) if (at > cloud[k].from && at < cloud[k].to) now = cloud[k].kind; }
        if (now == kind) continue;
        if (i && n < LOS_WORLD_ZONES-1) { s->zone[n].end = (float)i*cell; s->zone[n++].kind = kind; }
        kind = now;
    }
    s->zone[n].end = (float)steps*cell; s->zone[n++].kind = kind;
    s->zones = n;
}

/* As los_fan_classify: 1 seen, 2 hidden, 0 cannot say. (x,y): from the eye; z: of the sight point. */
static u32 los_world_state(const los_world_job *job, float x, float y, float z)
{
    float flat = x*x+y*y, rise = z-job->eye[2], squared = flat+rise*rise, near = job->minimum+LOS_ENDPOINT_TOLERANCE;
    float reach = (job->range > job->minimum ? job->range : job->minimum)+LOS_ENDPOINT_TOLERANCE;
    if (!(squared < 1e14f)) return 0;
    if (squared <= near*near) return 1;
    if (squared > reach*reach) return 2;
    float distance = wg_sqrt(flat);
    if (!(distance > 1) || distance > job->radius*1.001f) return 0;
    const los_world_spoke *s = &g_world_spoke[los_world_spoke_at(x,y)];
    if (job->relief) {
        u32 i = (u32)(distance/LOS_WORLD_STEP);
        if (i > LOS_WORLD_RUNG) i = LOS_WORLD_RUNG;
        if (s->horizon[i]*distance > rise) return 2;
    }
    /* los_fan_ground wants the heights after the eye's from `first` on, `spacing` apart. */
    los_fan_ray ray = {s->zone,s->zones,s->profile,LOS_WORLD_STEP,LOS_WORLD_STEP,job->kind,job->eye[2],job->range,job->minimum,job->relief};
    reach = los_fan_reach(&ray,distance,z)+LOS_ENDPOINT_TOLERANCE;
    return squared <= reach*reach ? 1 : 2;
}

/* A whole circle, as a drawn one would need it: every spoke, then every point of the lattice. */
static void los_world_work(void)
{
    const los_world_job *job = &g_world_job;
    long long start, middle, end;
    QueryPerformanceCounter(&start);
    for (u32 i = 0; i < LOS_WORLD_SPOKES; i++) los_world_spoke_make(job,i);
    QueryPerformanceCounter(&middle);
    u32 points = 0, visible = 0;
    int half = (int)(job->radius/LOS_WORLD_STEP);
    for (int j = -half; j <= half; j++) for (int i = -half; i <= half; i++) {
        float x = (float)i*LOS_WORLD_STEP, y = (float)j*LOS_WORLD_STEP;
        if (x*x+y*y > job->radius*job->radius) continue;
        float z = los_world_height(job->eye[0]+x,job->eye[1]+y);
        if (z >= LOS_WORLD_NONE) continue;
        points++; visible += los_world_state(job,x,y,z+g_los_ground_offset[2]) == 1;
    }
    QueryPerformanceCounter(&end);
    g_world_spokes_us = los_elapsed_us(start,middle); g_world_points_us = los_elapsed_us(middle,end);
    g_world_points = points; g_world_visible = visible;
}

static HANDLE g_world_event;
static u32 WINAPI los_world_main(void *unused)
{
    (void)unused;
    for (;;) {
        WaitForSingleObject(g_world_event,0xFFFFFFFFu);
        WG_GUARD(WF_LOS) { los_world_work(); }
        __sync_lock_release(&g_world_busy);
    }
    return 0;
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

/* The game's thread: the same eye as the fan's that was just begun. */
static void los_world_submit(const los_ground_context *g, float radius)
{
    if (!g_los_world_ok || !g_world.ready || g->garrison.count || !g->obstacles || radius <= 0 || radius > LOS_WORLD_STEP*(LOS_WORLD_RUNG-2)) return;
    if (__sync_fetch_and_add(&g_world_busy,0)) return;
    if (!g_world_event) {
        g_world_event = CreateEventA(0,0,0,0);
        HANDLE thread = g_world_event ? CreateThread(0,0,los_world_main,0,0,0) : 0;
        if (!thread) { los_world_give_up("no thread"); g_los_world_ok = 0; return; }
        CloseHandle(thread);
    }
    los_world_job *job = &g_world_job;
    memcpy(job->eye,g->eye,sizeof job->eye);
    job->range = g->range; job->minimum = *g_los_overlay_minimum_range; job->radius = radius; job->relief = g->relief;
    job->smokes = los_world_smokes(job->smoke);
    job->kinds = g_world.kinds;
    for (u32 i = 0; i < g_world.kinds; i++) {
        u8 *d = g_los_type(*g_los_types_manager,g_world.type[i]);
        los_fan_kind *k = &job->kind[i];
        k->type = g_world.type[i]; k->height = *(const float *)(d+0x48); k->hard = d[0x56] != 0;
        k->costs = g_los_type_blocks(d,g->kind) != 0; k->cost = g_los_forest_cost(d,g->kind,0,g->forest);
    }
    g_world_done = 1;
    g_world_busy = 1; __sync_synchronize();
    SetEvent(g_world_event);
}

/* The game has just answered for this point (los_fan_compare): what does the copy say? */
static void los_world_compare(const los_ground_context *g, const float *point, const float *offset, u32 real)
{
    if (!g_los_world_ok || !g_world_done || __sync_fetch_and_add(&g_world_busy,0)) return;
    const los_world_job *job = &g_world_job;
    for (u32 i = 0; i < 3; i++) if (job->eye[i] != g->eye[i]) return;
    static float timed[3];
    if (memcmp(timed,job->eye,sizeof timed)) {       /* this job's times, once */
        memcpy(timed,job->eye,sizeof timed);
        u32 all = g_world_spokes_us+g_world_points_us;
        g_world_checked.jobs++; g_world_checked.spokes_us += g_world_spokes_us; g_world_checked.points_us += g_world_points_us;
        if (all > g_world_checked.most) g_world_checked.most = all;
    }
    u32 state = los_world_state(job,point[0]+offset[0]-job->eye[0],point[1]+offset[1]-job->eye[1],point[2]+offset[2]);
    if (!state) return;
    g_world_checked.asked++;
    if (state != real) { if (state == 1) g_world_checked.seen++; else g_world_checked.hidden++; }
    if (g_world_checked.asked < 2000) return;
    static u32 said;
    if (said++ < 60) {
        sbuf b = SBUF(400); u32 jobs = g_world_checked.jobs ? g_world_checked.jobs : 1;
        sb_s(&b,"dui: LOS world: of "); sb_u(&b,g_world_checked.asked); sb_s(&b," points checked with the game "); sb_u(&b,g_world_checked.seen);
        sb_s(&b," were wrongly visible, "); sb_u(&b,g_world_checked.hidden); sb_s(&b," wrongly hidden; "); sb_u(&b,g_world_checked.jobs);
        sb_s(&b," circles on the thread, us each: lines "); sb_u(&b,g_world_checked.spokes_us/jobs); sb_s(&b,", points "); sb_u(&b,g_world_checked.points_us/jobs);
        sb_s(&b,", the longest "); sb_u(&b,g_world_checked.most); sb_s(&b,"; last: points "); sb_u(&b,g_world_points); sb_s(&b,", visible "); sb_u(&b,g_world_visible);
        sb_s(&b,", smokes "); sb_u(&b,job->smokes); sb_s(&b,"; zone cells changed "); sb_u(&b,g_world.changed); sb_s(&b," of "); sb_u(&b,g_world.watched);
        sb_log(&b);
    }
    memset(&g_world_checked,0,sizeof g_world_checked);
}
#endif
