/* ------------------------------------------------------------------------------------------------ */
/* Aircraft: where bombs will fall and when, the planned flight path, and enemy planes coming into sight */
/*
 * RE: tools/re/aircraft-notes.md. Runs inside the order display (orders.h), after the artillery markers: the producer on
 * the IA thread from od_update, its quads and captions in the same published frame. Nothing is written to game memory
 * and no game function is called beyond the module lookups and the terrain query the other producers use.
 *
 * Bombs (own and allied planes, [aircraft] bombs): a red X on the ground at the aim point, with the seconds until the
 * first bomb leaves the plane and until it lands. Not a guess at a typical bomb run: air_release_in() solves the
 * condition the game itself tests every tick (0xD89DD0), which drops when the point the bomb would fall on now, moved
 * on by half of the salvo's length, reaches the target. Once bombs are in the air, their impact ticks are read from the
 * projectile queue, like artillery rounds'.
 *
 * Path (own planes, [aircraft] path): white dashes along the arcs and straights the flight planner has laid out ahead
 * of the plane, at the height it will fly them, then straight legs through the rest of its waypoints.
 *
 * Helicopters ([aircraft] helicopters): the same dashes from each own helicopter through the points it flies to, held at
 * its height over the ground below the line, then to where its orders queued with Shift take it.
 *
 * Spotting ([events] enemy_aircraft): an enemy plane the local team comes to see is handed to the event log. Only its
 * visibility to the team is tested; nothing else of an unseen plane is read, and none is ever drawn (every client holds
 * the whole match, so that would leak it).
 *
 * Sim state read:
 *  - a plane: a unit whose movement handler (key +A8) is TMouvementHandlerAirplane (vtable 19BA120). Its +1D0 is the
 *    path being flown, TTargetAirplane (19BE148): +4 loops, +6 current item, items at +14, count +18, 0x44 bytes each
 *    (0xD7BFC0): +4 the point, +28 a target id, whose position 0xD83770 keeps in +2C. +37C is the planner's deque of
 *    nodes (0xCF4EB0): map +380, map size +384, first +388, count +38C; a node is XYZ, the direction flown there at +C,
 *    and at +18 the item it completes, or -1. Between two nodes the plane flies the circle that leaves the first in
 *    its direction and meets the second (0x530720);
 *  - a helicopter: handler TMouvementHandlerHelicopter (19BA3FC), +1BC its TTargetHelico (19BE2B0, ctor 0xD73BB0) or 0:
 *    XYZ points at +20, count +24, flown in order;
 *  - its spatial module (unit +E4): position +30, velocity +3C, both of which the drop test uses;
 *  - a bomb rack: a turret of class TTurretBombardier (19BEAC0) in the weapon manager: +80 the active weapon, +120 the
 *    target. The weapon and stock are as in artillery.h; ammunition +5C is the time between bombs, +A8 the blast
 *    radius, +C0 the drag, +D8 bombs per shot, +EC the projectile type, 4 for every bomb;
 *  - the order: the front group of the stack's queue (od_queue), AirplaneShoot at a point or AirplaneAttack at a unit.
 */

#define AIR_VT_HANDLER   0x019BA120u
#define AIR_VT_PATH      0x019BE148u
#define AIR_VT_RACK      AR_VT_BOMB_RACK
#define AIR_VT_HELICOPTER 0x019BA3FCu
#define AIR_VT_HELICOPTER_PATH 0x019BE2B0u
#define AIR_BOMB_TYPE    4          /* ammunition +EC */
#define AIR_MAX          64         /* own and allied planes followed */
#define AIR_MAX_SPOTTED  128
#define AIR_SCAN_MS      200
#define AIR_RESPOT_MS    30000      /* out of sight this long, a plane is news again */
#define AIR_GRAVITY      3000.0f    /* native units/s2, 0xC53B8000 in the drop test */
#define AIR_FALL_MAX_S   20.0f      /* the drop test's own limit */
#define AIR_TICK_S       0.2f
#define AIR_DROP_RADIUS  10750.0f   /* the drop test's reach to the side (0x19BA9EC) */
#define AIR_MAX_NODES    64
#define AIR_MAX_ITEMS    64
#define AIR_MAX_POINTS   512
#define AIR_ARC_STEP     0.1f       /* radians of turn per sample */
#define AIR_SAME_AIM     1500.0f    /* aim points this close share one X */
/* Display choices in tactical metres. */
#define AIR_PATH_HALF_M  2.0f
#define AIR_PATH_STEP_M  20.0f
#define AIR_PATTERN      1.3333f    /* its dashes are 60 m and 40 of nothing (line_style.h) */
#define AIR_PATH_ALPHA   0xC0u
#define AIR_HEAD_M       26.0f      /* the arrowhead at a path's end */
#define AIR_HEAD_HALF_M  10.0f
#define AIR_HOVER_M      25.0f      /* a helicopter's line is at least this high over the ground */
#define AIR_X_MIN_M      25.0f
#define AIR_X_MAX_M      70.0f
#define AIR_X_LEAST_PX   16.0f      /* an arm's reach on screen, seen from afar */
#define AIR_X_LEAST_HALF_PX 2.2f
#define AIR_X_SAMPLES    9

/* Tells the event log about an enemy plane in sight (events.h). identified: its type may be named. first: it was not
 * in sight before, rather than only now identified. */
static void (*g_air_spotted)(const u8 *unit, int identified, int first);

typedef struct {
    u32 id, team, mine;
    u32 seen;                          /* the last scan that found it */
    u32 falling;                       /* its bombs in the air */
    int first_impact, last_impact;     /* their ticks */
    u32 aimed;                         /* aim is that of a run whose bombs may still be falling */
    float aim[3], splash;
    u32 he, ap, bombs;
    u32 told, dropped;                 /* the first exact forecast of this run, to log against what happens */
    float told_at, told_drop, told_hit;
} air_plane;
static air_plane g_air_plane[AIR_MAX];
static u32 g_air_planes;
static int g_air_ok;   /* the game's code is the one the layouts come from (install_orders) */
static struct { u32 id, tick, state; } g_air_seen[AIR_MAX_SPOTTED];
static u32 g_air_helicopter[AIR_MAX], g_air_helicopters;   /* own ones, from the last scan */
static u32 g_air_seen_count, g_air_last_scan;
static const void *g_air_world;

enum { AIR_DIAG_SCAN, AIR_DIAG_PLANE, AIR_DIAG_PATH, AIR_DIAG_DRAWN, AIR_DIAG_FULL,
       AIR_DIAG_SPOTTED, AIR_DIAG_TURRET, AIR_DIAG_HELICOPTER, AIR_DIAG_HELICOPTER_QUEUE };
static volatile u32 g_air_diagnostics;
static int air_once(u32 stage) { return first_time(&g_air_diagnostics,stage); }
static u32 g_air_logged_drops, g_air_logged_runs;   /* the first few bomb runs are logged with what they were worked out from */

/* ---- maths ---- */

