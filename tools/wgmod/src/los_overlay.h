/* Ground visibility samples. Produced on the existing IA cursor/query thread.
 * Work and published frames contain values, never unit/spatial/snapshot pointers. */
#define LOS_OVERLAY_MAX_CELLS 512
#define LOS_OVERLAY_MAX_POINTS ((LOS_OVERLAY_MAX_CELLS + 1) * (LOS_OVERLAY_MAX_CELLS + 1))
#define LOS_OVERLAY_RING 360
#define LOS_OVERLAY_MAX_RINGS 6
#define LOS_OVERLAY_LABEL_HEIGHT 26
/* Cursor observer's centre marker: display choices, not game rules. */
#define LOS_MARKER_SEGMENTS 24
#define LOS_MARKER_RADIUS 11.0f /* tactical metres, dark rim included */
#define LOS_MARKER_FILL .65f    /* the white dot's share of that radius */
/* Bounded transition cache. Saturation leaves a midpoint contour at grid
 * accuracy; it never drops a sampled island or grows an unbounded queue. */
#define LOS_CONTOUR_MAX_EDGES 16384
#define LOS_CONTOUR_HASH_SIZE (LOS_CONTOUR_MAX_EDGES * 2)
typedef struct {
    u32 a, b;
    float fraction, height; /* from a to b; negative fraction = missing terrain */
} los_contour_edge;
typedef struct {
    u32 mode, count;
    float ranges[LOS_OVERLAY_MAX_RINGS];
} los_detection_profile;
typedef struct {
    float position[3];
    /* 0 unknown, 1 visible, 2 hidden, 3 no terrain surface,
     * 4 beyond the guard band: no patch touching the disk can use it. */
    u32 state;
} los_overlay_point;
typedef struct {
    u32 sequence, active, tick, shooter_id, cells, next, complete, adaptive, started_tick;
    u32 sampled, edge_count, edge_next, edge_overflow, incremental, mesh;
    float origin[3], eye[3], radius, units_per_metre;
    /* World-aligned lattice: centre snapped to a multiple of the fine step and
     * one extra cell of extent, so every sweep samples the same ground points. */
    float grid[2], step;
    los_detection_profile detection;
    /* View axes (view.h) the captions were laid out in. */
    float label_axes[4];
    /* Cursor observer only: terrain under the marker's rim around origin. */
    los_overlay_point marker[LOS_MARKER_SEGMENTS];
} los_overlay_header;
typedef struct {
    los_overlay_header header;
    los_overlay_point points[LOS_OVERLAY_MAX_POINTS];
    los_overlay_point ring[LOS_OVERLAY_MAX_RINGS * LOS_OVERLAY_RING * 2];
    los_overlay_point labels[LOS_OVERLAY_MAX_RINGS * 4];
    los_contour_edge edges[LOS_CONTOUR_MAX_EDGES];
    u32 edge_hash[LOS_CONTOUR_HASH_SIZE]; /* record index + 1; zero is empty */
} los_overlay_frame;
static los_overlay_frame g_los_overlay_work, g_los_overlay_published;
static volatile u32 g_los_overlay_worker, g_los_overlay_exchange;
static u32 g_los_overlay_sequence, g_los_overlay_publish_tick, g_los_overlay_done_tick;
static u32 g_los_overlay_failures;
static u32 g_los_overlay_last_query_tick;
/* B3B190..B3B1A3 clamps the returned range to this live game setting before
 * building the Fire Pos. segments, including when relief produced a shorter range. */
static const float *g_los_overlay_minimum_range = (const float *)0x202625C;
#include "los_ground_query.h"
#include "los_detection.h"
/* Stock FakeTargetInGeoDB #114265 RelativeScanningPosition (engine units). */
static const float g_los_ground_offset[3] = {0,0,520};

static u32 los_elapsed_us(long long start, long long end)
{
    return end >= start && g_los_frequency > 0 ?
        (u32)((double)(end - start) * 1000000.0 / (double)g_los_frequency) : 0;
}

static u32 los_overlay_point_count(const los_overlay_frame *frame)
{ return (frame->header.cells + 1) * (frame->header.cells + 1); }
static u32 los_overlay_ring_segments(const los_overlay_frame *frame)
{ return frame->header.adaptive ? 60 : LOS_OVERLAY_RING; }
static u32 los_overlay_ring_points(const los_overlay_frame *frame)
{ return frame->header.detection.count * los_overlay_ring_segments(frame) * 2; }
static u32 los_overlay_decoration_points(const los_overlay_frame *frame)
{ return los_overlay_ring_points(frame) + frame->header.detection.count * 4; }

