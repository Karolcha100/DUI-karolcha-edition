/* Smooth line of sight: the hidden ground as one surface whose edge glides, from the copy of the world (los_world.h).
 *
 * Two sorts of work, each at its own pace, on [los] threads of our own (1: one does both; more: they share the first sort):
 *  the sight, whenever the eye, the unit or the smoke has changed; the eye goes with the model as it is seen (los_mark.h),
 *  and the pictures, up to about 100 a second while anything moves, each a step of the way to the newest sight.
 *  1. every direction and every lattice point around the eye, seen or hidden, from the copy (about 10 ms for 3500 m);
 *  2. how far each point lies from the edge, in lattice steps: found between neighbours that differ, +1 deep in sight, -1
 *     deep in the hidden ground. The edge is where that is 0, so it does not follow the lattice;
 *  3. what is drawn goes evenly to those distances, in the time until the next ones are due, instead of jumping to them;
 *  4. fill, grid lines and edge as finished quads, for the render thread to copy (los_record.h).
 * All sleep once nothing changes. The game's thread only hands over the eye, the unit's values and the smoke, and a few
 * points with the game's own answers to compare with. The lattice is the world's, so it stays put under a moving unit.
 * A squad in a building sees from every firing position of its block: the sight is worked out from each, and a point is as far
 * from the edge as the one that sees it best has it. That takes as many times as long, but such a squad stands still.
 * Places outside the copy are left to the grid of los_fan.h. */
#ifndef WGMOD_LOS_SMOOTH_H
#define WGMOD_LOS_SMOOTH_H
IMPORT void WINAPI Sleep(u32);
#define LOS_SM_SIDE     1024            /* the lattice wraps round: a radius of 7000 m takes 2*511 points */
#define LOS_SM_PERIOD   (24+(LOS_SM_ROUND-10)*2)   /* ms: sights start at most this often, 24 at the full rate */
#define LOS_SM_AT(x,y)  ((((u32)(y)) & (LOS_SM_SIDE-1))*LOS_SM_SIDE+(((u32)(x)) & (LOS_SM_SIDE-1)))
#define LOS_SM_BLOCK    16
#define LOS_SM_QUADS    (2560*64)
#define LOS_SM_COARSE   3               /* steps of simpler ground when a picture does not fit */
#define LOS_SM_EDGES    65536
#define LOS_SM_CHECKS   4
#define LOS_SM_LEAST    24              /* ms: the way to a new sight takes as long as the last one was ago, within these */
#define LOS_SM_LONGEST  260
#define LOS_SM_THREADS  4
#define LOS_SM_ROUND    (1000/(g_los_pictures < 15 ? 15u : g_los_pictures))              /* ms: a round starts at most this often */
#define LOS_SM_FRESH    400             /* ms without a new request: nothing is drawn */

typedef struct { float p[4][3]; u32 colour; } los_recorded_quad;
typedef struct { u32 opacity, metres, grid, edge, end; float units; } los_smooth_look;
typedef struct {
    los_world_job world;
    los_smooth_look look;
    u32 session;              /* g_sm_session when it was asked for */
    u32 id, mode, step;       /* step: worked out first is every point of every step-th row and column: 1, 2, 4 */
    u32 eyes; float eye[LOS_EYES_MOST][3], apart;                 /* of a squad in a building, 0 for others; how far they lie from world.eye */
    struct { float at[3]; u32 real; } check[LOS_SM_CHECKS];      /* last: not part of what makes two requests differ */
} los_smooth_job;
typedef struct { los_recorded_quad *quad; float (*box)[2][3]; u32 count, id, mode, session, wider; } los_smooth_picture;

static los_smooth_job g_sm_asked;        /* under g_smooth_lock */
static volatile u32 g_smooth_lock, g_sm_asked_n;
static volatile u32 g_sm_id = 0xFFFFFFFFu, g_sm_tick;      /* whom the picture is for, and the last request */
static u32 g_sm_session;       /* a new one after a pause: what was drawn before it is of another place, or another match */
static los_smooth_picture g_sm_picture[3];
static volatile u32 g_sm_front, g_sm_reading;              /* +1; 0 none */
/* A sight worked out: two, one drawn from while the other is filled. raw: 0 off the circle, 1 seen, 2 hidden, 3 no ground.
 * want: how far from the edge, below 0 hidden. */
typedef struct { float z; short want; unsigned short raw; } los_smooth_point;     /* want: in LOS_SM_WHOLE-ths of a step */
#define LOS_SM_WHOLE    16384
typedef struct { los_smooth_point *point; los_smooth_job job; int centre[2], n; } los_smooth_sight;
static los_smooth_sight g_sm_sight[2];
static los_smooth_point *g_sm_at;                          /* the one drawn from */
static volatile u32 g_sm_drawn, g_sm_ready;                /* which that is; 1: the other is finished and waits */
static struct { u32 state; float now; } *g_sm_now;         /* what is drawn: state says which point of the world it is, 0 none */
static u8 *g_sm_class; static u32 *g_sm_edge;
static int g_smooth_tried;
static struct { u32 rounds, mesh, most, gap, quads, from, sights, lines, points, slow, asked, seen, hidden; } g_sm_stat;     /* the last six: the sight's */

/* ---- what is where ---- */

/* 1 seen, 2 hidden. Past the circle a point stands for the one on it in the same direction. */
/* job: whose circle it is, (x,y) from its eye. g_sm_see: the eye that looks, the same but for a squad in a building. */
static const los_world_job *g_sm_see;
static u32 los_smooth_state(const los_world_job *job, float x, float y, float z)
{
    const los_world_job *see = g_sm_see;
    float flat = x*x+y*y;
    if (flat > job->radius*job->radius) {
        float share = job->radius/wg_sqrt(flat), ground;
        x *= share; y *= share; ground = los_world_height(job->eye[0]+x,job->eye[1]+y);
        if (ground < LOS_WORLD_NONE) z = ground+g_los_ground_offset[2];
    }
    x += job->eye[0]-see->eye[0]; y += job->eye[1]-see->eye[1];
    u32 state = los_world_state(see,x,y,z);
    return state ? state : x*x+y*y > 4 ? 2 : 1;                   /* it cannot say: right at the eye */
}

/* The edge between two neighbours that differ, as a share of the way from the first. */
static float los_smooth_between(const los_world_job *job, int ax, int ay, int bx, int by, float az, float bz, u32 first)
{
    float low = 0, high = 1;
    for (u32 i = 0; i < 4; i++) {
        float t = (low+high)*.5f;
        u32 s = los_smooth_state(job,((float)ax+(float)(bx-ax)*t)*LOS_WORLD_STEP-job->eye[0],((float)ay+(float)(by-ay)*t)*LOS_WORLD_STEP-job->eye[1],
                                 az+(bz-az)*t+g_los_ground_offset[2]);
        if (s == first) low = t; else high = t;
    }
    return (low+high)*.5f;
}

