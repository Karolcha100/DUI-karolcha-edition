/* Optional in-game measurements, never substituted with mock timings. Query and
 * render own separate counters/log throttles. Disabled profiling makes no QPC
 * calls here. Units are microseconds except the preview/snapshot ages in ms. */
typedef struct {
    u32 terrain_us, terrain_calls, visibility_us, visibility_calls;
    u32 copy_us, mesh_us, submit_us, chunks, max_chunk_us, preview_ms, edges, overflow;
} los_profile_stats;
static los_profile_stats g_los_profile_query, g_los_profile_render;
static u32 g_los_profile_query_log_tick, g_los_profile_render_log_tick;

static long long los_profile_begin(void)
{
    long long start = 0;
    if (g_los_profile) QueryPerformanceCounter(&start);
    return start;
}

static u32 los_profile_end(long long start, u32 *total, u32 *calls)
{
    if (!g_los_profile) return 0;
    long long end = 0;
    QueryPerformanceCounter(&end);
    u32 elapsed = end >= start && g_los_frequency > 0 ?
        (u32)((double)(end-start)*1000000.0/(double)g_los_frequency) : 0;
    if (total) *total += elapsed;
    if (calls) (*calls)++;
    return elapsed;
}

static char *los_profile_text(char *out, const char *text)
{ while (*text) *out++ = *text++; return out; }
static char *los_profile_value(char *out, const char *label, u32 value)
{
    char digits[10]; u32 n = 0;
    out = los_profile_text(out,label);
    do { digits[n++] = '0'+value%10; value /= 10; } while (value);
    while (n) *out++ = digits[--n];
    return out;
}

static void los_profile_report(const char *stage, const los_profile_stats *stats, u32 age, u32 *last)
{
    if (!g_los_profile) return;
    u32 tick = GetTickCount();
    if (tick-*last < 1000) return;
    *last = tick;
    /* Fixed labels plus fourteen maximum-width u32s fit in this buffer. */
    char line[512], *out = los_profile_text(line,"wgmod: LOS profile ");
    out = los_profile_text(out,stage);
    out = los_profile_value(out," age_ms=",age);
    out = los_profile_value(out," preview_ms=",stats->preview_ms);
    out = los_profile_value(out," terrain_us=",stats->terrain_us);
    out = los_profile_value(out," terrain_calls=",stats->terrain_calls);
    out = los_profile_value(out," visibility_us=",stats->visibility_us);
    out = los_profile_value(out," visibility_calls=",stats->visibility_calls);
    out = los_profile_value(out," copy_us=",stats->copy_us);
    out = los_profile_value(out," mesh_us=",stats->mesh_us);
    out = los_profile_value(out," submit_us=",stats->submit_us);
    out = los_profile_value(out," chunks=",stats->chunks);
    out = los_profile_value(out," max_chunk_us=",stats->max_chunk_us);
    out = los_profile_value(out," edges=",stats->edges);
    out = los_profile_value(out," overflow=",stats->overflow);
    *out++ = '\n'; *out = 0; log_s(line);
}