static float air_atan2(float y, float x)
{
    float out;
    __asm__("fpatan" : "=t"(out) : "0"(x), "u"(y) : "st(1)");
    return out;
}
static void air_sincos(float a, float *s, float *c) { __asm__("fsincos" : "=t"(*c), "=u"(*s) : "0"(a)); }

/* e^-x for x >= 0. */
static float air_decay(float x)
{
    float y = x/256, e = 1-y*(1-y/2*(1-y/3));
    for (u32 i = 0; i < 8; i++) e *= e;
    return e;
}

/* How long a bomb let go at horizontal speed vh and vertical speed vz falls before it is dz higher (so dz < 0) and how
 * far it gets, as 0xF271B0: linear drag, gravity AIR_GRAVITY. 0 when it does not get there within the game's limit. */
static float air_fall(float drag, float vh, float vz, float dz, float *range)
{
    if (!(drag > 1e-4f && drag < 10) || !los_finite(vh) || !los_finite(vz) || !los_finite(dz)) return 0;
    float terminal = AIR_GRAVITY/drag, lo = 0, hi = AIR_FALL_MAX_S;
    for (u32 i = 0; i < 24; i++) {
        float t = (lo+hi)/2, z = (vz+terminal)*(1-air_decay(drag*t))/drag-terminal*t;
        if (z > dz) lo = t; else hi = t;
    }
    if (hi >= AIR_FALL_MAX_S || lo <= 0) return 0;
    *range = vh*(1-air_decay(drag*hi))/drag;
    return hi;
}

/* Half of what a salvo takes, from its first bomb to its last, as the drop test counts it: whole ticks. */
static float air_half_salvo(u32 shots, float interval)
{
    if (shots < 2 || !(interval > 0 && interval < 60)) return 0;
    return (float)(int)((float)(shots-1)*interval/AIR_TICK_S)*AIR_TICK_S*.5f;
}

/* Seconds until the first bomb leaves a plane that still flies `along` to pass over the target. */
static float air_release_in(float along, float range, float speed, float half)
{
    float t = (along-range)/speed-half;
    return t > 0 ? t : 0;
}

/* ---- sim reads (IA thread) ---- */

static const u8 *air_handler(u32 id)
{
    const u8 *h = sim_module(0,0xA8,id,AIR_VT_HANDLER);
    return mapped_ptr(h,0x390) ? h : 0;
}

typedef struct { float at[3], v[3], speed; } air_motion;
static int air_motion_of(u32 id, air_motion *m)
{
    const u8 *unit = od_object(id);
    if (!mapped_ptr(unit,0xE8) || !od_unit_position(unit,id,m->at)) return 0;
    const u8 *spatial = (const u8 *)(*(const u32 *)(unit+0xE4) & ~3u);
    if (!mapped_ptr(spatial,0x48)) return 0;
    memcpy(m->v,spatial+0x3C,12);
    for (u32 i = 0; i < 3; i++) if (!los_finite(m->v[i])) return 0;
    m->speed = od_length(m->v[0],m->v[1]);
    return m->speed > 1;
}

/* The bomb rack that will drop next: switched on and with bombs left. */
typedef struct { const u8 *T, *ammo; u32 bombs, shots, target; float interval; } air_rack;
static int air_rack_of(u32 id, air_rack *out)
{
    const u8 *m = module_of(0,AR_KEY_WEAPON_MANAGER,id);
    if (!mapped_ptr(m,0x28) || *(const u32 *)m != AR_VT_WEAPON_MANAGER) return 0;
    const u32 *turrets = (const u32 *)*(const u32 *)(m+0x20);
    u32 count = *(const u32 *)(m+0x24);
    if (count > 16 || (count && !mapped_ptr(turrets,count*4))) return 0;
    for (u32 t = 0; t < count; t++) {
        const u8 *T = (const u8 *)turrets[t];
        if (!mapped_ptr(T,0x124) || *(const u32 *)T != AIR_VT_RACK) continue;
        /* +80 is only set once the target is in reach: before that, the rack's own (first) weapon. */
        const u8 *W = (const u8 *)*(const u32 *)(T+0x80);
        if (!mapped_ptr(W,0x70)) W = *(const u32 *)(T+0x24) ? (const u8 *)*(const u32 *)(T+0x20) : 0;
        if (!mapped_ptr(W,0x70) || *(const u32 *)W) continue;
        const u8 *mounted = (const u8 *)*(const u32 *)(W+0x14), *S = (const u8 *)*(const u32 *)(W+0x6C);
        if (!mapped_ptr(mounted,0x10) || !mapped_ptr(S,0x18)) continue;
        const u8 *ammo = (const u8 *)*(const u32 *)(mounted+0xC);
        if (!mapped_ptr(ammo,0xF0) || *(const u32 *)(ammo+0xEC) != AIR_BOMB_TYPE) continue;
        /* +0 in reserve, +8 loaded, +10 units a bomb, +14 bombs a salvo. */
        int reserve = *(const int *)S, left = *(const int *)(S+8), per = *(const int *)(S+0x10), salvo = *(const int *)(S+0x14);
        if (per <= 0 || left < 0 || reserve < 0 || salvo < 0 || salvo > 1000) continue;
        int bombs = left > 0 ? left/per : reserve/per < salvo ? reserve/per : salvo;
        if (bombs <= 0 || bombs > 1000) continue;
        u32 k = *(const u32 *)(ammo+0xD8);
        if (k < 1 || k > 100) k = 1;
        out->T = T; out->ammo = ammo; out->bombs = (u32)bombs; out->shots = (u32)bombs/k;
        out->target = *(const u32 *)(T+0x120);
        out->interval = *(const float *)(ammo+0x5C);
        return 1;
    }
    return 0;
}

/* The target of the plane's first attack order, or ~0; queued: another order comes first. A bombing sortie starts as a
 * take-off with the attack queued behind it (2026-12-30 log), and it is in front only for the last seconds. */
static u32 air_order_target(u32 id, int *queued)
{
    *queued = 0;
    const u8 *queue = od_queue(id);
    if (!mapped_ptr(queue,0x24)) return 0xFFFFFFFFu;
    const u32 *group = (const u32 *)*(const u32 *)(queue+0x1C);
    u32 count = *(const u32 *)(queue+0x20);
    if (!count || count > 256 || !mapped_ptr(group,count*4)) return 0xFFFFFFFFu;
    for (u32 i = 0; i < count && i <= OD_MAX_QUEUED; i++) {
        const u8 *g = sim_module(1,0x88,group[i],OD_VT_GROUP);
        if (!mapped_ptr(g,0x94)) continue;
        const u8 *params = (const u8 *)*(const u32 *)(g+0x90);
        if (!mapped_ptr(params,4)) continue;
        /* By class, not by token: an AirplaneAttack group's token reads None (order-display-notes.md). */
        u32 vt = *(const u32 *)params;
        if (vt != OD_VT_TARGET && vt != OD_VT_ATTACK && vt != OD_VT_SHOOT) continue;
        od_params p;
        od_read_params(params,&p);
        if (p.target == 0xFFFFFFFFu) continue;
        *queued = i > 0;
        return p.target;
    }
    return 0xFFFFFFFFu;
}