/* Unprojected lattice point, relative to the disk centre (header.origin). */
static void los_overlay_lattice(const los_overlay_frame *frame, u32 x, u32 y, float *ox, float *oy)
{
    float half = (float)frame->header.cells * .5f, step = frame->header.step;
    *ox = frame->header.grid[0] + ((float)x - half) * step - frame->header.origin[0];
    *oy = frame->header.grid[1] + ((float)y - half) * step - frame->header.origin[1];
}

static u32 los_overlay_coarse_stride(u32 cells)
{
    u32 stride = 1;
    while (cells / stride > 32u && cells % (stride * 2) == 0) stride *= 2;
    return stride;
}

static u32 los_overlay_frame_stride(const los_overlay_frame *frame)
{
    u32 cells = frame->header.cells, stride = los_overlay_coarse_stride(cells);
    if (frame->header.adaptive && cells/stride > 16 && cells % (stride*2) == 0) stride *= 2;
    return stride;
}

/* Enumerate every vertex exactly once: a coarse lattice, then successively
 * halved spacings. Odd rows contribute all points; even rows only odd columns.
 * This uses constant storage and works for every permitted even cell count. */
static u32 los_overlay_grid_index_stride(u32 cells, u32 sequence, u32 stride)
{
    u32 n = cells / stride;
    u32 count = (n + 1) * (n + 1);
    if (sequence < count)
        return sequence / (n + 1) * stride * (cells + 1) + sequence % (n + 1) * stride;
    sequence -= count;
    for (;;) {
        stride /= 2; n *= 2;
        count = n * n * 3 / 4 + n;
        if (sequence < count) {
            u32 pair_width = n * 3 / 2 + 1;
            u32 y = sequence / pair_width * 2, x = sequence % pair_width;
            if (x < n / 2) x = x * 2 + 1;
            else { x -= n / 2; y++; }
            return y * stride * (cells + 1) + x * stride;
        }
        sequence -= count;
    }
}

/* These frame copies are all word aligned and multiples of four bytes. Avoid a
 * byte loop over several MB while the exchange try-lock is held (no CRT). */
static void los_overlay_copy(void *destination, const void *source, u32 bytes)
{
    typedef u32 __attribute__((may_alias)) word;
    word *out = destination; const word *in = source;
    for (u32 i = 0; i < bytes/4; i++) out[i] = in[i];
}

static void los_overlay_publish(u32 tick, int force)
{
    if (!force && tick - g_los_overlay_publish_tick < 100) return;
    if (!__sync_bool_compare_and_swap(&g_los_overlay_exchange, 0, 1)) return;
    los_overlay_frame *work = &g_los_overlay_work;
    work->header.tick = tick;
    if (!force && work->header.complete && g_los_overlay_published.header.complete &&
        work->header.sequence == g_los_overlay_published.header.sequence &&
        work->header.next == g_los_overlay_published.header.next) {
        /* Keep a completed mesh alive without copying MB or rebuilding its cache.
         * Completion itself is forced, so a missed final publication retries below. */
        g_los_overlay_published.header.tick = tick;
        g_los_overlay_publish_tick = tick;
        __sync_lock_release(&g_los_overlay_exchange);
        return;
    }
    work->header.sequence = ++g_los_overlay_sequence;
    long long copy_start = los_profile_begin();
    los_overlay_copy(&g_los_overlay_published.header, &work->header, sizeof work->header);
    if (work->header.active) {
        los_overlay_copy(g_los_overlay_published.points, work->points,
               los_overlay_point_count(work) * sizeof work->points[0]);
        los_overlay_copy(g_los_overlay_published.ring, work->ring, sizeof work->ring);
        los_overlay_copy(g_los_overlay_published.labels, work->labels, sizeof work->labels);
        los_overlay_copy(g_los_overlay_published.edges, work->edges,
                         work->header.edge_count * sizeof work->edges[0]);
        los_overlay_copy(g_los_overlay_published.edge_hash, work->edge_hash, sizeof work->edge_hash);
    }
    g_los_overlay_publish_tick = tick;
    __sync_lock_release(&g_los_overlay_exchange);
    los_profile_end(copy_start,&g_los_profile_query.copy_us,0);
    if (work->header.active && work->header.next > los_overlay_ring_points(work))
        los_log_once(LOS_DIAG_PUBLISHED,"wgmod: LOS sampled frame published\n");
}

