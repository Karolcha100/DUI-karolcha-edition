/* [debug] sync_log and [dev] sync_code, both on the DEV tab: a check that the mod leaves the simulation alone. Every 10 seconds of game time dui.log gets three
 * numbers: one made of every unit's position, one of the damage, one of the suppression. A replay runs the match again from its orders alone, so
 * the same numbers in the match and in its replay (tests/compare-sync.py) mean that nothing but orders steered it.
 *
 * Units' ids are left out on purpose. They come from a table the ghosts of bought units and other things only one client
 * has take places in, so the same unit has another id on another client and in a replay (seen 2026-12-30: plane 0x1BF
 * was 0x1C0 in the replay, its bomb run the same to 0.01 s).
 *
 * Runs in the damage tick, which the sim calls once per unit and step. Only reads. The sum does not depend on the units'
 * order. The numbers cover both sides, so they are opaque: no unit count or anything else about the enemy. Ghosts
 * of bought units exist for one side only and are left out. */
#ifndef WGMOD_SYNC_LOG_H
#define WGMOD_SYNC_LOG_H

#define SYNC_TICKS 50   /* sim steps of 0.2 s */
static struct { int tick, last; u32 sum[3]; } g_sync = {-1,-1,{0,0,0}};
static int g_sync_ok = 1;       /* 0: another build, or faults */
/* For the screen (dev.h): the three numbers as one, and how those of this battle compare with the last one's in the same run
 * of the game, which are the same when this is its replay. at, different: seconds. */
#define SYNC_KEEP 1200          /* 200 minutes */
static u32 g_sync_seen[2][SYNC_KEEP];
static struct { volatile u32 code; u32 now, same, different, other; int at; } g_sync_view;

static u32 sync_mix(u32 h, u32 v) { h = (h ^ v)*16777619u; return h ^ h >> 15; }

static void sync_compare(int tick, const u32 *sum, int fresh)
{
    if (fresh) { g_sync_view.now ^= 1; memset(g_sync_seen[g_sync_view.now],0,sizeof g_sync_seen[0]); g_sync_view.same = g_sync_view.different = g_sync_view.other = g_sync_view.code = 0; }
    u32 k = (u32)(tick/SYNC_TICKS-1), code = sync_mix(sync_mix(sync_mix(2166136261u,sum[0]),sum[1]),sum[2]) | 1;
    g_sync_view.at = tick/5;
    if (!(sum[0] | sum[1] | sum[2])) return;        /* nobody on the map yet */
    g_sync_view.code = code;
    if (k >= SYNC_KEEP) return;
    g_sync_seen[g_sync_view.now][k] = code;
    u32 before = g_sync_seen[!g_sync_view.now][k];
    if (!before || g_sync_view.other || g_sync_view.different) return;
    if (before == code) g_sync_view.same++;
    else if (!g_sync_view.same) g_sync_view.other = 1;      /* another battle altogether */
    else g_sync_view.different = (u32)tick/5;
}

static void sync_write(void)
{
    if (g_sync.tick < 0) return;
    sync_compare(g_sync.tick,g_sync.sum,g_sync.tick <= g_sync.last);
    if (!g_sync_log) { memset(g_sync.sum,0,sizeof g_sync.sum); g_sync.last = g_sync.tick; g_sync.tick = -1; return; }
    sbuf b = SBUF(100);
    if (g_sync.tick <= g_sync.last) sb_s(&b,"dui: sync: a new match\n");
    sb_s(&b,"dui: sync: "); sb_i(&b,g_sync.tick/5); sb_s(&b," s");
    for (u32 i = 0; i < 3; i++) { sb_s(&b," "); sb_x(&b,g_sync.sum[i]); g_sync.sum[i] = 0; }
    sb_log(&b);
    g_sync.last = g_sync.tick; g_sync.tick = -1;
}

/* One unit's state at a step; value: position, damage, suppression, as the bits the sim holds. */
static void sync_unit(int tick, const u32 *value)
{
    if (tick != g_sync.tick) sync_write();
    if (tick <= 0 || tick%SYNC_TICKS) return;
    g_sync.tick = tick;
    u32 at = 2166136261u;
    for (u32 i = 0; i < 3; i++) at = sync_mix(at,value[i]);
    g_sync.sum[0] += at;
    /* tied to where the unit is, so that two units cannot swap theirs unseen; nothing for a healthy one */
    if (value[3]) g_sync.sum[1] += sync_mix(at,value[3]);
    if (value[4]) g_sync.sum[2] += sync_mix(at,value[4]);
}

/* Before the step's own work on module mod. */
static void sync_tick(void *mod)
{
    int tick = sim_ticks();
    if (g_sync.tick < 0 && (tick <= 0 || tick%SYNC_TICKS)) return;
    if (tick != g_sync.tick) sync_write();
    if (tick <= 0 || tick%SYNC_TICKS) return;
    const u8 *m = mod, *unit = ((fn_ptr)0x00C52DE0)(mod);   /* as lr_stun_duration: the module's unit */
    u32 v[5];
    float at[3];
    if (!mapped_ptr(unit,0xE8)) return;
    u32 id = *(const u32 *)(unit+0x20);
    if (sim_module(0,IN_KEY_GHOST,id,IN_VT_GHOST) || !od_unit_position(unit,id,at)) return;
    memcpy(v,at,12); memcpy(v+3,m+0x19C,4); memcpy(v+4,m+0x190,4);
    sync_unit(tick,v);
}
#endif