/* ---- the planned path ---- */

typedef struct { u32 n, loops; float p[AIR_MAX_POINTS][3]; } air_path;

static void air_path_add(air_path *path, float x, float y, float z)
{
    if (path->n == AIR_MAX_POINTS || !los_finite(x) || !los_finite(y) || !los_finite(z)) return;
    float *p = path->p[path->n++];
    p[0] = x; p[1] = y; p[2] = z;
}

/* From the path's last point, left in direction (dx,dy), to `to`: along the circle through both. */
static void air_path_arc(air_path *path, float dx, float dy, const float *to)
{
    const float *last = path->p[path->n-1];
    float from[3] = {last[0],last[1],last[2]};
    float cx = to[0]-from[0], cy = to[1]-from[1], chord = od_length(cx,cy);
    if (chord > 1) {
        float s = dx*cy-dy*cx, c = dx*cx+dy*cy, turn = air_atan2(s,c);   /* the chord lies half of the arc's turn off */
        float size = turn < 0 ? -turn : turn;
        if (size > .01f && size < 3.0f) {
            float sine, cosine;
            air_sincos(turn,&sine,&cosine);
            u32 steps = (u32)(size*2/AIR_ARC_STEP)+1;
            for (u32 i = 1; i < steps; i++) {
                float t = (float)i/(float)steps, sn, cs;
                air_sincos(turn*t,&sn,&cs);
                float reach = chord*sn/sine;
                air_path_add(path,from[0]+(dx*cs-dy*sn)*reach,from[1]+(dx*sn+dy*cs)*reach,from[2]+(to[2]-from[2])*t);
            }
        }
    }
    air_path_add(path,to[0],to[1],to[2]);
}

/* Where the path item goes: its target while the team may know where that is, else its point. */
static int air_item_point(const u8 *item, u32 team, float altitude, float out[3])
{
    u32 target = *(const u32 *)(item+0x28), unit;
    if (target != 0xFFFFFFFFu) {
        if (!od_aim_point(target,team,out,&unit)) return 0;
        out[2] = altitude;
        return 1;
    }
    memcpy(out,item+4,12);
    if (!los_finite(out[0]) || !los_finite(out[1]) || !los_finite(out[2])) return 0;
    if (out[0] == 0 && out[1] == 0 && out[2] == 0) return 0;
    if (!(out[2] > altitude*.25f)) out[2] = altitude;   /* a ground point, not a height to fly */
    return 1;
}

/* The node the plane flies to: the end of whichever of the first stretches passes nearest to it. Which node lies ahead
 * of its nose would not tell: on a wide turn the end of the arc can lie behind. */
static u32 air_next_node(float (*node)[5], u32 n, const float *at)
{
    static air_path stretch;
    float best = 1e30f;
    u32 next = 1;
    for (u32 i = 0; i+1 < n && i < 3; i++) {
        stretch.n = 0;
        air_path_add(&stretch,node[i][0],node[i][1],node[i][2]);
        air_path_arc(&stretch,node[i][3],node[i][4],node[i+1]);
        for (u32 k = 0; k+1 < stretch.n; k++) {
            const float *a = stretch.p[k], *b = stretch.p[k+1];
            float dx = b[0]-a[0], dy = b[1]-a[1], squared = dx*dx+dy*dy;
            if (!(squared > 0)) continue;
            float t = ((at[0]-a[0])*dx+(at[1]-a[1])*dy)/squared;
            if (t > 1 && k+2 == stretch.n && i+2 < n) continue;   /* past its end: on the next one */
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float ex = a[0]+dx*t-at[0], ey = a[1]+dy*t-at[1], off = ex*ex+ey*ey;
            if (off < best) { best = off; next = i+1; }
        }
    }
    return next;
}

/* The path ahead of the plane, from where it is now. */
static void air_path_read(const u8 *h, const air_motion *m, u32 team, air_path *path)
{
    path->n = path->loops = 0;
    air_path_add(path,m->at[0],m->at[1],m->at[2]);
    const u8 *flown = (const u8 *)*(const u32 *)(h+0x1D0);
    if (!mapped_ptr(flown,0x1C) || *(const u32 *)flown != AIR_VT_PATH) return;
    u32 items = *(const u32 *)(flown+0x18), at = *(const unsigned short *)(flown+6);
    const u8 *item = (const u8 *)*(const u32 *)(flown+0x14);
    if (!items || items > AIR_MAX_ITEMS || !mapped_ptr(item,items*0x44)) return;
    at %= items;

    static float node[AIR_MAX_NODES][5];
    static int done[AIR_MAX_NODES];
    const u32 *map = (const u32 *)*(const u32 *)(h+0x380);
    u32 size = *(const u32 *)(h+0x384), first = *(const u32 *)(h+0x388), count = *(const u32 *)(h+0x38C), n = 0;
    if (!size || (size & (size-1)) || size > 4096 || count > size || !mapped_ptr(map,size*4)) count = 0;
    if (count > AIR_MAX_NODES) count = AIR_MAX_NODES;
    for (u32 i = 0; i < count; i++) {
        u8 copy[0x28];
        if (!probe_copy(copy,(const void *)map[(first+i) & (size-1)],sizeof copy)) break;
        memcpy(node[n],copy,20);
        done[n] = *(const int *)(copy+0x18);
        int ok = 1;
        for (u32 k = 0; k < 5; k++) ok &= los_finite(node[n][k]);
        if (!ok) break;
        n++;
    }
    u32 next = at;
    int looping = *(const unsigned short *)(flown+4) != 0;
    path->loops = (u32)looping;
    if (n >= 2) {
        u32 k = air_next_node(node,n,m->at);
        /* It is on that arc, so the arc's rest starts here in the direction flown now. */
        air_path_arc(path,m->v[0]/m->speed,m->v[1]/m->speed,node[k]);
        for (u32 i = k; i+1 < n; i++) air_path_arc(path,node[i][3],node[i][4],node[i+1]);
        for (u32 i = k; i < n; i++) if (done[i] >= 0 && (u32)done[i] < items) next = (u32)done[i]+1;
        if (next >= items && looping) return;   /* a patrol: once round is on screen already */
    }
    for (u32 i = next; i < items; i++) {
        float to[3];
        if (!air_item_point(item+i*0x44,team,m->at[2],to)) break;
        const float *last = path->p[path->n-1];
        if (od_length(to[0]-last[0],to[1]-last[1]) > 1) air_path_add(path,to[0],to[1],to[2]);
    }
}

/* How far along the path the plane first passes the aim point, or -1 when it does not come near enough to drop. With no
 * path to go by, the straight line it flies. */
