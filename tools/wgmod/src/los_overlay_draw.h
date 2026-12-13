/* Render-side consumer. Included after the validated Fire Pos. mesh helpers.
 * Only copied coordinates/classifications and live render-owned resources are used. */
static los_overlay_frame g_los_overlay_render;
static los_mesh_vertex g_los_overlay_vertices[64 * 4];
/* Held while this thread draws; the value is the owner's thread id (a registered lock word, fault_guard.h): a
 * guarded render block that faults releases the hold it took, and no other thread's. */
static volatile u32 g_los_overlay_render_busy;
static int los_render_enter(void) { return __sync_bool_compare_and_swap(&g_los_overlay_render_busy,0,GetCurrentThreadId()); }
typedef struct { u32 a,b,c,d; } los_overlay_quad;
static los_overlay_quad g_los_overlay_quads[LOS_OVERLAY_MAX_CELLS * LOS_OVERLAY_MAX_CELLS + LOS_OVERLAY_MAX_RINGS * LOS_OVERLAY_RING];
static u32 g_los_overlay_quad_count;
static u32 g_los_overlay_cache_sequence;

static int los_overlay_flush(void *batch, u32 quads)
{
    long long start = los_profile_begin();
    u32 *vtable = (u32 *)(*(u32 *)batch);
    los_mesh_allocation allocation;
    memset(&allocation, 0, sizeof allocation);
    ((fn_los_mesh_allocate)vtable[0])(batch, &allocation, quads * 4, quads * 6, 0, 0);
    int valid = allocation.vertices && allocation.indices &&
        (!allocation.short_indices || allocation.base_vertex <= 65536u - quads * 4);
    if (valid) {
        memcpy((void *)allocation.vertices, g_los_overlay_vertices, quads * 4 * sizeof(los_mesh_vertex));
        for (u32 i = 0; i < quads; i++) los_mesh_quad_indices(&allocation, i);
    }
    ((fn_los_mesh_commit)vtable[2])(batch, allocation.handle);
    los_profile_end(start,&g_los_profile_render.submit_us,0);
    los_log_once(valid ? LOS_DIAG_SUBMITTED : LOS_DIAG_ALLOCATION,valid ?
        "wgmod: LOS mesh geometry submitted\n" : "wgmod: LOS waiting: mesh allocation missing buffers or index space\n");
    return valid;
}

static int los_overlay_add_quad(void *batch, const los_overlay_point *a, const los_overlay_point *b,
                                const los_overlay_point *c, const los_overlay_point *d,
                                u32 ring_colour, u32 *quads)
{
    const los_overlay_point *points[4] = {a,b,c,d};
    for (u32 i = 0; i < 4; i++) {
        const los_overlay_point *point = points[i];
        /* Hidden ground: a faint white wash under the white grid lines. */
        u32 alpha = (g_los_overlay_opacity * 48 + 50) / 100;
        u32 colour = ring_colour ? ring_colour : (alpha << 24) | 0x00FFFFFFu;
        los_mesh_point(&g_los_overlay_vertices[*quads * 4 + i], point->position[0],
                       point->position[1], point->position[2] + 26, colour);
    }
    (*quads)++;
    if (*quads < 64) return 1;
    *quads = 0;
    return los_overlay_flush(batch, 64);
}

static int los_overlay_surface(const los_overlay_point *point)
{ return point->state == 1 || point->state == 2; }

#include "los_labels_draw.h"
#include "los_contour_draw.h"

static void los_overlay_cache_quad(u32 a, u32 b, u32 c, u32 d)
{
    los_overlay_quad *quad = &g_los_overlay_quads[g_los_overlay_quad_count++];
    quad->a = a; quad->b = b; quad->c = c; quad->d = d;
}

/* Merge only when EVERY fine sample agrees, and its height fits the two parent
 * triangles within 13 engine units (half the mesh's ground clearance). A small
 * hidden island or a ridge inside four agreeing corners must survive reduction. */
static int los_overlay_uniform_patch(const los_overlay_frame *frame, u32 x, u32 y, u32 step, u32 state)
{
    u32 stride = frame->header.cells + 1, base = y * stride + x;
    float z00 = frame->points[base].position[2], z10 = frame->points[base+step].position[2];
    float z01 = frame->points[base+step*stride].position[2];
    float z11 = frame->points[base+step*stride+step].position[2];
    for (u32 j = 0; j <= step; j++) for (u32 i = 0; i <= step; i++) {
        const los_overlay_point *point = &frame->points[base + j*stride + i];
        if (point->state == 4) continue; /* Off the disk: clipped away anyway. */
        if (point->state != state) return 0;
        if (state == 1) continue;
        float u = (float)i / (float)step, v = (float)j / (float)step;
        float expected = i+j <= step ? z00 + (z10-z00)*u + (z01-z00)*v :
            z11 + (z01-z11)*(1-u) + (z10-z11)*(1-v);
        if (!los_close(point->position[2], expected, 13)) return 0;
    }
    return 1;
}