static void los_overlay_clear(void)
{
    g_los_authorized_id = 0xFFFFFFFFu;
    /* Retry publication even if a previous clear lost the try-lock. */
    g_los_overlay_work.header.active = 0;
    los_overlay_publish(GetTickCount(), 1);
}

/* A retained mesh can outlive the render timeout while its replacement fills.
 * Only renew its lifetime: its sequence and geometry must stay unchanged. */
static void los_overlay_keep_alive(u32 tick)
{
    if (!__sync_bool_compare_and_swap(&g_los_overlay_exchange, 0, 1)) return;
    if (g_los_overlay_published.header.active &&
        g_los_overlay_published.header.shooter_id == g_los_overlay_work.header.shooter_id)
        g_los_overlay_published.header.tick = tick;
    __sync_lock_release(&g_los_overlay_exchange);
}

static void los_overlay_reject(const char *reason)
{
    los_overlay_clear();
    if (g_los_overlay_failures < 8) {
        g_los_overlay_failures++;
        log_s("wgmod: LOS waiting: "); log_s(reason); log_s("\n");
    }
}

static void los_overlay_ring_direction(u32 index, float *x, float *y);
static void los_overlay_sample_marker(los_overlay_frame *frame)
{
    float r = frame->header.units_per_metre*LOS_MARKER_RADIUS;
    for (u32 i = 0; i < LOS_MARKER_SEGMENTS; i++) {
        los_overlay_point *p = &frame->header.marker[i];
        float x, y;
        los_overlay_ring_direction(i*(LOS_OVERLAY_RING/LOS_MARKER_SEGMENTS),&x,&y);
        p->position[0] = frame->header.origin[0]+x*r;
        p->position[1] = frame->header.origin[1]+y*r;
        /* Missing terrain at the rim keeps the centre's height: the dot stays whole. */
        if (!los_ground_height(p->position[0],p->position[1],&p->position[2]))
            p->position[2] = frame->header.origin[2];
        p->state = 1;
    }
}

static void los_overlay_begin(const los_unit *unit, const float *origin, float sight_range, u32 cells,
                              u32 tick, int clear_published, const los_detection_profile *detection)
{
    los_overlay_frame *frame = &g_los_overlay_work;
    memset(&g_los_profile_query,0,sizeof g_los_profile_query);
    memset(&frame->header, 0, sizeof frame->header);
    frame->header.active = 1;
    frame->header.mesh = 1; /* Full geometry by default; producer can request rings only. */
    frame->header.shooter_id = unit->id;
    frame->header.cells = cells;
    frame->header.units_per_metre = los_units_per_metre();
    frame->header.radius = sight_range;
    frame->header.started_tick = tick;
    if (detection) frame->header.detection = *detection;
    view_axes(frame->header.label_axes);
    memcpy(frame->header.origin, origin, sizeof frame->header.origin);
    memcpy(frame->header.eye, unit->eye, sizeof frame->header.eye);
    /* The lattice spans radius+step around a centre within half a step of the
     * unit, so the whole disk stays covered. A moving unit therefore resamples
     * fixed world points instead of dragging every sample along with it. */
    float step = 2 * sight_range / (float)(cells - 2);
    frame->header.step = step;
    for (u32 i = 0; i < 2; i++) {
        float cell = origin[i] / step;
        frame->header.grid[i] = (float)(int)(cell + (cell >= 0 ? .5f : -.5f)) * step;
    }
    memset(frame->points, 0, los_overlay_point_count(frame) * sizeof frame->points[0]);
    memset(frame->ring, 0, sizeof frame->ring);
    memset(frame->labels, 0, sizeof frame->labels);
    memset(frame->edge_hash, 0, sizeof frame->edge_hash);
    if (unit->id == LOS_CURSOR_ID) los_overlay_sample_marker(frame);
    if (clear_published) los_overlay_publish(tick,1);
}

/* A stopped unit can continue the last moving snapshot if its sight context
 * still matches exactly. Expand the 60-angle ring samples in place, keeping
 * their real heights/misses. Dense enumeration fills only the missing points.
 * All existing lattice points and transition jobs remain at the same XYZ. */
static void los_overlay_refine_dense(los_overlay_frame *frame)
{
    u32 segments = los_overlay_ring_segments(frame), count = frame->header.detection.count;
    for (u32 ring = count; ring-- > 0;) for (u32 angle = LOS_OVERLAY_RING; angle-- > 0;)
    for (u32 side = 0; side < 2; side++) {
        los_overlay_point *out = &frame->ring[(ring*LOS_OVERLAY_RING+angle)*2+side];
        if (angle % (LOS_OVERLAY_RING/segments) == 0)
            *out = frame->ring[(ring*segments+angle/(LOS_OVERLAY_RING/segments))*2+side];
        else out->state = 0;
    }
    frame->header.adaptive = 0;
    frame->header.incremental = 1;
    frame->header.next = frame->header.sampled = frame->header.complete = 0;
}

