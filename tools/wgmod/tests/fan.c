/* The sight fan (src/los_fan.h) against whole rays, over a made-up world of hills, forest, town and smoke: how often they agree,
 * what a point costs, and that a sweep through los_update uses it, notices smoke and gives way to the engine's answers. The
 * walk's rules themselves are compared with the game's code by check-fan.py. */
#include <pthread.h>
#define FAN_THREADS
static __thread unsigned int this_thread = 1;
#define WG_HOST_THREAD this_thread
#define main los_regression_main
#define LOS_WORLD_MOST (587u*1280)      /* less than the map here: its window moves */
#include "los.c"
#undef main
#include <time.h>
static double seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (double)t.tv_sec+(double)t.tv_nsec*1e-9; }
extern double sqrt(double); extern double sin(double);
#define M 74.2857f                        /* engine units per metre */
static float hill = 1;
static float ditch, ditch_at[2];
static int cheap;     /* a world that costs the mocks next to nothing, to time the rest */
/* cheap == 3: the hills, forest and town as below, from tables 8 m apart around tab_at */
#define TAB 1024
static float tab_land[TAB][TAB], tab_at[2]; static u8 tab_type[TAB][TAB];
static float land(float x, float y)
{
    if (cheap == 3) {
        float u = (x-tab_at[0])/(8*M)+TAB/2, v = (y-tab_at[1])/(8*M)+TAB/2;
        int i = (int)u, j = (int)v;
        if (i < 0 || j < 0 || i >= TAB-1 || j >= TAB-1) return 20000;
        u -= (float)i; v -= (float)j;
        return (tab_land[j][i]*(1-u)+tab_land[j][i+1]*u)*(1-v)+(tab_land[j+1][i]*(1-u)+tab_land[j+1][i+1]*u)*v;
    }
    x /= M; y /= M;
    if (cheap == 2) return 20000;
    if (cheap) { float u = x/900-(float)(int)(x/900), v = y/700-(float)(int)(y/700); return (u*(1-u)*160+v*(1-v)*120)*M+20000; }
    double h = 45*sin(x/420+1)*sin(y/510)+18*sin(x/130+y/170)+5*sin(x/47)*sin(y/39+2);
    if (ditch > 0) {      /* a river bed 9 m wide running past ditch_at, its banks higher than an eye in it */
        float side = (x-ditch_at[0]/M)*.6f+(y-ditch_at[1]/M)*.8f;
        if (side < 0) side = -side;
        if (side < 4.5f) h -= ditch*(1-side/4.5f);
    }
    return (float)(h*hill)*M+20000;
}
/* types: 0 open, 2 forest, 3 town (hard), 4 hedge, 5 smoke (hard) */
static float smoke[3] = {0,0,-1};
static u32 zone_type(float x, float y)
{
    float dx = x-smoke[0], dy = y-smoke[1];
    if (smoke[2] > 0 && dx*dx+dy*dy < smoke[2]*smoke[2]) return 5;
    if (cheap == 3) {
        int i = (int)((x-tab_at[0])/(8*M)+TAB/2+.5f), j = (int)((y-tab_at[1])/(8*M)+TAB/2+.5f);
        return i < 0 || j < 0 || i >= TAB || j >= TAB ? 0 : tab_type[j][i];
    }
    if (cheap) return 0;
    x /= M; y /= M;
    double a = sin(x/210+2)*sin(y/260+1)+.4*sin(x/70)*sin(y/80);
    if (a > .75) return 2;
    if (a < -.85) return ((int)(x/35+10000)+(int)(y/35+10000))%3 ? 3 : 0;
    double b = sin(x/300+y/90);
    return b > .997 ? 4 : 0;
}
static u8 fan_types[6][0x60];
static u8 *THISCALL fan_type(void *self, u32 type) { (void)self; return fan_types[type]; }
static u8 THISCALL fan_blocks(void *type, u32 kind) { (void)kind; return ((u8 *)type)[0x55]; }
static float THISCALL fan_cost(void *type, u32 kind, u32 to, float altitude) { (void)kind; (void)to; (void)altitude; return *(float *)((u8 *)type+0xC); }
static void THISCALL fan_cells(void *self, void *out, const float *from, const float *to) { (void)self; (void)out; (void)from; (void)to; }
static u32 line_calls, ray_calls;
static float fan_data[4096][2];
static u32 stretches(float x, float y, float dx, float dy, float length, float (*out)[2])
{
    u32 n = 0, type = zone_type(x,y);
    float to = smoke[2] > 0 ? (smoke[0]-x)*dx+(smoke[1]-y)*dy : 0, side = (smoke[0]-x)*dy-(smoke[1]-y)*dx;
    if (cheap && cheap != 3 && !(smoke[2] > 0 && to > 0 && side*side < smoke[2]*smoke[2])) { out[0][0] = length; *(u32 *)&out[0][1] = 0; return 1; }
    for (float at = 0; at < length; at += cheap == 3 ? 4*M : M) {
        u32 now = zone_type(x+dx*at,y+dy*at);
        if (now != type) { out[n][0] = at; *(u32 *)&out[n++][1] = type; type = now; }
    }
    out[n][0] = length; *(u32 *)&out[n++][1] = type;
    return n;
}
static void THISCALL fan_line(void *self, void *scratch, const los_fan_line *l, u32 mask, void *cells)
{
    (void)self; (void)cells; CHECK(mask == 77); line_calls++;
    if (cheap == 1) { double until = seconds()+2.5e-6; while (seconds() < until) {} }     /* what it takes in the game (2026-12-31 log) */
    u32 n = stretches(l->x,l->y,l->dx,l->dy,l->length,fan_data);
    for (u32 i = 0; i < n; i++) fan_data[i][0] /= l->length;
    *(u32 *)((u8 *)scratch+0x88) = (u32)fan_data; *(u32 *)((u8 *)scratch+0x8C) = n;
}
static u8 THISCALL fan_terrain(void *self, const float *from, const float *to, float *hit, int flag)
{
    (void)self; (void)flag;
    if (from[2] >= 900000) { memcpy(hit,from,12); hit[2] = land(from[0],from[1]); return 1; }
    float d[3] = {to[0]-from[0],to[1]-from[1],to[2]-from[2]}, l = (float)sqrt(d[0]*d[0]+d[1]*d[1]);
    for (float at = 3*M; at < l; at += 3*M) {
        float t = at/l, x = from[0]+d[0]*t, y = from[1]+d[1]*t, z = from[2]+d[2]*t;
        if (land(x,y) > z) { hit[0] = x; hit[1] = y; hit[2] = z; return 1; }
    }
    return 0;
}
/* A whole ray, by the rules check-fan.py has checked, with its own stretches and ground. */
static void __attribute__((cdecl)) fan_walk(void *scratch, const float *from, const float *to, void *runs, int relief,
                                            int a, int b, int c, void *d, void *cells)
{
    (void)scratch; (void)a; (void)b; (void)c; (void)d; (void)cells; ray_calls++;
    static float data[4096][2], profile[LOS_FAN_STEPS+1];
    static los_fan_zone zone[4096]; static los_fan_run run[LOS_FAN_RUNS]; static u32 out[LOS_FAN_RUNS][2];
    float dx = to[0]-from[0], dy = to[1]-from[1], l = (float)sqrt(dx*dx+dy*dy), dz = to[2]-from[2];
    u32 n = stretches(from[0],from[1],dx/l,dy/l,l,data);
    static los_fan_kind kind[6];
    for (u32 i = 0; i < 6; i++) { kind[i].type = i; kind[i].height = *(float *)(fan_types[i]+0x48); }
    for (u32 i = 0; i < n; i++) { zone[i].end = data[i][0]; zone[i].kind = *(u32 *)&data[i][1]; }
    for (u32 i = 0; i <= LOS_FAN_STEPS; i++) profile[i] = land(from[0]+dx*(float)i/LOS_FAN_STEPS,from[1]+dy*(float)i/LOS_FAN_STEPS);
    los_fan_ray r = {zone,n,profile,l/LOS_FAN_STEPS,l/LOS_FAN_STEPS,kind,from[2],0,0,relief};
    n = los_fan_runs(&r,l,to[2],run);
    float stretch = (float)sqrt(l*l+dz*dz)/l;
    for (u32 i = 0; i < n; i++) { ((float *)out[i])[0] = run[i].length*stretch; out[i][1] = run[i].kind; }
    *(u32 *)((u8 *)runs+0x88) = (u32)out; *(u32 *)((u8 *)runs+0x8C) = n;
}
static u8 THISCALL fan_map_add(void *out, const u32 *type, u32 **pair)
{
    u32 *map = out, *data = (u32 *)map[1];
    for (u32 i = 0; i < map[0]; i++) if (data[i*2] == *type) { *pair = data+i*2; return 0; }
    *pair = data+map[0]*2; map[0]++; return 1;
}
static u32 seed = 1;
/* The game's line shader, from its OpenGL build (pc/shader/v34/opengl.shc): what a vertex puts out, before blending as
 * out+ground*(1-alpha). Away from edges U and V do not change over a pixel, so both derivatives are at their least. */
