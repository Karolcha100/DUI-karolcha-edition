/* UI input publishes only click intent. The query worker resolves the fresh
 * under-mouse list and selection; no engine pointer crosses threads. */
/* Unused high control bits are session-local, so closing LoS atomically drops
 * both a mouse override and any unprocessed click. */
enum { LOS_FOLLOW_CLICK = 1u << 16 };
static u32 g_los_follow_selected_id = 0xFFFFFFFFu, g_los_follow_selected_count = 0xFFFFFFFFu;

/* A press the HUD consumed (rail buttons, the selected-unit panel, native
 * widgets) is not a battlefield click: it leaves the tracking mode as it is. */
static void los_follow_click(int left, int over_ui)
{
    if (left != 1 || over_ui || !g_los_overlay || !los_input_active()) return;
    u32 before, after;
    do {
        before = los_controls_raw();
        if (!(before & LOS_CONTROL_HELD)) return;
        after = before | LOS_CONTROL_FOLLOW_MOUSE | LOS_FOLLOW_CLICK;
    } while (!__sync_bool_compare_and_swap(&g_los_controls,before,after));
}

static int los_follow_detached(const u8 *cursor, const u8 *selected)
{
    u32 count = *(const u32 *)(selected+0x30), id = 0xFFFFFFFFu;
    const u32 *data = (const u32 *)*(const u32 *)(selected+0x2C);
    if (count == 1 && heap_ptr(data)) {
        const u8 *unit = (const u8 *)*data;
        if (heap_ptr(unit)) id = *(const u32 *)(unit+0x20);
    }
    int changed = count != g_los_follow_selected_count || id != g_los_follow_selected_id;
    g_los_follow_selected_count = count; g_los_follow_selected_id = id;
    u32 before, after;
    do {
        before = los_controls_raw();
        after = before & ~LOS_FOLLOW_CLICK;
        if (changed) after &= ~LOS_CONTROL_FOLLOW_MOUSE;
        /* Only battlefield presses get here, after native input refreshed the hover list. */
        if (before & LOS_FOLLOW_CLICK) {
            const u8 *under_mouse = (const u8 *)*(const u32 *)(cursor+0x78);
            if (heap_ptr(under_mouse) && *(const u32 *)(under_mouse+0x30))
                after &= ~LOS_CONTROL_FOLLOW_MOUSE;
            else after |= LOS_CONTROL_FOLLOW_MOUSE;
        }
    } while (!__sync_bool_compare_and_swap(&g_los_controls,before,after));
    /* No selection or a stack: the cursor observer. */
    return count != 1 || (after & LOS_CONTROL_FOLLOW_MOUSE) != 0;
}
