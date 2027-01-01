/* Smooth line of sight: the hidden ground as one surface whose edge glides, from the copy of the world (los_world.h).
 *
 * A thread of its own works in rounds, up to about 80 a second while anything moves:
 *  1. every direction and every lattice point around the eye, seen or hidden, from the copy (about 10 ms for 3500 m);
 *  2. how far each point lies from the edge, in lattice steps: found between neighbours that differ, +1 deep in sight, -1
 *     deep in the hidden ground. The edge is where that is 0, so it does not follow the lattice;
 *  3. what is drawn follows those distances within about a tenth of a second instead of jumping to them;
 *  4. fill, grid lines and edge as finished quads, for the render thread to copy (los_record.h).
 * It sleeps once nothing changes. The game's thread only hands over the eye, the unit's values and the smoke, and a few
 * points with the game's own answers to compare with. The lattice is the world's, so it stays put under a moving unit.
 * Garrisons (many eyes) and places outside the copy are left to the grid of los_fan.h. */
#ifndef WGMOD_LOS_SMOOTH_H
#define WGMOD_LOS_SMOOTH_H
IMPORT void WINAPI Sleep(u32);
#define LOS_SM_SIDE     512             /* the lattice wraps round: a radius takes 2*255 points */
#define LOS_SM_AT(x,y)  ((((u32)(y)) & (LOS_SM_SIDE-1))*LOS_SM_SIDE+(((u32)(x)) & (LOS_SM_SIDE-1)))
#define LOS_SM_BLOCK    16
#define LOS_SM_QUADS    (2560*64)
#define LOS_SM_COARSE   3               /* steps of simpler ground when a picture does not fit */
#define LOS_SM_EDGES    65536
#define LOS_SM_CHECKS   4
#define LOS_SM_FOLLOW   70.0f           /* ms: what is drawn covers two thirds of the way in this time */
#define LOS_SM_ROUND    12              /* ms: a round starts at most this often */
#define LOS_SM_FRESH    400             /* ms without a new request: nothing is drawn */

typedef struct { float p[4][3]; u32 colour; } los_recorded_quad;
typedef struct { u32 opacity, metres, grid, edge; float units; } los_smooth_look;
typedef struct {
    los_world_job world;
    los_smooth_look look;
    u32 id, mode;
    struct { float at[3]; u32 real; } check[LOS_SM_CHECKS];      /* last: not part of what makes two requests differ */
} los_smooth_job;
typedef struct { los_recorded_quad *quad; float (*box)[2][3]; u32 count, id, mode, wider; } los_smooth_picture;

static los_smooth_job g_sm_asked, g_sm_job;      /* under g_smooth_lock; the thread's own */
static volatile u32 g_smooth_lock, g_sm_asked_n;
static volatile u32 g_sm_id = 0xFFFFFFFFu, g_sm_tick;      /* whom the picture is for, and the last request */
static los_smooth_picture g_sm_picture[3];
static volatile u32 g_sm_front, g_sm_reading;              /* +1; 0 none */
static struct { u32 raw, state; float z, want, now; } *g_sm_point;
static u8 *g_sm_class; static u32 *g_sm_edge;
static int g_smooth_tried;
static struct { u32 rounds, lines, points, mesh, most, quads, asked, seen, hidden, from, busy; } g_sm_stat;

/* ---- what is where ---- */