/* The work is split by directions, then by the lattice's rows: part k of `of`. */
enum { LOS_SM_ALL, LOS_SM_SECOND, LOS_SM_BETWEEN, LOS_SM_SEARCH };      /* stages of the points */
static struct { los_smooth_sight *to; int stage, step; } g_sm_part;      /* step: between points this far apart */
static void los_smooth_lines(u32 k, u32 of)
{ for (u32 n = g_sm_part.to->job.world.spokes, i = n*k/of; i < n*(k+1)/of; i++) los_world_spoke_make(g_sm_see,i); }

static void los_smooth_edge(const los_world_job *job, los_smooth_point *p, int x, int y, int k)
{
    u32 a = LOS_SM_AT(x,y), b = k ? LOS_SM_AT(x,y+1) : LOS_SM_AT(x+1,y), s = p[a].raw;
    if (p[a].raw+p[b].raw != 3 || !s || s == 3) return;
    float f = los_smooth_between(job,x,y,x+!k,y+k,p[a].z,p[b].z,s);
    short near = (short)(f*LOS_SM_WHOLE), rest = (short)(LOS_SM_WHOLE-near);
    if (near < p[a].want) p[a].want = near;
    if (rest < p[b].want) p[b].want = rest;
}

/* [los] precision below high: a point between others of every step-th row and column that agree is as they are; 0 when they do
 * not, or one of them is not there. What is smaller than a step, 28 or 55 m, can go unseen. */
static u32 los_smooth_agreed(const los_smooth_point *p, const int *centre, int n, int step, int x, int y)
{
    int x0 = x & -step, x1 = x0+(x > x0 ? step : 0), y0 = y & -step, y1 = y0+(y > y0 ? step : 0);
    if (x0 < centre[0]-n || y0 < centre[1]-n || x1 > centre[0]+n || y1 > centre[1]+n) return 0;
    u32 a = p[LOS_SM_AT(x0,y0)].raw;
    return (a == 1 || a == 2) && p[LOS_SM_AT(x1,y0)].raw == a && p[LOS_SM_AT(x0,y1)].raw == a && p[LOS_SM_AT(x1,y1)].raw == a ? a : 0;
}

static void los_smooth_points(u32 k, u32 of)
{
    los_smooth_sight *to = g_sm_part.to;
    const los_world_job *job = &to->job.world; const int *centre = to->centre; int n = to->n;
    los_smooth_point *point = to->point;
    int first = centre[1]-n+(2*n+1)*(int)k/(int)of, last = centre[1]-n+(2*n+1)*(int)(k+1)/(int)of-1;
    int stage = g_sm_part.stage, step = g_sm_part.step;
    if (stage == LOS_SM_SEARCH) {      /* within its own rows; those between two parts come after */
        for (int y = first; y <= last; y++) for (int x = centre[0]-n; x <= centre[0]+n; x++) {
            if (x < centre[0]+n) los_smooth_edge(job,point,x,y,0);
            if (y < last) los_smooth_edge(job,point,x,y,1);
        }
        return;
    }
    float guard = job->radius+2.6f*LOS_WORLD_STEP;       /* the cells under the circle, which may be a step behind */
    guard *= guard;
    for (int y = first; y <= last; y++) for (int x = centre[0]-n; x <= centre[0]+n; x++) {
        los_smooth_point *p = &point[LOS_SM_AT(x,y)];
        int second = !((x | y) & (step-1));
        if (stage == LOS_SM_SECOND ? !second : stage == LOS_SM_BETWEEN && (second || (x | y) & (step/2-1))) continue;
        float dx = (float)x*LOS_WORLD_STEP-job->eye[0], dy = (float)y*LOS_WORLD_STEP-job->eye[1];
        p->raw = 0;
        if (dx*dx+dy*dy > guard) continue;
        u32 i = (u32)(x-g_world.first[0]), j = (u32)(y-g_world.first[1]);
        float z = i < g_world.w && j < g_world.h ? g_world_height[j*g_world.w+i] : LOS_WORLD_NONE;
        if (z >= LOS_WORLD_NONE) { p->raw = 3; continue; }
        p->z = z; p->want = LOS_SM_WHOLE;
        u32 agreed = stage == LOS_SM_BETWEEN ? los_smooth_agreed(point,centre,n,step,x,y) : 0;
        p->raw = (unsigned short)(agreed ? agreed : los_smooth_state(job,dx,dy,z+g_los_ground_offset[2]));
    }
}

/* What is drawn goes `share` of the way to what should be; points that were not there before start right. */
static void los_smooth_follow(const int *centre, int n, float share)
{
    for (int y = centre[1]-n; y <= centre[1]+n; y++) for (int x = centre[0]-n; x <= centre[0]+n; x++) {
        u32 a = LOS_SM_AT(x,y), key = (u32)(x+32768) << 16 | ((u32)(y+32768) & 0xFFFF), raw = g_sm_at[a].raw;
        if (raw != 1 && raw != 2) { g_sm_now[a].state = 0; continue; }
        float want = (raw == 2 ? -1.0f : 1.0f)/LOS_SM_WHOLE*(float)(g_sm_at[a].want ? g_sm_at[a].want : 1);
        if (g_sm_now[a].state != key || share >= 1) { g_sm_now[a].now = want; g_sm_now[a].state = key; }
        else g_sm_now[a].now += (want-g_sm_now[a].now)*share;
    }
}

/* ---- the picture ---- */

typedef struct { float p[3], v, r; } los_smooth_corner;       /* v: from the edge, below 0 hidden; r: inside the circle */
static struct { los_smooth_picture *to; u32 colour, most; int full; float eye[2], radius, dip, lift; } g_sm_draw;
static int g_sm_coarse;       /* kept from picture to picture, or the ground would flicker between two shapes */

/* A finished quad, and the box around it and those before it in its batch. first: it is the batch's first. */
static inline void los_quad_put(los_recorded_quad *q, float box[2][3], int first, const float *a, const float *b, const float *c, const float *d, u32 colour)
{
    const float *p[4] = {a,b,c,d};
    if (first) for (u32 k = 0; k < 3; k++) box[0][k] = box[1][k] = a[k];
    for (u32 i = 0; i < 4; i++) for (u32 k = 0; k < 3; k++) {
        float v = p[i][k];
        q->p[i][k] = v;
        if (v < box[0][k]) box[0][k] = v;
        if (v > box[1][k]) box[1][k] = v;
    }
    q->colour = colour;
}
static void los_smooth_quad(const float *a, const float *b, const float *c, const float *d)
{
    los_smooth_picture *o = g_sm_draw.to;
    if (o->count >= g_sm_draw.most) { g_sm_draw.full = 1; return; }
    u32 at = o->count++;
    los_quad_put(&o->quad[at],o->box[at/64],at%64 == 0,a,b,c,d,g_sm_draw.colour);
}