static float air_along(const air_path *path, const air_motion *m, const float *aim)
{
    float travelled = 0, best = AIR_DROP_RADIUS*AIR_DROP_RADIUS, along = -1;
    for (u32 i = 0; i+1 < path->n; i++) {
        const float *a = path->p[i], *b = path->p[i+1];
        float dx = b[0]-a[0], dy = b[1]-a[1], squared = dx*dx+dy*dy, length = wg_sqrt(squared);
        if (!(squared > 0)) continue;
        float t = ((aim[0]-a[0])*dx+(aim[1]-a[1])*dy)/squared;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        float ex = a[0]+dx*t-aim[0], ey = a[1]+dy*t-aim[1], off = ex*ex+ey*ey;
        if (off < best) { best = off; along = travelled+length*t; }
        else if (along >= 0 && off > AIR_DROP_RADIUS*AIR_DROP_RADIUS) return along;   /* the first pass, not a later one */
        travelled += length;
    }
    if (along > 0) return along;
    float dx = aim[0]-m->at[0], dy = aim[1]-m->at[1], ux = m->v[0]/m->speed, uy = m->v[1]/m->speed;
    float ahead = dx*ux+dy*uy, side = dx*uy-dy*ux;
    return ahead > 0 && side < AIR_DROP_RADIUS && side > -AIR_DROP_RADIUS ? ahead : -1;
}

/* ---- finding planes ---- */

static void air_spot(const u8 *unit, u32 id, u32 state, u32 ms)
{
    u32 i = 0;
    while (i < g_air_seen_count && g_air_seen[i].id != id) i++;
    int first = i == g_air_seen_count || ms-g_air_seen[i].tick > AIR_RESPOT_MS;
    if (i == g_air_seen_count) {
        if (g_air_seen_count < AIR_MAX_SPOTTED) g_air_seen_count++;
        else {   /* the one out of sight the longest */
            i = 0;
            for (u32 k = 1; k < AIR_MAX_SPOTTED; k++) if (ms-g_air_seen[k].tick > ms-g_air_seen[i].tick) i = k;
        }
        g_air_seen[i].id = id; g_air_seen[i].state = 0;
    }
    if (first) g_air_seen[i].state = 0;
    int named = state == 2 && g_air_seen[i].state != 2;
    g_air_seen[i].tick = ms;
    if (first || named) {
        g_air_seen[i].state = state;
        if (air_once(AIR_DIAG_SPOTTED)) log_s("dui: aircraft: an enemy plane came into sight\n");
        if (g_air_spotted) g_air_spotted(unit,state == 2,first);
    }
}

static air_plane *air_follow(u32 id)
{
    for (u32 i = 0; i < g_air_planes; i++) if (g_air_plane[i].id == id) return &g_air_plane[i];
    if (g_air_planes == AIR_MAX) {
        if (air_once(AIR_DIAG_FULL)) log_s("dui: aircraft: too many planes; some not shown\n");
        return 0;
    }
    air_plane *p = &g_air_plane[g_air_planes++];
    memset(p,0,sizeof *p);
    p->id = id;
    if (air_once(AIR_DIAG_PLANE)) log_s("dui: aircraft: a plane of the local side found\n");
    return p;
}

/* Every unit with a stack, as ar_scan finds them: own and allied planes are followed, enemy ones in sight reported. */
static void air_scan(const u8 *player, u32 team, u32 ms)
{
    module_span spans[2];
    g_air_helicopters = 0;
    if (!module_spans(module_collection(0,AR_KEY_COMPANY_UNIT),spans)) return;
    for (u32 s = 0; s < 2; s++) {
        if (spans[s].n > 65536 || !mapped_ptr((const void *)spans[s].p,spans[s].n*4)) continue;
        const u32 *list = (const u32 *)spans[s].p;
        for (u32 i = 0; i < spans[s].n; i++) {
            const u8 *cm = (const u8 *)list[i];
            if (!mapped_ptr(cm,0x14) || *(const u32 *)cm != AR_VT_COMPANY_UNIT) continue;
            u32 id = *(const u32 *)(cm+8);
            if (!air_handler(id)) {
                if (g_air_helicopters < AIR_MAX && sim_module(0,0xA8,id,AIR_VT_HELICOPTER) && od_owner(id) == player)
                    g_air_helicopter[g_air_helicopters++] = id;
                continue;
            }
            const u8 *owner = od_owner(id), *unit = od_object(id);
            if (!mapped_ptr(owner,0x60) || !mapped_ptr(unit,0x144)) continue;
            u32 owner_team = *(const u32 *)(owner+0x5C);
            if (owner == player || ar_allied(team,owner_team)) {
                air_plane *p = air_follow(id);
                if (p) { p->seen = ms; p->team = owner_team; p->mine = owner == player; }
            } else if (g_air_alert && team < 25 && ar_relation(team,owner_team) == 2) {
                const u8 *visibility = (const u8 *)(*(const u32 *)(unit+0x140) & ~3u);
                if (!mapped_ptr(visibility,0x28+25*16)) continue;
                u32 state = visibility[0x28+team*16];
                if (state == 1 || state == 2) air_spot(unit,id,state,ms);
            }
        }
    }
}

/* The queue's bombs, per plane that dropped them. */
static void air_read_falling(int ticks)
{
    for (u32 i = 0; i < g_air_planes; i++) g_air_plane[i].falling = 0;
    const u8 *pm = *AR_PROJECTILES;
    if (!mapped_ptr(pm,0x34)) return;
    const u8 *data = (const u8 *)*(const u32 *)(pm+0x2C);
    u32 count = *(const u32 *)(pm+0x30);
    if (count > AR_MAX_RECORDS || (count && !mapped_ptr(data,count*0x68))) return;
    for (u32 i = 0; i < count; i++) {
        const u8 *r = data+i*0x68;
        u32 shooter = *(const u32 *)(r+8);
        int impact = *(const int *)(r+0x4C);
        if (impact < ticks) continue;
        air_plane *p = 0;
        for (u32 k = 0; k < g_air_planes && !p; k++) if (g_air_plane[k].id == shooter) p = &g_air_plane[k];
        if (!p) continue;
        const u8 *ammo = (const u8 *)*(const u32 *)r;
        if (!mapped_ptr(ammo,0xF0) || *(const u32 *)(ammo+0xEC) != AIR_BOMB_TYPE) continue;
        if (!p->falling++) p->first_impact = p->last_impact = impact;
        if (impact < p->first_impact) p->first_impact = impact;
        if (impact > p->last_impact) p->last_impact = impact;
    }
}

/* ---- the bomb marker ---- */

typedef struct {
    float aim[3], splash;
    float drop, hit;       /* seconds; -1 not known */
    u32 rough;             /* only by the distance: the plane is not on its way there yet */
    u32 dropping;          /* bombs are in the air: hit counts down to the first of them */
    u32 mine, team, bombs, he, ap;
} air_marker;

