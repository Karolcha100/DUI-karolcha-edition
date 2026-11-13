/* Current LOS query, producer, mesh and owned-task regression tests.
 * Engine/Win32 calls are mocked; this does not prove the Windows ABI or game layouts. */
#define _GNU_SOURCE
#include <sys/mman.h>
#include <ucontext.h>
typedef unsigned int u32;
typedef unsigned char u8;
typedef int BOOL;
typedef void *HANDLE;
#define WINAPI __attribute__((stdcall))
#define THISCALL __attribute__((thiscall))
static int failed, alt;
static u32 tick = 1000, counter_step, forward_calls, height_cost = 4;
static long long counter;
static int missing_terrain, high_terrain;
static float minimum_range, distance_multiplier = 1;
static u8 shooter[0x1A4], shooter_spatial[0xE8], descriptor[0x40], cursor[0x90], selection[0x34];
static void *manager = (void *)0x1234;
static void *memset(void *d,int c,u32 n) { u8 *p=d; while(n--) *p++=(u8)c; return d; }
static void *memcpy(void *d,const void *s,u32 n) { u8 *p=d; const u8 *q=s; while(n--) *p++=*q++; return d; }
static void log_s(const char *s) { (void)s; }
static int heap_ptr(const void *p) { return (u32)p >= 0x10000; }
static u32 WINAPI GetTickCount(void) { return tick; }
static BOOL WINAPI QueryPerformanceCounter(long long *out) { *out=counter; counter+=counter_step; return 1; }
static BOOL WINAPI QueryPerformanceFrequency(long long *out) { *out=1000000; return 1; }
static HANDLE WINAPI GetModuleHandleA(const char *s) { (void)s; return 0; }
static void *WINAPI GetProcAddress(HANDLE h,const char *s) { (void)h; (void)s; return 0; }
static void *hook(u32 at,const u8 *expect,u32 n,void *to) { (void)at; (void)expect; (void)n; (void)to; return 0; }
static int g_los_overlay;
static u32 g_los_overlay_cells=512, g_los_overlay_budget=3000, g_los_overlay_opacity=100;
#include "../src/los.h"
extern int puts(const char *);
extern int printf(const char *,...);
#define CHECK(c) do { if (!(c) && !failed) { failed=__LINE__; printf("Failed line %d: %s\n",__LINE__,#c); } } while(0)
static short WINAPI key_state(int key) { CHECK(key==0x12); return alt ? (short)0x8000 : 0; }
static float terrain_z(float x,float y)
{ return 32767.0625f+x*.002f+y*.003f+(high_terrain ? 10000 : 0); }
static struct { u32 before; los_mesh_vertex v[256]; u32 after; } vertices;
static struct { u32 before; u32 v[384]; u32 after; } indices;
static u32 batch[1], mesh_vtable[3], short_indices, allocated_quads, allocations, commits, emitted;
static int missing_vertices, excessive_base;
static u8 visited[LOS_OVERLAY_MAX_POINTS];
static u8 module_descriptor[0xB8], optics[0x80];
static void *module_descriptor_ptr = module_descriptor;
static u32 module_tables[1], table[1], table_vtable[16], optics_array[32];
static u8 relief_enabled = 1, obstacles_enabled = 1;
static u8 terrain_types[3][0x60];
static float run_lengths[16];
static u32 run_types[16], run_count, ground_queries, snapshot_calls;
static int terrain_hit, use_heap_vectors, frees, allocator_frees, map_cleanups, endpoint_oracle;
static float terrain_distance = 100, optics_range = 13000;
static u32 shooter_kind = 2;
static u8 heap_runs[128], heap_cells[128], heap_scratch[4][128];
static u8 tasks[4][0x48], proxy[0xB4], task_resources[0x14], task_resource[0x30];
static u32 tasks_allocated, tasks_registered, tasks_removed, proxy_updates, proxy_destroys;
static u32 tasks_pending[4], task_callbacks, tasks_rescheduled;
static void *task_manager = (void *)0x123;