/* 1 seen, 2 hidden. Past the circle a point stands for the one on it in the same direction. */
static u32 los_smooth_state(const los_world_job *job, float x, float y, float z)
{
    float flat = x*x+y*y;
    if (flat > job->radius*job->radius) {
        float share = job->radius/wg_sqrt(flat), ground;
        x *= share; y *= share; ground = los_world_height(job->eye[0]+x,job->eye[1]+y);
        if (ground < LOS_WORLD_NONE) z = ground+g_los_ground_offset[2];
    }
    return los_world_state(job,x,y,z) == 2 ? 2 : 1;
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

/* raw: 0 off the circle, 1 seen, 2 hidden, 3 no ground. want: the distance from the edge. */
static void los_smooth_points(const los_world_job *job, const int *centre, int n)
{
    float guard = job->radius+1.5f*LOS_WORLD_STEP;
    guard *= guard;
    for (int y = centre[1]-n; y <= centre[1]+n; y++) for (int x = centre[0]-n; x <= centre[0]+n; x++) {
        u32 at = LOS_SM_AT(x,y);
        float dx = (float)x*LOS_WORLD_STEP-job->eye[0], dy = (float)y*LOS_WORLD_STEP-job->eye[1];
        g_sm_point[at].raw = 0;
        if (dx*dx+dy*dy > guard) continue;
        u32 i = (u32)(x-g_world.first[0]), j = (u32)(y-g_world.first[1]);
        float z = i < g_world.w && j < g_world.h ? g_world_height[j*g_world.w+i] : LOS_WORLD_NONE;
        if (z >= LOS_WORLD_NONE) { g_sm_point[at].raw = 3; continue; }
        g_sm_point[at].z = z;
        g_sm_point[at].raw = los_smooth_state(job,dx,dy,z+g_los_ground_offset[2]);
        g_sm_point[at].want = 1;
    }
    for (int y = centre[1]-n; y <= centre[1]+n; y++) for (int x = centre[0]-n; x <= centre[0]+n; x++) {
        u32 a = LOS_SM_AT(x,y), s = g_sm_point[a].raw;
        if (s != 1 && s != 2) continue;
        for (int k = 0; k < 2; k++) {
            if ((k ? y : x) == centre[k]+n) continue;
            u32 b = k ? LOS_SM_AT(x,y+1) : LOS_SM_AT(x+1,y);
            if (g_sm_point[b].raw+s != 3) continue;
            float f = los_smooth_between(job,x,y,x+!k,y+k,g_sm_point[a].z,g_sm_point[b].z,s);
            if (f < g_sm_point[a].want) g_sm_point[a].want = f;
            if (1-f < g_sm_point[b].want) g_sm_point[b].want = 1-f;
        }
    }
    for (int y = centre[1]-n; y <= centre[1]+n; y++) for (int x = centre[0]-n; x <= centre[0]+n; x++) {
        u32 a = LOS_SM_AT(x,y);
        if (g_sm_point[a].raw == 2) g_sm_point[a].want = -g_sm_point[a].want;
    }
}

/* What is drawn goes part of the way to what should be; points that were not there before start right. 1: not there yet. */
static int los_smooth_follow(const int *centre, int n, float share)
{
    int moving = 0;
    for (int y = centre[1]-n; y <= centre[1]+n; y++) for (int x = centre[0]-n; x <= centre[0]+n; x++) {
        u32 a = LOS_SM_AT(x,y), key = (u32)(x+32768) << 16 | ((u32)(y+32768) & 0xFFFF);
        if (g_sm_point[a].raw != 1 && g_sm_point[a].raw != 2) { g_sm_point[a].state = 0; continue; }
        float rest = g_sm_point[a].want-g_sm_point[a].now;
        if (g_sm_point[a].state != key || (rest < .02f && rest > -.02f)) { g_sm_point[a].now = g_sm_point[a].want; g_sm_point[a].state = key; }
        else { g_sm_point[a].now += rest*share; moving = 1; }
    }
    return moving;
}

/* ---- the picture ---- */

typedef struct { float p[3], v, r; } los_smooth_corner;       /* v: from the edge, below 0 hidden; r: inside the circle */
static struct { los_smooth_picture *to; u32 colour; int full; float eye[2], radius, dip, lift; } g_sm_draw;
static int g_sm_coarse;       /* kept from picture to picture, or the ground would flicker between two shapes */

static void los_smooth_quad(const float *a, const float *b, const float *c, const float *d)
{
    los_smooth_picture *o = g_sm_draw.to;
    if (o->count == LOS_SM_QUADS) { g_sm_draw.full = 1; return; }
    u32 at = o->count++;
    los_recorded_quad *q = &o->quad[at];
    float (*box)[3] = o->box[at/64];
    const float *p[4] = {a,b,c,d};
    if (at%64 == 0) for (u32 k = 0; k < 3; k++) box[0][k] = box[1][k] = a[k];
    for (u32 i = 0; i < 4; i++) for (u32 k = 0; k < 3; k++) {
        float v = p[i][k];
        q->p[i][k] = v;
        if (v < box[0][k]) box[0][k] = v;
        if (v > box[1][k]) box[1][k] = v;
    }
    q->colour = g_sm_draw.colour;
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
    c->p[0] = (float)x*LOS_WORLD_STEP; c->p[1] = (float)y*LOS_WORLD_STEP; c->p[2] = g_sm_point[a].z;
    c->v = g_sm_point[a].now;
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
    float a = g_sm_point[LOS_SM_AT(x,y)].z, b = g_sm_point[LOS_SM_AT(x+step,y)].z, c = g_sm_point[LOS_SM_AT(x,y+step)].z, d = g_sm_point[LOS_SM_AT(x+step,y+step)].z;
    /* middle and sides first: they usually decide */
    float share = 1.0f/(float)step;
    for (int big = step/2; ; big /= 2) { if (big < 1) break;
    for (int j = 0; j <= step; j += big) for (int i = 0; i <= step; i += big) {
        float u = (float)i*share, v = (float)j*share;
        float above = g_sm_point[LOS_SM_AT(x+i,y+j)].z-(i+j <= step ? a+(b-a)*u+(c-a)*v : d+(c-d)*(1-u)+(b-d)*(1-v));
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
            c[i][0] = (float)px*LOS_WORLD_STEP; c[i][1] = (float)py*LOS_WORLD_STEP; c[i][2] = g_sm_point[LOS_SM_AT(px,py)].z;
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
            {(float)k*LOS_WORLD_STEP,g_sm_point[p].z*g+g_sm_point[q].z*share,g_sm_point[p].now*g+g_sm_point[q].now*share},
            {((float)k+g)*LOS_WORLD_STEP,g_sm_point[q].z*share+g_sm_point[r].z*g,g_sm_point[q].now*share+g_sm_point[r].now*g},
            {(float)(k+1)*LOS_WORLD_STEP,g_sm_point[r].z*g+g_sm_point[s].z*share,g_sm_point[r].now*g+g_sm_point[s].now*share}};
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

static void los_smooth_build(const los_smooth_job *job, const int *centre, int n, los_smooth_picture *to)
{
    const los_smooth_look *look = &job->look;
    g_sm_draw.to = to; g_sm_draw.full = 0; g_sm_draw.radius = job->world.radius;
    g_sm_draw.eye[0] = job->world.eye[0]; g_sm_draw.eye[1] = job->world.eye[1];
    static const float dip[LOS_SM_COARSE+1] = {40,90,180,350}, lift[LOS_SM_COARSE+1] = {13,16,20,24};
    g_sm_draw.dip = dip[g_sm_coarse]; g_sm_draw.lift = lift[g_sm_coarse];
    to->count = 0; to->id = job->id; to->mode = job->mode; to->wider = 1;
    memset(g_sm_class,0,LOS_SM_SIDE*LOS_SM_SIDE);
    u32 edges = 0;
    float inner = job->world.radius > 0 ? job->world.radius*job->world.radius : 0;
    for (int y = centre[1]-n; y < centre[1]+n; y++) for (int x = centre[0]-n; x < centre[0]+n; x++) {
        u32 hidden = 0, inside = 0, known = 0;
        for (int i = 0; i < 4; i++) {
            u32 a = LOS_SM_AT(x+(i & 1),y+(i >> 1));
            if (!g_sm_point[a].state) break;
            float dx = (float)(x+(i & 1))*LOS_WORLD_STEP-g_sm_draw.eye[0], dy = (float)(y+(i >> 1))*LOS_WORLD_STEP-g_sm_draw.eye[1];
            known++; hidden += g_sm_point[a].now < 0; inside += dx*dx+dy*dy < inner;
        }
        if (known < 4 || !hidden || !inside) continue;
        u8 kind = hidden == 4 && inside == 4 ? 1 : 2;
        g_sm_class[LOS_SM_AT(x,y)] = kind;
        if (kind == 2 && edges < LOS_SM_EDGES) g_sm_edge[edges++] = (u32)(x+32768) << 16 | ((u32)(y+32768) & 0xFFFF);
    }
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
    /* Too much for the buffer: simpler ground first, then lines twice as far apart. The edge has its place either way. */
    u32 filled = to->count, room = LOS_SM_QUADS > 2*edges ? LOS_SM_QUADS-2*edges : 0;
    for (float spacing = look->units*(float)look->metres; spacing > 0 && to->wider <= 16; spacing *= 2, to->wider *= 2) {
        g_sm_draw.full = 0; to->count = filled;
        g_sm_draw.colour = (look->opacity*160+50)/100 << 24 | (look->grid & 0xFFFFFF);
        for (u32 axis = 0; axis < 2; axis++)
            for (int line = los_world_floor((g_sm_draw.eye[axis]-g_sm_draw.radius)/spacing)+1; (float)line*spacing < g_sm_draw.eye[axis]+g_sm_draw.radius && to->count <= room; line++)
                los_smooth_line(axis,(float)line*spacing,look->units);
        if (to->count <= room) break;
        if (g_sm_coarse < LOS_SM_COARSE) { g_sm_coarse++; los_smooth_build(job,centre,n,to); return; }
        to->count = filled;
    }
    g_sm_draw.colour = 0xFF000000u | (look->edge & 0xFFFFFF);
    for (u32 i = 0; i < edges; i++) los_smooth_cell(LOS_SM_EDGE_X(i),LOS_SM_EDGE_Y(i),1,look->units);
}

/* ---- the thread ---- */

static void los_smooth_report(void)
{
    static u32 said;
    u32 now = GetTickCount(), n = g_sm_stat.rounds;
    if (!g_sm_stat.from) g_sm_stat.from = now | 1;
    if ((int)(now-g_sm_stat.from) < 10000 || n < 20) return;
    if (said++ < 60) {
        sbuf b = SBUF(480);
        sb_s(&b,"dui: LOS smooth: "); sb_u(&b,n); sb_s(&b," pictures in s "); sb_f(&b,(float)(now-g_sm_stat.from)/1000,1);
        sb_s(&b,", us each: lines "); sb_u(&b,g_sm_stat.lines/n); sb_s(&b,", points "); sb_u(&b,g_sm_stat.points/n); sb_s(&b,", mesh "); sb_u(&b,g_sm_stat.mesh/n);
        sb_s(&b,", the longest "); sb_u(&b,g_sm_stat.most); sb_s(&b,"; quads at most "); sb_u(&b,g_sm_stat.quads); if (g_sm_coarse) { sb_s(&b," (ground simpler by "); sb_u(&b,(u32)g_sm_coarse); sb_s(&b,")"); }
        sb_s(&b,"; of "); sb_u(&b,g_sm_stat.asked); sb_s(&b," points checked with the game "); sb_u(&b,g_sm_stat.seen); sb_s(&b," wrongly visible, "); sb_u(&b,g_sm_stat.hidden);
        sb_s(&b," wrongly hidden; zone cells changed "); sb_u(&b,g_world.changed); sb_s(&b," of "); sb_u(&b,g_world.watched); sb_s(&b,", smokes "); sb_u(&b,g_sm_job.world.smokes);
        sb_log(&b);
    }
    memset(&g_sm_stat,0,sizeof g_sm_stat);
}

static int g_sm_again, g_sm_fresh = 1; static u32 g_sm_taken, g_sm_last;
/* One round; 1 when another is due although nobody asks. The world's lock is held. */
static int los_smooth_round(void)
{
    static los_smooth_job next;
    long long start, middle, end;
    int differs = 0, taken = 0;
    if (!g_world.ready) { g_sm_fresh = 1; return 0; }
    if (g_sm_taken != g_sm_asked_n) {
        if (!__sync_bool_compare_and_swap(&g_smooth_lock,0,GetCurrentThreadId())) return 1;
        next = g_sm_asked; g_sm_taken = g_sm_asked_n;
        __sync_lock_release(&g_smooth_lock);
        taken = 1;
        differs = g_sm_fresh || memcmp(&next,&g_sm_job,__builtin_offsetof(los_smooth_job,check));
        if (next.id != g_sm_job.id || next.mode != g_sm_job.mode) g_sm_fresh = 1;
    }
    if (!taken && !g_sm_again) return 0;
    QueryPerformanceCounter(&start); middle = start;
    if (differs) {
        g_sm_job = next;
        for (u32 i = 0; i < LOS_WORLD_SPOKES; i++) los_world_spoke_make(&g_sm_job.world,i);
        QueryPerformanceCounter(&middle);
        g_sm_stat.lines += los_elapsed_us(start,middle);
    }
    const los_world_job *job = &g_sm_job.world;
    if (taken && (!g_sm_fresh || differs)) for (u32 i = 0; i < LOS_SM_CHECKS; i++) {
        if (!next.check[i].real) continue;
        const float *p = next.check[i].at;
        u32 state = los_world_state(job,p[0]-job->eye[0],p[1]-job->eye[1],p[2]+g_los_ground_offset[2]);
        if (!state) continue;
        g_sm_stat.asked++;
        if (state != next.check[i].real) { if (state == 1) g_sm_stat.seen++; else g_sm_stat.hidden++; }
    }
    if (!differs && !g_sm_again) return 0;
    int centre[2] = {los_world_floor(job->eye[0]/LOS_WORLD_STEP+.5f),los_world_floor(job->eye[1]/LOS_WORLD_STEP+.5f)}, n = (int)(job->radius/LOS_WORLD_STEP)+2;
    if (n > LOS_SM_SIDE/2-1) n = LOS_SM_SIDE/2-1;
    if (differs) los_smooth_points(job,centre,n);
    /* from rest the way begins now, not when the last picture was made */
    u32 now = GetTickCount(), passed = g_sm_again ? now-g_sm_last : LOS_SM_ROUND;
    if (g_sm_fresh) { g_sm_coarse = 0; for (u32 i = 0; i < LOS_SM_SIDE*LOS_SM_SIDE; i++) g_sm_point[i].state = 0; }
    g_sm_fresh = 0; g_sm_last = now;
    if (passed > 100) passed = 100;
    g_sm_again = los_smooth_follow(centre,n,(float)passed/((float)passed+LOS_SM_FOLLOW));
    QueryPerformanceCounter(&end);
    g_sm_stat.points += los_elapsed_us(middle,end);
    u32 back = 0;
    while (g_sm_front == back+1 || g_sm_reading == back+1) back++;      /* three pictures: one is always free */
    los_smooth_build(&g_sm_job,centre,n,&g_sm_picture[back]);
    __sync_synchronize();
    g_sm_front = back+1;
    __sync_synchronize();
    middle = end; QueryPerformanceCounter(&end);
    u32 all = los_elapsed_us(start,end);
    g_sm_stat.mesh += los_elapsed_us(middle,end); g_sm_stat.rounds++;
    if (all > g_sm_stat.most) g_sm_stat.most = all;
    if (g_sm_picture[back].count > g_sm_stat.quads) g_sm_stat.quads = g_sm_picture[back].count;
    los_smooth_report();
    return g_sm_again;
}

static u32 WINAPI los_smooth_main(void *unused)
{
    (void)unused;
    for (int due = 0;;) {
        if (!due) WaitForSingleObject(g_smooth_event,0xFFFFFFFFu);
        u32 start = GetTickCount(), me = GetCurrentThreadId();
        due = 0;
        if (__sync_bool_compare_and_swap(&g_world_lock,0,me)) {
            WG_GUARD(WF_LOS) {
                if (g_world_zones == LOS_ZONES_ASKED) { los_world_draw_zones(); g_world_zones = LOS_ZONES_DONE; }
                due = los_smooth_round();
            }
            if (g_world_zones == LOS_ZONES_ASKED) g_world_zones = LOS_ZONES_BY_POINT;      /* it faulted */
            if (g_smooth_lock == me) __sync_lock_release(&g_smooth_lock);
            __sync_lock_release(&g_world_lock);
        } else due = 1;
        u32 took = GetTickCount()-start;
        Sleep(took < LOS_SM_ROUND ? LOS_SM_ROUND-took : 1);
    }
    return 0;
}

static int los_smooth_thread(void)
{
    if (g_smooth_tried) return g_smooth_event != 0;
    g_smooth_tried = 1;
    g_sm_point = VirtualAlloc(0,LOS_SM_SIDE*LOS_SM_SIDE*(u32)sizeof *g_sm_point,0x3000,4);
    g_sm_class = VirtualAlloc(0,LOS_SM_SIDE*LOS_SM_SIDE,0x3000,4);
    g_sm_edge = VirtualAlloc(0,LOS_SM_EDGES*4,0x3000,4);
    int ok = g_sm_point && g_sm_class && g_sm_edge;
    for (u32 i = 0; i < 3; i++) {
        g_sm_picture[i].quad = VirtualAlloc(0,LOS_SM_QUADS*(u32)sizeof(los_recorded_quad),0x3000,4);
        g_sm_picture[i].box = VirtualAlloc(0,LOS_SM_QUADS/64*24,0x3000,4);
        ok = ok && g_sm_picture[i].quad && g_sm_picture[i].box;
    }
    HANDLE event = ok ? CreateEventA(0,0,0,0) : 0;
    g_smooth_event = event;
    HANDLE thread = event ? CreateThread(0,0,los_smooth_main,0,0,0) : 0;
    if (thread) CloseHandle(thread); else g_smooth_event = 0;
    log_s(thread ? "dui: LOS smooth: thread started\n" : "dui: LOS smooth: off (no memory or no thread)\n");
    return thread != 0;
}

/* The game's thread: asks for the picture around this eye. 0: not possible here or not yet, the grid is to be used. */
static int los_smooth_submit(const los_ground_context *g, u32 id, u32 mode, float radius)
{
    if (!g_los_smooth || !g_los_world_ok || !g_smooth_event || g->garrison.count || !g->obstacles || !(radius > LOS_WORLD_STEP) || radius > LOS_WORLD_STEP*(LOS_SM_SIDE/2-2)) return 0;
    if (!g_world.ready) return 0;
    if (!los_world_covers(g->eye,radius)) { g_world_wants = 1; memcpy(g_world_wanted,g->eye,sizeof g_world_wanted); return 0; }
    g_sm_id = id; g_sm_tick = GetTickCount();
    if (!__sync_bool_compare_and_swap(&g_smooth_lock,0,GetCurrentThreadId())) return 1;      /* next time */
    los_smooth_job *job = &g_sm_asked;
    memset(job,0,sizeof *job);
    los_world_fill(&job->world,g,radius);
    job->look = (los_smooth_look){g_los_overlay_opacity,g_los_overlay_grid_metres,g_co[CO_GRID],g_co[CO_EDGE],los_units_per_metre()};
    job->id = id; job->mode = mode;
    static u32 seed = 7;
    for (u32 i = 0; i < LOS_SM_CHECKS; i++) {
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
    SetEvent(g_smooth_event);
    return 1;
}
static void los_smooth_stop(void) { g_sm_id = 0xFFFFFFFFu; }
static int los_smooth_shown(u32 id) { return g_sm_id == id && id != 0xFFFFFFFFu && GetTickCount()-g_sm_tick < LOS_SM_FRESH; }
#endif