/* What plane p is about to bomb, or has just bombed; 0 for nothing. m: 0 when it is not in the air (yet, or any more). */
static int air_bombing(air_plane *p, const air_motion *m, const air_path *path, u32 team, float now, air_marker *out)
{
    air_rack rack;
    float aim[3];
    u32 unit_target, target = 0xFFFFFFFFu;
    int armed = air_rack_of(p->id,&rack), run = 0, queued = 0;
    memset(out,0,sizeof *out);
    out->drop = out->hit = -1;
    if (armed) {
        if (air_once(AIR_DIAG_TURRET)) log_s("dui: aircraft: bomb racks read\n");
        target = air_order_target(p->id,&queued);
        run = target != 0xFFFFFFFFu && !air_handler(target) && od_aim_point(target,team,aim,&unit_target);
        float range, fall = 0, along = -1;
        const float *drag = (const float *)(rack.ammo+0xC0);
        /* Without an order of its own the rack may still have picked a target: shown once it is about to drop. */
        int picked = !run && rack.target != 0xFFFFFFFFu && !air_handler(rack.target) &&
            od_aim_point(rack.target,team,aim,&unit_target);
        if (m && (run || picked)) {
            along = air_along(path,m,aim);
            if (queued && run) { along = od_length(aim[0]-m->at[0],aim[1]-m->at[1]); out->rough = 1; }
            /* Far off, the plane may still be climbing or turning: it bombs from level flight. */
            float vz = along > m->speed*6 ? 0 : m->v[2];
            fall = air_fall(*drag,m->speed,vz,aim[2]-m->at[2],&range);
        }
        /* By distance alone, a plane already too close has to come round first: no telling when. */
        if (out->rough && fall > 0 && along < range+m->speed) along = -1;
        if (fall > 0 && along >= 0) {
            out->drop = air_release_in(along,range,m->speed,air_half_salvo(rack.shots,rack.interval));
            out->hit = out->drop+fall;
            run |= picked && out->drop < 3;
        }
        if (run) {
            int known = p->aimed && od_length(p->aim[0]-aim[0],p->aim[1]-aim[1]) < AIR_SAME_AIM;
            memcpy(p->aim,aim,sizeof aim);
            p->aimed = 1;
            float splash = *(const float *)(rack.ammo+0xA8), he = *(const float *)(rack.ammo+0xAC);
            p->splash = los_finite(splash) && splash > 0 ? splash : 0;
            p->he = los_finite(he) && he > 0 && he < 100000 ? (u32)(he+.5f) : 0;
            p->ap = p->he <= 1 ? ar_card_ap(*(const u32 *)(rack.ammo+0xE8)) : 0;
            p->bombs = rack.bombs;
            if (!known) p->told = 0;
            if (out->drop >= 0 && !queued && !p->told) {
                p->told = 1; p->told_at = now; p->told_drop = out->drop; p->told_hit = out->hit;
            }
            if (!known && g_air_logged_runs < 24) {
                g_air_logged_runs++;
                sbuf b = SBUF(320);
                sb_s(&b,"dui: aircraft: bomb run, "); sb_s(&b,p->mine ? "own" : "ally"); sb_s(&b," plane "); sb_x(&b,p->id);
                sb_s(&b,", target "); sb_x(&b,target); sb_s(&b,unit_target ? " (a unit), " : " (ground), ");
                sb_u(&b,rack.bombs); sb_s(&b," bombs in "); sb_u(&b,rack.shots); sb_s(&b," drops "); sb_f(&b,rack.interval,2);
                sb_s(&b," s apart, drag "); sb_f(&b,*drag,3);
                if (m) {
                    sb_s(&b,", speed "); sb_f(&b,m->speed,1);
                    sb_s(&b,", height over target "); sb_f(&b,m->at[2]-aim[2],1);
                } else sb_s(&b,", not in the air");
                if (queued) sb_s(&b,", attack still queued");
                sb_s(&b,", path points "); sb_u(&b,path->n); sb_s(&b,", drop in "); sb_f(&b,out->drop,2);
                sb_s(&b," s, impact in "); sb_f(&b,out->hit,2); sb_s(&b," s");
                sb_log(&b);
            }
        }
    }
    if (p->falling && p->aimed) {
        out->dropping = 1;
        out->hit = ((float)p->first_impact-now)*AIR_TICK_S;
        if (out->hit < 0) out->hit = 0;
        if (!p->dropped && g_air_logged_drops < 24) {
            g_air_logged_drops++;
            sbuf b = SBUF(280);
            sb_s(&b,"dui: aircraft: bombs away, plane "); sb_x(&b,p->id); sb_s(&b,", first lands in "); sb_f(&b,out->hit,2);
            sb_s(&b," s, last in "); sb_f(&b,((float)p->last_impact-now)*AIR_TICK_S,2); sb_s(&b," s");
            if (p->told) {
                float since = (now-p->told_at)*AIR_TICK_S;
                sb_s(&b,"; foretold drop in "); sb_f(&b,p->told_drop,2); sb_s(&b," s, took "); sb_f(&b,since,2);
                sb_s(&b," s; foretold impact in "); sb_f(&b,p->told_hit,2); sb_s(&b," s, takes "); sb_f(&b,since+out->hit,2); sb_s(&b," s");
            }
            sb_log(&b);
        }
        p->dropped = 1;
    } else p->dropped = 0;
    if (out->dropping) {} else if (!run) { p->aimed = 0; return 0; }
    memcpy(out->aim,p->aim,sizeof out->aim);
    out->splash = p->splash; out->mine = p->mine; out->team = p->team;
    out->bombs = p->bombs; out->he = p->ap ? 0 : p->he; out->ap = p->ap;
    return 1;
}

/* Planes bombing one spot share its X: the earliest times, all the bombs. */
static int air_merge(air_marker *list, u32 n, const air_marker *m)
{
    for (u32 i = 0; i < n; i++) {
        air_marker *o = &list[i];
        if (od_length(o->aim[0]-m->aim[0],o->aim[1]-m->aim[1]) > AIR_SAME_AIM || o->team != m->team) continue;
        if (m->drop >= 0 && (o->drop < 0 || m->drop < o->drop)) { o->drop = m->drop; o->rough = m->rough; }
        if (m->hit >= 0 && (o->hit < 0 || m->hit < o->hit)) o->hit = m->hit;
        o->dropping |= m->dropping; o->bombs += m->bombs;
        if (m->splash > o->splash) o->splash = m->splash;
        return 1;
    }
    return 0;
}

/* One arm of the X, draped over the ground: from the centre `reach` both ways along (dx,dy). */
static void air_emit_arm(od_frame *f, const float *aim, float dx, float dy, float reach, float half, u32 colour, float lift)
{
    if (!od_room(f,AIR_X_SAMPLES)) return;
    od_strip *s = &f->strip[f->h.strips++]; s->kind = OD_AS_IS;
    s->start = f->h.next; s->pairs = AIR_X_SAMPLES; s->colour = colour;
    for (u32 i = 0; i < AIR_X_SAMPLES; i++) {
        float t = reach*((float)i/(AIR_X_SAMPLES-1)*2-1), x = aim[0]+dx*t, y = aim[1]+dy*t;
        int known;
        float z = ar_ground(x,y,aim[2],&known)+lift;
        od_point(&f->p[f->h.next++],x-dy*half,y+dx*half,z,known);
        od_point(&f->p[f->h.next++],x+dy*half,y-dx*half,z,known);
    }
}

