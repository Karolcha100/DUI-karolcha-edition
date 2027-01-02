/* The damage module's tick on the sim thread: suppression recovery and unstun (module, tick), once per unit and sim
 * step. One hook for the two features that need it, each behind its own guard: the panel copies the suppression
 * (panel_damage.h), so also that of a unit that has never been suppressed, and the labels follow the sim clock's rate
 * for the stun stripes. In a patch transaction of its own, before both. Requires patch.h and panel_damage.h. */
#ifndef WGMOD_DAMAGE_TICK_H
#define WGMOD_DAMAGE_TICK_H

#define DAMAGE_TICK 0x00CA0620u   /* thiscall (module, tick), ret 4 */

#include "sync_log.h"

static void lr_stun_tick(const void *tick);   /* labels.h */
static fn_void_ptr orig_damage_tick;          /* 0: not hooked */

static void THISCALL hk_damage_tick(void *mod, void *tick)
{
    if (g_sync_ok && (g_sync_log || g_dev_sync)) { WG_GUARD(WF_SYNC_LOG) { sync_tick(mod); } }
    orig_damage_tick(mod, tick);
    if (g_panel_redraw) { WG_GUARD(WF_PANEL) { pm_damage_capture(mod); } }
    if (g_label_redesign && g_label_stun_stripes) { WG_GUARD(WF_LABELS) { lr_stun_tick(tick); } }
}

static void install_damage_tick(void)
{
    static const u8 b_tick[6] = {0x83, 0xEC, 0x08, 0x56, 0x8B, 0xF1};   /* sub esp,8; push esi; mov esi,ecx */
    static const wg_fingerprint unit_of[] = {{0xC52DE0,0x8,0xAEF4CDF9u}};
    if (!images_match(unit_of,1)) g_sync_ok = 0;
    if (g_sync_ok && g_sync_log) log_s("dui: sync: writing the simulation's numbers every 10 s of game time\n");
    if (!g_sync_ok && !g_panel_redraw && !(g_label_redesign && g_label_stun_stripes)) return;
    orig_damage_tick = (fn_void_ptr)hook(DAMAGE_TICK, b_tick, 6, (void *)hk_damage_tick);
}

#endif