static void los_overlay_cache_patch(const los_overlay_frame *frame, u32 x, u32 y, u32 step)
{
    u32 stride = frame->header.cells + 1, b = y*stride+x, a = b+step*stride;
    u32 d = b+step, c = a+step;
    int surface = los_overlay_surface(&frame->points[a]) && los_overlay_surface(&frame->points[b]) &&
        los_overlay_surface(&frame->points[c]) && los_overlay_surface(&frame->points[d]);
    if (step > 1) {
        u32 state = frame->points[b].state, half = step/2;
        if (surface && frame->points[a].state == state && frame->points[c].state == state &&
            frame->points[d].state == state && los_overlay_uniform_patch(frame,x,y,step,state)) {
            if (state == 2) los_overlay_cache_quad(a,b,c,d);
            return;
        }
        /* Dense sweeps change whole levels together. Adaptive moving sweeps
         * refine individual patches once all five shared midpoints are ready. */
        u32 finer_cells = frame->header.cells / half;
        int whole_level_ready = frame->header.next >= los_overlay_decoration_points(frame)+(finer_cells+1)*(finer_cells+1);
        if ((frame->header.adaptive || frame->header.incremental || whole_level_ready) &&
            frame->points[b+half].state && frame->points[a+half].state &&
            frame->points[b+half*stride].state && frame->points[d+half*stride].state &&
            frame->points[b+half*stride+half].state) {
            los_overlay_cache_patch(frame,x,y,half);
            los_overlay_cache_patch(frame,x+half,y,half);
            los_overlay_cache_patch(frame,x,y+half,half);
            los_overlay_cache_patch(frame,x+half,y+half,half);
            return;
        }
    }
    if (surface && step > 1) {
        /* An unfinished refinement may already contain a known missing surface.
         * Do not cover that hole with the still-available coarse parent face. */
        for (u32 j = 0; j <= step; j++) for (u32 i = 0; i <= step; i++)
            if (frame->points[b+j*stride+i].state == 3) return;
    }
    if (surface && (frame->points[a].state == 2 || frame->points[b].state == 2 ||
                   frame->points[c].state == 2 || frame->points[d].state == 2))
        los_overlay_cache_quad(a,b,c,d);
}

static void los_overlay_cache_mesh(const los_overlay_frame *frame)
{
    g_los_overlay_quad_count = 0;
    if (!frame->header.active) return;
    u32 step = los_overlay_frame_stride(frame);
    for (u32 y = 0; y < frame->header.cells; y += step)
        for (u32 x = 0; x < frame->header.cells; x += step)
            los_overlay_cache_patch(frame,x,y,step);
    u32 segments = los_overlay_ring_segments(frame);
    for (u32 ring = 0; ring < frame->header.detection.count; ring++)
    for (u32 i = 0; i < segments; i++) {
        u32 base = ring*segments*2;
        u32 a = base+i*2, c = base+((i+1)%segments)*2;
        if (los_overlay_surface(&frame->ring[a]) && los_overlay_surface(&frame->ring[a+1]) &&
            los_overlay_surface(&frame->ring[c]) && los_overlay_surface(&frame->ring[c+1]))
            los_overlay_cache_quad(LOS_OVERLAY_MAX_POINTS+a, LOS_OVERLAY_MAX_POINTS+a+1,
                                   LOS_OVERLAY_MAX_POINTS+c, LOS_OVERLAY_MAX_POINTS+c+1);
    }
}

static const los_overlay_point *los_overlay_mesh_point(const los_overlay_frame *frame, u32 index)
{
    return index >= LOS_OVERLAY_MAX_POINTS ? &frame->ring[index-LOS_OVERLAY_MAX_POINTS] : &frame->points[index];
}

/* Moving rings retain the cheap 60-angle terrain sampling, but draw the same
 * 360-piece circular outline as stationary rings. Normalize interpolated XY
 * back onto the circle; Z still interpolates the two real terrain heights.
 * Missing endpoints are rejected by cache_mesh(), never bridged here. */