static void los_overlay_ring_direction(u32 index, float *x, float *y)
{
    /* Producer-only immutable-after-fill lookup: one recurrence per angle,
     * rather than up to 359 rotations for every terrain vertex of every ring. */
    static float directions[LOS_OVERLAY_RING][2];
    static u32 ready;
    while (ready <= index) {
        float dx = ready ? directions[ready-1][0] : 1;
        float dy = ready ? directions[ready-1][1] : 0;
        directions[ready][0] = ready ? dx*0.9998476952f-dy*0.0174524064f : dx;
        directions[ready][1] = ready ? dy*0.9998476952f+dx*0.0174524064f : dy;
        float squared = directions[ready][0]*directions[ready][0]+directions[ready][1]*directions[ready][1];
        float length;
        __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
        /* Keep rounding/recurrence drift inside the radius, including the
         * outer edge of the Poor-stealth ring. */
        directions[ready][0] *= 0.99999988f/length;
        directions[ready][1] *= 0.99999988f/length;
        ready++;
    }
    *x = directions[index][0]; *y = directions[index][1];
}

/* Reuse the panel's font data without pulling in any UI drawing or resources. */
#ifndef PF_FIRST
#include "panel_font.h"
#endif

static float los_overlay_label_width(const char *text)
{
    float width = 6;
    for (; *text; text++) width += pf_sizes[14-PF_MIN_PX].g[(u8)*text-PF_FIRST].adv16/16.0f;
    return width;
}

/* One corner of a ground caption inside a ring of radius range, offset from the
 * ring's centre. angle is a los_overlay_ring_direction index, counted on screen
 * (from screen right toward screen bottom) in the view axes (view.h), so the
 * captions keep their places and read upright at every minimap rotation. The
 * whole label stays inside its ring; a small ring shrinks its label. */
static void los_label_offset(float units_per_metre, float range, u32 angle, const char *text,
                             const float *axes, u32 corner, float *out)
{
    float width = los_overlay_label_width(text);
    float height = LOS_OVERLAY_LABEL_HEIGHT, pixel = units_per_metre*4;
    if (pixel > range/128) pixel = range/128;
    float x, y;
    los_overlay_ring_direction(angle,&x,&y);
    float inset = (width+height)*pixel/2, along = (corner >= 2 ? .5f : -.5f)*width*pixel;
    float down = (corner & 1 ? .5f : -.5f)*height*pixel;
    float sx = x*(range-inset)+along, sy = y*(range-inset)+down;
    out[0] = sx*axes[0]+sy*axes[2];
    out[1] = sx*axes[1]+sy*axes[3];
}

static void los_overlay_label_corner(const los_overlay_header *h, u32 ring, u32 corner, float *out)
{
    /* Different angular positions keep labels distinct when capped rings overlap. */
    los_label_offset(h->units_per_metre,h->detection.ranges[ring],30+ring*60,
                     los_detection_label(h->detection.mode,ring),h->label_axes,corner,out);
    out[0] += h->origin[0];
    out[1] += h->origin[1];
}

/* The minimap turned: lay a frame's sampled captions (labels, for header h) out
 * again in axes. Four ground probes per ring and no visibility query; corners
 * not sampled yet stay unknown, and the sweep lays them out in the new axes. */
static void los_overlay_relabel(los_overlay_header *h, los_overlay_point *labels, const float *axes)
{
    memcpy(h->label_axes,axes,sizeof h->label_axes);
    for (u32 i = 0; i < h->detection.count*4; i++) {
        los_overlay_point *point = &labels[i];
        if (!point->state) continue;
        los_overlay_label_corner(h,i/4,i%4,point->position);
        point->state = los_ground_height(point->position[0],point->position[1],&point->position[2]) ? 1 : 3;
    }
}

static void los_contour_track(los_overlay_frame *frame, u32 index);

/* Shared by lattice and transition probes. No interpolation is used for the
 * height or visibility of a refined boundary point. */