/* A flat strip; each end is drawn on by `more`, so that the pieces of a bent line leave no notches. */
static void los_smooth_strip(const float *a, const float *b, float half, float lift, float more)
{
    float dx = b[0]-a[0], dy = b[1]-a[1], l = dx*dx+dy*dy;
    if (!(l > .01f)) return;
    l = wg_sqrt(l); dx /= l; dy /= l;
    float p[4][3];
    for (u32 i = 0; i < 4; i++) {
        const float *at = i < 2 ? a : b;
        float side = i & 1 ? half : -half, on = i < 2 ? -more : more;
        p[i][0] = at[0]+dy*side+dx*on; p[i][1] = at[1]-dx*side+dy*on; p[i][2] = at[2]+lift;
    }
    los_smooth_quad(p[0],p[1],p[2],p[3]);
}

static void los_smooth_corner_at(int x, int y, los_smooth_corner *c)
{
    u32 a = LOS_SM_AT(x,y);
    c->p[0] = (float)x*LOS_WORLD_STEP; c->p[1] = (float)y*LOS_WORLD_STEP; c->p[2] = g_sm_at[a].z;
    c->v = g_sm_now[a].now;
    float dx = c->p[0]-g_sm_draw.eye[0], dy = c->p[1]-g_sm_draw.eye[1];
    c->r = g_sm_draw.radius-wg_sqrt(dx*dx+dy*dy);
}

static void los_smooth_mix(const los_smooth_corner *a, const los_smooth_corner *b, float t, los_smooth_corner *o)
{
    for (u32 k = 0; k < 3; k++) o->p[k] = a->p[k]+(b->p[k]-a->p[k])*t;
    o->v = a->v+(b->v-a->v)*t; o->r = a->r+(b->r-a->r)*t;
}

/* The part of a polygon that is inside the circle (what 0), or hidden (what 1). */
static u32 los_smooth_cut(const los_smooth_corner *in, u32 n, int what, los_smooth_corner *out)
{
    u32 m = 0;
    for (u32 i = 0; i < n; i++) {
        const los_smooth_corner *a = &in[i], *b = &in[(i+1)%n];
        float p = what ? -a->v : a->r, q = what ? -b->v : b->r;
        if (p > 0) out[m++] = *a;
        if ((p > 0) != (q > 0)) los_smooth_mix(a,b,p/(p-q),&out[m++]);
    }
    return m;
}

/* A cell's two triangles, cut along (x,y+1)-(x+1,y) as the whole patches are. stroke: the edge, else the fill. */
static void los_smooth_cell(int x, int y, int stroke, float units)
{
    los_smooth_corner c[4];
    for (u32 i = 0; i < 4; i++) los_smooth_corner_at(x+(int)(i >> 1),y+!(i & 1),&c[i]);      /* a b / c d: (0,1) (0,0) (1,1) (1,0) */
    static const u8 half[2][3] = {{0,3,1},{0,2,3}};
    for (u32 t = 0; t < 2; t++) {
        los_smooth_corner p[3], q[8], r[8];
        for (u32 i = 0; i < 3; i++) p[i] = c[half[t][i]];
        u32 n = los_smooth_cut(p,3,0,q);
        if (n < 3) continue;
        if (stroke) {
            los_smooth_corner end[2]; u32 found = 0;
            for (u32 i = 0; i < n && found < 2; i++) {
                const los_smooth_corner *a = &q[i], *b = &q[(i+1)%n];
                if ((a->v < 0) != (b->v < 0)) los_smooth_mix(a,b,a->v/(a->v-b->v),&end[found++]);
            }
            if (found == 2) los_smooth_strip(end[0].p,end[1].p,units*2,13,units*.8f);
            continue;
        }
        n = los_smooth_cut(q,n,1,r);
        for (u32 i = 1; i+1 < n; i += 2) los_smooth_quad(r[0].p,r[i+2 < n ? i+2 : i+1].p,r[i].p,r[i+1].p);
    }
}

/* 0 nothing to draw, 1 hidden all over, 2 the edge or the circle goes through. Whole patches of 1 grow while the ground
 * under them fits: up to half the mesh's clearance above them, or a dip of half a metre (more when it must be simpler). */
static int los_smooth_flat(int x, int y, int step)
{
    float a = g_sm_at[LOS_SM_AT(x,y)].z, b = g_sm_at[LOS_SM_AT(x+step,y)].z, c = g_sm_at[LOS_SM_AT(x,y+step)].z, d = g_sm_at[LOS_SM_AT(x+step,y+step)].z;
    /* middle and sides first: they usually decide */
    float share = 1.0f/(float)step;
    for (int big = step/2; ; big /= 2) { if (big < 1) break;
    for (int j = 0; j <= step; j += big) for (int i = 0; i <= step; i += big) {
        float u = (float)i*share, v = (float)j*share;
        float above = g_sm_at[LOS_SM_AT(x+i,y+j)].z-(i+j <= step ? a+(b-a)*u+(c-a)*v : d+(c-d)*(1-u)+(b-d)*(1-v));
        if (!(above <= g_sm_draw.lift && above >= -g_sm_draw.dip)) return 0;
    } }
    return 1;
}

static void los_smooth_patch(int x, int y, int step)
{
    int whole = 1, none = 1;
    for (int j = 0; j < step; j++) for (int i = 0; i < step; i++) { u8 c = g_sm_class[LOS_SM_AT(x+i,y+j)]; whole &= c == 1; none &= c != 1; }
    if (none) return;
    if (whole && (step == 1 || los_smooth_flat(x,y,step))) {
        float c[4][3];
        for (u32 i = 0; i < 4; i++) {
            int px = x+(i >> 1 ? step : 0), py = y+(i & 1 ? 0 : step);
            c[i][0] = (float)px*LOS_WORLD_STEP; c[i][1] = (float)py*LOS_WORLD_STEP; c[i][2] = g_sm_at[LOS_SM_AT(px,py)].z;
        }
        los_smooth_quad(c[0],c[1],c[2],c[3]);
        return;
    }
    step /= 2;
    los_smooth_patch(x,y,step); los_smooth_patch(x+step,y,step); los_smooth_patch(x,y+step,step); los_smooth_patch(x+step,y+step,step);
}

