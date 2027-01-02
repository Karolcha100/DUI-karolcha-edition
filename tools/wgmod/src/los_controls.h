/* Rail button callbacks (SLT / OPT / WPN / FA / MESH). No game orders here.
 * Stealth = selected unit's exposure; optics = selected unit's spotting.
 * The three ring sets (stealth, optics, weapons) are mutually exclusive: turning
 * one on turns the other two off. One atomic word makes that visible to every thread.
 * LOS_CONTROL_HELD marks an Alt session: los_controls_sync() (los.h) starts one
 * when left Alt goes down and hides every toggle on release, unless LOS_CONTROL_LATCHED
 * (a double tap of left Alt) keeps the session open without the key. The released session's
 * toggles are kept in the SAVED bits of the same word (mesh before the first
 * session), so the next press restores them without a separate, racy variable.
 *
 * The wide rail ([rail] wide=1) also pins layers: the PINNED bits stay on for the selected unit without Alt, over
 * sessions and matches, until clicked off. What is on screen is the session's toggles and the pins together
 * (los_controls_shown_of). */
enum {
    LOS_CONTROL_STEALTH = 1, LOS_CONTROL_OPTICS = 2,
    LOS_CONTROL_WEAPONS = 4, LOS_CONTROL_ARMOR = 8,
    LOS_CONTROL_MESH = 32, LOS_CONTROL_TOGGLES = 47,
    LOS_CONTROL_RINGS = LOS_CONTROL_STEALTH | LOS_CONTROL_OPTICS | LOS_CONTROL_WEAPONS, LOS_CONTROL_HELD = 16, LOS_CONTROL_LATCHED = 64,
    /* Tracking is session-local; it is neither a rail toggle nor a saved choice. */
    LOS_CONTROL_FOLLOW_MOUSE = 128,
    LOS_CONTROL_SAVED_SHIFT = 8, LOS_CONTROL_SAVED = LOS_CONTROL_TOGGLES << LOS_CONTROL_SAVED_SHIFT,
    LOS_CONTROL_PIN_SHIFT = 20, LOS_CONTROL_PINNED = LOS_CONTROL_TOGGLES << LOS_CONTROL_PIN_SHIFT,
    LOS_CONTROL_DETECTION = LOS_CONTROL_STEALTH | LOS_CONTROL_OPTICS   /* one sweep, so never both */
};
static volatile u32 g_los_controls = LOS_CONTROL_MESH << LOS_CONTROL_SAVED_SHIFT;

static u32 los_controls_raw(void)
{ return __sync_fetch_and_or(&g_los_controls,0); }

/* The live session only (HELD and the toggles in effect), never the saved bits. */
static u32 los_controls_state(void)
{ return los_controls_raw() & (LOS_CONTROL_HELD | LOS_CONTROL_TOGGLES); }

/* The word once the session in it is over: its toggles saved, HELD and LATCHED gone. */
static u32 los_controls_ended(u32 before)
{
    return (before & LOS_CONTROL_PINNED) | (before & LOS_CONTROL_HELD ?
        (before & LOS_CONTROL_TOGGLES) << LOS_CONTROL_SAVED_SHIFT : before & LOS_CONTROL_SAVED);
}

/* The layers a control word shows: the open session's, and the pinned ones. A session's own detection rings take the
 * place of pinned ones of the other kind. */
static u32 los_controls_shown_of(u32 word)
{
    u32 live = word & LOS_CONTROL_HELD ? word & LOS_CONTROL_TOGGLES : 0;
    u32 pins = g_rail_wide ? word >> LOS_CONTROL_PIN_SHIFT & LOS_CONTROL_TOGGLES : 0;
    if (live & LOS_CONTROL_DETECTION) pins &= ~LOS_CONTROL_DETECTION;
    return live | pins;
}
/* Ends the session whatever the key says, as when a match ends. */
static void los_controls_end(void)
{
    u32 before;
    do before = los_controls_raw();
    while (!__sync_bool_compare_and_swap(&g_los_controls,before,los_controls_ended(before)));
}

static void los_control_toggle(u32 control)
{
    if (control != LOS_CONTROL_STEALTH && control != LOS_CONTROL_OPTICS &&
        control != LOS_CONTROL_WEAPONS && control != LOS_CONTROL_ARMOR && control != LOS_CONTROL_MESH) return;
    u32 before, after;
    do {
        before = los_controls_raw();
        after = before ^ control;
        if ((after & control) && (control & LOS_CONTROL_RINGS)) after &= ~(LOS_CONTROL_RINGS & ~control);
    } while (!__sync_bool_compare_and_swap(&g_los_controls,before,after));
}

static inline void los_toggle_stealth(void) { los_control_toggle(LOS_CONTROL_STEALTH); }
static inline void los_toggle_optics(void) { los_control_toggle(LOS_CONTROL_OPTICS); }
static inline void los_toggle_weapons(void) { los_control_toggle(LOS_CONTROL_WEAPONS); }
static inline void los_toggle_front_armor(void) { los_control_toggle(LOS_CONTROL_ARMOR); }

static inline void los_toggle_mesh(void) { los_control_toggle(LOS_CONTROL_MESH); }

/* A click on a layer of the wide rail. One that shows goes off, session and pin alike. One that does not comes on: for
 * the session while Alt holds one open, pinned otherwise. */
static void los_layer_click(u32 control)
{
    u32 before, after;
    do {
        before = after = los_controls_raw();
        if (los_controls_shown_of(before) & control) after &= ~(control | control << LOS_CONTROL_PIN_SHIFT);
        else if (before & LOS_CONTROL_HELD) {
            if (control & LOS_CONTROL_RINGS) after &= ~LOS_CONTROL_RINGS;
            after |= control;
        } else {
            if (control & LOS_CONTROL_DETECTION) after &= ~(LOS_CONTROL_DETECTION << LOS_CONTROL_PIN_SHIFT);
            after |= control << LOS_CONTROL_PIN_SHIFT;
        }
    } while (!__sync_bool_compare_and_swap(&g_los_controls,before,after));
}
