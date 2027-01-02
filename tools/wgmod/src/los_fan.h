/* The sight fan: the ground's visibility from one eye, answered from values instead of one engine query per point.
 *
 * An engine query (los_ground_trace) walks the whole ray from the eye to its endpoint, so neighbouring endpoints pay for the
 * same ground again: 2 to 2.5 us each in the game (2026-12-31 log), half a second for a full 512-cell grid. Seen from above,
 * though, everything a ray meets depends on its direction alone (0xAEDCB0, tools/re/los-notes.md "The walk's rules"):
 *  - the zone map gives the stretches of forest, town, smoke ... along a straight line on the map: the engine's own query for
 *    it ([2026E74] slot 2) is made once per direction, out to the edge;
 *  - each kind of zone has one height above the ground, and only a ray lower than that is in it;
 *  - the ground hides a point when it rises above the ray somewhere before: a running maximum of slopes.
 * So a spoke of the fan holds its stretches, the ground's profile and the horizon, and an endpoint needs only its own slope.
 * Spokes are made when first asked for, inside the caller's budget.
 *
 * It is close, not exact: a point uses the nearest spoke (under 7 m aside at 3500 m, 14 on the move) and the lattice's heights between lattice
 * points. A unit at rest therefore still gets the engine's own answers after it (los_update.h), and los_fan_compare compares
 * the two all the time; after too many differences the engine answers alone for a while (g_fan_rest). */
#ifndef WGMOD_LOS_FAN_H
#define WGMOD_LOS_FAN_H
#define LOS_FAN_SIDE     512                    /* spokes per side of a square around the eye: no angles needed */
#define LOS_FAN_SIDE_MOVING 256                 /* a spoke takes about 4 us in the game, half of a moving sweep with all of them */
#define LOS_FAN_SPOKES   (4*LOS_FAN_SIDE)
#define LOS_FAN_STEPS    272                    /* profile samples per spoke: the radius takes 255, a garrison's eyes lie off its centre */
#define LOS_FAN_ZONES    40                     /* stretches per spoke; a spoke with more asks the engine */
#define LOS_FAN_KINDS    64
#define LOS_FAN_RUNS     160
#define LOS_FAN_SPLIT    52000.0f               /* 0x199CF8C: longest piece of a stretch whose height is taken as one */
#define LOS_FAN_SPLIT_END 5200.0f               /* a tenth of it for the ray's first and last stretch (0x193D3D0) */

typedef struct { u32 type; float height, cost; u8 hard, costs; } los_fan_kind;
typedef struct { float end; u32 kind; } los_fan_zone;     /* end: distance on the map; the stretch starts where the last ended */
typedef struct {
    const los_fan_zone *zone; u32 zones;
    const float *profile; float first, spacing;           /* ground heights at 0, first, first+spacing, first+2*spacing ... */
    const los_fan_kind *kind;
    float eye_z, range, minimum;
    int relief;
    u32 steps;                                            /* heights after the first, 0: LOS_FAN_STEPS */
} los_fan_ray;

/* In line wherever they are used: los_world.h has rays with constants in them. */
#define LOS_FAN_INLINE static inline __attribute__((always_inline))
LOS_FAN_INLINE float los_fan_ground(const los_fan_ray *r, float at)
{
    if (at < r->first) return r->profile[0]+(r->profile[1]-r->profile[0])*(at/r->first);
    float f = (at-r->first)/r->spacing;
    int i = (int)f, steps = (int)(r->steps ? r->steps : LOS_FAN_STEPS);
    if ((u32)i >= (u32)(steps-1)) return r->profile[steps];
    return r->profile[i+1]+(r->profile[i+2]-r->profile[i+1])*(f-(float)i);
}

typedef struct { float length; u32 kind; } los_fan_run;
LOS_FAN_INLINE void los_fan_add(los_fan_run *run, u32 *n, u32 kind, float length)
{
    if (*n && run[*n-1].kind == kind) { run[*n-1].length += length; return; }   /* 0xAEFFB0 */
    if (*n < LOS_FAN_RUNS) { run[*n].length = length; run[*n].kind = kind; ++*n; }
}