static void air_seconds(sbuf *t, const char *label, float s)
{
    sb_s(t,label);
    if (s < 0) { sb_s(t,"--"); return; }
    u32 whole = (u32)s;
    sb_u(t,(float)whole < s ? whole+1 : whole); sb_s(t,"s");
}

static void air_emit_marker(od_frame *f, const air_marker *m)
{
    float u = g_od_units, axes[4], reach = m->splash;
    view_axes(axes);
    if (!(reach > u*AIR_X_MIN_M)) reach = u*AIR_X_MIN_M;
    if (reach > u*AIR_X_MAX_M) reach = u*AIR_X_MAX_M;
    float pixel = view_pixel(&g_od_lens,m->aim[0],m->aim[1],m->aim[2]), size = reach;    /* size: on the ground, for the captions */
    reach = ar_at_least_by(reach,pixel*AIR_X_LEAST_PX,1.04f);
    float half = ar_at_least_by(reach*.11f,pixel*AIR_X_LEAST_HALF_PX,1.04f), edge = ar_at_least_by(reach*.035f,pixel,1.04f), diagonal = .70710678f;
    /* Upright on screen at any map rotation. od_render draws strips last first: the red goes in before its edge. */
    for (u32 layer = 0; layer < 2; layer++) for (u32 arm = 0; arm < 2; arm++) {
        float across = arm ? -diagonal : diagonal;
        air_emit_arm(f,m->aim,axes[0]*across+axes[2]*diagonal,axes[1]*across+axes[3]*diagonal,layer ? reach+edge : reach,
                     layer ? half+edge : half,layer ? GP_ARGB(GP_BLOCK_6) : co_argb(0xE6,CO_BOMBS),
                     layer ? AR_LIFT : AR_LIFT*2);
    }
    ar_ring_geo g;
    memset(&g,0,sizeof g);
    g.x = m->aim[0]; g.y = m->aim[1]; g.z = m->aim[2];
    float px = AR_TEXT_SCALE*size*.2f/LOS_OVERLAY_LABEL_HEIGHT;
    if (px < u*.8f*AR_TEXT_SCALE) px = u*.8f*AR_TEXT_SCALE;
    if (px > u*4*AR_TEXT_SCALE) px = u*4*AR_TEXT_SCALE;
    ar_caption c_text;
    ar_caption_size(&g,axes,&px,g_bomb_text_size,g_bomb_text_scaling,&c_text);
    c_text.edge = reach*diagonal+half;
    float line = LOS_OVERLAY_LABEL_HEIGHT*px*g.tall, from = c_text.edge+line*.3f;
    u32 rgb[3] = {GP_LINE_1 >> 8, GP_TEXT_8 >> 8, g_co[CO_BOMBS]}, plate = AR_PLATE, lines = 0;
    char text[24];
    u8 colour[24];
    sbuf t = {text,0,sizeof text};
    for (u32 row = 0; row < 3; row++) {
        sb_clear(&t);
        u32 split = 5;
        if (row == 0) { if (m->dropping) continue; air_seconds(&t,m->rough && m->drop >= 0 ? "DROP ~" : "DROP ",m->drop); }
        else if (row == 1) { split = 4; if (m->dropping && m->hit <= 0) sb_s(&t,"HIT NOW"); else air_seconds(&t,m->rough && !m->dropping && m->hit >= 0 ? "HIT ~" : "HIT ",m->hit); }
        else {
            if (!m->bombs || !(m->he || m->ap)) continue;
            sb_u(&t,m->bombs); sb_s(&t,"x "); split = 0;
            sb_u(&t,m->ap ? m->ap : m->he); sb_s(&t,m->ap ? " AP" : " HE");
        }
        for (u32 i = 0; i < t.n; i++) colour[i] = row == 2 ? 1 : i < split ? 1 : 0;
        ar_text(f,&g,from+line*(.5f+(float)lines++),px,axes,text,colour,rgb,plate);
    }
    if (m->mine) return;
    char name[AR_MAX_TAG+1];
    u32 dark[3] = {GP_BLOCK_6 >> 8, GP_BLOCK_6 >> 8, GP_BLOCK_6 >> 8};
    ar_team_name_get(m->team,name);
    sb_clear(&t); sb_s(&t,name[0] ? name : "ALLY");
    for (u32 i = 0; i < t.n; i++) colour[i] = 0;
    ar_text(f,&g,-from-line*.5f,px,axes,text,colour,dark,GP_ARGB(GP_PLAYER_ALLY_LIGHT));
}

/* ---- the path's dashes ---- */

/* The ground under a helicopter's line. From the copy of the map when there is one, which costs no question to the game: questions are
 * limited for each refresh, orders on the ground ask first, and with a dozen helicopters and a moving camera most of each line went
 * without an answer and was left out, other parts of it every time (recording of 2027-01-02). */
static float air_ground(float x, float y, float fallback, int *known)
{
    if (g_world.ready && g_world.battle == g_los_battle) {
        float z = los_world_height(x,y);
        if (z < LOS_WORLD_NONE) { *known = 1; return z; }
    }
    return ar_ground(x,y,fallback,known);
}
/* The height of a path at (x,y): z, or with over >= 0 that far above the ground there (z where there is none). *last: the ground at the
 * point before, which stands in for one not answered yet; LOS_WORLD_NONE while there is none. */
static float air_path_height(float x, float y, float z, float over, float *last, int *known)
{
    *known = 1;
    if (over < 0) return z;
    float ground = air_ground(x,y,z-over,known);
    if (*known) *last = ground; else if (*last < LOS_WORLD_NONE) { ground = *last; *known = 1; }
    return ground+over;
}

/* A ribbon, dashed unless chosen otherwise, at the path's own height, or `over` the ground, with an arrowhead where it ends (not for a patrol,
 * which does not). Samples and dashes are counted from the far end, so they stay where they are while the aircraft flies
 * along them. */