static void los_overlay_classify(los_overlay_point *point, const los_ground_context *ground)
{
    point->state = 3;
    if (!los_ground_height(point->position[0], point->position[1], &point->position[2])) return;
    long long start = los_profile_begin();
    point->state = los_ground_classify(ground,point->position,g_los_ground_offset);
    los_profile_end(start,&g_los_profile_query.visibility_us,&g_los_profile_query.visibility_calls);
}

/* Disk-aware probe for lattice and boundary points. A point in the guard band
 * outside the radius keeps its real XY and terrain height, so the mesh around
 * the rim is real ground that the renderer clips to the circle. Its visibility
 * is the ground on the circle in the same direction: beyond the sight radius
 * the engine reports everything hidden, which would pull a false boundary in. */
static void los_overlay_classify_disk(const los_overlay_header *h, los_overlay_point *point,
                                      const los_ground_context *ground)
{
    float x = point->position[0]-h->origin[0], y = point->position[1]-h->origin[1];
    float squared = x*x+y*y, length;
    if (!(squared > h->radius*h->radius)) { los_overlay_classify(point,ground); return; }
    point->state = 3;
    if (!los_ground_height(point->position[0],point->position[1],&point->position[2])) return;
    __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
    los_overlay_point rim = *point;
    rim.position[0] = h->origin[0]+x*(h->radius*.99999988f/length);
    rim.position[1] = h->origin[1]+y*(h->radius*.99999988f/length);
    los_overlay_classify(&rim,ground);
    point->state = rim.state;
}

/* Largest power-of-two patch that can use lattice point (x,y) as a corner. */
static u32 los_overlay_point_level(const los_overlay_frame *frame, u32 x, u32 y)
{
    u32 level = 1, maximum = los_overlay_frame_stride(frame);
    while (level < maximum && x % (level*2) == 0 && y % (level*2) == 0) level *= 2;
    return level;
}

static void los_overlay_sample(los_overlay_frame *frame, u32 index, const los_ground_context *ground)
{
    u32 count = los_overlay_point_count(frame), cells = frame->header.cells;
    los_overlay_point *point;
    float radius = frame->header.radius;
    if (index < count) {
        point = &frame->points[index];
        float step = frame->header.step, x, y;
        los_overlay_lattice(frame, index % (cells + 1), index / (cells + 1), &x, &y);
        point->state = 4;
        float squared = x*x+y*y;
        /* Sample a guard band past the radius, so every patch that touches
         * the disk has all four corners and the renderer can clip it to the
         * circle. A patch of size s touching the disk has its corners within
         * radius+s*sqrt(2); a point is a corner of patches up to its level. */
        u32 level = los_overlay_point_level(frame,index % (cells+1),index / (cells+1));
        float guard = radius+step*(float)level*1.414214f;
        if (squared > guard*guard) return;
        point->position[0] = frame->header.origin[0] + x;
        point->position[1] = frame->header.origin[1] + y;
    } else if (index-count < los_overlay_ring_points(frame)) {
        u32 ring_index = index - count;
        point = &frame->ring[ring_index];
        u32 segments = los_overlay_ring_segments(frame);
        u32 ring = ring_index / (segments*2);
        float x, y;
        los_overlay_ring_direction((ring_index / 2 % segments)*(LOS_OVERLAY_RING/segments), &x, &y);
        float half_width = frame->header.units_per_metre * 2;
        float r = frame->header.detection.ranges[ring] + (ring_index & 1 ? half_width : -half_width);
        if (r < 0) r = 0;
        if (r > radius) r = radius;
        /* Equal/capped detection circles share immutable sweep coordinates.
         * Reuse earlier height results, including misses, without retaining a
         * terrain service pointer or caching across world updates. */
        for (u32 previous = 0; previous < ring; previous++) {
            float prior = frame->header.detection.ranges[previous] + (ring_index & 1 ? half_width : -half_width);
            if (prior < 0) prior = 0;
            if (prior > radius) prior = radius;
            const los_overlay_point *cached = &frame->ring[previous*segments*2+ring_index%(segments*2)];
            if (prior == r && cached->state) { *point = *cached; return; }
        }
        point->position[0] = frame->header.origin[0] + x*r;
        point->position[1] = frame->header.origin[1] + y*r;
    } else {
        u32 label_index = index-count-los_overlay_ring_points(frame);
        point = &frame->labels[label_index];
        los_overlay_label_corner(&frame->header,label_index/4,label_index%4,point->position);
    }
    if (index < count) {
        los_overlay_classify_disk(&frame->header,point,ground);
        los_contour_track(frame,index);
    } else {
        point->state = los_ground_height(point->position[0],point->position[1],&point->position[2]) ? 1 : 3;
    }
}