/* What a ray to a point at `distance` on the map, whose sight point is at height z, goes through: 0xAEDCB0. kind 0 and 1 are
 * the open (types 0 and 1). tests/check-fan.py compares it with the game's own code. */
LOS_FAN_INLINE u32 los_fan_runs(const los_fan_ray *r, float distance, float z, los_fan_run *run)
{
    u32 n = 0;
    float slope = (z-r->eye_z)/distance, from = 0;
    int split = r->relief && distance > LOS_FAN_SPLIT;
    for (u32 i = 0; i < r->zones && from < distance; i++) {
        u32 kind = r->zone[i].kind;
        int last = r->zone[i].end >= distance || i+1 == r->zones;
        float to = last ? distance : r->zone[i].end;
        if (kind < 2 || !r->relief) { los_fan_add(run,&n,kind,to-from); from = to; continue; }
        float piece = !i || last ? LOS_FAN_SPLIT_END : LOS_FAN_SPLIT, height = r->kind[kind].height;
        float ground = los_fan_ground(r,from);
        while (from < to) {
            float end = split && to-from > piece ? from+piece : to, next = los_fan_ground(r,end);
            float top = (ground > next ? ground : next)+height, z0 = r->eye_z+slope*from, z1 = r->eye_z+slope*end;
            int in0 = top > z0, in1 = top > z1 || (last && end == to);     /* the endpoint's own zone always counts */
            if (in0 == in1) los_fan_add(run,&n,in0 ? kind : 0,end-from);
            else {
                /* Where the ray meets a zone's top the walk takes the sine of its angle for the tangent (0xAEE1C2), so a steep
                 * ray enters later than it should. Measured on the map: */
                float squared = 1+slope*slope, rise = slope/wg_sqrt(1+slope*slope/squared), cross = end-from;
                if (rise != 0) { float x = (top-z0)/rise; if (x >= 0 && x <= cross) cross = x; }
                los_fan_add(run,&n,in0 ? kind : 0,cross);
                los_fan_add(run,&n,in0 ? 0 : kind,end-from-cross);
            }
            ground = next; from = end;
        }
        from = to;
    }
    if (from < distance) los_fan_add(run,&n,0,distance-from);
    return n;
}

/* How far the eye sees towards that point: the second half of los_ground_trace. The ground itself is not in it. */
LOS_FAN_INLINE float los_fan_reach(const los_fan_ray *r, float distance, float z)
{
    los_fan_run run[LOS_FAN_RUNS];
    u32 n = los_fan_runs(r,distance,z,run);
    float slope = (z-r->eye_z)/distance, stretch = r->relief ? wg_sqrt(1+slope*slope) : 1;
    u32 clear = n ? n-1 : 0;
    while (clear && r->kind[run[clear].kind].hard) clear--;
    int covered = 1;
    float at = 0, cutoff = r->range, range = r->range;
    for (u32 i = 0; i < n; i++) {
        const los_fan_kind *k = &r->kind[run[i].kind];
        int blocks = k->hard;
        if (!blocks) covered = 0;
        else if (covered || i >= clear) blocks = 0;
        if (blocks && at < cutoff) cutoff = at;
        if (blocks || k->costs) range -= k->cost*run[i].length*stretch;
        at += run[i].length*stretch;
    }
    if (range < r->minimum) range = r->minimum;
    return cutoff < range ? cutoff : range;
}

#ifndef LOS_FAN_RULES_ONLY
#define LOS_FAN_PATCH    8         /* a moving sweep's patches are split at least down to this many cells: it can afford to */
#define LOS_FAN_DRAPE    40.0f     /* half a metre: how far a moving sweep's hidden patches may lie off the ground */
#define LOS_FAN_MOVING_MS 400u    /* a moving sweep is shown unfinished after this long */
#define LOS_FAN_PERIOD_MS 50      /* moving sweeps start at most this often: each is a mesh to copy and draw */
#define LOS_FAN_WATCH    12        /* spokes asked for again per callback while the unit rests: smoke comes and goes */
#define LOS_FAN_CHECK    64        /* every so many lattice points are asked of the engine too */
#define LOS_FAN_TRUST    1000      /* that many comparisons with more than LOS_FAN_WRONG percent apart rest the fan */
#define LOS_FAN_WRONG    20
#define LOS_FAN_REST_MS  5000      /* so long, twice as long after each time in a row, up to */
#define LOS_FAN_REST_MOST 80000