/* A grid line along axis 1-axis at coordinate c, over the surface's own triangles; pieces join while they stay close to it. */
typedef struct { float t, z, v; } los_smooth_sample;
static struct { int on; float from[2], to[2], low, high, c, half; u32 axis; } g_sm_line;
static void los_smooth_line_end(void)
{
    if (!g_sm_line.on) return;
    float a[3], b[3];
    a[g_sm_line.axis] = b[g_sm_line.axis] = g_sm_line.c;
    a[1-g_sm_line.axis] = g_sm_line.from[0]; a[2] = g_sm_line.from[1];
    b[1-g_sm_line.axis] = g_sm_line.to[0]; b[2] = g_sm_line.to[1];
    los_smooth_strip(a,b,g_sm_line.half,6,0);
    g_sm_line.on = 0;
}
static void los_smooth_line_add(float t0, float z0, float t1, float z1)
{
    if (!(t1 > t0)) return;
    if (g_sm_line.on && g_sm_line.to[0] == t0) {
        float along = t0-g_sm_line.from[0], least = (z0-6-g_sm_line.from[1])/along, most = (z0+g_sm_draw.dip-g_sm_line.from[1])/along;
        if (least > g_sm_line.low) g_sm_line.low = least;
        if (most < g_sm_line.high) g_sm_line.high = most;
        float slope = (z1-g_sm_line.from[1])/(t1-g_sm_line.from[0]);
        if (slope >= g_sm_line.low && slope <= g_sm_line.high) { g_sm_line.to[0] = t1; g_sm_line.to[1] = z1; return; }
    }
    los_smooth_line_end();
    g_sm_line.on = 1; g_sm_line.low = -1e30f; g_sm_line.high = 1e30f;
    g_sm_line.from[0] = t0; g_sm_line.from[1] = z0; g_sm_line.to[0] = t1; g_sm_line.to[1] = z1;
}
static void los_smooth_line(u32 axis, float c, float half)
{
    float off = c-g_sm_draw.eye[axis], reach = g_sm_draw.radius*g_sm_draw.radius-off*off;
    if (!(reach > 0)) return;
    reach = wg_sqrt(reach);
    float first = g_sm_draw.eye[1-axis]-reach, last = g_sm_draw.eye[1-axis]+reach;
    int across = los_world_floor(c/LOS_WORLD_STEP), from = los_world_floor(first/LOS_WORLD_STEP), to = los_world_floor(last/LOS_WORLD_STEP);
    float share = c/LOS_WORLD_STEP-(float)across;
    g_sm_line.on = 0; g_sm_line.axis = axis; g_sm_line.c = c; g_sm_line.half = half;
    for (int k = from; k <= to; k++) {
        int x = axis ? k : across, y = axis ? across : k;
        u8 kind = g_sm_class[LOS_SM_AT(x,y)];
        if (!kind || kind == 4) { los_smooth_line_end(); continue; }
        /* the cell's corners: p at (0,0), q one across, r one along, s both; the cut runs from q to r */
        u32 p = LOS_SM_AT(x,y), q = axis ? LOS_SM_AT(x,y+1) : LOS_SM_AT(x+1,y), r = axis ? LOS_SM_AT(x+1,y) : LOS_SM_AT(x,y+1), s = LOS_SM_AT(x+1,y+1);
        float g = 1-share;
        los_smooth_sample at[3] = {
            {(float)k*LOS_WORLD_STEP,g_sm_at[p].z*g+g_sm_at[q].z*share,g_sm_now[p].now*g+g_sm_now[q].now*share},
            {((float)k+g)*LOS_WORLD_STEP,g_sm_at[q].z*share+g_sm_at[r].z*g,g_sm_now[q].now*share+g_sm_now[r].now*g},
            {(float)(k+1)*LOS_WORLD_STEP,g_sm_at[r].z*g+g_sm_at[s].z*share,g_sm_now[r].now*g+g_sm_now[s].now*share}};
        for (u32 i = 0; i < 2; i++) {
            los_smooth_sample a = at[i], b = at[i+1];
            if (!(b.t > a.t)) continue;
            if (a.v >= 0 && b.v >= 0) { los_smooth_line_end(); continue; }
            float t0 = a.v < 0 ? 0 : a.v/(a.v-b.v), t1 = b.v < 0 ? 1 : a.v/(a.v-b.v), l = b.t-a.t;
            if (a.t+l*t0 < first) t0 = (first-a.t)/l;
            if (a.t+l*t1 > last) t1 = (last-a.t)/l;
            los_smooth_line_add(t0 == 0 ? a.t : a.t+l*t0,a.z+(b.z-a.z)*t0,t1 == 1 ? b.t : a.t+l*t1,a.z+(b.z-a.z)*t1);
        }
    }
    los_smooth_line_end();
}

/* The circle where the picture ends, over the ground. */
#define LOS_SM_ROUNDS 360
static float los_smooth_ground(float x, float y)
{
    float u = x/LOS_WORLD_STEP, v = y/LOS_WORLD_STEP;
    int i = los_world_floor(u), j = los_world_floor(v);
    u -= (float)i; v -= (float)j;
    u32 a = LOS_SM_AT(i,j), b = LOS_SM_AT(i+1,j), c = LOS_SM_AT(i,j+1), d = LOS_SM_AT(i+1,j+1);
    if (!g_sm_now[a].state || !g_sm_now[b].state || !g_sm_now[c].state || !g_sm_now[d].state) return LOS_WORLD_NONE;
    return u+v <= 1 ? g_sm_at[a].z+(g_sm_at[b].z-g_sm_at[a].z)*u+(g_sm_at[c].z-g_sm_at[a].z)*v
                    : g_sm_at[d].z+(g_sm_at[c].z-g_sm_at[d].z)*(1-u)+(g_sm_at[b].z-g_sm_at[d].z)*(1-v);
}
static void los_smooth_end(float units)
{
    float x = 1, y = 0, was[3] = {0,0,LOS_WORLD_NONE}, r = g_sm_draw.radius-units*2;
    for (u32 i = 0; i <= LOS_SM_ROUNDS; i++) {
        float at[3] = {g_sm_draw.eye[0]+x*r,g_sm_draw.eye[1]+y*r,0}, next = x*.999847695f-y*.0174524064f;
        at[2] = los_smooth_ground(at[0],at[1]);
        if (i && at[2] < LOS_WORLD_NONE && was[2] < LOS_WORLD_NONE) los_smooth_strip(was,at,units*2,13,units*.5f);
        memcpy(was,at,sizeof was);
        y = y*.999847695f+x*.0174524064f; x = next;
    }
}