static void check_progressive_order(void)
{
    for (u32 cells = 16; cells <= 512; cells += 2) {
        u32 count = (cells+1)*(cells+1), coarse_stride = los_overlay_coarse_stride(cells);
        u32 n = cells/coarse_stride;
        memset(visited,0,count);
        for (u32 i = 0; i < count; i++) {
            u32 index = los_overlay_grid_index(cells,i);
            CHECK(index < count);
            if (index >= count) return;
            CHECK(!visited[index]); visited[index] = 1;
            if (i < (n+1)*(n+1))
                CHECK(index % (cells+1) % coarse_stride == 0 && index / (cells+1) % coarse_stride == 0);
        }
        for (u32 i = 0; i < count; i++) CHECK(visited[i]);
    }
}

static void check_mesh_reduction(void)
{
    los_overlay_frame *frame = &g_los_overlay_work;
    frame->header.cells = 512; frame->header.active = 1; frame->header.next = 720+513*513;
    memset(frame->ring,0,sizeof frame->ring);
    for (u32 y = 0; y <= 512; y++) for (u32 x = 0; x <= 512; x++) {
        los_overlay_point *p = &frame->points[y*513+x];
        p->state = 2; p->position[0] = (float)x; p->position[1] = (float)y;
        p->position[2] = terrain_z((float)x,(float)y);
    }
    los_overlay_cache_mesh(frame);
    CHECK(g_los_overlay_quad_count == 32*32); /* 256 flat fine faces become one. */
    u32 island = 4*513+4;
    frame->points[island].state = 1;
    los_overlay_cache_mesh(frame); CHECK(g_los_overlay_quad_count > 32*32);
    frame->points[island].state = 2;
    frame->points[island].position[2] += 100;
    los_overlay_cache_mesh(frame); CHECK(g_los_overlay_quad_count > 32*32); /* Preserve a ridge. */
    frame->points[island].position[2] -= 100;
    for (u32 i = 0; i < LOS_OVERLAY_MAX_POINTS; i++) frame->points[i].state = 1;
    los_overlay_cache_mesh(frame); CHECK(!g_los_overlay_quad_count);
    frame->points[island].state = 2;
    los_overlay_cache_mesh(frame); CHECK(g_los_overlay_quad_count == 4); /* Hidden interior, clear corners. */
    frame->points[island].state = 3;
    los_overlay_cache_mesh(frame); CHECK(!g_los_overlay_quad_count);
    /* Only coarse samples available: display a preview instead of waiting for fine samples. */
    for (u32 i = 0; i < LOS_OVERLAY_MAX_POINTS; i++) frame->points[i].state = 0;
    const u32 corners[4] = {0,16,16*513,16*513+16};
    frame->header.next = 720+33*33;
    for (u32 i = 0; i < 4; i++) frame->points[corners[i]].state = 2;
    los_overlay_cache_mesh(frame); CHECK(g_los_overlay_quad_count == 1);
    frame->points[island].state = 3;
    los_overlay_cache_mesh(frame); CHECK(!g_los_overlay_quad_count);
    frame->header.next = 720+513*513;
    /* Worst case: every cell crosses a visibility boundary, plus a full ring. */
    for (u32 y = 0; y <= 512; y++) for (u32 x = 0; x <= 512; x++)
        frame->points[y*513+x].state = (x+y)%2 ? 1 : 2;
    for (u32 i = 0; i < LOS_OVERLAY_RING*2; i++) frame->ring[i].state = 1;
    los_overlay_cache_mesh(frame); CHECK(g_los_overlay_quad_count == 512*512+LOS_OVERLAY_RING);
    for (u32 i = 0; i < g_los_overlay_quad_count; i++) {
        const los_overlay_quad *p = &g_los_overlay_quads[i];
        CHECK(p->a < LOS_OVERLAY_MAX_POINTS+720 && p->b < LOS_OVERLAY_MAX_POINTS+720 &&
              p->c < LOS_OVERLAY_MAX_POINTS+720 && p->d < LOS_OVERLAY_MAX_POINTS+720);
    }
}