/* The zone map ([2026E74], TTriangleTerrainZoneQueryEngine 19DEC00): slot 2 fills a vector as the walk's scratch with
 * (share of the line, type) for each stretch of a line. */
typedef struct { float x, y, dx, dy, zero, length; } los_fan_line;
typedef void (THISCALL *fn_los_line)(void *, void *, const los_fan_line *, u32, void *);
static void **g_los_zone_map = (void **)0x2026E74;

static int g_los_fan_ok;           /* install_los: the walk is the one the rules above come from */
static struct { int on, made; float eye[3], radius, step; u32 side, kinds, turn, watch, changes; los_fan_kind kind[LOS_FAN_KINDS]; } g_fan;
static u8 g_fan_spoke[LOS_FAN_SPOKES], g_fan_zones[LOS_FAN_SPOKES];     /* state: 0 not made, 1 ready, 2 ask the engine */
static los_fan_zone g_fan_zone[LOS_FAN_SPOKES][LOS_FAN_ZONES];
static float g_fan_first[LOS_FAN_SPOKES], g_fan_spacing[LOS_FAN_SPOKES];
static float g_fan_profile[LOS_FAN_SPOKES][LOS_FAN_STEPS+1], g_fan_horizon[LOS_FAN_SPOKES][LOS_FAN_STEPS+1];
/* seen: the fan said visible and the engine hidden; ground: of the other ones, those the fan put behind the ground. */
static struct { u32 asked, seen, hidden, ground, spokes, us, sweeps, ms, cut; } g_fan_checked;
static int g_fan_ground;           /* the last answer was "behind the ground" */
static struct { u32 from, ms; } g_fan_rest;     /* ms 0: not resting, and the last thousand was good */

/* Whether a sweep of this observer can use the fan; a garrison sees from many eyes (los_eyes.h). */
static int los_fan_available(const los_ground_context *g)
{ return g_los_fast && g_los_fan_ok && g->obstacles && *g_los_zone_map && !(g_fan_rest.ms && GetTickCount()-g_fan_rest.from < g_fan_rest.ms); }

static u32 los_fan_kind_of(const los_ground_context *g, u32 type)
{
    for (u32 i = 0; i < g_fan.kinds; i++) if (g_fan.kind[i].type == type) return i;
    if (g_fan.kinds == LOS_FAN_KINDS) return LOS_FAN_KINDS;
    u8 *d = g_los_type(*g_los_types_manager,type);
    los_fan_kind *k = &g_fan.kind[g_fan.kinds];
    k->type = type; k->height = *(const float *)(d+0x48); k->hard = d[0x56] != 0;
    k->costs = g_los_type_blocks(d,g->kind) != 0;
    k->cost = g_los_forest_cost(d,g->kind,0,g->forest);
    return g_fan.kinds++;
}

/* step: the lattice's, whose heights the profiles use. */
static void los_fan_begin(const los_ground_context *g, float radius, float step, u32 side)
{
    g_fan.side = side;
    memcpy(g_fan.eye,g->eye,sizeof g_fan.eye);
    g_fan.radius = radius; g_fan.step = step;
    g_fan.kinds = g_fan.watch = g_fan.changes = 0;
    memset(g_fan_spoke,0,sizeof g_fan_spoke);
    los_fan_kind_of(g,0); los_fan_kind_of(g,1);
    g_fan.on = g_fan.made = radius > 0 && step > 0;
}

/* The spoke nearest to a direction. */
static u32 los_fan_spoke_at(float x, float y)
{
    float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, u;
    u32 side;
    if (ax >= ay) { side = x < 0; u = ax > 0 ? y/ax : 0; } else { side = y < 0 ? 3 : 2; u = x/ay; }
    u32 i = (u32)((u+1)*((float)g_fan.side*.5f));
    return side*g_fan.side+(i < g_fan.side ? i : g_fan.side-1);
}
static void los_fan_direction(u32 spoke, float *x, float *y)
{
    u32 side = spoke/g_fan.side;
    float u = ((float)(spoke%g_fan.side)+.5f)*(2.0f/(float)g_fan.side)-1, l = wg_sqrt(1+u*u), a = (side & 1 ? -1 : 1)/l;
    if (side < 2) { *x = a; *y = u/l; } else { *x = u/l; *y = a; }
}