/* eye: where the circle is drawn around, on its way to the job's. */
static void los_smooth_build(const los_smooth_job *job, const float *eye, const int *centre, int n, los_smooth_picture *to)
{
    const los_smooth_look *look = &job->look;
    g_sm_draw.to = to; g_sm_draw.full = 0; g_sm_draw.radius = job->world.radius;
    g_sm_draw.eye[0] = eye[0]; g_sm_draw.eye[1] = eye[1];
    static const float dip[LOS_SM_COARSE+1] = {40,90,180,350}, lift[LOS_SM_COARSE+1] = {13,16,20,24};
    g_sm_draw.dip = dip[g_sm_coarse]; g_sm_draw.lift = lift[g_sm_coarse];
    to->count = 0; to->id = job->id; to->mode = job->mode; to->session = job->session; to->wider = 1;
    memset(g_sm_class,0,LOS_SM_SIDE*LOS_SM_SIDE);
    u32 edges = 0;
    float inner = job->world.radius > 0 ? job->world.radius*job->world.radius : 0;
    /* Every point is a corner of four cells, and is looked at once: known, hidden and inside the circle, counted in one number. */
    enum { KNOWN = 1, HIDDEN = 8, INSIDE = 64 };
    static u8 corner[2][LOS_SM_SIDE+1];
    for (int y = centre[1]-n; y <= centre[1]+n; y++) {
        u8 *row = corner[y & 1]; const u8 *above = corner[~y & 1];
        float dy = (float)y*LOS_WORLD_STEP-g_sm_draw.eye[1];
        for (int i = 0, x = centre[0]-n; i <= 2*n; i++, x++) {
            u32 a = LOS_SM_AT(x,y);
            float dx = (float)x*LOS_WORLD_STEP-g_sm_draw.eye[0];
            row[i] = (u8)(!g_sm_now[a].state ? 0 : KNOWN+(g_sm_now[a].now < 0 ? HIDDEN : 0)+(dx*dx+dy*dy < inner ? INSIDE : 0));
        }
        if (y > centre[1]-n) for (int i = 0, x = centre[0]-n; i < 2*n; i++, x++) {
            u32 four = (u32)above[i]+above[i+1]+row[i]+row[i+1];
            if ((four & 7) < 4 || !(four & 7*HIDDEN) || four < INSIDE) continue;
            u8 kind = four == 4*(KNOWN+HIDDEN+INSIDE) ? 1 : 2;
            g_sm_class[LOS_SM_AT(x,y-1)] = kind;
            if (kind == 2 && edges < LOS_SM_EDGES) g_sm_edge[edges++] = (u32)(x+32768) << 16 | ((u32)(y-1+32768) & 0xFFFF);
        }
    }
    /* The edge and the circle at the end have their place whatever else there is. */
    u32 room = LOS_SM_QUADS > 2*edges+LOS_SM_ROUNDS ? LOS_SM_QUADS-2*edges-LOS_SM_ROUNDS : 0;
    g_sm_draw.most = room;
    g_sm_draw.colour = (look->opacity*48+50)/100 << 24 | (look->grid & 0xFFFFFF);
    int bx = los_world_floor((float)(centre[0]-n)/LOS_SM_BLOCK)*LOS_SM_BLOCK, by = los_world_floor((float)(centre[1]-n)/LOS_SM_BLOCK)*LOS_SM_BLOCK;
    for (int y = by; y < centre[1]+n; y += LOS_SM_BLOCK) for (int x = bx; x < centre[0]+n; x += LOS_SM_BLOCK) {
        /* at the rim a block reaches past the lattice, where it would meet the other side's points */
        if (x < centre[0]-n || y < centre[1]-n || x+LOS_SM_BLOCK > centre[0]+n || y+LOS_SM_BLOCK > centre[1]+n) {
            for (int j = y; j < y+LOS_SM_BLOCK; j++) for (int i = x; i < x+LOS_SM_BLOCK; i++)
                if (i >= centre[0]-n && j >= centre[1]-n && i < centre[0]+n && j < centre[1]+n) los_smooth_patch(i,j,1);
        } else los_smooth_patch(x,y,LOS_SM_BLOCK);
    }
#define LOS_SM_EDGE_X(i) ((int)(g_sm_edge[i] >> 16)-32768)
#define LOS_SM_EDGE_Y(i) ((int)(g_sm_edge[i] & 0xFFFF)-32768)
    for (u32 i = 0; i < edges; i++) los_smooth_cell(LOS_SM_EDGE_X(i),LOS_SM_EDGE_Y(i),0,look->units);
    /* Too much for the buffer: simpler ground first, then lines twice as far apart. */
    if (g_sm_draw.full && g_sm_coarse < LOS_SM_COARSE) { g_sm_coarse++; los_smooth_build(job,eye,centre,n,to); return; }
    u32 filled = to->count;
    for (float spacing = look->units*(float)look->metres; spacing > 0 && to->wider <= 16; spacing *= 2, to->wider *= 2) {
        g_sm_draw.full = 0; to->count = filled;
        g_sm_draw.colour = (look->opacity*160+50)/100 << 24 | (look->grid & 0xFFFFFF);
        for (u32 axis = 0; axis < 2; axis++)
            for (int line = los_world_floor((g_sm_draw.eye[axis]-g_sm_draw.radius)/spacing)+1; (float)line*spacing < g_sm_draw.eye[axis]+g_sm_draw.radius && !g_sm_draw.full; line++)
                los_smooth_line(axis,(float)line*spacing,look->units);
        if (!g_sm_draw.full) break;
        if (g_sm_coarse < LOS_SM_COARSE) { g_sm_coarse++; los_smooth_build(job,eye,centre,n,to); return; }
        to->count = filled;
    }
    g_sm_draw.most = LOS_SM_QUADS;
    g_sm_draw.colour = 0xFF000000u | (look->edge & 0xFFFFFF);
    for (u32 i = 0; i < edges; i++) los_smooth_cell(LOS_SM_EDGE_X(i),LOS_SM_EDGE_Y(i),1,look->units);
    if (look->end) los_smooth_end(look->units);
}

/* ---- the threads ---- */

static HANDLE g_sm_sight_event, g_sm_help_event[LOS_SM_THREADS-2];
static u32 los_smooth_threads(void) { return g_los_threads < 1 ? 1 : g_los_threads > LOS_SM_THREADS ? LOS_SM_THREADS : g_los_threads; }
/* Whoever works out the sight now. */
static void los_smooth_wake(void) { SetEvent(los_smooth_threads() > 1 ? g_sm_sight_event : g_smooth_event); }

/* One function over all its parts: the helpers take one each, the rest is done here. */
static void (*volatile g_sm_part_of)(u32, u32);
static volatile u32 g_sm_part_count, g_sm_part_left;
/* Until every helper is done. They started together and have as much to do each: a short wait. */
static void los_smooth_together(void)
{
    for (u32 spins = 0; __sync_fetch_and_add(&g_sm_part_left,0); spins++) { if (spins > 2000) Sleep(0); else __asm__ volatile("pause"); }
}
static void los_smooth_share(void (*what)(u32, u32), u32 parts)
{
    u32 help = parts-1;
    g_sm_part_of = what; g_sm_part_count = parts; g_sm_part_left = help;
    __sync_synchronize();
    for (u32 i = 0; i < help; i++) SetEvent(g_sm_help_event[i]);
    what(0,parts);
    los_smooth_together();
}
static u32 WINAPI los_smooth_helper(void *which)
{
    u32 k = (u32)(__UINTPTR_TYPE__)which;
    for (;;) {
        WaitForSingleObject(g_sm_help_event[k-1],0xFFFFFFFFu);
        WG_GUARD(WF_LOS) { g_sm_part_of(k,g_sm_part_count); }
        __sync_fetch_and_sub(&g_sm_part_left,1);       /* after a fault too: the other one waits for it */
    }
    return 0;
}