static void air_emit_path(od_frame *f, const air_path *path, float over, u32 alpha, u32 color)
{
    float last = LOS_WORLD_NONE, total = 0, step = g_od_units*AIR_PATH_STEP_M, half = g_od_units*AIR_PATH_HALF_M;
    for (u32 i = 0; i+1 < path->n; i++) total += od_length(path->p[i+1][0]-path->p[i][0],path->p[i+1][1]-path->p[i][1]);
    const float *end = path->p[path->n-1];
    u32 look = color == CO_PLANE ? LN_PLANE : LN_HELICOPTER;
    const ln_look *ln = ln_of(look);
    alpha = ln_alpha(ln,alpha);
    float tall = ln_grow(ln)*(float)ln->head/100;
    float zoom = od_zoom(end[0],end[1],end[2]);     /* seen from afar everything grows, as orders' lines (orders.h) */
    u32 heads = path->loops ? 0 : ln->heads;
    float one = g_od_units*AIR_HEAD_M*zoom*tall, head = one*(float)heads;
    /* whole doublings: the points stay where they are while the camera moves, and so do the answers about the ground there */
    for (float far = zoom; far >= 2; far /= 2) step *= 2;
    if (!(total > head+step)) return;
    for (u32 h = heads; h-- > 0 && od_room(f,2);) {       /* the one next to the line first */
        const float *tip = path->p[path->n-1];
        u32 k = path->n-1;
        while (k > 1 && od_length(tip[0]-path->p[k-1][0],tip[1]-path->p[k-1][1]) < head) k--;
        float dx = tip[0]-path->p[k-1][0], dy = tip[1]-path->p[k-1][1], l = od_length(dx,dy);
        float bx = tip[0]-dx/l*one*(float)(h+1), by = tip[1]-dy/l*one*(float)(h+1), px = tip[0]-dx/l*one*(float)h, py = tip[1]-dy/l*one*(float)h, wide = g_od_units*AIR_HEAD_HALF_M*zoom*tall;
        int base_ok, tip_ok;
        float base_z = air_path_height(bx,by,tip[2],over,&last,&base_ok), tip_z = air_path_height(px,py,tip[2],over,&last,&tip_ok);
        od_strip *a = od_new_strip(f,2,co_argb(alpha,color),OD_HEAD,look,tip[0],tip[1],tip_z,zoom);
        a->arrow = h+1 == heads; a->half = half*ln_width(ln); a->px = OD_MIN_HALF_PX*ln_width(ln);
        od_point(&f->p[f->h.next++],bx-dy/l*wide,by+dx/l*wide,base_z,base_ok && tip_ok);
        od_point(&f->p[f->h.next++],bx+dy/l*wide,by-dx/l*wide,base_z,base_ok && tip_ok);
        od_point(&f->p[f->h.next++],px,py,tip_z,base_ok && tip_ok);
        od_point(&f->p[f->h.next++],px,py,tip_z,base_ok && tip_ok);
    }
    total -= head;
    u32 pairs = (u32)(total/step)+1;
    if (pairs > OD_MAX_SAMPLES) { step = total/(float)(OD_MAX_SAMPLES-1); pairs = OD_MAX_SAMPLES; }
    if (!od_room(f,pairs)) return;
    od_strip *s = od_new_strip(f,0,co_argb(alpha,color),OD_LINE,look,end[0],end[1],end[2],zoom);
    s->end = head; s->half = half*ln_width(ln); s->px = OD_MIN_HALF_PX*ln_width(ln); s->scale = g_od_units*AIR_PATTERN; s->arrow = head > 0;
    float back = head;
    u32 seg = path->n-1;
    float left = head;   /* how far back into segment seg-1 -> seg the next sample lies */
    for (u32 i = 0; i < pairs; i++) {
        const float *b = path->p[seg], *a = path->p[seg-1];
        float dx = b[0]-a[0], dy = b[1]-a[1], length = od_length(dx,dy);
        while (left > length && seg > 1) {
            left -= length; seg--;
            b = path->p[seg]; a = path->p[seg-1];
            dx = b[0]-a[0]; dy = b[1]-a[1]; length = od_length(dx,dy);
        }
        float t = length > 0 ? left/length : 0;
        if (t > 1) t = 1;
        float x = b[0]-dx*t, y = b[1]-dy*t, z = b[2]+(a[2]-b[2])*t;
        float wide = od_half(x,y,z,half,OD_MIN_HALF_PX)*ln_width(ln);
        float nx = length > 0 ? -dy/length*wide : 0, ny = length > 0 ? dx/length*wide : 0;
        int known;
        z = air_path_height(x,y,z,over,&last,&known);
        /* Back to front, so the sides are swapped to face up like every other ribbon. */
        f->back[f->h.next/2] = back;
        od_point(&f->p[f->h.next++],x-nx,y-ny,z,known);
        od_point(&f->p[f->h.next++],x+nx,y+ny,z,known);
        s->pairs++;
        left += step; back += step;
    }
}

/* The points a helicopter is flying through now, added to path; their number. 0 while it lands or climbs where it is:
 * whatever is left there is not its way. For a part of that the helicopter itself does nothing and only its stack's queue
 * has the order in front (2026-12-31 log). */
static u32 air_helicopter_now(u32 id, const u8 *h, const u8 *front, air_path *path)
{
    const u8 *target = (const u8 *)*(const u32 *)(h+0x1BC), *se = sim_module(0,0xC8,id,OD_VT_STATE_ENGINE);
    if (!mapped_ptr(target,0x28) || *(const u32 *)target != AIR_VT_HELICOPTER_PATH) return 0;
    u32 offset;
    const char *name;
    if (mapped_ptr(se,0x14) && od_style(*(const u32 *)(se+0x10),&offset,&name) == OD_ALTITUDE) return 0;
    if (mapped_ptr(front,OD_GROUP_OPTIONS+2) && od_style(od_group_token(front),&offset,&name) == OD_ALTITUDE) return 0;
    const float *point = (const float *)*(const u32 *)(target+0x20);
    u32 count = *(const u32 *)(target+0x24);
    if (!count || count > AIR_MAX_ITEMS || !mapped_ptr(point,count*12)) return 0;
    for (u32 i = 0; i < count; i++) {
        const float *last = path->p[path->n-1];
        if (los_finite(point[i*3]) && los_finite(point[i*3+1]) && od_length(point[i*3]-last[0],point[i*3+1]-last[1]) > 1)
            air_path_add(path,point[i*3],point[i*3+1],last[2]);
    }
    return count;
}

/* An own helicopter's way: from where it is through the points it was sent to, then to where each order queued with
 * Shift takes it, fainter and with its own arrowhead, as the arrows on the ground under them. */
