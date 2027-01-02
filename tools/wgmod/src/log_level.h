/* How much goes into dui.log: [dev] log and log_mb, the DEV tab. Pure; requires u32.
 *
 * SMALL leaves out the lines that come again and again with measurements. NORMAL has them, some of them only so many times.
 * FULL has all of them for as long as the game runs. Faults are written whatever is set, also past the size limit. */
#ifndef WGMOD_LOG_LEVEL_H
#define WGMOD_LOG_LEVEL_H

enum { LOG_SMALL, LOG_NORMAL, LOG_FULL };
static u32 g_log_level = LOG_SMALL;
static u32 g_log_mb = 20;               /* 0: no limit */
static u32 g_log_bytes, g_log_stopped;

static inline int log_starts(const char *s, const char *with)
{
    while (*with) if (*s++ != *with++) return 0;
    return 1;
}
/* Whole lines only: what is written in pieces starts with something else. */
static const char *const g_log_often[] = {
    "dui: panel draw over","dui: label redesign over","dui: orders: drawing over","dui: orders: unit ","dui: orders: route planned",
    "dui: drawing over","dui: frames over","dui: LOS fan: of ","dui: LOS building: ","dui: artillery: round","dui: panel controls bound","dui: LOS smooth: threads ","dui: LOS ring: ","dui: LOS render: tasks","dui: LOS profile "};

/* 1 to write s, 0 not to, 2 to write that the log is full in its place. */
static inline int log_wanted(const char *s, u32 n)
{
    if (log_starts(s,"dui: FAULT")) return 1;
    if (g_log_level == LOG_SMALL) for (u32 i = 0; i < sizeof g_log_often/sizeof *g_log_often; i++) if (log_starts(s,g_log_often[i])) return 0;
    if (g_log_mb && (g_log_stopped || g_log_bytes+n > g_log_mb*1048576u)) { if (g_log_stopped) return 0; g_log_stopped = 1; return 2; }
    g_log_bytes += n;
    return 1;
}
#endif