static void los_smooth_report(void)
{
    static u32 said;
    u32 now = GetTickCount(), n = g_sm_stat.rounds, k = g_sm_stat.sights ? g_sm_stat.sights : 1;
    if (!g_sm_stat.from) g_sm_stat.from = now | 1;
    if ((int)(now-g_sm_stat.from) < 10000 || n < 20) return;
    if (said++ < 60 || g_log_level == LOG_FULL) {
        sbuf b = SBUF(560);
        sb_s(&b,"dui: LOS smooth: threads "); sb_u(&b,los_smooth_threads()); sb_s(&b,"; "); sb_u(&b,n); sb_s(&b," pictures in s "); sb_f(&b,(float)(now-g_sm_stat.from)/1000,1);
        sb_s(&b,", us each "); sb_u(&b,g_sm_stat.mesh/n); sb_s(&b,", the longest "); sb_u(&b,g_sm_stat.most); sb_s(&b,", the longest wait ms "); sb_u(&b,g_sm_stat.gap);
        sb_s(&b,"; "); sb_u(&b,g_sm_stat.sights); sb_s(&b," sights, us each: lines "); sb_u(&b,g_sm_stat.lines/k); sb_s(&b,", points "); sb_u(&b,g_sm_stat.points/k); sb_s(&b,", the longest "); sb_u(&b,g_sm_stat.slow);
        sb_s(&b,"; quads at most "); sb_u(&b,g_sm_stat.quads); if (g_sm_coarse) { sb_s(&b," (ground simpler by "); sb_u(&b,(u32)g_sm_coarse); sb_s(&b,")"); }
        sb_s(&b,"; of "); sb_u(&b,g_sm_stat.asked); sb_s(&b," points checked with the game "); sb_u(&b,g_sm_stat.seen); sb_s(&b," wrongly visible, "); sb_u(&b,g_sm_stat.hidden);
        sb_s(&b," wrongly hidden; zone cells changed "); sb_u(&b,g_world.changed); sb_s(&b,", smokes "); sb_u(&b,g_sm_sight[g_sm_drawn].job.world.smokes);
        sb_log(&b);
    }
    memset(&g_sm_stat,0,sizeof g_sm_stat);
}

/* What one more eye saw, joined with the others': the best any of them has of a point. */
static short *g_sm_best;
static void los_smooth_join(los_smooth_sight *to, int first, int last)
{
    for (int y = to->centre[1]-to->n; y <= to->centre[1]+to->n; y++) for (int x = to->centre[0]-to->n; x <= to->centre[0]+to->n; x++) {
        u32 i = LOS_SM_AT(x,y); los_smooth_point *p = &to->point[i];
        if (p->raw != 1 && p->raw != 2) continue;
        short has = p->want ? p->want : 1;
        if (p->raw == 2) has = (short)-has;
        if (first || has > g_sm_best[i]) g_sm_best[i] = has;
        if (last) { p->raw = g_sm_best[i] > 0 ? 1 : 2; p->want = g_sm_best[i] > 0 ? g_sm_best[i] : (short)-g_sm_best[i]; }
    }
}

static u32 g_sm_taken; static int g_sm_first = 1;
/* The newest request worked out into the sight that is not drawn from. 1: it has to wait, come again. The world's lock is held. */
static int los_smooth_see(void)
{
    static los_smooth_job next, last; static const los_smooth_sight *made;
    if (g_world_zones == LOS_ZONES_ASKED) { los_world_draw_zones(); g_world_zones = LOS_ZONES_DONE; }
    if (!g_world.ready) { g_sm_first = 1; return 0; }
    if (g_sm_taken == g_sm_asked_n) return 0;
    if (g_sm_ready) return 1;
    if (!__sync_bool_compare_and_swap(&g_smooth_lock,0,GetCurrentThreadId())) return 1;
    next = g_sm_asked; g_sm_taken = g_sm_asked_n;
    __sync_lock_release(&g_smooth_lock);
    if (g_sm_first || memcmp(&next,&last,__builtin_offsetof(los_smooth_job,check))) {
        long long start, middle, end;
        los_smooth_sight *to = &g_sm_sight[!g_sm_drawn];
        u32 parts = los_smooth_threads() > 2 ? los_smooth_threads()-1 : 1;
        g_sm_first = 1;             /* until it is done: a fault leaves the lines half made */
        to->job = last = next;
        const los_world_job *job = &to->job.world;
        for (u32 i = 0; i < 2; i++) to->centre[i] = los_world_floor(job->eye[i]/LOS_WORLD_STEP+.5f);
        to->n = (int)(job->radius/LOS_WORLD_STEP)+3;
        if (to->n > LOS_SM_SIDE/2-1) to->n = LOS_SM_SIDE/2-1;
        g_sm_part.to = to;
        static los_world_job one;            /* as one of a squad's eyes has it */
        u32 a = 0, b = 0;
        for (u32 eye = 0; eye < (next.eyes ? next.eyes : 1); eye++) {
            g_sm_see = job;
            if (next.eyes) {
                one = *job;
                memcpy(one.eye,next.eye[eye],sizeof one.eye);
                one.radius += next.apart;
                if (one.radius > LOS_WORLD_STEP*(LOS_WORLD_RUNG-2)) one.radius = LOS_WORLD_STEP*(LOS_WORLD_RUNG-2);
                g_sm_see = &one;
            }
            QueryPerformanceCounter(&start);
            los_smooth_share(los_smooth_lines,parts);
            QueryPerformanceCounter(&middle);
            g_sm_part.step = (int)next.step; g_sm_part.stage = next.step < 2 ? LOS_SM_ALL : LOS_SM_SECOND; los_smooth_share(los_smooth_points,parts);
            /* closer and closer between them */
            for (g_sm_part.stage = LOS_SM_BETWEEN; g_sm_part.step > 1; g_sm_part.step /= 2) los_smooth_share(los_smooth_points,parts);
            g_sm_part.stage = LOS_SM_SEARCH; los_smooth_share(los_smooth_points,parts);
            for (u32 k = 1; k < parts; k++) {
                int y = to->centre[1]-to->n+(2*to->n+1)*(int)k/(int)parts-1;
                for (int x = to->centre[0]-to->n; x <= to->centre[0]+to->n; x++) los_smooth_edge(job,to->point,x,y,1);
            }
            if (next.eyes) los_smooth_join(to,eye == 0,eye+1 == next.eyes);
            QueryPerformanceCounter(&end);
            a += los_elapsed_us(start,middle); b += los_elapsed_us(middle,end);
        }
        made = to;
        g_sm_first = 0;
        g_sm_stat.lines += a; g_sm_stat.points += b; g_sm_stat.sights++;
        if (a+b > g_sm_stat.slow) g_sm_stat.slow = a+b;
        __sync_synchronize();
        g_sm_ready = 1;
    }
    for (u32 i = 0; i < LOS_SM_CHECKS; i++) {
        if (!next.check[i].real) continue;
        const float *p = next.check[i].at;
        u32 state = last.eyes ? made->point[LOS_SM_AT(los_world_floor(p[0]/LOS_WORLD_STEP+.5f),los_world_floor(p[1]/LOS_WORLD_STEP+.5f))].raw : los_world_state(&last.world,p[0]-last.world.eye[0],p[1]-last.world.eye[1],p[2]+g_los_ground_offset[2]);
        if (state != 1 && state != 2) continue;
        g_sm_stat.asked++;
        if (state != next.check[i].real) { if (state == 1) g_sm_stat.seen++; else g_sm_stat.hidden++; }
    }
    return 0;
}
static int los_smooth_see_locked(void)
{
    int again = !WG_FEATURE_OFF(WF_LOS);       /* after a fault, once more; switched off by them, no more */
    u32 me = GetCurrentThreadId();
    if (!__sync_bool_compare_and_swap(&g_world_lock,0,me)) return 1;
    WG_GUARD(WF_LOS) { again = los_smooth_see(); }
    los_smooth_together();      /* after a fault here the helpers may still be at it; the next round counts them anew */
    if (g_world_zones == LOS_ZONES_ASKED) g_world_zones = LOS_ZONES_BY_POINT;      /* it faulted */
    __sync_lock_release(&g_world_lock);
    return again;
}