static void air_helicopter(od_frame *f, u32 id, u32 team, air_path *path)
{
    const u8 *h = sim_module(0,0xA8,id,AIR_VT_HELICOPTER), *unit = od_object(id);
    float at[3];
    if (!mapped_ptr(h,0x1C0) || !od_unit_position(unit,id,at)) return;
    const u8 *queue = od_queue(id);
    u32 queued = mapped_ptr(queue,0x24) ? *(const u32 *)(queue+0x20) : 0;
    const u32 *group = queued ? (const u32 *)*(const u32 *)(queue+0x1C) : 0;
    if (queued > 256 || !mapped_ptr(group,queued*4)) queued = 0;
    const u8 *front = queued ? sim_module(1,0x88,group[0],OD_VT_GROUP) : 0;
    path->n = path->loops = 0;
    air_path_add(path,at[0],at[1],at[2]);
    u32 count = air_helicopter_now(id,h,front,path);
    if (path->n < 2 && queued < 2) return;
    int known;
    float over = at[2]-air_ground(at[0],at[1],at[2],&known), least = g_od_units*AIR_HOVER_M;
    if (!known) return;   /* the ground below it is asked for; next refresh */
    float height = over > least ? over : least;
    if (path->n > 1) {
        air_emit_path(f,path,height,AIR_PATH_ALPHA,CO_HELICOPTER);
        if (air_once(AIR_DIAG_HELICOPTER)) {
            sbuf b = SBUF(200);
            sb_s(&b,"dui: aircraft: a helicopter's path drawn, "); sb_x(&b,id); sb_s(&b,", points "); sb_u(&b,count);
            sb_s(&b,", height over ground "); sb_f(&b,over,1);
            sb_log(&b);
        }
    }
    float end[2] = {path->p[path->n-1][0],path->p[path->n-1][1]};
    u32 legs = 0;
    for (u32 i = 1; i < queued && i <= OD_MAX_QUEUED; i++) {
        od_order o;
        od_params p;
        float goal[2];
        u32 offset;
        const char *name;
        if (!od_queued_order(group[i],id,&o)) continue;
        u32 style = od_style(o.look,&offset,&name);
        if (style == OD_EVACUATE) break;   /* it leaves the map: nothing is known of its way there, or after it */
        /* an attack: it closes in only as far as it must, so the next order starts where this one did, as on the ground */
        if (!g_od_looks[style].line || style == OD_ATTACK) continue;
        od_read_params(o.params,&p);
        if (od_goal(&o,&p,style,team,end,goal) != 1) continue;
        path->n = 0;
        air_path_add(path,end[0],end[1],at[2]);
        air_path_add(path,goal[0],goal[1],at[2]);
        if (path->n < 2) continue;
        air_emit_path(f,path,height,OD_ALPHA_QUEUED,CO_HELICOPTER);
        end[0] = goal[0]; end[1] = goal[1];
        legs++;
    }
    if (legs && air_once(AIR_DIAG_HELICOPTER_QUEUE)) {
        sbuf b = SBUF(120);
        sb_s(&b,"dui: aircraft: a helicopter's queued path drawn, "); sb_x(&b,id); sb_s(&b,", legs "); sb_u(&b,legs);
        sb_s(&b," of queued orders "); sb_u(&b,queued-1);
        sb_log(&b);
    }
}

/* ---- from od_update ---- */

static void air_forget(void) { g_air_planes = g_air_helicopters = g_air_seen_count = 0; g_air_world = 0; }

static void air_update(od_frame *f, const u8 *world, const u8 *player, u32 team, u32 ms)
{
    if (air_once(AIR_DIAG_SCAN)) log_s("dui: aircraft: producer reached\n");
    if (world != g_air_world) { air_forget(); g_air_world = world; }
    int ticks = ar_ticks();
    if (ticks < 0) return;
    if (ms-g_air_last_scan >= AIR_SCAN_MS) {
        g_air_last_scan = ms;
        air_scan(player,team,ms);
        for (u32 i = 0; i < g_air_planes;)   /* shot down, or gone with its last bombs landed */
            if (ms-g_air_plane[i].seen > 1000 && !g_air_plane[i].falling) g_air_plane[i] = g_air_plane[--g_air_planes];
            else i++;
    }
    static air_path path;
    if (g_air_heli_path) for (u32 i = 0; i < g_air_helicopters; i++) air_helicopter(f,g_air_helicopter[i],team,&path);
    if (!g_air_bombs && !g_air_path) return;
    if (g_air_bombs) air_read_falling(ticks);
    float now = ar_smooth_ticks(ticks,ms);
    static air_marker marker[AIR_MAX];
    u32 markers = 0;
    for (u32 i = 0; i < g_air_planes; i++) {
        air_plane *p = &g_air_plane[i];
        air_motion motion;
        const u8 *h = air_handler(p->id);
        path.n = 0;
        /* Not in the air: about to take off, or shot down after it dropped, and its bombs still land. */
        int flying = h && air_motion_of(p->id,&motion);
        if (flying) air_path_read(h,&motion,team,&path);
        if (g_air_path && p->mine && path.n >= 2) {
            air_emit_path(f,&path,-1,AIR_PATH_ALPHA,CO_PLANE);
            if (air_once(AIR_DIAG_PATH)) log_s("dui: aircraft: a plane's planned path drawn\n");
        }
        if (!g_air_bombs) continue;
        air_marker m;
        if (!air_bombing(p,flying ? &motion : 0,&path,team,now,&m)) continue;
        if (!air_merge(marker,markers,&m)) marker[markers++] = m;
    }
    for (u32 i = 0; i < markers; i++) air_emit_marker(f,&marker[i]);
    if (markers && air_once(AIR_DIAG_DRAWN)) log_s("dui: aircraft: a bomb marker drawn\n");
}

/* The code the layouts above come from; a mismatch turns the feature off (install_orders). */
static const wg_fingerprint g_air_guards[] = {
    /* The drop test: rack +80/+B8/+C0/+120, position module +30/+3C, ammunition +5C/+C0/+D8, its reach and limits. */
    {0xD89DD0,0x498,0x54B7CAE7u}, {0xD8ADA0,0x37,0x0A077B2Au}, {0x19BECE4,0x4,0x514B2D64u},
    {0x19BA9EC,0x4,0x777BA6A0u},
    /* The fall it solves, and the same solution used for the impact point of projectile type 4. */
    {0xF271B0,0x27B,0x05CE5543u}, {0xC2BC16,0x13,0x750AEBC0u}, {0xC2BD5F,0x2B,0xEF85ADB3u},
    {0xC2BE4C,0x18,0xCF1236B0u}, {0xC2C130,0x120,0x8BA75C2Eu},
    /* Units left in a salvo, over units per bomb. */
    {0xCE3430,0x8,0x9FB99874u}, {0xDACAF0,0x11,0x86B4BB25u},
    /* Path: item +14/+18/+6 with stride 0x44, targets at +28 -> +2C, constructor, point +4, and the handler that sets +1D0. */
    {0xD7BFC0,0x1D,0xCAE7FC36u}, {0xD83770,0x7E,0x984BE90Fu}, {0xD73A00,0x79,0x42EF0F1Au},
    {0xD7F140,0x18,0xD16A37B9u}, {0xD7E4C0,0x6B,0x4E2BE5CAu}, {0xCD0C17,0x6,0x9ACBA3E7u},
    /* Planner nodes: the deque at +378 and a node's fields; the circle between two. */
    {0xCF4EB0,0x9C,0xB1F74BF2u}, {0xCDAD4F,0x3C,0x36DC3BABu},
    /* Helicopter: its path at +1BC, the path's points at +20 and count +24. Class tables: both handlers and paths, the rack. */
    {0xCE3420,0x7,0x409AE763u}, {0xD73BB0,0xC2,0x6109990Eu},
    {0xCE9E77,0xB,0xEB4E86BEu}, {0x19BA3FC,0x20,0xE264881Fu}, {0x19BE2B0,0x10,0x9B3AB5D3u},
    {0x19BA120,0x20,0xDA5CD973u}, {0x19BE148,0x10,0x6B32C39Cu}, {0x19BEAC0,0x5C,0x3C3DA318u},
};