static void THISCALL overlay_allocate(void *b, los_mesh_allocation *out, u32 v, u32 n, u32 a, u32 c)
{
    CHECK(b == batch && v && v <= 256 && v % 4 == 0 && n == v/4*6 && !a && !c);
    allocated_quads = v/4; allocations++;
    memset(&vertices,0xCC,sizeof vertices); memset(&indices,0xCC,sizeof indices);
    vertices.before = vertices.after = 0x12345678; indices.before = indices.after = 0x87654321;
    out->vertices = missing_vertices ? 0 : (u32)vertices.v;
    out->indices = (u32)indices.v; out->short_indices = short_indices;
    out->base_vertex = excessive_base ? 65535 : 100; out->handle = 123;
}
static void THISCALL overlay_commit(void *b, u32 handle)
{
    CHECK(b == batch && handle == 123); commits++;
    CHECK(vertices.before == 0x12345678 && vertices.after == 0x12345678);
    CHECK(indices.before == 0x87654321 && indices.after == 0x87654321);
    if (missing_vertices || excessive_base) {
        CHECK(vertices.v[0].colour == 0xCCCCCCCC && indices.v[0] == 0xCCCCCCCC); return;
    }
    for (u32 i = 0; i < allocated_quads * 6; i++) {
        u32 n = short_indices ? ((unsigned short *)indices.v)[i] : indices.v[i];
        CHECK(n >= 100 && n < 100 + allocated_quads*4);
    }
    u32 index_words = allocated_quads * (short_indices ? 3 : 6);
    if (index_words < 384) CHECK(indices.v[index_words] == 0xCCCCCCCC);
    for (u32 i = 0; i < allocated_quads*4; i++) {
        const los_mesh_vertex *v = &vertices.v[i];
        CHECK(los_close(v->position[2], terrain_z(v->position[0],v->position[1]) + 26, 0.01f));
        CHECK(v->u == 13000 && v->v == 0.5f && !v->extrude[0] && !v->extrude[1]);
        CHECK(v->colour == 0xFFFFC060 || v->colour == 0xFF402060 || v->colour == 0x00402060 ||
              v->colour == 0x80402060);
    }
    if (allocated_quads < 64) CHECK(vertices.v[allocated_quads*4].colour == 0xCCCCCCCC);
    emitted += allocated_quads;
}

