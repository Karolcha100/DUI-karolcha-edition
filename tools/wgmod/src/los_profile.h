#include "text.h"

/* Optional in-game measurements, never substituted with mock timings. Query and
 * render own separate counters/log throttles. Disabled profiling makes no QPC
 * calls here. Units are microseconds except the preview/snapshot ages in ms. */
typedef struct {
    u32 terrain_us, terrain_calls, visibility_us, visibility_calls;
    u32 copy_us, mesh_us, submit_us, chunks, max_chunk_us, preview_ms, edges, overflow;
} los_profile_stats;
static los_profile_stats g_los_profile_query, g_los_profile_render;
static int g_los_profile_points = 1;    /* 0: the points are quicker than the clock is read (los_fan.h); only counted */
static u32 g_los_profile_query_log_tick, g_los_profile_render_log_tick;

static long long los_profile_begin(void)
{
    long long start = 0;
    if (g_los_profile) QueryPerformanceCounter(&start);
    return start;
}

static long long los_profile_begin_point(void) { return g_los_profile_points ? los_profile_begin() : 0; }

static u32 los_elapsed_us(long long start, long long end)
{
    return end >= start && g_los_frequency > 0 ?
        (u32)((double)(end - start) * 1000000.0 / (double)g_los_frequency) : 0;
}

static u32 los_profile_end(long long start, u32 *total, u32 *calls)
{
    if (!g_los_profile) return 0;
    if (!start) { if (calls) (*calls)++; return 0; }
    long long end = 0;
    QueryPerformanceCounter(&end);
    u32 elapsed = los_elapsed_us(start,end);
    if (total) *total += elapsed;
    if (calls) (*calls)++;
    return elapsed;
}

static void los_profile_report(const char *stage, const los_profile_stats *stats, u32 age, u32 *last)
{
    if (!g_los_profile) return;
    u32 tick = GetTickCount();
    if (tick-*last < 1000) return;
    *last = tick;
    /* Fixed labels plus fourteen maximum-width u32s fit in this buffer. */
    sbuf b = SBUF(512);
    sb_s(&b,"dui: LOS profile "); sb_s(&b,stage);
    sb_s(&b," age_ms="); sb_u(&b,age);
    sb_s(&b," preview_ms="); sb_u(&b,stats->preview_ms);
    sb_s(&b," terrain_us="); sb_u(&b,stats->terrain_us);
    sb_s(&b," terrain_calls="); sb_u(&b,stats->terrain_calls);
    sb_s(&b," visibility_us="); sb_u(&b,stats->visibility_us);
    sb_s(&b," visibility_calls="); sb_u(&b,stats->visibility_calls);
    sb_s(&b," copy_us="); sb_u(&b,stats->copy_us);
    sb_s(&b," mesh_us="); sb_u(&b,stats->mesh_us);
    sb_s(&b," submit_us="); sb_u(&b,stats->submit_us);
    sb_s(&b," chunks="); sb_u(&b,stats->chunks);
    sb_s(&b," max_chunk_us="); sb_u(&b,stats->max_chunk_us);
    sb_s(&b," edges="); sb_u(&b,stats->edges);
    sb_s(&b," overflow="); sb_u(&b,stats->overflow);
    sb_log(&b);
}