/* The stretches along a spoke from the engine; how many, or more than LOS_FAN_ZONES when they do not fit. */
static u32 los_fan_ask(const los_ground_context *g, u32 spoke, los_fan_zone *zone)
{
    u8 cells[0x94], scratch[0x300];
    float dx, dy;
    los_fan_direction(spoke,&dx,&dy);
    float to[3] = {g_fan.eye[0]+dx*g_fan.radius,g_fan.eye[1]+dy*g_fan.radius,g_fan.eye[2]};
    los_fan_line line = {g_fan.eye[0],g_fan.eye[1],dx,dy,0,g_fan.radius};
    memset(cells,0,sizeof cells); memset(scratch,0,sizeof scratch);
    *(u32 *)(cells+0x8C) = (u32)(cells+4);
    los_ground_vector_init(scratch,0x80);
    los_ground_vector_init(scratch+0x90,0x40);
    los_ground_vector_init(scratch+0xE0,0x80);
    los_ground_vector_init(scratch+0x170,0x180);
    g_los_cells(*g_los_cells_manager,cells,g_fan.eye,to);
    void *map = *g_los_zone_map;
    ((fn_los_line)(*(void ***)map)[2])(map,scratch,&line,*(const u32 *)((const u8 *)*g_los_types_manager+2*4+0xC4),cells);
    u32 count = *(u32 *)(scratch+0x8C), n = 0;
    const u32 *data = (const u32 *)*(u32 *)(scratch+0x88);   /* lint: ok a vector in our own scratch */
    for (u32 i = 0; i < count && n <= LOS_FAN_ZONES; i++) {
        u32 kind = los_fan_kind_of(g,data[i*2+1]);
        float end = ((const float *)data)[i*2]*g_fan.radius;
        if (kind == LOS_FAN_KINDS || !(end >= 0 && end < g_fan.radius*2)) { n = LOS_FAN_ZONES+1; break; }
        if (n < LOS_FAN_ZONES) { zone[n].end = end; zone[n].kind = kind; }
        n++;
    }
    los_ground_vector_release(scratch+0x170,0x180);
    los_ground_vector_release(scratch+0xE0,0x80);
    los_ground_vector_release(scratch+0x90,0x40);
    los_ground_vector_release(scratch,0x80);
    if (*(u32 *)(cells+0x84) && *(u32 *)(cells+0x8C))
        g_los_allocator_free(g_los_allocator(),(void *)*(u32 *)(cells+0x8C));
    return n;
}

static int los_lattice_height(int gx, int gy, float step, float *z);

static void los_fan_make(const los_ground_context *g, u32 spoke)
{
    long long start = 0, end = 0;
    if (g_los_profile) QueryPerformanceCounter(&start);
    u32 n = los_fan_ask(g,spoke,g_fan_zone[spoke]);
    g_fan_spoke[spoke] = n > LOS_FAN_ZONES ? 2 : 1;
    g_fan_zones[spoke] = (u8)(n > LOS_FAN_ZONES ? 0 : n);
    /* The ground where the spoke crosses the lattice's lines, across its longer axis: there it lies on the straight edge
     * between two lattice points, so two heights give it. */
    float d[2], *profile = g_fan_profile[spoke], *horizon = g_fan_horizon[spoke], highest = -1e30f, step = g_fan.step;
    los_fan_direction(spoke,&d[0],&d[1]);
    u32 main = spoke/g_fan.side < 2 ? 0 : 1, other = 1-main;
    float along = d[main] < 0 ? -d[main] : d[main], start_at = g_fan.eye[main]/step, spacing = step/along;
    int way = d[main] < 0 ? -1 : 1, line = (int)start_at-(start_at < 0);      /* the lattice line at or below the eye */
    float rest = way > 0 ? (float)(line+1)-start_at : start_at-(float)line;
    if (way > 0) line++;
    if (rest < .02f) { rest += 1; line += way; }
    g_fan_first[spoke] = rest*spacing; g_fan_spacing[spoke] = spacing;
    if (!los_ground_height(g_fan.eye[0],g_fan.eye[1],&profile[0])) profile[0] = g_fan.eye[2];
    horizon[0] = highest;
    float across = g_fan.eye[other]/step+d[other]*g_fan_first[spoke]/step, more = d[other]/along, at = g_fan_first[spoke];
    for (u32 i = 1; i <= LOS_FAN_STEPS && n <= LOS_FAN_ZONES; i++, at += spacing, across += more, line += way) {
        int low = (int)across-(across < 0);
        float share = across-(float)low, a, b;
        int found = main ? los_lattice_height(low,line,step,&a) && los_lattice_height(low+1,line,step,&b) :
                           los_lattice_height(line,low,step,&a) && los_lattice_height(line,low+1,step,&b);
        if (found) {
            profile[i] = a+(b-a)*share;
            float slope = (profile[i]-g_fan.eye[2])/at;
            if (slope > highest) highest = slope;
        } else profile[i] = profile[i-1];
        horizon[i] = highest;
    }
    if (g_los_profile) { QueryPerformanceCounter(&end); g_fan_checked.us += los_elapsed_us(start,end); }
    g_fan_checked.spokes++;
}