static float unit(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static void line_shader(const los_mesh_vertex *v, float out[4])
{
    float x = v->u*7.69231e-5f, style = v->width, d = .0001f, c[4] = {(v->colour >> 16 & 255)/255.f,(v->colour >> 8 & 255)/255.f,(v->colour & 255)/255.f,(v->colour >> 24)/255.f};
    float stripe = unit((unit(-1.16667f+3.33333f*(v->v+.5f*d))-unit(-1.16667f+3.33333f*(v->v-.5f*d)))/(3.33333f*d));
    float f = 2*x-.5f; f -= (float)(int)f;
    float dash = unit((unit(1.66667f-6.66667f*(f+.5f*d))-unit(1.66667f-6.66667f*(f-.5f*d)))/(-6.66667f*d));
    for (u32 i = 0; i < 4; i++) out[i] = c[i]*c[3]*stripe*.5f*unit(x)*(1-style)+c[i]*dash*stripe*style;
}
static void true_colours_test(void)
{
    los_mesh_vertex v; float out[4];
    g_los_true_colours = 1;
    los_mesh_point(&v,1,2,3,0xC07A3D9C); line_shader(&v,out);      /* violet: its own light, and all of its alpha */
    CHECK(los_close(out[3],0xC0/255.f,.01f));
    static const u32 rgb[3] = {0x7A,0x3D,0x9C};
    for (u32 i = 0; i < 3; i++) { float want = __builtin_powf(rgb[i]/255.f,2.2f)*LOS_LIGHT*0xC0/255.f; CHECK(los_close(out[i],want,.006f)); }
    los_mesh_point(&v,0,0,0,0xFFFF0000); line_shader(&v,out); CHECK(los_close(out[0],LOS_LIGHT,.01f) && !out[1] && !out[2] && los_close(out[3],1,.01f));
    /* white, and everything with the switch off: as before */
    los_mesh_point(&v,0,0,0,0xA0FFFFFF); CHECK(v.colour == 0xA0FFFFFF && v.u == 13000 && !v.width);
    g_los_true_colours = 0; los_mesh_point(&v,0,0,0,0xC07A3D9C); CHECK(v.colour == 0xC07A3D9C && v.u == 13000 && !v.width);
    line_shader(&v,out); CHECK(los_close(out[3],.5f*0xC0*0xC0/65025.f,.01f));
}
static float rnd(void) { seed = seed*1664525u+1013904223u; return (float)(seed >> 8)/16777216.0f; }
static long long clock_us(void);
static u8 fan_manager[0x200]; static void *fan_manager_p = fan_manager;
static void *fan_vt[3], *fan_map[1] = {fan_vt}, *fan_map_p = fan_map;

/* The copy of the world and the smooth picture from it (src/los_world.h, src/los_smooth.h). */
static u32 *THISCALL fan_zone_at(void *self, u32 *out, const float *at, u32 mask) { (void)self; CHECK(mask == 77); *out = zone_type(at[0],at[1]); return out; }
static u8 __attribute__((cdecl)) fan_rank(u32 type) { return (u8)(type == 1 ? 0 : type == 9 ? 2 : type & 3); }
static u8 zone_map[0x40] __attribute__((aligned(16))), zone_layers[2*0x6C], smoke_manager[0x200] __attribute__((aligned(16)));
static struct { u32 on; float x, y, r; } smoke_list[3]; static u32 smoke_types[3] = {5,5,5};
static void *zone_map_p = zone_map, *smoke_manager_p = smoke_manager;
static void *world_vt[5];
/* The game's zone triangles drawn into cells, against its rule for a point. */
static void triangles_test(void)
{
    enum { N = 400 };
    static u32 index[N][3], type[N]; static float corner[N*3][2]; static const u32 types[5] = {2,3,4,9,13};
    for (u32 i = 0; i < N; i++) {
        float x = (rnd()-.5f)*9e4f, y = (rnd()-.5f)*9e4f;
        for (u32 k = 0; k < 3; k++) { index[i][k] = i*3+k; corner[i*3+k][0] = x+(rnd()-.5f)*2e4f; corner[i*3+k][1] = y+(rnd()-.5f)*2e4f; }
        type[i] = types[(u32)(rnd()*4.99f)];
    }
    u8 *l = zone_layers+0x70;
    *(u32 *)(l+0x18) = (u32)index; *(u32 *)(l+0x1C) = N; *(u32 *)(l+0x28) = (u32)type; *(u32 *)(l+0x2C) = N; *(u32 *)(l+0x38) = (u32)corner; *(u32 *)(l+0x3C) = N*3;
    float *box = (float *)l; box[0] = box[1] = -40000; box[2] = box[3] = 40000;
    los_world_begin(zone_map,M,(float[2]){0,0});
    CHECK(!g_world.failed && g_world_zones == LOS_ZONES_ASKED && g_world.w < 100);
    los_world_draw_zones(); g_world_zones = LOS_ZONES_DONE;
    u32 wrong = 0, set = 0;
    for (u32 c = 0; c < g_world.fw*g_world.fh; c++) {
        float px = g_world.low[0]+((float)(c%g_world.fw)+.5f)*LOS_WORLD_CELL, py = g_world.low[1]+((float)(c/g_world.fw)+.5f)*LOS_WORLD_CELL;
        u32 best = 1;
        for (u32 i = 0; i < N; i++) {
            if (!(type[i] & 77) || type[i] == best || fan_rank(type[i]) < fan_rank(best)) continue;
            int in = 1;
            for (u32 k = 0; k < 3 && in; k++) {
                const float *v = corner[i*3+k], *n = corner[i*3+(k+1)%3];
                in = (px-v[0])*(n[1]-v[1])-(n[0]-v[0])*(py-v[1]) > 0;
            }
            if (in) best = type[i];
        }
        set += best != 1; wrong += g_world.type[g_world_zone[c]] != best;
    }
    printf("world: triangles into cells: %u of %u cells differ from the game's rule (%u in a zone)\n",wrong,g_world.fw*g_world.fh,set);
    CHECK(set > 5000 && wrong*2000 < g_world.fw*g_world.fh);
    memset(l+0x10,0,0x30);
}
static long long clock_us(void);
/* Which points of a picture are under its fill. */
#define SHOT 1024
static u8 shot[SHOT][SHOT];
static void shoot(const los_smooth_picture *p, const float *eye, float radius)
{
    memset(shot,0,sizeof shot);
    for (u32 q = 0; q < p->count; q++) {
        static const u8 order[2][3] = {{0,3,1},{0,2,3}};
        u8 ink = p->quad[q].colour >> 24 == 0xFF ? 3 : p->quad[q].colour >> 24 == (g_los_overlay_opacity*48+50)/100 ? 1 : 2;
        for (u32 t = 0; t < 2; t++) {
            float x[3], y[3], x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
            for (u32 i = 0; i < 3; i++) {
                x[i] = ((p->quad[q].p[order[t][i]][0]-eye[0])/radius+1)*SHOT/2-.5f; y[i] = ((p->quad[q].p[order[t][i]][1]-eye[1])/radius+1)*SHOT/2-.5f;
                if (x[i] < x0) x0 = x[i]; if (x[i] > x1) x1 = x[i]; if (y[i] < y0) y0 = y[i]; if (y[i] > y1) y1 = y[i];
            }
            for (int j = y0 < 0 ? 0 : (int)y0; j <= (int)y1 && j < SHOT; j++) for (int i = x0 < 0 ? 0 : (int)x0; i <= (int)x1 && i < SHOT; i++) {
                u32 in = 0;
                for (u32 k = 0; k < 3; k++) { u32 n = (k+1)%3; float e = (x[n]-x[k])*((float)j-y[k])-(y[n]-y[k])*((float)i-x[k]); in += e >= 0 ? 1 : 4; }
                if ((in == 3 || in == 12) && shot[j][i] < ink) shot[j][i] = ink;
            }
        }
    }
}
static void save_shot(const char *name)
{
    FILE *f = fopen(name,"wb"); if (!f) return;
    fwrite("P5\n1024 1024\n255\n",1,17,f);
    for (u32 j = 0; j < SHOT; j++) for (u32 i = 0; i < SHOT; i++) { u8 v = (u8)(shot[j][i] == 3 ? 255 : shot[j][i] == 2 ? 190 : shot[j][i] ? 120 : 30); fwrite(&v,1,1,f); }
    fclose(f);
}
/* Both sorts of work, as with one thread. */
static void *late_helper(void *a) { struct timespec t = {0,20000000}; nanosleep(&t,0); __sync_fetch_and_sub(&g_sm_part_left,1); return a; }
static int los_smooth_round(void) { int again = los_smooth_see(); return los_smooth_draw() | again; }
/* A request and rounds until it is settled; how many. */
static u32 settle(const los_ground_context *g, float radius, u32 most)
{
    CHECK(los_smooth_submit(g,5,1,radius));
    u32 n = 0;
    while (n < most && los_smooth_round()) { n++; tick += 12; }
    return n;
}
static void world_main(void)
{
    void **was_map = g_los_zone_map, **was_cells = g_los_cells_manager, *was_battle = g_los_battle;
    const float half = 300000;
    world_vt[2] = (void *)fan_line; world_vt[4] = (void *)fan_zone_at;
    *(void **)zone_map = world_vt; g_los_zone_rank = fan_rank;
    *(u32 *)(zone_map+0x1C) = (u32)zone_layers; *(u32 *)(zone_map+0x20) = 2;
    *(u32 *)zone_layers = 2;                                         /* not ours; the second has our mask */
    *(u32 *)(zone_layers+0x6C) = 255;
    *(u32 *)(smoke_manager+0x14) = (u32)smoke_list; *(u32 *)(smoke_manager+0x18) = 3; *(u32 *)(smoke_manager+0x128) = (u32)smoke_types;
    g_los_zone_map = &zone_map_p; g_los_cells_manager = &smoke_manager_p; g_los_battle = zone_map;
    hill = 1; smoke[2] = -1; real_clock = clock_us;
    triangles_test(); g_los_battle = smoke_list;
    float *box = (float *)(zone_layers+0x70); box[0] = -half; box[1] = -5*half; box[2] = half; box[3] = 5*half;     /* goes on past the window */
    g_los_world_ok = g_los_smooth = 1;
    los_smooth_thread(); CHECK(!g_smooth_event); g_smooth_event = zone_map;       /* no thread here: its rounds are called */
    u32 calls = 0; float middle[3] = {0,0,0};
    while (!g_world.ready && !g_world.failed && calls < 200000) { los_world_step(middle); calls++; }
    CHECK(g_world.ready && g_world.w == 587 && g_world.h == 1280 && g_world_zones == LOS_ZONES_BY_POINT);
    printf("world: copied in %u slices, heights %u ms, zones one by one %u ms with these mocks\n",g_world.slices,g_world.us_heights/1000,g_world.us_zones/1000);
    CHECK(!g_world.holes && g_world.slices > 10);
    static los_ground_context g;
    float sum = 0, worst = 0, off = 0; u32 us[3] = {0,0,0}, most = 0;
    g_los_overlay_grid_metres = 25; g_los_overlay_opacity = 50;
    for (u32 w = 0; w < 9; w++) {
        memset(&g,0,sizeof g);
        g.eye[0] = (rnd()-.5f)*6e4f; g.eye[1] = (rnd()-.5f)*6e4f; g.eye[2] = land(g.eye[0],g.eye[1])+(w%6 == 5 ? 100*M : 7*M);
        g.range = 260000; g.kind = 2; g.relief = 1; g.obstacles = 1;
        smoke[2] = -1; memset(smoke_list,0,sizeof smoke_list);
        if (w%3 == 2) {
            smoke[0] = g.eye[0]+600*M; smoke[1] = g.eye[1]+100*M; smoke[2] = 90*M;
            smoke_list[1].on = 0xFFFFFF01; smoke_list[1].x = smoke[0]; smoke_list[1].y = smoke[1]; smoke_list[1].r = smoke[2];
        }
        float radius = w%2 ? 260000 : 120000;
        g_sm_first = 1; g_sm_at = 0; memset(&g_sm_stat,0,sizeof g_sm_stat);
        u32 n = settle(&g,radius,50);
        CHECK(n == 0 && g_sm_front && g_sm_sight[g_sm_drawn].job.world.smokes == (w%3 == 2));          /* a new eye is right at once */
        const los_smooth_picture *p = &g_sm_picture[g_sm_front-1];
        CHECK(p->count > 500 && p->count < LOS_SM_QUADS && p->id == 5);
        if (p->count > most) most = p->count;
        if (w%2) { us[0] += g_sm_stat.lines/4; us[1] += g_sm_stat.points/4; us[2] += g_sm_stat.mesh/4; }
        u32 wrong = 0, asked = 0, drawn = 0;
        shoot(p,g.eye,radius);
        if (w == 1) save_shot("build/smooth.pgm");
        for (u32 i = 0; i < 5000; i++) {
            float a = (rnd()*2-1)*radius, b = (rnd()*2-1)*radius, q[3] = {g.eye[0]+a,g.eye[1]+b,0};
            if (a*a+b*b > radius*radius*.99f) continue;
            q[2] = land(q[0],q[1]);
            u32 state = los_world_state(&g_sm_sight[g_sm_drawn].job.world,a,b,q[2]+g_los_ground_offset[2]), real = los_ground_classify(&g,q,g_los_ground_offset);
            if (!state) continue;
            asked++; wrong += state != real;
            drawn += (shot[(u32)((b/radius+1)*SHOT/2)][(u32)((a/radius+1)*SHOT/2)] ? 2u : 1u) != real;
        }
        float share = 100.0f*(float)wrong/(float)asked;
        sum += share/9; off += 100.0f*(float)drawn/(float)asked/9; if (share > worst) worst = share;
        CHECK(asked > 3000);
    }
    printf("world: %.2f%% of points differ from whole rays on average, %.1f%% at worst; in the drawn picture, its 4 m edge included, %.1f%%\n",sum,worst,off);
    printf("smooth: 3500 m: lines %u us, points %u us, mesh %u us, at most %u quads with a 25 m grid\n",us[0],us[1],us[2],most);
    CHECK(sum < 5 && worst < 12 && off < 8);
    /* 15 m/s: how much of the picture changes from one round to the next, against what a grid at 20 pictures a second jumps */
    memset(&g_sm_stat,0,sizeof g_sm_stat); tick = 500000;
    settle(&g,120000,200);
    static float before[LOS_SM_SIDE*LOS_SM_SIDE]; static u32 was[LOS_SM_SIDE*LOS_SM_SIDE]; float step = 0; u32 rounds = 0, jumps = 0;
    for (u32 r = 0; r < 60; r++) {
        for (u32 i = 0; i < LOS_SM_SIDE*LOS_SM_SIDE; i++) before[i] = g_sm_now[i].now, was[i] = g_sm_now[i].state;
        g.eye[0] += .18f*M; tick += 12;
        CHECK(los_smooth_submit(&g,5,1,120000)); los_smooth_round(); rounds++;
        for (u32 i = 0; i < LOS_SM_SIDE*LOS_SM_SIDE; i++) if (was[i] && g_sm_now[i].state == was[i]) {
            float d = before[i]-g_sm_now[i].now; if (d < 0) d = -d;
            if (d > step) step = d; jumps += d > .6f;
        }
    }
    printf("smooth: on the move no point goes further than %.2f of the way from seen to hidden (2) in a round\n",step);
    CHECK(rounds == 60 && !jumps);
    memset(&g_sm_stat,0,sizeof g_sm_stat);
    for (u32 r = 0; r < 20; r++) { g.eye[0] += .18f*M; tick += 12; if (r == 1) memset(&g_sm_stat,0,sizeof g_sm_stat); CHECK(los_smooth_submit(&g,5,1,260000)); los_smooth_round(); }
    printf("smooth: on the move, 3500 m: a picture takes lines %u us, points %u us, mesh %u us, the longest %u us\n",g_sm_stat.lines/19,g_sm_stat.points/19,g_sm_stat.mesh/19,g_sm_stat.most);
    u32 n = settle(&g,120000,200); CHECK(n < 60 && !los_smooth_round());              /* it comes to rest, and then sleeps */
    u32 front = g_sm_front; CHECK(settle(&g,120000,50) == 0 && g_sm_front == front);   /* the same again draws nothing new */
    smoke[0] = g.eye[0]-400*M; smoke[1] = g.eye[1]; smoke[2] = 60*M;
    smoke_list[0].on = 1; smoke_list[0].x = smoke[0]; smoke_list[0].y = smoke[1]; smoke_list[0].r = smoke[2];
    n = settle(&g,120000,200); CHECK(n > 2 && g_sm_front != front);                     /* smoke fades in */
    /* 7000 m: past the sight's range what a clear line reaches, never more than the same with the range so long; a circle at the end */
    {
        static los_smooth_sight *now; const float far = 7000*M; u32 nearer = 0, beyond = 0, wrong = 0, ends = 0;
        smoke_list[0].on = 0; smoke[2] = -1; g_los_end_ring = 1; memset(&g_sm_stat,0,sizeof g_sm_stat);
        g.eye[0] = g.eye[1] = 0; g.eye[2] = land(0,0)+150*M; settle(&g,far,200); now = &g_sm_sight[g_sm_drawn];
        CHECK(now->job.world.spokes == LOS_WORLD_SPOKES && now->n == 510 && now->job.world.range == 260000);
        printf("smooth: 7000 m: lines %u us, points %u us, mesh %u us, %u quads\n",g_sm_stat.lines,g_sm_stat.points,g_sm_stat.mesh,g_sm_stat.quads);
        static los_world_job longer; longer = now->job.world; longer.range = far;
        for (u32 i = 0; i < 20000; i++) {
            float a = (rnd()*2-1)*far, b = (rnd()*2-1)*far, z = land(a,b)+520, d = a*a+b*b;
            if (a < -half || a > half || d > far*far) continue;
            u32 s = los_world_state(&now->job.world,a,b,z);
            if (d < 250000.f*250000.f) { nearer += s == 1; continue; }
            if (d < 262000.f*262000.f) continue;
            beyond += s == 1; wrong += s == 1 && los_world_state(&longer,a,b,z) != 1;
        }
        CHECK(nearer > 50 && beyond > 50 && !wrong);
        const los_smooth_picture *p = &g_sm_picture[g_sm_front-1];
        for (u32 i = p->count; i-- > 0 && p->quad[i].colour >> 24 == 0xFF;) { float x = p->quad[i].p[0][0], y = p->quad[i].p[0][1], d = x*x+y*y; ends += d > far*far*.99f; }
        CHECK(ends > 50); g_los_end_ring = 0;
    }
    /* the mouse jumps 700 m: the circle at the end goes along at once, whole, and around what is drawn */
    {
        g_los_end_ring = 1; g.eye[2] = land(0,0)+500; settle(&g,120000,200);
        for (u32 r = 0; r < 3; r++) {
            g.eye[0] += 700*M; tick += 12; CHECK(los_smooth_submit(&g,5,1,120000)); los_smooth_round();
            const los_smooth_picture *p = &g_sm_picture[g_sm_front-1]; u32 on = 0, out = 0;
            for (u32 i = 0; i < p->count; i++) {
                float x = p->quad[i].p[0][0]-g.eye[0], y = p->quad[i].p[0][1]-g.eye[1], d = (float)sqrt(x*x+y*y);
                out += d > 120000+2*LOS_WORLD_STEP; on += i+LOS_SM_ROUNDS >= p->count && los_close(d,120000,2*LOS_WORLD_STEP);
            }
            if (out || on <= LOS_SM_ROUNDS-5) printf("  circle: %u pieces, %u outside\n",on,out);
            CHECK(!out && on > LOS_SM_ROUNDS-5);
        }
        g_los_end_ring = 0; g.eye[0] = 0; settle(&g,120000,200);
    }
    /* shown for its unit only, and while it is asked for */
    CHECK(los_smooth_shown(5) && !los_smooth_shown(6)); tick += 1000; CHECK(!los_smooth_shown(5));
    /* lower precision: how much quicker, and how far from whole rays */
    for (u32 quick = 0; quick < 3; quick++) {
        u32 asked = 0, wrong = 0, hid = 0; float at = 0; g_los_precision = LOS_HIGH-quick; memset(&g_sm_stat,0,sizeof g_sm_stat); memset(smoke_list,0,sizeof smoke_list); smoke[2] = -1;
        for (u32 w = 0; w < 4; w++) {
            g.eye[0] = (float)w*23000-30000; g.eye[1] = (float)w*-17000+20000; g.eye[2] = land(g.eye[0],g.eye[1])+(w == 3 ? 90 : 7)*M; settle(&g,260000,200);
            const los_smooth_sight *now = &g_sm_sight[g_sm_drawn]; CHECK(now->job.world.spokes == 2048u >> quick);
            for (int y = now->centre[1]-now->n; y <= now->centre[1]+now->n; y += 7) for (int x = now->centre[0]-now->n; x <= now->centre[0]+now->n; x += 7) {
                const los_smooth_point *p = &now->point[LOS_SM_AT(x,y)]; float q[3] = {(float)x*LOS_WORLD_STEP,(float)y*LOS_WORLD_STEP,0}, dx = q[0]-g.eye[0], dy = q[1]-g.eye[1];
                if ((p->raw != 1 && p->raw != 2) || dx*dx+dy*dy > 255000.f*255000.f) continue;
                q[2] = land(q[0],q[1]); u32 real = los_ground_classify(&g,q,g_los_ground_offset); asked++; wrong += real != p->raw; hid += real == 1 && p->raw == 2;
            }
        }
        at = 100.0f*(float)wrong/(float)asked;
        printf("smooth: %s: lines %u us, points %u us; %.2f%% of points differ from whole rays (%u of %u seen and drawn hidden)\n",quick == 2 ? "low" : quick ? "medium" : "high",g_sm_stat.lines/g_sm_stat.sights,g_sm_stat.points/g_sm_stat.sights,at,hid,wrong);
        CHECK(at < (quick == 2 ? 6 : quick ? 3 : 1));
    }
    g_los_precision = LOS_HIGH;
    /* a squad in a block 60 m wide: what any of its positions sees */
    {
        static los_ground_context one; u32 asked = 0, wrong = 0, seen = 0, alone = 0;
        memset(smoke_list,0,sizeof smoke_list); smoke[2] = -1;
        g.eye[0] = 20000; g.eye[1] = -30000; g.eye[2] = land(g.eye[0],g.eye[1])+7*M; g.garrison.count = 20;
        for (u32 i = 0; i < 20; i++) {
            double a = i*.314; float *e = g.garrison.eye[i];
            e[0] = g.eye[0]+(float)sin(a)*30*M; e[1] = g.eye[1]+(float)sin(a+1.5708)*30*M; e[2] = land(e[0],e[1])+(float)(i%3)*3*M+7*M;
        }
        memset(&g_sm_stat,0,sizeof g_sm_stat); settle(&g,120000,200); one = g; one.garrison.count = 0;
        const los_smooth_sight *now = &g_sm_sight[g_sm_drawn]; CHECK(now->job.eyes == 20 && now->job.apart > 29*M);
        for (int y = now->centre[1]-now->n; y <= now->centre[1]+now->n; y += 5) for (int x = now->centre[0]-now->n; x <= now->centre[0]+now->n; x += 5) {
            const los_smooth_point *p = &now->point[LOS_SM_AT(x,y)];
            float q[3] = {(float)x*LOS_WORLD_STEP,(float)y*LOS_WORLD_STEP,0}, dx = q[0]-g.eye[0], dy = q[1]-g.eye[1];
            if ((p->raw != 1 && p->raw != 2) || dx*dx+dy*dy > 118000.f*118000.f) continue;
            q[2] = land(q[0],q[1]); u32 real = los_ground_classify(&g,q,g_los_ground_offset);
            asked++; wrong += real != p->raw; seen += real == 1; alone += los_ground_classify(&one,q,g_los_ground_offset) == 1;
        }
        printf("smooth: a garrison of 20 positions in %u ms: %.1f%% differ from all rays of all positions (%u%% visible, %u%% from its middle alone)\n",(g_sm_stat.lines+g_sm_stat.points)/1000,100.0*wrong/asked,100*seen/asked,100*alone/asked);
        CHECK(asked > 1000 && wrong*100 < asked && seen > alone);
        g.garrison.count = 0; g.eye[0] = g.eye[1] = 0; g.eye[2] = land(0,0)+500; settle(&g,120000,200);
    }
    /* A round left by a fault waits for the helpers before another counts them anew. */
    {
        pthread_t id; g_sm_part_left = 1; CHECK(!pthread_create(&id,0,late_helper,0));
        los_smooth_see_locked(); u32 left = g_sm_part_left; pthread_join(id,0); CHECK(!left && !g_world_lock);
    }
    /* Switched off by its faults, no thread comes again at once. */
    g_feature_off[WF_LOS] = 1; CHECK(!los_smooth_see_locked()); g_feature_off[WF_LOS] = 0;
    /* a place outside the window is the grid's; the window moves there after a second */
    g.eye[1] = 4*half; CHECK(!los_smooth_submit(&g,5,1,120000) && g_world_wants);
    los_world_step(middle); CHECK(g_world.ready); los_world_step(middle); CHECK(g_world.ready);      /* the second hook of a frame, which asks for nothing */
    for (u32 i = 0; i < 9; i++) { tick += 150; los_smooth_submit(&g,5,1,120000); if (i < 6) { los_world_step(middle); los_world_step(middle); CHECK(g_world.ready); } }
    smoke_list[0].on = 0; smoke[2] = -1;
    g_world_lock = 99; los_world_step(middle); CHECK(g_world.ready); g_world_lock = 0;     /* the thread is at it: later, not never */
    los_world_step(middle); CHECK(!g_world.ready && g_world.low[1] > 0);
    for (calls = 0; !g_world.ready && calls < 200000; calls++) los_world_step(middle);
    g.eye[2] = land(g.eye[0],g.eye[1])+500; CHECK(los_smooth_submit(&g,5,1,120000));
    /* a zone that changes is noticed, and another match starts again */
    u32 cell = 12345; for (u32 i = 0; i < 20000; i++) g_world_zone[cell+i] ^= 1;
    for (u32 i = 0; i < 4000000 && !g_world.changed; i++) los_world_step(middle);
    CHECK(g_world.changed > 0);
    g_los_battle = smoke_manager; los_world_step(middle); CHECK(!g_world.ready && g_world.slices == 1 && !g_world.changed);
    *(u32 *)(zone_map+0x20) = 0; g_los_battle = zone_layers; los_world_step(middle); CHECK(g_world.failed && !los_smooth_submit(&g,5,1,120000));
    memset(&g_world,0,sizeof g_world); los_smooth_stop();
    g_los_world_ok = g_los_smooth = 0; smoke[2] = -1; real_clock = 0; g_smooth_event = 0;
    g_los_overlay_grid_metres = 100; g_los_overlay_opacity = 100;
    g_los_zone_map = was_map; g_los_cells_manager = was_cells; g_los_battle = was_battle;
}

static int sweep_main(void);
static int fan_main(void)
{
    static const struct { float height, cost; int hard, costs; } types[6] = {{0,0,0,0},{0,0,0,0},{14,1.5f,0,1},{9,0,1,0},{5,.8f,0,1},{25,0,1,0}};
    los_regression_setup();
    for (u32 i = 0; i < 6; i++) {
        *(float *)(fan_types[i]+0x48) = types[i].height*M; *(float *)(fan_types[i]+0xC) = types[i].cost;
        fan_types[i][0x56] = (u8)types[i].hard; fan_types[i][0x55] = (u8)types[i].costs;
    }
    *(u32 *)(fan_manager+2*4+0xC4) = 77;
    g_los_types_manager = g_los_cells_manager = &fan_manager_p; fan_vt[2] = (void *)fan_line; g_los_zone_map = &fan_map_p;
    g_los_terrain = fan_terrain; g_los_cells = fan_cells; g_los_walk = fan_walk; g_los_type = fan_type; g_los_type_blocks = fan_blocks;
    g_los_forest_cost = fan_cost; g_los_map_add = fan_map_add;
    g_los_fast = g_los_fan_ok = 1;
    float worst = 0, sum = 0, half[2] = {0,0}; u32 worlds = 0;
    double cost = 0; u32 costed = 0;
    for (u32 w = 0; w < 24; w++) {
        los_ground_context g; memset(&g,0,sizeof g);
        hill = w%4 == 3 ? 0 : 1;
        g.eye[0] = (rnd()-.5f)*4e5f; g.eye[1] = (rnd()-.5f)*4e5f;
        g.eye[2] = land(g.eye[0],g.eye[1])+(w%6 == 5 ? 100*M : 7*M);
        g.range = 260000; g.kind = 2; g.relief = 1; g.obstacles = 1;
        float radius = w%2 ? 260000 : 120000, step = 2*radius/510;
        los_heights_begin(step,M);
        los_fan_begin(&g,radius,step,w < 12 ? LOS_FAN_SIDE : LOS_FAN_SIDE_MOVING);
        u32 asked = 0, wrong = 0, seen = 0, visible = 0;
        static float point[6000][3];
        for (u32 i = 0; i < 6000; i++) {
            float a = (rnd()*2-1)*radius, b = (rnd()*2-1)*radius;
            if (a*a+b*b > radius*radius) { i--; continue; }
            point[i][0] = g.eye[0]+a; point[i][1] = g.eye[1]+b; point[i][2] = land(point[i][0],point[i][1]);
        }
        for (u32 i = 0; i < 6000; i++) {
            u32 fan = los_fan_classify(&g,point[i],g_los_ground_offset);
            if (!fan) continue;
            u32 real = los_ground_classify(&g,point[i],g_los_ground_offset);
            asked++; visible += real == 1;
            if (fan != real) { wrong++; seen += fan == 1; }
        }
        double t = seconds();
        u32 sink = 0;
        for (u32 k = 0; k < 5; k++) for (u32 i = 0; i < 6000; i++) sink += los_fan_classify(&g,point[i],g_los_ground_offset);
        cost += seconds()-t; costed += 30000; CHECK(sink);
        float share = 100.0f*(float)wrong/(float)asked;
        if (w%6 == 1) printf("  world %u: %.0f%% visible, %.1f%% differ (%u wrongly visible of %u), %.0f m\n",w,100.0*visible/asked,share,seen,wrong,radius/M);
        CHECK(asked > 5500);
        if (share > worst) worst = share;
        sum += share; worlds++; half[w >= 12] += share/12;
    }
    printf("fan: %.2f%% of points differ from whole rays on average, %.1f%% at worst; %.0f ns a point once its spoke is made\n",sum/worlds,worst,cost/costed*1e9);
    printf("fan: %.2f%% with all spokes, %.2f%% with a moving unit's\n",half[0],half[1]);
    CHECK(sum/worlds < 5 && worst < 12);
    /* an eye down in a river bed: the lattice's points, 7 to 14 m apart, step over the bed and its banks */
    float bed = 0, bed_worst = 0; hill = 1;
    for (u32 w = 0; w < 12; w++) {
        los_ground_context g; memset(&g,0,sizeof g);
        ditch_at[0] = g.eye[0] = (rnd()-.5f)*4e5f; ditch_at[1] = g.eye[1] = (rnd()-.5f)*4e5f; ditch = 12;
        g.eye[2] = land(g.eye[0],g.eye[1])+7*M;
        g.range = 260000; g.kind = 2; g.relief = 1; g.obstacles = 1;
        float step = 2*260000.f/510;
        g_los_heights_of.step = 0; los_heights_begin(step,M);
        los_fan_begin(&g,260000,step,LOS_FAN_SIDE_MOVING);
        u32 asked = 0, wrong = 0;
        for (u32 i = 0; i < 3000; i++) {
            float a = (rnd()*2-1)*260000, b = (rnd()*2-1)*260000, p[3] = {g.eye[0]+a,g.eye[1]+b,0};
            if (a*a+b*b > 260000.f*260000.f) continue;
            p[2] = land(p[0],p[1]);
            u32 fan = los_fan_classify(&g,p,g_los_ground_offset);
            if (fan) { asked++; wrong += fan != los_ground_classify(&g,p,g_los_ground_offset); }
        }
        float share = 100.0f*(float)wrong/(float)asked;
        bed += share/12; if (share > bed_worst) bed_worst = share;
    }
    ditch = 0; g_los_heights_of.step = 0;
    printf("fan: from a river bed %.1f%% differ on average, %.1f%% at worst\n",bed,bed_worst);
    CHECK(bed < 5 && bed_worst < 12);
    world_main();
    return failed != 0 || sweep_main();
}
/* Real threads and events behind the Windows calls. */
typedef struct { pthread_mutex_t lock; pthread_cond_t set; int on; } real_event;
static real_event events[16]; static u32 event_count;
static HANDLE WINAPI CreateEventA(void *a, BOOL b, BOOL c, const char *d)
{ (void)a; (void)b; (void)c; (void)d; if (!with_thread) return 0; real_event *e = &events[event_count++]; pthread_mutex_init(&e->lock,0); pthread_cond_init(&e->set,0); return e; }
static BOOL WINAPI SetEvent(HANDLE h)
{ real_event *e = h; if (e < events || e >= events+16) return 1; pthread_mutex_lock(&e->lock); e->on = 1; pthread_cond_signal(&e->set); pthread_mutex_unlock(&e->lock); return 1; }
static u32 WINAPI WaitForSingleObject(HANDLE h, u32 ms)
{ real_event *e = h; (void)ms; pthread_mutex_lock(&e->lock); while (!e->on) pthread_cond_wait(&e->set,&e->lock); e->on = 0; pthread_mutex_unlock(&e->lock); return 0; }
static void WINAPI Sleep(u32 ms) { struct timespec t = {0,(long)ms*1000000}; if (this_thread > 1) nanosleep(&t,0); }
typedef struct { u32 (WINAPI *run)(void *); void *with; u32 id; } real_thread;
static real_thread threads[8]; static u32 thread_count;
static void *thread_start(void *a) { real_thread *t = a; this_thread = t->id; t->run(t->with); return 0; }
static HANDLE WINAPI CreateThread(void *a, u32 b, u32 (WINAPI *run)(void *), void *c, u32 d, u32 *e)
{ pthread_t id; (void)a; (void)b; (void)d; (void)e; if (!with_thread) return 0; real_thread *t = &threads[thread_count++]; t->run = run; t->with = c; t->id = thread_count+1; return pthread_create(&id,0,thread_start,t) ? 0 : (HANDLE)t; }
/* What one frame draws: how many quads, and a sum over every vertex. */
static u32 drawn_quads; static unsigned long long drawn_sum;
static struct { los_mesh_vertex v[256]; u32 i[384]; } quiet;
static u32 quiet_vertices;
static void THISCALL quiet_allocate(void *b, los_mesh_allocation *out, u32 v, u32 n, u32 a, u32 c)
{ (void)b; (void)n; (void)a; (void)c; quiet_vertices = v; out->vertices = (u32)quiet.v; out->indices = (u32)quiet.i; out->short_indices = 0; out->base_vertex = 0; out->handle = 1; }
static void THISCALL quiet_commit(void *b, u32 handle)
{
    (void)b; (void)handle; drawn_quads += quiet_vertices/4;
    const u32 *w = (const u32 *)quiet.v;
    unsigned long long s = 0;
    for (u32 i = 0; i < quiet_vertices*10; i++) s += (unsigned long long)w[i]*(i%1021+1);
    drawn_sum += s;
}
static void draw_frame(void) { drawn_quads = 0; drawn_sum = 0; los_render_overlay(batch); }
/* a zone map that puts a town right around the eye, which the rays do not meet */
static void THISCALL blind_line(void *self, void *scratch, const los_fan_line *l, u32 mask, void *cells)
{
    (void)self; (void)cells; (void)l; (void)mask;
    fan_data[0][0] = .01f; *(u32 *)&fan_data[0][1] = 0; fan_data[1][0] = .02f; *(u32 *)&fan_data[1][1] = 3; fan_data[2][0] = 1; *(u32 *)&fan_data[2][1] = 0;
    *(float *)(fan_types[3]+0x48) = 1e6f;
    *(u32 *)((u8 *)scratch+0x88) = (u32)fan_data; *(u32 *)((u8 *)scratch+0x8C) = 3;
}
static long long clock_us(void) { return (long long)(seconds()*1e6); }
/* Callbacks 5 ms apart until the work frame is done; the unit moves by `by` metres a second. */
static u32 callbacks_to_finish(float by)
{
    u32 n = 0;
    do {
        tick += 5; n++;
        *(float *)(shooter_spatial+0x30) += by*M*.005f;
        *(float *)(shooter_spatial+0x38) = land(*(float *)(shooter_spatial+0x30),*(float *)(shooter_spatial+0x34));
        los_update(cursor,0);
    } while (!g_los_overlay_work.header.complete && n < 600);
    return n;
}
static u32 disagree(void)
{
    u32 wrong = 0, tested = 0, count = los_overlay_point_count(&g_los_overlay_work);
    los_ground_context g; CHECK(los_ground_prepare(&g,shooter,0,LOS_MODE_SPOTTING));
    memcpy(g.eye,g_los_overlay_work.header.eye,12);
    for (u32 i = 0; i < count; i += 211) {
        const los_overlay_point *p = &g_los_overlay_work.points[i];
        float x = p->position[0]-g.eye[0], y = p->position[1]-g.eye[1];
        if (p->state != 1 && p->state != 2) continue;
        if (x*x+y*y < g_los_overlay_work.header.radius*g_los_overlay_work.header.radius)
            wrong += los_ground_classify(&g,p->position,g_los_ground_offset) != p->state, tested++;
    }
    CHECK(tested > 100);
    if (wrong*50 > tested) printf("%u of %u\n",wrong,tested);
    return wrong*50 > tested;
}
/* A squad in a building with firing positions round a block 60 m wide, in a world where they see different things. */
static float block[40][5];
static void __attribute__((cdecl)) block_points(u32 district, void *out, void *other, int flag)
{ (void)district; (void)other; (void)flag; u32 *v = out; v[0] = 2; v[2] = (u32)block; v[3] = 40; }
static void THISCALL block_cleanup(void *out) { (void)out; }
static void garrison(void)
{
    float keep[3]; memcpy(keep,shooter_spatial+0x30,12);
    int was = cheap; smoke[2] = -1; g_los_heights_of.step = 0;
    float x = 40000, y = -30000;
    cheap = 0; tab_at[0] = x; tab_at[1] = y;
    for (int j = 0; j < TAB; j++) for (int i = 0; i < TAB; i++) {
        float px = x+(float)(i-TAB/2)*8*M, py = y+(float)(j-TAB/2)*8*M; tab_land[j][i] = land(px,py); tab_type[j][i] = (u8)zone_type(px,py); }
    cheap = 3;
    for (u32 i = 0; i < 40; i++) {
        double a = i*.157; block[i][0] = x+(float)sin(a)*30*M; block[i][1] = y+(float)sin(a+1.5708)*30*M; block[i][2] = land(block[i][0],block[i][1])+(float)(i%4)*3*M;
    }
    float at[3] = {x,y,land(x,y)}; memcpy(shooter_spatial+0x30,at,12);
    *(u32 *)(module_descriptor+0x1A4) = 1; module_tables[1] = (u32)district_table; district_table[0] = (u32)district_vtable;
    district_vtable[0x3C/4] = (u32)ground_district_table; district_array[7] = (u32)district_link;
    *(u32 *)(district_link+4) = (u32)district_descriptor; *(float *)(district_descriptor+0x20) = 520; *(u32 *)(district_link+0x10) = 42;
    g_los_district_points = block_points; g_los_district_points_cleanup = block_cleanup;
    memset(&g_fan_checked,0,sizeof g_fan_checked);
    const los_overlay_header *h = &g_los_overlay_work.header;
    u32 n = 0, first = 0;
    g_los_motion_id = 0; g_los_overlay_budget = 3000;           /* just picked, at the shipped time per frame */
    do { tick += 5; los_update(cursor,0); n++;
         if (!first && g_los_overlay_published.header.active && g_los_overlay_published.header.next > 1000 && g_los_overlay_published.header.started_tick == h->started_tick) first = n;
    } while (!(h->complete && g_fan.on) && n < 4000);
    CHECK(h->complete && g_eyes.count == LOS_EYES_MOST && h->edge_next == h->edge_count && h->edge_count > 100);
    /* against the union of all forty */
    static los_ground_context g; CHECK(los_ground_prepare(&g,shooter,0,LOS_MODE_SPOTTING) && g.garrison.count == 40);
    u32 asked = 0, wrong = 0, visible = 0, middle = 0, count = los_overlay_point_count(&g_los_overlay_work);
    los_ground_context one = g; one.garrison.count = 0;
    for (u32 i = 7; i < count; i += 499) {
        const los_overlay_point *p = &g_los_overlay_work.points[i];
        float dx = p->position[0]-h->origin[0], dy = p->position[1]-h->origin[1];
        if ((p->state != 1 && p->state != 2) || dx*dx+dy*dy > h->radius*h->radius) continue;
        u32 real = los_ground_classify(&g,p->position,g_los_ground_offset);
        asked++; wrong += real != p->state; visible += real == 1;
        middle += los_ground_classify(&one,p->position,g_los_ground_offset) == 1;
    }
    printf("fan: a garrison of 40 positions: first picture after %u callbacks, whole after %u; %.1f%% differ from all rays of all positions (%u%% visible, %u%% from its middle alone)\n",
        first,n,100.0*wrong/asked,100*visible/asked,100*middle/asked);
    CHECK(first && first < n && n < 1000);
    CHECK(asked > 300 && wrong*25 < asked && visible > middle);
    /* the engine's pass follows behind the picture, and smoke brings a new one at once */
    u32 shown = g_los_overlay_published.header.started_tick;
    for (u32 i = 0; i < 80; i++) { tick += 5; los_update(cursor,0); }
    CHECK(!g_fan.on && !h->complete && g_los_overlay_published.header.started_tick == shown);
    for (u32 i = 0; i < 200; i++) { tick += 5; los_update(cursor,0); }          /* the watch learns the directions */
    smoke[0] = x+500*M; smoke[1] = y; smoke[2] = 80*M;
    for (n = 0; !(g_fan.on && h->complete) && n < 4000; n++) { tick += 5; los_update(cursor,0); }
    printf("fan: smoke before a garrison: shown after %u callbacks\n",n);
    CHECK(n < 1000);
    g_los_overlay_budget = 1000;
    smoke[2] = -1; *(u32 *)(module_descriptor+0x1A4) = 4096; cheap = was; g_los_heights_of.step = 0;
    memcpy(shooter_spatial+0x30,keep,12);
    for (u32 i = 0; i < 40; i++) callbacks_to_finish(15);
}
/* What a moving unit's finished sweeps leave out: of the lattice's points in the disk, those hidden from the same eye that lie in
 * a patch drawn as seen. Percent; *ms: a sweep's length on average. */
static float picture(float up, float speed, u32 *took)
{
    const los_overlay_header *h = &g_los_overlay_work.header;
    u32 n = h->cells, hidden = 0, missed = 0, extra = 0, total = 0, ms = 0, rounds = 4;
    for (u32 r = 0; r < rounds; r++) {
        do {
            tick += 5;
            *(float *)(shooter_spatial+0x30) += speed*M*.005f;
            *(float *)(shooter_spatial+0x38) = land(*(float *)(shooter_spatial+0x30),*(float *)(shooter_spatial+0x34))+up*M;
            los_update(cursor,0);
        } while (!h->complete);
        ms += tick-h->started_tick;
        los_ground_context g; los_ground_prepare(&g,shooter,0,LOS_MODE_SPOTTING); memcpy(g.eye,h->eye,12);
        n = h->cells;
        for (u32 y = 1; y < n; y += 3) for (u32 x = 1; x < n; x += 3) {
            u32 s = 32, best = 0;
            for (; s; s /= 2) {
                u32 a = x/s*s, b = y/s*s;
                if (a+s > n || b+s > n) continue;
                const los_overlay_point *p[4] = {&g_los_overlay_work.points[b*(n+1)+a],&g_los_overlay_work.points[b*(n+1)+a+s],&g_los_overlay_work.points[(b+s)*(n+1)+a],&g_los_overlay_work.points[(b+s)*(n+1)+a+s]};
                if (!p[0]->state || !p[1]->state || !p[2]->state || !p[3]->state) break;
                best = p[(x-a > s/2)+2*(y-b > s/2)]->state;
            }
            float q[3], cx, cy; los_overlay_lattice(&g_los_overlay_work,x,y,&cx,&cy);
            q[0] = h->origin[0]+cx; q[1] = h->origin[1]+cy; q[2] = land(q[0],q[1]);
            if (cx*cx+cy*cy > h->radius*h->radius*.95f) continue;
            u32 real = los_fan_classify(&g,q,g_los_ground_offset);
            total++; hidden += real == 2; missed += real == 2 && best != 2; extra += real == 1 && best == 2;
        }
    }
    CHECK(hidden > 1000 && extra*200 < total);
    *took = ms/rounds;
    return 100.0f*(float)missed/(float)hidden;
}

/* The whole way: a unit picked, its picture from the copy, drawn in a frame; the grid again when it is switched off. */
static void smooth_way(void)
{
    void **was_map = g_los_zone_map, **was_cells = g_los_cells_manager, *was_battle = g_los_battle;
    u32 was_controls = g_los_controls;
    float *box = (float *)(zone_layers+0x70), at[3] = {0,0,0}; memcpy(at,shooter_spatial+0x30,12);
    *(u32 *)(zone_map+0x20) = 2; box[0] = at[0]-290000; box[1] = at[1]-290000; box[2] = at[0]+290000; box[3] = at[1]+290000;
    memset(smoke_list,0,sizeof smoke_list); smoke[2] = -1;
    g_los_zone_map = &zone_map_p; g_los_cells_manager = &smoke_manager_p; g_los_battle = zone_map;
    g_los_world_ok = g_los_smooth = 1; g_smooth_event = zone_map;
    for (u32 i = 0; i < 200000 && !g_world.ready; i++) los_world_step(at);
    CHECK(g_world.ready);
    tick += 5; los_update(cursor,0); CHECK(los_smooth_shown(g_los_authorized_id));
    while (los_smooth_round()) tick += 12;
    for (u32 i = 0; i < 5; i++) { tick += 5; los_update(cursor,0); }
    const los_overlay_header *h = &g_los_overlay_work.header;
    CHECK(!h->mesh && h->complete && h->active && !g_fan.on && g_sm_front);
    draw_frame(); u32 smooth = drawn_quads; CHECK(smooth >= g_sm_picture[g_sm_front-1].count/2 && !g_sm_reading);
    /* after a pause the old picture is not shown while the new one is made */
    tick += 1000; los_update(cursor,0); CHECK(los_smooth_shown(g_los_authorized_id)); draw_frame(); CHECK(drawn_quads < 5000);
    while (los_smooth_round()) tick += 12;
    tick += 5; los_update(cursor,0); draw_frame(); CHECK(drawn_quads == smooth);
    /* one to four real threads come to the same picture, also when their number changes while they work */
    {
        static float single[LOS_SM_SIDE*LOS_SM_SIDE]; static los_ground_context g;
        CHECK(los_ground_prepare(&g,shooter,0,LOS_MODE_SPOTTING)); g.garrison.count = 0;
        u32 was = g_sm_sight[g_sm_drawn].job.id, mode = g_sm_sight[g_sm_drawn].job.mode; float radius = g_sm_sight[g_sm_drawn].job.world.radius, x = g.eye[0];
        for (u32 i = 0; i < LOS_SM_SIDE*LOS_SM_SIDE; i++) single[i] = g_sm_now[i].state ? g_sm_now[i].now : 9;
        g_smooth_tried = 0; CHECK(los_smooth_thread() && thread_count >= 4);
        for (u32 n = 1; n <= 5; n++) {
            g_los_threads = n < 5 ? n : 1;
            memset(&g_sm_stat,0,sizeof g_sm_stat);
            double from = seconds(); u32 front = g_sm_front, pictures = 0;
            tick += 1000;
            while (seconds()-from < .8) {              /* ten steps a second, as the game's */
                struct timespec ms = {0,1000000}; nanosleep(&ms,0);
                tick = 2000000+(u32)(seconds()*1000)%100000000;
                double t = seconds()-from;
                if (n == 5) g_los_threads = 1+(u32)(t*50)%4;
                g.eye[0] = t > .5 ? x : x+(float)(int)(t*10)*1.5f*M;
                los_smooth_submit(&g,was,mode,radius);
                if (g_sm_front != front) { front = g_sm_front; pictures++; }
            }
            u32 wrong = 0;
            for (u32 i = 0; i < LOS_SM_SIDE*LOS_SM_SIDE; i++) wrong += single[i] < 9 && single[i] != (g_sm_now[i].state ? g_sm_now[i].now : 9);      /* others: left behind beyond the rim */
            if (n < 5) printf("smooth: %u threads: %u pictures in 0.8 s, sights %u of %u us, at most %u ms between two\n",n,g_sm_stat.rounds,g_sm_stat.sights,g_sm_stat.sights ? (g_sm_stat.lines+g_sm_stat.points)/g_sm_stat.sights : 0,g_sm_stat.gap);
            if (wrong) printf("  %u points differ\n",wrong);
            CHECK(!wrong && pictures > 5);
        }
        g_los_threads = 1; tick += 5; los_update(cursor,0);
    }
    /* another unit's picture is never drawn for this one */
    g_sm_picture[g_sm_front-1].id++; draw_frame(); CHECK(drawn_quads < 5000);      /* the rings stay */ g_sm_picture[g_sm_front-1].id--;
    /* MESH off takes it away at once */
    g_los_smooth = 0; for (u32 i = 0; i < 200 && !(h->mesh && h->complete); i++) { tick += 5; los_update(cursor,0); }
    CHECK(h->mesh && h->complete && !los_smooth_shown(g_los_authorized_id));
    for (u32 i = 0; i < 1000; i++) { struct timespec ms = {0,1000000}; nanosleep(&ms,0); draw_frame(); if (drawn_quads > 1000) break; }
    CHECK(drawn_quads > 1000);
    printf("smooth: through the whole way: %u quads in a frame\n",smooth);
    g_los_world_ok = 0; g_los_controls = was_controls;
    g_los_zone_map = was_map; g_los_cells_manager = was_cells; g_los_battle = was_battle;
}
static int sweep_main(void)
{
    cheap = 1; hill = 1; smoke[2] = -1; real_clock = clock_us; tick = 100000;
    g_los_overlay_cells = 512; g_los_overlay_budget = 1000;
    *(u32 *)(module_descriptor+0x1A4) = 4096;
    optics_range = 260000; *(float *)(optics+0x30) = 100; distance_multiplier = .35f;
    float at[3] = {5000,5000,0}; at[2] = land(5000,5000); memcpy(shooter_spatial+0x30,at,12);
    static u32 picked[1]; picked[0] = (u32)shooter;
    cursor[0x70] = 1; *(u32 *)(cursor+0x3C) = (u32)selection; *(u32 *)(selection+0x2C) = (u32)picked; *(u32 *)(selection+0x30) = 1;
    *(u32 *)(world+0x64) = (u32)viewing_player; *(u32 *)(viewing_player+0x5C) = 0;
    *(u32 *)(shooter+0x140) = (u32)visibility_module; visibility_module[0x28] = 2; *(float *)(visibility_module+0x24) = stealth_distance_scale;
    *(u32 *)(shooter+0xE4) = (u32)shooter_spatial; g_los_stealth_distance_scale = &stealth_distance_scale;
    hold_mode(1);
    u32 first = callbacks_to_finish(0);
    const los_overlay_header *h = &g_los_overlay_work.header;
    printf("fan: a unit just picked: whole after %u callbacks of 1 ms (%u spokes, radius %.0f m)\n",first,g_fan_checked.spokes,h->radius/M);
    CHECK(h->complete && h->adaptive); CHECK(g_fan.on); CHECK(!disagree());
    /* the detail at the edges is there at once: patches down to single cells, every boundary refined */
    CHECK(h->edge_next == h->edge_count && h->edge_count > 200);
    u32 sweeps = 0, started = h->started_tick, from = tick, longest = 0;
    for (u32 i = 0; i < 400; i++) {
        u32 n = callbacks_to_finish(15);
        if (n > longest) longest = n;
        if (h->started_tick != started) { sweeps++; started = h->started_tick; }
        if (tick-from >= 1000) break;
    }
    printf("fan: on the move at 15 m/s: %u sweeps a second, the longest %u callbacks\n",sweeps,longest);
    CHECK(sweeps >= 7 && g_fan.on && h->adaptive);
    /* it stops: the dense grid from the same fan, then the engine's own answers behind it */
    for (u32 i = 0; i < 100 && (h->adaptive || !h->complete); i++) { tick += 5; los_update(cursor,0); }
    for (u32 i = 0; i < 400 && (h->adaptive || !h->complete); i++) callbacks_to_finish(0);
    CHECK(h->complete && !h->adaptive && g_fan.on && !disagree());
    u32 shown = g_los_overlay_published.header.started_tick;
    for (u32 i = 0; i < 70; i++) { tick += 5; los_update(cursor,0); }
    CHECK(!g_fan.on && !h->complete && g_los_overlay_published.header.started_tick == shown);
    /* smoke lands meanwhile: seen by the spokes, and a fresh picture follows at once; and again when it clears */
    for (int clears = 0; clears < 2; clears++) {
        const float *eye = g_los_overlay_work.header.eye;
        smoke[0] = eye[0]+900*M; smoke[1] = eye[1]+300*M; smoke[2] = clears ? -1 : 60*M;
        u32 waited = 0;
        while (!(g_fan.on && h->complete) && waited < 400) { tick += 5; los_update(cursor,0); waited++; }
        printf("fan: smoke %s: shown after %u callbacks\n",clears ? "clears" : "lands",waited);
        CHECK(waited < 300 && !disagree());
        for (u32 i = 0; i < 100; i++) callbacks_to_finish(0);                  /* back to the dense grid */
        while (g_fan.on && waited++ < 2000) { tick += 5; los_update(cursor,0); }  /* and to the engine's answers */
        CHECK(!g_fan.on);
    }
    garrison();
    /* a helicopter 104 m up, where the game is slow: its sweeps take longer than 100 ms and are still whole */
    {
        float keep[3]; memcpy(keep,shooter_spatial+0x30,12);
        int was = cheap; cheap = 0; hill = .25f; tab_at[0] = keep[0]; tab_at[1] = keep[1];
        for (int j = 0; j < TAB; j++) for (int i = 0; i < TAB; i++) {
            float px = keep[0]+(float)(i-TAB/2)*8*M, py = keep[1]+(float)(j-TAB/2)*8*M; tab_land[j][i] = land(px,py); tab_type[j][i] = (u8)zone_type(px,py); }
        cheap = 3; g_los_heights_of.step = 0;
        u32 slow, quick;
        g_los_overlay_budget = 900; float missing = picture(104,50,&slow);
        g_los_overlay_budget = 3000; float least = picture(104,50,&quick);
        printf("fan: a helicopter in flight: %.1f%% of the hidden ground left out at %u ms a sweep, %.1f%% at %u ms\n",missing,slow,least,quick);
        CHECK(slow > 100 && missing < 6 && least < 6);
        g_los_overlay_budget = 1000; cheap = was; hill = 1; g_los_heights_of.step = 0;
        memcpy(shooter_spatial+0x30,keep,12);
        for (u32 i = 0; i < 40; i++) callbacks_to_finish(15);
    }
    /* what a finished sweep costs the renderer to turn into quads */
    batch[0] = (u32)mesh_vtable; mesh_vtable[0] = (u32)quiet_allocate; mesh_vtable[2] = (u32)quiet_commit;
    double spent = 0; u32 drawn = 0;
    for (u32 i = 0; i < 40; i++) {
        callbacks_to_finish(15);
        double t = seconds(); los_render_overlay(batch); spent += seconds()-t; drawn++;
    }
    printf("fan: %.1f ms to draw a new sweep (%u recorded quads)\n",spent*1000/drawn,g_los_record.count);
    /* the same from the builder's thread: the unit drives on while frames are drawn, never an empty one, each a whole recording;
     * once both rest, the picture is the one made while drawing */
    with_thread = 1; g_los_builder_tried = 0; g_los_front = 0; g_los_record.valid = 0;
    los_render_overlay(batch); CHECK(g_los_builder);
    for (u32 i = 0; i < 2000 && !g_los_front; i++) { struct timespec ms = {0,1000000}; nanosleep(&ms,0); los_render_overlay(batch); }
    CHECK(g_los_front); if (!g_los_front) return 1;
    double slowest = 0; u32 pictures = 0, last = 0;
    for (u32 i = 0; i < 300; i++) {
        tick += 5; *(float *)(shooter_spatial+0x30) += 15*M*.005f;
        *(float *)(shooter_spatial+0x38) = land(*(float *)(shooter_spatial+0x30),*(float *)(shooter_spatial+0x34));
        los_update(cursor,0);
        double t = seconds(); draw_frame(); t = seconds()-t;
        if (t > slowest) slowest = t;
        CHECK(drawn_quads > 1000);
        if (g_los_built[g_los_front-1].key.sequence != last) { last = g_los_built[g_los_front-1].key.sequence; pictures++; }
    }
    printf("fan: with a thread: %u pictures over 300 frames, the slowest frame %.1f ms\n",pictures,slowest*1000);
    CHECK(pictures > 5);
    for (u32 i = 0; i < 3000 && (g_los_building || g_los_built[g_los_front-1].key.sequence != g_los_overlay_published.header.sequence); i++) {
        struct timespec ms = {0,1000000}; nanosleep(&ms,0); los_render_overlay(batch); }
    draw_frame();
    unsigned long long threaded = drawn_sum; u32 threaded_quads = drawn_quads;
    while (g_los_building) {}
    g_los_builder = 0; g_los_record.valid = 0; g_los_overlay_cache_sequence = 0;
    draw_frame();
    CHECK(threaded_quads == drawn_quads && threaded == drawn_sum);
    g_los_builder = 1; smooth_way();
    /* two tasks a frame over one batch: the second is skipped and colours make up for it from the next frame on; over two
     * batches both draw */
    int one = 1, two = 2; u32 other[1];
    memset(&g_los_frame,0,sizeof g_los_frame);
    for (u32 i = 0; i < 4; i++) { CHECK(los_first_task(&one,batch) && g_los_drawn_twice == (i > 0)); CHECK(!los_first_task(&two,batch)); tick += 5; }
    for (u32 i = 0; i < 4; i++) { CHECK(los_first_task(&one,batch) && los_first_task(&two,other)); tick += 5; }
    CHECK(!g_los_drawn_twice);
    for (u32 i = 0; i < 4; i++) { CHECK(los_first_task(&one,batch)); tick += 5; }     /* one alone */
    tick += 500; CHECK(los_first_task(&two,batch)); tick += 5; CHECK(los_first_task(&two,batch));   /* the first one gone */
    /* a colour drawn once in place of two layers of it */
    g_los_drawn_twice = 1; CHECK(los_mesh_colour(0x80123456) == 0xC0123456 && los_mesh_colour(0xFF000000) == 0xFF000000 && !los_mesh_colour(0)); g_los_drawn_twice = 0;
    true_colours_test();
    /* rules that do not fit: the comparison notices and hands over to the engine */
    cheap = 2; g_los_heights_of.step = 0; memset(&g_fan_checked,0,sizeof g_fan_checked);
    fan_vt[2] = (void *)blind_line;
    for (u32 i = 0; i < 3000 && !g_fan_rest.ms; i++) callbacks_to_finish(400);
    CHECK(g_fan_rest.ms == LOS_FAN_REST_MS && !g_fan.on && g_los_fan_ok);
    callbacks_to_finish(400); CHECK(h->complete && !g_fan.on);
    /* it tries again after a while, and rests twice as long when it is no better */
    tick += LOS_FAN_REST_MS;
    for (u32 i = 0; i < 3000 && g_fan_rest.ms == LOS_FAN_REST_MS; i++) callbacks_to_finish(400);
    CHECK(g_fan_rest.ms == 2*LOS_FAN_REST_MS && !g_fan.on);
    /* where the rules fit it is back for good, as if nothing had been */
    *(float *)(fan_types[3]+0x48) = 9*M; fan_vt[2] = (void *)fan_line;
    tick += 2*LOS_FAN_REST_MS; memset(&g_fan_checked,0,sizeof g_fan_checked);
    for (u32 i = 0; i < 3000 && g_fan_rest.ms; i++) callbacks_to_finish(400);
    CHECK(!g_fan_rest.ms && g_fan.on);
    return failed != 0;
}
static int fan_result;
static void on_fan_stack(void) { fan_result = fan_main(); }
int main(void)
{
    void *stack = mmap(0,4*1024*1024,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    if (stack == MAP_FAILED) return 2;
    getcontext(&test_context);
    test_context.uc_stack.ss_sp = stack; test_context.uc_stack.ss_size = 4*1024*1024;
    test_context.uc_link = &host_context;
    makecontext(&test_context,on_fan_stack,0);
    swapcontext(&host_context,&test_context);
    if (failed) printf("fan tests FAILED at line %d\n",failed);
    return fan_result;
}