static void *THISCALL ground_snapshot(void *out, void *sp)
{
    CHECK(sp == shooter_spatial); snapshot_calls++;
    memset(out,0,52); memcpy(out,(u8 *)sp+0x30,12);
    *(u32 *)((u8 *)out+0x28) = *(u32 *)((u8 *)sp+0xE4);
    *(float *)((u8 *)out+0x2C) = *(float *)((u8 *)sp+0x7C);
    return out;
}
static void THISCALL ground_table(void *self, u32 *view, void *extra)
{ CHECK(self == table && !extra); view[0] = (u32)optics_array; view[1] = 32; }
static float __attribute__((cdecl)) ground_range(void *sp, void *snap, void *op)
{ CHECK(sp == shooter_spatial && op == optics && snap); return optics_range; }
static u32 THISCALL ground_kind(void *unit) { CHECK(unit == shooter); return shooter_kind; }
static float __attribute__((cdecl)) ground_altitude(void *sp, float alt)
{ CHECK(sp == shooter_spatial && alt == *(float *)(shooter_spatial+0x7C)); return 0.75f; }
static u8 THISCALL ground_terrain(void *self,const float *from,const float *to,float *hit,int flag)
{
    CHECK(self == manager && !flag);
    if (from[2] == 1000000) {
        memcpy(hit,from,12); hit[2] = terrain_z(from[0],from[1]); counter += height_cost; return !missing_terrain;
    }
    (void)to;
    if (!terrain_hit) return 0;
    memcpy(hit,from,12); hit[0] += terrain_distance; return 1;
}
static void THISCALL ground_cells(void *self,void *out,const float *from,const float *to)
{
    CHECK(self == manager && from && to);
    CHECK(*(u32 *)((u8 *)out+0x8C) == (u32)((u8 *)out+4));
    CHECK(!*(u32 *)((u8 *)out+0x84) && !*(u32 *)((u8 *)out+0x90));
    if (use_heap_vectors) {
        *(u32 *)((u8 *)out+0x84) = 1; *(u32 *)((u8 *)out+0x8C) = (u32)heap_cells;
    }
}
static int oracle_hidden(float x, float y)
{
    return (x > optics_range*.15f && x < optics_range*.45f && y > -optics_range*.5f && y < optics_range*.5f) ||
        y > optics_range*.4f;
}
static void __attribute__((cdecl)) ground_walk(void *scratch,const float *from,const float *to,void *runs,
    int relief,int ground,int zero,int flags,void *extra,void *cells)
{
    CHECK(relief == (shooter_kind == 4 || relief_enabled) && ground == 1 && !zero && flags == 2 && !extra && cells);
    CHECK(from && to); ground_queries++; counter += 10;
    const u32 offsets[4] = {0,0x90,0xE0,0x170}, caps[4] = {0x80,0x40,0x80,0x180};
    for (u32 i = 0; i < 4; i++) {
        u8 *v = (u8 *)scratch+offsets[i];
        CHECK(!*(u32 *)(v+caps[i]) && *(u32 *)(v+caps[i]+8) == (u32)v && !*(u32 *)(v+caps[i]+12));
        if (use_heap_vectors) { *(u32 *)(v+caps[i]) = 1; *(u32 *)(v+caps[i]+8) = (u32)heap_scratch[i]; }
    }
    u8 *v = runs;
    CHECK(!*(u32 *)(v+0x80) && *(u32 *)(v+0x88) == (u32)v && !*(u32 *)(v+0x8C));
    if (use_heap_vectors) { *(u32 *)(v+0x80) = 1; *(u32 *)(v+0x88) = (u32)heap_runs; }
    u32 *data = (u32 *)*(u32 *)(v+0x88);
    u32 count = run_count;
    if (endpoint_oracle) {
        count = oracle_hidden(to[0],to[1]) ? 1 : 0;
        if (count) { ((float *)data)[0] = optics_range; data[1] = 2; }
    } else for (u32 i = 0; i < count; i++) {
        ((float *)data)[i*2] = run_lengths[i]; data[i*2+1] = run_types[i];
    }
    *(u32 *)(v+0x8C) = count;
}
static u8 *THISCALL ground_type(void *self,u32 type)
{ CHECK(self == manager && type < 3); return terrain_types[type]; }
static u8 THISCALL ground_blocks(void *type,u32 kind)
{ CHECK(kind == shooter_kind); return ((u8 *)type)[0x55]; }
static float THISCALL ground_forest(void *type,u32 kind,u32 target_kind,float altitude)
{
    CHECK(kind == shooter_kind && target_kind == 0);
    CHECK(altitude == (kind == 4 ? 0.75f : 0));
    return *(float *)((u8 *)type+0xC);
}
static u8 THISCALL ground_map_add(void *out,const u32 *type,u32 **pair)
{
    u32 *map = out, *data = (u32 *)map[1], count = map[0];
    CHECK(data == map+2 && count < 3);
    for (u32 i = 0; i < count; i++) if (data[i*2] == *type) { *pair = data+i*2; return 0; }
    *pair = data+count*2; map[0]++; return 1;
}
static void THISCALL ground_map_cleanup(void *map) { CHECK(map); map_cleanups++; }
static void __attribute__((cdecl)) ground_free(u32 flags,void *p)
{ CHECK(!flags && (p == heap_runs || p == heap_scratch[0] || p == heap_scratch[1] || p == heap_scratch[2] || p == heap_scratch[3])); frees++; }
static void *__attribute__((cdecl)) ground_allocator(void) { return manager; }
static void THISCALL ground_allocator_free(void *self,void *p)
{ CHECK(self == manager && p == heap_cells); allocator_frees++; }