/* The state of a ground point (los_overlay_point), or 0: ask the engine. */
static u32 los_fan_classify(const los_ground_context *g, const float *point, const float *offset)
{
    float x = point[0]+offset[0]-g_fan.eye[0], y = point[1]+offset[1]-g_fan.eye[1], z = point[2]+offset[2];
    g_fan_ground = 0;
    float flat = x*x+y*y, rise = z-g_fan.eye[2], squared = flat+rise*rise, minimum = *g_los_overlay_minimum_range;
    float reach = g->range > minimum ? g->range : minimum, near = minimum+LOS_ENDPOINT_TOLERANCE;
    if (!(squared < 1e14f)) return 0;
    if (squared <= near*near) return 1;
    reach += LOS_ENDPOINT_TOLERANCE;
    if (squared > reach*reach) return 2;
    float distance = wg_sqrt(flat);
    if (!(distance > 1) || distance > g_fan.radius*1.001f) return 0;
    u32 spoke = los_fan_spoke_at(x,y);
    if (!g_fan_spoke[spoke]) los_fan_make(g,spoke);
    if (g_fan_spoke[spoke] != 1) return 0;
    if (g->relief) {
        float past = distance-g_fan_first[spoke];
        u32 i = past < 0 ? 0 : 1+(u32)(past/g_fan_spacing[spoke]);
        if (i > LOS_FAN_STEPS) i = LOS_FAN_STEPS;
        if (g_fan_horizon[spoke][i]*distance > rise) { g_fan_ground = 1; return 2; }
    }
    los_fan_ray ray = {g_fan_zone[spoke],g_fan_zones[spoke],g_fan_profile[spoke],g_fan_first[spoke],g_fan_spacing[spoke],g_fan.kind,g_fan.eye[2],
                       g->range,minimum,g->relief,0};
    reach = los_fan_reach(&ray,distance,z)+LOS_ENDPOINT_TOLERANCE;
    return squared <= reach*reach ? 1 : 2;
}