/* One picture, when there is a way to go: 1 when another is due although nothing new comes. */
static struct { int going; u32 last, got, until; float eye[2]; } g_sm_way;
static int los_smooth_draw(void)
{
    u32 now = GetTickCount(); int on_the_way = g_sm_way.going;
    if (g_sm_ready) {
        u32 other = !g_sm_drawn, ago = now-g_sm_way.got;
        const los_smooth_job *is = &g_sm_sight[g_sm_drawn].job, *will = &g_sm_sight[other].job;
        int fresh = !g_sm_at || is->id != will->id || is->mode != will->mode || is->session != will->session || g_sm_first;
        g_sm_drawn = other; g_sm_at = g_sm_sight[other].point;
        __sync_synchronize();
        g_sm_ready = 0;                       /* the other may be filled again */
        if (los_smooth_threads() > 1) SetEvent(g_sm_sight_event);
        if (!g_sm_way.going) g_sm_way.last = now-LOS_SM_ROUND;       /* from rest the way begins now */
        g_sm_way.got = now; g_sm_way.until = now+(ago < LOS_SM_LEAST ? LOS_SM_LEAST : ago > LOS_SM_LONGEST ? LOS_SM_LONGEST : ago)+LOS_SM_ROUND;
        g_sm_way.going = 1;
        if (fresh) { g_sm_coarse = 0; g_sm_way.until = now; for (u32 i = 0; i < LOS_SM_SIDE*LOS_SM_SIDE; i++) g_sm_now[i].state = 0; }
    }
    if (!g_sm_way.going) return 0;
    const los_smooth_sight *s = &g_sm_sight[g_sm_drawn];
    long long start, end;
    QueryPerformanceCounter(&start);
    int left = (int)(g_sm_way.until-g_sm_way.last), step = (int)(now-g_sm_way.last);
    float share = (int)(g_sm_way.until-now) <= 0 || left <= 0 ? 1 : step <= 0 ? 0 : (float)step/(float)left;
    if (step > (int)g_sm_stat.gap && on_the_way) g_sm_stat.gap = (u32)step;
    g_sm_way.last = now; g_sm_way.going = share < 1;
    los_smooth_follow(s->centre,s->n,share);
    for (u32 k = 0; k < 2; k++) g_sm_way.eye[k] = share >= 1 ? s->job.world.eye[k] : g_sm_way.eye[k]+(s->job.world.eye[k]-g_sm_way.eye[k])*share;
    /* Never further behind than the points round the circle reach: the mouse can jump half a map, and the circle was then left
     * behind by what it is around (recording of 2027-01-01). */
    float off[2] = {g_sm_way.eye[0]-s->job.world.eye[0],g_sm_way.eye[1]-s->job.world.eye[1]}, behind = off[0]*off[0]+off[1]*off[1];
    if (behind > LOS_WORLD_STEP*LOS_WORLD_STEP) {
        float keep = LOS_WORLD_STEP/wg_sqrt(behind);
        for (u32 k = 0; k < 2; k++) g_sm_way.eye[k] = s->job.world.eye[k]+off[k]*keep;
    }
    u32 back = 0;
    while (g_sm_front == back+1 || g_sm_reading == back+1) back++;      /* three pictures: one is always free */
    los_smooth_build(&s->job,g_sm_way.eye,s->centre,s->n,&g_sm_picture[back]);
    __sync_synchronize();
    g_sm_front = back+1;
    __sync_synchronize();
    QueryPerformanceCounter(&end);
    u32 all = los_elapsed_us(start,end);
    g_sm_stat.mesh += all; g_sm_stat.rounds++;
    if (all > g_sm_stat.most) g_sm_stat.most = all;
    if (g_sm_picture[back].count > g_sm_stat.quads) g_sm_stat.quads = g_sm_picture[back].count;
    los_smooth_report();
    return g_sm_way.going;
}

static u32 WINAPI los_smooth_sights(void *unused)
{
    (void)unused;
    for (;;) {
        WaitForSingleObject(g_sm_sight_event,0xFFFFFFFFu);
        /* Nothing to do for it with one thread; a request left over is the other's. */
        u32 start = GetTickCount();
        for (int again = 1; again && los_smooth_threads() > 1;) { again = !g_sm_ready && los_smooth_see_locked(); if (again) Sleep(1); }
        if (g_sm_ready) SetEvent(g_smooth_event);
        u32 took = GetTickCount()-start;
        if (took < LOS_SM_PERIOD) Sleep(LOS_SM_PERIOD-took);
    }
    return 0;
}

static u32 WINAPI los_smooth_main(void *unused)
{
    (void)unused;
    for (int due = 0;;) {
        if (!due) WaitForSingleObject(g_smooth_event,0xFFFFFFFFu);
        u32 start = GetTickCount();
        due = 0;
        if (los_smooth_threads() == 1) due = los_smooth_see_locked();
        WG_GUARD(WF_LOS) { due |= los_smooth_draw(); }
        u32 took = GetTickCount()-start;
        Sleep(took < LOS_SM_ROUND ? LOS_SM_ROUND-took : 1);
    }
    return 0;
}