static void los_overlay_ring_between(const los_overlay_frame *frame, const los_overlay_point *a,
                                      const los_overlay_point *b, float t, los_overlay_point *out)
{
    if (t == 0) { *out = *a; return; }
    if (t == 1) { *out = *b; return; }
    *out = *a;
    for (u32 axis = 0; axis < 3; axis++)
        out->position[axis] += (b->position[axis]-a->position[axis])*t;
    float ax = a->position[0]-frame->header.origin[0], ay = a->position[1]-frame->header.origin[1];
    float x = out->position[0]-frame->header.origin[0], y = out->position[1]-frame->header.origin[1];
    float squared = x*x+y*y, scale;
    if (!(squared > 0)) return;
    float ratio = (ax*ax+ay*ay)/squared;
    __asm__("sqrtss %1, %0" : "=x"(scale) : "x"(ratio));
    out->position[0] = frame->header.origin[0]+x*scale;
    out->position[1] = frame->header.origin[1]+y*scale;
}

static int los_overlay_draw_ring(void *batch, const los_overlay_frame *frame,
                                 const los_overlay_quad *q, u32 colour, u32 *quads)
{
    const los_overlay_point *a = los_overlay_mesh_point(frame,q->a), *b = los_overlay_mesh_point(frame,q->b);
    const los_overlay_point *c = los_overlay_mesh_point(frame,q->c), *d = los_overlay_mesh_point(frame,q->d);
    u32 pieces = LOS_OVERLAY_RING/los_overlay_ring_segments(frame);
    los_overlay_point left = *a, right = *b;
    for (u32 i = 1; i <= pieces; i++) {
        los_overlay_point next_left, next_right;
        los_overlay_ring_between(frame,a,c,(float)i/pieces,&next_left);
        los_overlay_ring_between(frame,b,d,(float)i/pieces,&next_right);
        if (!los_overlay_add_quad(batch,&left,&right,&next_left,&next_right,colour,quads)) return 0;
        left = next_left; right = next_right;
    }
    return 1;
}

/* Detached (cursor) observer: a small white dot with a dark rim at the shown
 * sweep's centre. While the mouse moves, the last finished sweep stays on
 * screen, so the cursor alone does not say where that sweep looks from. */
static int los_overlay_draw_marker(void *batch, const los_overlay_frame *frame, u32 *quads)
{
    const los_overlay_header *h = &frame->header;
    if (h->shooter_id != LOS_CURSOR_ID || h->marker[0].state != 1) return 1;
    static const float bands[3] = {0,LOS_MARKER_FILL,1};
    for (u32 band = 0; band < 2; band++) {
        u32 colour = band ? GP_ARGB(GP_BLOCK_4) : GP_ARGB(GP_TEXT_15);
        for (u32 i = 0; i < LOS_MARKER_SEGMENTS; i++) {
            /* Ring order: inner/outer at this angle, then at the next one. */
            los_overlay_point p[4];
            for (u32 k = 0; k < 4; k++) {
                const los_overlay_point *rim = &h->marker[(i+k/2)%LOS_MARKER_SEGMENTS];
                float t = bands[band+(k & 1)];
                for (u32 axis = 0; axis < 3; axis++)
                    p[k].position[axis] = h->origin[axis]+(rim->position[axis]-h->origin[axis])*t;
                p[k].position[2] += 26; /* above the fill, like the ring captions */
                p[k].state = 1;
            }
            if (!los_overlay_add_quad(batch,&p[0],&p[1],&p[2],&p[3],colour,quads)) return 0;
        }
    }
    return 1;
}