/* Now and then the engine is asked as well. Differences at the edges are expected; many mean the rules do not fit here. */
static void los_fan_compare(const los_ground_context *g, const float *point, const float *offset, u32 state)
{
    float x = point[0]-g_fan.eye[0], y = point[1]-g_fan.eye[1];
    if (++g_fan.turn % LOS_FAN_CHECK || x*x+y*y > g_fan.radius*g_fan.radius) return;      /* the rim's points stand for others */
    int ground = g_fan_ground;
    u32 real = los_ground_classify(g,point,offset);
    if (real != 1 && real != 2) return;
    g_fan_checked.asked++;
    if (real != state) { if (state == 1) g_fan_checked.seen++; else { g_fan_checked.hidden++; g_fan_checked.ground += (u32)ground; } }
    if (g_fan_checked.asked < LOS_FAN_TRUST) return;
    u32 wrong = g_fan_checked.seen+g_fan_checked.hidden;
    static u32 said, rounds;
    rounds++;
    int bad = wrong*100 > g_fan_checked.asked*LOS_FAN_WRONG;
    if (said < 40 || bad || g_fan_checked.cut || rounds%32 == 0) {        /* later ones now and then */
        said++;
        sbuf b = SBUF(480);
        sb_s(&b,"dui: LOS fan: of "); sb_u(&b,g_fan_checked.asked); sb_s(&b," points checked with the game "); sb_u(&b,g_fan_checked.seen);
        sb_s(&b," were wrongly visible, "); sb_u(&b,g_fan_checked.hidden); sb_s(&b," wrongly hidden; "); sb_u(&b,g_fan_checked.spokes);
        sb_s(&b," spokes, us "); sb_u(&b,g_fan_checked.us); sb_s(&b,"; "); sb_u(&b,g_fan_checked.sweeps);
        sb_s(&b," moving sweeps, ms each "); sb_u(&b,g_fan_checked.sweeps ? g_fan_checked.ms/g_fan_checked.sweeps : 0);
        if (g_fan_checked.cut) { sb_s(&b,", cut short "); sb_u(&b,g_fan_checked.cut); }
        if (bad) {
            /* Enough to find the place again: where the eye was, over what, and what the fan thought was in the way. */
            float height = 0, metre = los_units_per_metre();
            los_ground_height(g_fan.eye[0],g_fan.eye[1],&height);
            sb_s(&b,"; "); sb_u(&b,g_fan_checked.ground); sb_s(&b," of those behind the ground; eye at "); sb_f(&b,g_fan.eye[0]/metre,0); sb_s(&b,",");
            sb_f(&b,g_fan.eye[1]/metre,0); sb_s(&b," m, "); sb_f(&b,(g_fan.eye[2]-height)/metre,1); sb_s(&b," over the ground, kind ");
            sb_u(&b,g->kind); sb_s(&b,g->snapshot[11] > 0 ? " in the air" : ""); sb_s(&b,", in zone "); sb_u(&b,g_fan_zones[0] ? g_fan.kind[g_fan_zone[0][0].kind].type : 0);
            sb_s(&b,"; the game answers alone for a while");
        }
        sb_log(&b);
    }
    memset(&g_fan_checked,0,sizeof g_fan_checked);
    if (!bad) { g_fan_rest.ms = 0; return; }
    g_fan_rest.ms = !g_fan_rest.ms ? LOS_FAN_REST_MS : g_fan_rest.ms*2 > LOS_FAN_REST_MOST ? LOS_FAN_REST_MOST : g_fan_rest.ms*2;
    g_fan_rest.from = GetTickCount();
    g_fan.on = 0;
}

static int los_eyes_same(const los_ground_context *g);      /* los_eyes.h: the fan is one of this garrison's eyes */

/* The spokes stay good for watching the same eye after the engine has taken over the drawing. */
static int los_fan_watches(const los_ground_context *g)
{
    if (!g_fan.made || !los_fan_available(g)) return 0;
    if (g->garrison.count) return los_eyes_same(g);
    for (u32 i = 0; i < 3; i++) if (!los_close(g_fan.eye[i],g->eye[i],1)) return 0;
    return 1;
}

/* Whether what lies along the spokes has changed (smoke) since they were made; a few per call. */
static int los_fan_changed(const los_ground_context *g)
{
    for (u32 i = 0, tried = 0; i < LOS_FAN_WATCH && tried < 4*LOS_FAN_WATCH; tried++) {
        g_fan.watch = (g_fan.watch+61)%(4*g_fan.side);       /* no common factor: all spokes in turn, far apart */
        if (!g_fan_spoke[g_fan.watch]) los_fan_make(g,g_fan.watch);        /* from now on */
        if (g_fan_spoke[g_fan.watch] != 1) continue;
        i++;
        los_fan_zone now[LOS_FAN_ZONES];
        u32 n = los_fan_ask(g,g_fan.watch,now), differ = n != g_fan_zones[g_fan.watch];
        for (u32 k = 0; k < n && !differ; k++)
            differ = now[k].kind != g_fan_zone[g_fan.watch][k].kind || !los_close(now[k].end,g_fan_zone[g_fan.watch][k].end,40);
        if (differ && ++g_fan.changes >= 2) { g_fan.changes = 0; return 1; }
    }
    return 0;
}
#endif
#endif
