/* Ground visibility samples. Produced on the existing IA cursor/query thread.
 * Work and published frames contain values, never unit/spatial/snapshot pointers. */
#define LOS_OVERLAY_MAX_CELLS 512
#define LOS_OVERLAY_MAX_POINTS ((LOS_OVERLAY_MAX_CELLS + 1) * (LOS_OVERLAY_MAX_CELLS + 1))
#define LOS_OVERLAY_RING 360
typedef struct {
    float position[3];
    u32 state; /* 0 unknown, 1 visible, 2 hidden, 3 no surface/outside disk */
} los_overlay_point;
typedef struct {
    u32 sequence, active, tick, shooter_id, cells, next, complete;
    float origin[3], eye[3], radius, units_per_metre;
} los_overlay_header;
typedef struct {
    los_overlay_header header;
    los_overlay_point points[LOS_OVERLAY_MAX_POINTS];
    los_overlay_point ring[LOS_OVERLAY_RING * 2];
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
/* Stock FakeTargetInGeoDB #114265 RelativeScanningPosition (engine units). */
static const float g_los_ground_offset[3] = {0,0,520};

static u32 los_elapsed_us(long long start, long long end)
{
    return end >= start && g_los_frequency > 0 ?
        (u32)((double)(end - start) * 1000000.0 / (double)g_los_frequency) : 0;
}

static u32 los_overlay_point_count(const los_overlay_frame *frame)
{ return (frame->header.cells + 1) * (frame->header.cells + 1); }

static u32 los_overlay_coarse_stride(u32 cells)
{
    u32 stride = 1;
    while (cells / stride > 32u && cells % (stride * 2) == 0) stride *= 2;
    return stride;
}

/* Enumerate every vertex exactly once: a coarse lattice, then successively
 * halved spacings. Odd rows contribute all points; even rows only odd columns.
 * This uses constant storage and works for every permitted even cell count. */
static u32 los_overlay_grid_index(u32 cells, u32 sequence)
{
    u32 stride = los_overlay_coarse_stride(cells), n = cells / stride;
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
    los_overlay_copy(&g_los_overlay_published.header, &work->header, sizeof work->header);
    if (work->header.active) {
        los_overlay_copy(g_los_overlay_published.points, work->points,
               los_overlay_point_count(work) * sizeof work->points[0]);
        los_overlay_copy(g_los_overlay_published.ring, work->ring, sizeof work->ring);
    }
    g_los_overlay_publish_tick = tick;
    __sync_lock_release(&g_los_overlay_exchange);
}

static void los_overlay_clear(void)
{
    /* Retry publication even if a previous clear lost the try-lock. */
    g_los_overlay_work.header.active = 0;
    los_overlay_publish(GetTickCount(), 1);
}

static void los_overlay_reject(const char *reason)
{
    los_overlay_clear();
    if (g_los_overlay_failures < 8) {
        g_los_overlay_failures++;
        log_s("wgmod: LOS waiting: "); log_s(reason); log_s("\n");
    }
}

static void los_overlay_begin(const los_unit *unit, const float *origin, float sight_range, u32 cells,
                              u32 tick, int clear_published)
{
    los_overlay_frame *frame = &g_los_overlay_work;
    memset(&frame->header, 0, sizeof frame->header);
    frame->header.active = 1;
    frame->header.shooter_id = unit->id;
    frame->header.cells = cells;
    frame->header.units_per_metre = los_units_per_metre();
    frame->header.radius = sight_range;
    memcpy(frame->header.origin, origin, sizeof frame->header.origin);
    memcpy(frame->header.eye, unit->eye, sizeof frame->header.eye);
    memset(frame->points, 0, los_overlay_point_count(frame) * sizeof frame->points[0]);
    memset(frame->ring, 0, sizeof frame->ring);
    if (clear_published) los_overlay_publish(tick,1);
}

static void los_overlay_ring_direction(u32 index, float *x, float *y)
{
    /* 1 degree recurrence avoids a CRT dependency. At most 359 rotations per call. */
    float dx = 1, dy = 0;
    for (u32 i = 0; i < index; i++) {
        float nx = dx * 0.9998476952f - dy * 0.0174524064f;
        dy = dy * 0.9998476952f + dx * 0.0174524064f;
        dx = nx;
    }
    *x = dx; *y = dy;
}

static void los_overlay_sample(los_overlay_frame *frame, u32 index, const los_ground_context *ground)
{
    u32 count = los_overlay_point_count(frame), cells = frame->header.cells;
    los_overlay_point *point;
    float radius = frame->header.radius;
    if (index < count) {
        point = &frame->points[index];
        float step = 2 * radius / (float)cells;
        float x = (float)(index % (cells + 1)) * step - radius;
        float y = (float)(index / (cells + 1)) * step - radius;
        point->state = 3;
        if (x*x + y*y > radius*radius + 1) return;
        point->position[0] = frame->header.origin[0] + x;
        point->position[1] = frame->header.origin[1] + y;
    } else {
        u32 ring_index = index - count;
        point = &frame->ring[ring_index];
        float x, y;
        los_overlay_ring_direction(ring_index / 2, &x, &y);
        float half_width = frame->header.units_per_metre * 2;
        float r = radius + (ring_index & 1 ? half_width : -half_width);
        point->position[0] = frame->header.origin[0] + x*r;
        point->position[1] = frame->header.origin[1] + y*r;
    }
    point->state = 3;
    if (!los_ground_height(point->position[0], point->position[1], &point->position[2])) return;
    if (index >= count) { point->state = 1; return; }
    u8 blocked;
    float range = los_ground_test(ground,point->position,g_los_ground_offset,&blocked);
    /* The returned distance is along the 3D sight ray; blocked alone is not visibility. */
    float distance_squared = 0;
    for (u32 i = 0; i < 3; i++) {
        float delta = point->position[i]+g_los_ground_offset[i]-ground->eye[i];
        distance_squared += delta*delta;
    }
    if (!los_finite(range) || range < 0) { point->state = 3; return; }
    float minimum = *g_los_overlay_minimum_range;
    if (los_finite(minimum) && minimum > range) range = minimum;
    range += 2.0f; /* <8 cm endpoint tolerance, in engine units. */
    point->state = distance_squared <= range * range ? 1 : 2;
}