static void los_render_overlay(void *batch)
{
    if (!los_render_enter()) return;
    /* Never wait on simulation work or hold the exchange lock while submitting meshes.
     * A busy exchange (the producer copying a new sweep in, several MB at 512
     * cells, about ten times a second while moving) keeps this thread's own
     * previous copy: skipping the draw instead blinked the rings off. Stale or
     * foreign copies are still rejected below by observer, mode and age. */
    if (__sync_bool_compare_and_swap(&g_los_overlay_exchange, 0, 1)) {
        long long copy_start = los_profile_begin();
        if (g_los_overlay_render.header.sequence != g_los_overlay_published.header.sequence) {
            los_overlay_copy(&g_los_overlay_render.header, &g_los_overlay_published.header, sizeof(los_overlay_header));
            if (g_los_overlay_render.header.active) {
                los_overlay_copy(g_los_overlay_render.points, g_los_overlay_published.points,
                       los_overlay_point_count(&g_los_overlay_render) * sizeof(los_overlay_point));
                los_overlay_copy(g_los_overlay_render.ring, g_los_overlay_published.ring, sizeof g_los_overlay_render.ring);
                los_overlay_copy(g_los_overlay_render.edges, g_los_overlay_published.edges,
                                 g_los_overlay_render.header.edge_count * sizeof(los_contour_edge));
                los_overlay_copy(g_los_overlay_render.edge_hash, g_los_overlay_published.edge_hash,
                                 sizeof g_los_overlay_render.edge_hash);
            }
        } else g_los_overlay_render.header.tick = g_los_overlay_published.header.tick;
        /* Captions turn with the camera inside one sequence (los_overlay_follow_view). */
        if (g_los_overlay_render.header.active)
            los_overlay_copy(g_los_overlay_render.labels, g_los_overlay_published.labels, sizeof g_los_overlay_render.labels);
        __sync_lock_release(&g_los_overlay_exchange);
        los_profile_end(copy_start,&g_los_profile_render.copy_us,0);
    }
    const los_overlay_frame *frame = &g_los_overlay_render;
    u32 mode = los_input_mode();
    /* The cursor observer always sweeps in spotting mode (mesh only). */
    if (mode && frame->header.shooter_id == LOS_CURSOR_ID) mode = LOS_MODE_SPOTTING;
    if (!frame->header.active || frame->header.shooter_id != g_los_authorized_id ||
        frame->header.detection.mode != mode || GetTickCount() - frame->header.tick > 2000) goto done;
    u32 controls = los_controls_state();
    int mesh = (controls & LOS_CONTROL_MESH) && frame->header.mesh;
    int rings = (controls & (LOS_CONTROL_OPTICS | LOS_CONTROL_STEALTH)) != 0;
    los_log_once(LOS_DIAG_FRAME,"wgmod: LOS render received active frame\n");
    /* Rebuild outside the exchange lock. Cache only value indices into our own
     * copied frame; no game resources or pointers survive the render callback. */
    if (g_los_overlay_cache_sequence != frame->header.sequence) {
        long long mesh_start = los_profile_begin();
        los_overlay_cache_mesh(frame);
        los_profile_end(mesh_start,&g_los_profile_render.mesh_us,0);
        g_los_overlay_cache_sequence = frame->header.sequence;
    }
    long long draw_start = los_profile_begin();
    u32 submit_before = g_los_profile_render.submit_us;
    u32 quads = 0;
    if (!g_los_overlay_quad_count && frame->header.next >= los_overlay_ring_points(frame))
        los_log_once(LOS_DIAG_EMPTY,"wgmod: LOS waiting: sampled mesh contains no drawable surfaces\n");
    for (u32 i = 0; i < g_los_overlay_quad_count; i++) {
        const los_overlay_quad *q = &g_los_overlay_quads[i];
        if (q->a < LOS_OVERLAY_MAX_POINTS) {
            if (mesh && !los_contour_draw_patch(batch,frame,q,LOS_DRAW_FILL,&quads)) goto done;
            continue;
        }
        if (rings && !los_overlay_draw_ring(batch,frame,q,los_detection_colour(frame->header.detection.mode,
                                      (q->a-LOS_OVERLAY_MAX_POINTS)/(los_overlay_ring_segments(frame)*2)), &quads)) goto done;
    }
    /* Grid, then stroke, after every fill so adjacent hidden faces cannot paint over them. */
    for (int pass = LOS_DRAW_GRID; pass >= LOS_DRAW_STROKE; pass--)
    for (u32 i = 0; i < g_los_overlay_quad_count; i++) {
        const los_overlay_quad *q = &g_los_overlay_quads[i];
        if (mesh && q->a < LOS_OVERLAY_MAX_POINTS && !los_contour_draw_patch(batch,frame,q,pass,&quads)) goto done;
    }
    if (quads && !los_overlay_flush(batch, quads)) goto done;
    quads = 0;
    if (rings && !los_overlay_draw_labels(batch,frame,&quads)) goto done;
    if (!los_overlay_draw_marker(batch,frame,&quads)) goto done;
    if (quads) los_overlay_flush(batch,quads);
    u32 draw_us = los_profile_end(draw_start,0,&g_los_profile_render.chunks);
    u32 submit_us = g_los_profile_render.submit_us-submit_before;
    if (draw_us >= submit_us) g_los_profile_render.mesh_us += draw_us-submit_us;
    if (g_los_profile && GetTickCount()-g_los_profile_render_log_tick >= 1000) {
        los_profile_report("render",&g_los_profile_render,GetTickCount()-frame->header.started_tick,
                           &g_los_profile_render_log_tick);
        memset(&g_los_profile_render,0,sizeof g_los_profile_render);
    }
done:
    __sync_lock_release(&g_los_overlay_render_busy);
}
