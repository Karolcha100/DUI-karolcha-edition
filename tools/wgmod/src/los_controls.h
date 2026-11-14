/* Rail button callbacks (SLT / OPT / WPN / FA). No game orders here.
 * Stealth = selected unit's exposure; optics = selected unit's spotting.
 * One atomic word makes their mutual exclusion visible to every thread.
 * LOS_CONTROL_HELD marks an Alt session: los_controls_sync() (los.h) starts one
 * in spotting mode when either Alt goes down and clears every toggle on release. */
enum {
    LOS_CONTROL_STEALTH = 1, LOS_CONTROL_OPTICS = 2,
    LOS_CONTROL_WEAPONS = 4, LOS_CONTROL_ARMOR = 8,
    LOS_CONTROL_TOGGLES = 15, LOS_CONTROL_HELD = 16
};
static volatile u32 g_los_controls;

static u32 los_controls_state(void)
{ return __sync_fetch_and_or(&g_los_controls,0); }

static void los_control_toggle(u32 control)
{
    if (control != LOS_CONTROL_STEALTH && control != LOS_CONTROL_OPTICS &&
        control != LOS_CONTROL_WEAPONS && control != LOS_CONTROL_ARMOR) return;
    u32 before, after;
    do {
        before = los_controls_state();
        after = before ^ control;
        if (after & control) {
            if (control == LOS_CONTROL_STEALTH) after &= ~LOS_CONTROL_OPTICS;
            if (control == LOS_CONTROL_OPTICS) after &= ~LOS_CONTROL_STEALTH;
        }
    } while (!__sync_bool_compare_and_swap(&g_los_controls,before,after));
}

static inline void los_toggle_stealth(void) { los_control_toggle(LOS_CONTROL_STEALTH); }
static inline void los_toggle_optics(void) { los_control_toggle(LOS_CONTROL_OPTICS); }
static inline void los_toggle_weapons(void) { los_control_toggle(LOS_CONTROL_WEAPONS); }
static inline void los_toggle_front_armor(void) { los_control_toggle(LOS_CONTROL_ARMOR); }
