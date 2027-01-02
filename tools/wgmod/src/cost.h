/* What parts of the mod take, for the line about frames in dui.log (dev.h). Each part runs on one thread; the line is
 * written by another and clears the sums, so that a call may now and then be missed. Requires u32, QueryPerformanceCounter. */
#ifndef WGMOD_COST_H
#define WGMOD_COST_H
enum { COST_RAIL, COST_SELECTION, COST_SIGHT, COST_ORDERS, COST_PARTS };
static struct { long long sum, most; u32 calls; } g_cost[COST_PARTS];
static long long cost_begin(void) { long long t = 0; QueryPerformanceCounter(&t); return t; }
static void cost_end(u32 part, long long from)
{
    long long took = cost_begin()-from;
    g_cost[part].sum += took; g_cost[part].calls++;
    if (took > g_cost[part].most) g_cost[part].most = took;
}
#endif