static void * __attribute__((cdecl)) task_allocate(u32 size)
{ CHECK(size == 0x48 && tasks_allocated < 4); return tasks[tasks_allocated++]; }
static void *THISCALL task_construct(void *task) { memset(task,0,0x48); return task; }
static u32 task_index(void *task)
{
    for (u32 i = 0; i < tasks_allocated; i++) if (task == tasks[i]) return i;
    CHECK(0); return 0;
}
static void THISCALL task_register(void *task,void *self,int enabled)
{
    CHECK(self == task_manager && enabled == 1 && *(u32 *)task == (u32)g_los_task_vtable);
    tasks_pending[task_index(task)] = 1; tasks_registered++;
}
static void THISCALL task_reschedule(void *task,u32 delay)
{ CHECK(delay == 1); tasks_pending[task_index(task)] = 1; tasks_rescheduled++; }
/* Engine tasks leave the queue when dispatched; callbacks must requeue themselves. */
static void dispatch_task(void *task)
{
    u32 i = task_index(task);
    if (!tasks_pending[i]) return;
    tasks_pending[i] = 0; task_callbacks++;
    los_overlay_task_render(task);
}
static void *THISCALL task_destroy(void *task,u32 flags)
{ CHECK(task && flags == 1); tasks_pending[task_index(task)] = 0; tasks_removed++; return task; }
static void THISCALL proxy_update(void *p) { CHECK(p == proxy); proxy_updates++; }
static void *THISCALL proxy_destroy(void *p,u32 flags)
{ CHECK(p == proxy && flags == 5 && tasks_removed == tasks_registered); proxy_destroys++; return p; }
static void THISCALL normal_cursor(void *c,u32 event,void *order,void *position,int flag)
{ CHECK(c == cursor && event == 4 && order == (void *)0xAB && position == 0 && flag == 1); forward_calls++; }
static void update_cursor(void)
{ tick += 16; hk_cursor_feedback(cursor,4,(void *)0xAB,0,1); }

static void check_whole_level_refinement(void)
{
    los_overlay_frame *frame = &g_los_overlay_work;
    frame->header.active = 1; frame->header.cells = 128;
    memset(frame->ring,0,sizeof frame->ring);
    for (u32 y = 0; y <= 128; y++) for (u32 x = 0; x <= 128; x++) {
        los_overlay_point *p = &frame->points[y*129+x];
        p->position[0] = x; p->position[1] = y; p->position[2] = 0;
        p->state = (x+y)%2 ? 1 : 2;
    }
    /* Ready fine points alone must not make individual patches change level. */
    frame->header.next = 720+33*33; los_overlay_cache_mesh(frame);
    CHECK(g_los_overlay_quad_count == 32*32);
    frame->header.next = 720+65*65; los_overlay_cache_mesh(frame);
    CHECK(g_los_overlay_quad_count == 64*64);
    frame->header.next = 720+129*129; los_overlay_cache_mesh(frame);
    CHECK(g_los_overlay_quad_count == 128*128);
}