static int los_smooth_thread(void)
{
    if (g_smooth_tried) return g_smooth_event != 0;
    g_smooth_tried = 1;
    const u32 points = LOS_SM_SIDE*LOS_SM_SIDE;
    int ok = 1;
    for (u32 i = 0; i < 2; i++) ok &= (g_sm_sight[i].point = VirtualAlloc(0,points*(u32)sizeof(los_smooth_point),0x3000,4)) != 0;
    ok &= (g_sm_now = VirtualAlloc(0,points*(u32)sizeof *g_sm_now,0x3000,4)) != 0;
    ok &= (g_sm_best = VirtualAlloc(0,points*2,0x3000,4)) != 0;
    ok &= (g_sm_class = VirtualAlloc(0,points,0x3000,4)) != 0;
    ok &= (g_sm_edge = VirtualAlloc(0,LOS_SM_EDGES*4,0x3000,4)) != 0;
    for (u32 i = 0; i < 3; i++) {
        ok &= (g_sm_picture[i].quad = VirtualAlloc(0,LOS_SM_QUADS*(u32)sizeof(los_recorded_quad),0x3000,4)) != 0;
        ok &= (g_sm_picture[i].box = VirtualAlloc(0,LOS_SM_QUADS/64*24,0x3000,4)) != 0;
    }
    if (!ok) {      /* a 32-bit game may be short of room: give back what there was */
        for (u32 i = 0; i < 3; i++) { if (g_sm_picture[i].quad) VirtualFree(g_sm_picture[i].quad,0,0x8000); if (g_sm_picture[i].box) VirtualFree(g_sm_picture[i].box,0,0x8000); g_sm_picture[i].quad = 0; g_sm_picture[i].box = 0; }
        for (u32 i = 0; i < 2; i++) { if (g_sm_sight[i].point) VirtualFree(g_sm_sight[i].point,0,0x8000); g_sm_sight[i].point = 0; }
        if (g_sm_now) VirtualFree(g_sm_now,0,0x8000);
        g_sm_now = 0;
    }
    /* All of them from the start, asleep: how many work is a matter of whom is woken. */
    ok = ok && (g_sm_sight_event = CreateEventA(0,0,0,0)) != 0;
    for (u32 i = 0; i < LOS_SM_THREADS-2; i++) ok = ok && (g_sm_help_event[i] = CreateEventA(0,0,0,0)) != 0;
    HANDLE event = ok ? CreateEventA(0,0,0,0) : 0;
    g_smooth_event = event;
    for (u32 i = 0; i < LOS_SM_THREADS && g_smooth_event; i++) {
        HANDLE thread = CreateThread(0,0,i == 0 ? los_smooth_main : i == 1 ? los_smooth_sights : los_smooth_helper,i > 1 ? (void *)(__UINTPTR_TYPE__)(i-1) : 0,0,0);
        if (thread) CloseHandle(thread); else g_smooth_event = 0;
    }
    log_s(g_smooth_event ? "dui: LOS smooth: threads started\n" : "dui: LOS smooth: off (no memory or no thread)\n");
    return g_smooth_event != 0;
}

/* The game's thread: asks for the picture around this eye. 0: not possible here or not yet, the grid is to be used. */
static int los_smooth_submit(const los_ground_context *g, u32 id, u32 mode, float radius)
{
    if (!g_los_smooth || !g_los_world_ok || !g_smooth_event || !g->obstacles || !(radius > LOS_WORLD_STEP) || radius > LOS_WORLD_STEP*(LOS_SM_SIDE/2-2)) return 0;
    if (!g_world.ready) return 0;
    if (!los_world_covers(g->eye,radius > LOS_WORLD_NEAR ? LOS_WORLD_NEAR : radius)) { g_world_wants = GetTickCount() | 1; memcpy(g_world_wanted,g->eye,sizeof g_world_wanted); return 0; }
    static const void *battle;
    u32 now = GetTickCount();
    if (now-g_sm_tick >= LOS_SM_FRESH || battle != g_los_battle) { battle = g_los_battle; g_sm_session++; }
    __sync_synchronize();
    g_sm_id = id; g_sm_tick = now;
    if (!__sync_bool_compare_and_swap(&g_smooth_lock,0,GetCurrentThreadId())) return 1;      /* next time */
    los_smooth_job *job = &g_sm_asked;
    memset(job,0,sizeof *job);
    los_world_fill(&job->world,g,radius);
    job->look = (los_smooth_look){g_los_overlay_opacity,g_los_overlay_grid_metres,g_co[CO_GRID],g_co[CO_EDGE],(u32)(g_los_end_ring != 0),los_units_per_metre()};
    job->id = id; job->mode = mode; job->session = g_sm_session; job->step = g_los_precision >= LOS_HIGH ? 1 : g_los_precision == LOS_MEDIUM ? 2 : 4;
    job->world.spokes /= job->step;
    if (g->garrison.count) {                 /* picked anew only for another building, or when a position is lost */
        static los_garrison of; static float eye[LOS_EYES_MOST][3], apart, from[2]; static u32 n;
        if (!n || !los_garrison_equal(&of,&g->garrison) || from[0] != g->eye[0] || from[1] != g->eye[1]) { of = g->garrison; from[0] = g->eye[0]; from[1] = g->eye[1]; n = los_eyes_pick(&of,g->eye,eye,&apart); }
        job->eyes = n; job->apart = apart; memcpy(job->eye,eye,n*sizeof eye[0]);
    }
    static u32 seed = 7;
    for (u32 i = 0; i < (g->garrison.count ? 1u : LOS_SM_CHECKS); i++) {        /* one such answer takes a ray from every position */
        float d[2];
        for (u32 k = 0; k < 2; k++) { seed = seed*1664525u+1013904223u; d[k] = ((float)(seed >> 8)/8388608.0f-1)*radius; }
        int x = los_world_floor((g->eye[0]+d[0])/LOS_WORLD_STEP), y = los_world_floor((g->eye[1]+d[1])/LOS_WORLD_STEP);
        u32 w = (u32)(x-g_world.first[0]), h = (u32)(y-g_world.first[1]);
        if (d[0]*d[0]+d[1]*d[1] > radius*radius*.98f || w >= g_world.w || h >= g_world.h || g_world_height[h*g_world.w+w] >= LOS_WORLD_NONE) continue;
        float *p = job->check[i].at;
        p[0] = (float)x*LOS_WORLD_STEP; p[1] = (float)y*LOS_WORLD_STEP; p[2] = g_world_height[h*g_world.w+w];
        u32 real = los_ground_classify(g,p,g_los_ground_offset);
        job->check[i].real = real < 3 ? real : 0;
    }
    g_sm_asked_n++;
    __sync_lock_release(&g_smooth_lock);
    los_smooth_wake();
    return 1;
}
/* Whether a picture is what is asked for now. */
static int los_smooth_current(const los_smooth_picture *p, u32 id, u32 mode) { return p->id == id && p->mode == mode && p->session == g_sm_session; }
static void los_smooth_stop(void) { g_sm_id = 0xFFFFFFFFu; }
static int los_smooth_shown(u32 id) { return g_sm_id == id && id != 0xFFFFFFFFu && GetTickCount()-g_sm_tick < LOS_SM_FRESH; }
#endif