static int los_test_main(void)
{
    g_los_overlay = alt = 1;
    g_los_distance_multiplier = &distance_multiplier;
    g_los_overlay_minimum_range = &minimum_range;
    g_los_key_state = key_state; g_los_frequency = 1000000;
    g_los_terrain_manager = &manager;
    *(u32 *)(shooter+0xE4) = (u32)shooter_spatial;
    *(u32 *)(shooter_spatial+4) = (u32)descriptor;
    *(u32 *)(cursor+0x3C) = (u32)selection;
    batch[0] = (u32)mesh_vtable;
    mesh_vtable[0] = (u32)overlay_allocate; mesh_vtable[2] = (u32)overlay_commit;

    check_progressive_order();
    counter_step = 0; height_cost = 4; minimum_range = 0; missing_terrain = 0;
    distance_multiplier = 1; g_los_overlay_cells = 128;
    *(u32 *)(shooter+0x20) = 7; *(u32 *)(shooter_spatial+0xE4) = 2;
    memset(shooter_spatial+0x30,0,12); *(float *)(shooter_spatial+0x7C) = 0;
    *(float *)(descriptor+0x3C) = 520;
    module_tables[0] = (u32)table; table[0] = (u32)table_vtable;
    table_vtable[0x3C/4] = (u32)ground_table; optics_array[7] = (u32)optics;
    g_los_module_descriptor = &module_descriptor_ptr; g_los_module_tables = module_tables;
    g_los_snapshot = ground_snapshot; g_los_ground_range = ground_range;
    g_los_kind = ground_kind; g_los_altitude = ground_altitude;
    g_los_relief_enabled = &relief_enabled; g_los_obstacles_enabled = &obstacles_enabled;
    g_los_cells_manager = g_los_types_manager = &manager;
    g_los_terrain = ground_terrain; g_los_cells = ground_cells; g_los_walk = ground_walk;
    g_los_type = ground_type; g_los_type_blocks = ground_blocks; g_los_forest_cost = ground_forest;
    g_los_map_add = ground_map_add; g_los_map_cleanup = ground_map_cleanup;
    g_los_vector_free = ground_free; g_los_allocator = ground_allocator; g_los_allocator_free = ground_allocator_free;
    los_ground_context context;
    CHECK(los_ground_prepare(&context,shooter,0) && context.range == 13000 && context.eye[2] == 520);
    float endpoint[3] = {1000,0,0}, offset[3] = {0,0,520}; u8 blocked;
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 13000 && !blocked);
    context.obstacles = 0; terrain_hit = 1;
    u32 prior_queries = ground_queries;
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 13000 && !blocked && ground_queries == prior_queries);
    context.obstacles = 1; terrain_hit = 0;
    /* Hills cap the range and set blocked. Without relief checks they do neither. */
    terrain_hit = 1;
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 100 && blocked);
    context.relief = relief_enabled = 0;
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 13000 && !blocked);
    context.relief = relief_enabled = 1; terrain_hit = 0;
    /* A town between clear stretches blocks at its entry. Cover at the two ends
     * is allowed, just as AEDB90 and B3BCCE..B3BCDB prescribe. */
    run_count = 3; run_lengths[0] = 30; run_lengths[1] = 40; run_lengths[2] = 50;
    run_types[0] = 0; run_types[1] = 1; run_types[2] = 0; terrain_types[1][0x56] = 1;
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 30 && blocked);
    run_types[0] = 1; run_types[1] = 0; run_types[2] = 1;
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 13000 && !blocked);
    /* Forest cost aggregates repeated types, independently of hard blockage. */
    terrain_types[1][0x55] = 1; *(float *)(terrain_types[1]+0xC) = 2;
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 12840 && !blocked);
    minimum_range = 12900;
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 12900 && !blocked); minimum_range = 0;
    use_heap_vectors = 1;
    los_ground_test(&context,endpoint,offset,&blocked);
    CHECK(frees == 5 && allocator_frees == 1); use_heap_vectors = 0;
    *(u32 *)(shooter_spatial+0xE4) = shooter_kind = 4;
    CHECK(los_ground_prepare(&context,shooter,0) && context.forest == 0.75f);
    CHECK(los_ground_test(&context,endpoint,offset,&blocked) == 12840);
    *(u32 *)(shooter_spatial+0xE4) = 5; CHECK(!los_ground_prepare(&context,shooter,0));
    *(u32 *)(shooter_spatial+0xE4) = shooter_kind = 2;
    optics_array[7] = 0; CHECK(!los_ground_prepare(&context,shooter,0)); optics_array[7] = (u32)optics;
    optics_range = 0; CHECK(!los_ground_prepare(&context,shooter,0)); optics_range = 13000;
    optics_range = 0; minimum_range = 200;
    CHECK(los_ground_prepare(&context,shooter,0) && context.range == 200);
    optics_range = 13000; minimum_range = 0;
    run_count = 0; terrain_types[1][0x55] = terrain_types[1][0x56] = 0;
    *(float *)(shooter_spatial+0x38) = terrain_z(0,0);
    /* Normal cursor, no game LOS call, no target object, and continuous movement. */
    orig_cursor_feedback = normal_cursor; cursor[0x70] = 1;
    static u32 selected_data[1]; selected_data[0] = (u32)shooter;
    *(u32 *)(selection+0x2C) = (u32)selected_data; *(u32 *)(selection+0x30) = 1;
    los_overlay_clear(); g_los_motion_id = 0xFFFFFFFFu;
    u32 first_complete = 0, published_id = 0;
    for (u32 i = 0; i < 200; i++) {
        *(float *)(shooter_spatial+0x30) += 1; /* .038m per update: accumulated motion must be detected. */
        update_cursor();
        if (g_los_overlay_work.header.complete) first_complete++;
        if (g_los_overlay_published.header.active && g_los_overlay_published.header.next > 720) published_id = g_los_overlay_published.header.shooter_id;
    }
    CHECK(first_complete > 1 && published_id == 7 && g_los_overlay_work.header.cells == 64 && forward_calls >= 200);
    CHECK(g_los_overlay_work.header.origin[0] > 50 && ground_queries > 1000);
    /* Stop: restore the configured fine mesh, retain coarse geometry while it fills. */
    for (u32 i = 0; i < 700 && (i < 30 || !g_los_overlay_work.header.complete); i++) update_cursor();
    CHECK(g_los_overlay_work.header.cells == 128 && g_los_overlay_work.header.complete);
    CHECK(los_close(g_los_overlay_work.header.origin[0],200,0.1f));
    alt = 0; update_cursor(); CHECK(!g_los_overlay_published.header.active);
    alt = 1; update_cursor(); *(u32 *)(selection+0x30) = 2;
    update_cursor(); CHECK(!g_los_overlay_published.header.active); *(u32 *)(selection+0x30) = 1;
    optics_array[8] = (u32)optics; *(u32 *)(shooter+0x20) = 8; update_cursor();
    CHECK(g_los_overlay_published.header.shooter_id == 8 && g_los_overlay_published.header.next == 0);
    *(u32 *)(shooter+0x20) = 7; update_cursor();
    /* Independent task is registered once, renders without Fire Pos. target gfx,
     * and is destroyed before its proxy is freed. */
    orig_los_proxy_update = proxy_update; orig_los_proxy_destroy = proxy_destroy;
    g_los_task_allocate = task_allocate; g_los_task_construct = task_construct;
    g_los_task_register = task_register; g_los_task_destroy = task_destroy; g_los_task_manager = &task_manager;
    g_los_task_reschedule = task_reschedule;
    *(u32 *)(proxy+0x98) = (u32)task_resources; *(u32 *)(task_resources+0x10) = (u32)task_resource;
    *(u32 *)(task_resource+0x2C) = (u32)batch;
    hk_los_proxy_update(proxy); hk_los_proxy_update(proxy);
    CHECK(tasks_registered == 1 && tasks_allocated == 1 && proxy_updates == 2);
    /* First callbacks usually run before Alt is pressed. They must stay scheduled. */
    alt = 0; emitted = 0;
    dispatch_task(tasks[0]); dispatch_task(tasks[0]);
    CHECK(task_callbacks == 2 && tasks_rescheduled == 2 && emitted == 0);
    alt = 1;
    for (u32 i = 0; i < 700 && !g_los_overlay_work.header.complete; i++) update_cursor();
    emitted = 0; dispatch_task(tasks[0]); CHECK(emitted >= LOS_OVERLAY_RING && task_callbacks == 3);
    alt = 0; u32 prior_emitted = emitted; dispatch_task(tasks[0]); CHECK(emitted == prior_emitted);
    alt = 1; dispatch_task(tasks[0]); CHECK(emitted > prior_emitted && task_callbacks == 5);
    CHECK(hk_los_proxy_destroy(proxy,5) == proxy && proxy_destroys == 1 && tasks_removed == 1);
    dispatch_task(tasks[0]); CHECK(task_callbacks == 5 && !tasks_pending[0]);
    hk_los_proxy_update(proxy); CHECK(tasks_registered == 2); hk_los_proxy_destroy(proxy,5);
    CHECK(tasks_removed == 2 && !g_los_overlay_worker && !g_los_overlay_render_busy);
    check_whole_level_refinement();
    check_mesh_reduction();
    /* Stock tactical conversion and radius still use live optics. */
    distance_multiplier = .35f; optics_range = 260000;
    CHECK(los_close(optics_range/los_units_per_metre(),3500,.01f));
    alt = 1; g_los_overlay_cells = 64;
    los_overlay_clear(); update_cursor();
    CHECK(g_los_overlay_work.header.radius == 260000);
    optics_range = 312000; update_cursor();
    CHECK(g_los_overlay_work.header.radius == 312000);
    distance_multiplier = 0; update_cursor(); CHECK(!g_los_overlay_published.header.active);
    distance_multiplier = 1; optics_range = 13000;
    /* Query budget remains bounded when terrain calls become expensive. */
    height_cost = 400; g_los_overlay_budget = 1000; los_overlay_clear(); update_cursor();
    CHECK(g_los_overlay_work.header.next < 4);
    height_cost = 4; g_los_overlay_budget = 3000;
    los_overlay_clear(); missing_terrain = 1; update_cursor();
    for (u32 i=0;i<20 && !g_los_overlay_work.header.complete;i++) update_cursor();
    for (u32 i=0;i<los_overlay_point_count(&g_los_overlay_work);i++)
        CHECK(g_los_overlay_work.points[i].state == 3);
    missing_terrain = 0; los_overlay_clear(); update_cursor();
    for (u32 i=0;i<100 && !g_los_overlay_work.header.complete;i++) update_cursor();
    CHECK(g_los_overlay_work.header.complete);
    /* Render bounds, both index formats, missing allocations and stale suppression. */
    for (short_indices=0;short_indices<2;short_indices++) {
        emitted=0; los_render_overlay(batch); CHECK(emitted >= LOS_OVERLAY_RING);
    }
    u32 prior_allocations=allocations;
    g_los_overlay_exchange=1; los_render_overlay(batch); CHECK(allocations==prior_allocations);
    g_los_overlay_exchange=0;
    missing_vertices=1; los_render_overlay(batch); CHECK(allocations==prior_allocations+1);
    missing_vertices=0; excessive_base=1; los_render_overlay(batch); CHECK(allocations==prior_allocations+2);
    excessive_base=0;
    tick+=2001; prior_allocations=allocations; los_render_overlay(batch); CHECK(allocations==prior_allocations);

    /* Full-density producer and renderer, checked against a separate visibility oracle. */
    endpoint_oracle = 1; terrain_types[2][0x55] = 1; *(float *)(terrain_types[2]+0xC) = 1;
    g_los_overlay_cells = 512; los_overlay_clear(); update_cursor();
    for (u32 i=0;i<3000 && !g_los_overlay_work.header.complete;i++) update_cursor();
    CHECK(g_los_overlay_work.header.complete && g_los_overlay_published.header.complete);
    u32 visible=0, hidden=0;
    const los_overlay_frame *frame = &g_los_overlay_work;
    for (u32 i=0;i<los_overlay_point_count(frame);i++) {
        const los_overlay_point *point = &frame->points[i];
        if (point->state == 3) continue;
        float squared=0;
        for (u32 axis=0;axis<3;axis++) {
            float d=point->position[axis]+g_los_ground_offset[axis]-frame->header.eye[axis];
            squared+=d*d;
        }
        float range=oracle_hidden(point->position[0],point->position[1]) ? 2 : optics_range+2;
        CHECK((point->state==1) == (squared<=range*range));
        visible+=point->state==1; hidden+=point->state==2;
    }
    CHECK(visible && hidden);
    short_indices=1; emitted=0; los_render_overlay(batch);
    CHECK(emitted>LOS_OVERLAY_RING && allocations==commits);

    if (failed) { printf("LOS regression tests FAILED at line %d\n",failed); return 1; }
    puts("LOS regression tests passed"); return 0;
}

/* Engine vectors round-trip stack addresses
 * through u32 fields. Give this harness a real below-4GB stack, avoiding changes
 * to production layouts or pointer-reconstruction shortcuts in the mocks. */
static ucontext_t host_context, test_context;
static int test_result;
static void on_test_stack(void) { test_result = los_test_main(); }
int main(void)
{
    void *stack = mmap(0,1024*1024,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    if (stack == MAP_FAILED || (unsigned long)stack+1024*1024 > 0x100000000UL) return 2;
    getcontext(&test_context);
    test_context.uc_stack.ss_sp = stack; test_context.uc_stack.ss_size = 1024*1024;
    test_context.uc_link = &host_context;
    makecontext(&test_context,on_test_stack,0);
    swapcontext(&host_context,&test_context);
    munmap(stack,1024*1024);
    return test_result;
}
