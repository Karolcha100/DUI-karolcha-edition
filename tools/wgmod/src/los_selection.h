/* Identification belongs to the viewing team, not the unit's owner. BA6C60
 * resolves allies/shared spotting into visibility+28+16*team: 0 hidden,
 * 1 visible/unidentified, 2 identified, 3 unresolved. BA9AE0 publishes that
 * same state to the UI; the selected panel requires 2 at 11E0339. */
static volatile u32 g_los_authorized_id = 0xFFFFFFFFu;

static int los_selection_identified(const u8 *unit)
{
    const u8 *world = *g_los_terrain_manager;
    if (!mapped_ptr(world,0x68)) return 0;
    /* BD5A4E -> 70AC20: current viewing player is world+64; team is player+5C. */
    const u8 *player = (const u8 *)*(const u32 *)(world+0x64);
    if (!mapped_ptr(player,0x60)) return 0;
    u32 team = *(const u32 *)(player+0x5C);
    if (team >= 25) return 0;
    if (!mapped_ptr(unit,0x144)) return 0;
    const u8 *visibility = (const u8 *)(*(const u32 *)(unit+0x140) & ~3u);
    return mapped_ptr(visibility,0x28+25*16) && visibility[0x28+team*16] == 2;
}

static float los_ground_optical_strength(u32 id);       /* los_ground_query.h */
/* The one unit of the selection the tool shows: of several the first that can spot ground units, else the first, and the
 * same one for as long as it stays selected. Picking a stack in the unit panel or with Tab narrows the game's own
 * selection, so the tool goes along; with one stack Tab goes from unit to unit (g_los_step, by their ids, which stay put while
 * the list may not). 0 with nothing selected. Query thread only. */
static volatile u32 g_los_selected;     /* how many */
static volatile int g_los_step;         /* UI thread: 1 the next unit, -1 the one before */
static const u8 *los_selection_unit(const u8 *selected)
{
    static u32 last_id = 0xFFFFFFFFu, last_at;
    u32 count = *(const u32 *)(selected+0x30);
    const u32 *list = (const u32 *)*(const u32 *)(selected+0x2C);
    if (!count || !mapped_ptr(list,4)) { g_los_selected = 0; return 0; }
    if (count > 256) count = 256;
    if (!mapped_ptr(list,count*4)) count = 1;
    g_los_selected = count;
    int step = count > 1 ? __sync_lock_test_and_set(&g_los_step,0) : 0;
    if (step) {
        const u8 *next = 0, *end = 0;       /* the nearest id that way; the farthest the other way, to start over */
        u32 next_id = 0, end_id = 0, next_at = 0, end_at = 0;
        for (u32 i = 0; i < count; i++) {
            const u8 *unit = (const u8 *)list[i];
            if (!mapped_ptr(unit,0x144)) continue;
            u32 id = *(const u32 *)(unit+0x20);
            if (!(los_ground_optical_strength(id) > 0)) continue;
            if (step > 0 ? id > last_id && (!next || id < next_id) : id < last_id && (!next || id > next_id)) { next = unit; next_id = id; next_at = i; }
            if (!end || (step > 0 ? id < end_id : id > end_id)) { end = unit; end_id = id; end_at = i; }
        }
        if (!next) { next = end; next_id = end_id; next_at = end_at; }
        if (next) { last_id = next_id; last_at = next_at; return next; }
    }
    if (last_at < count) {
        const u8 *unit = (const u8 *)list[last_at];
        if (mapped_ptr(unit,0x144) && *(const u32 *)(unit+0x20) == last_id) return unit;
    }
    for (u32 pass = 0; pass < 2 && count > 1; pass++) for (u32 i = 0; i < count; i++) {
        const u8 *unit = (const u8 *)list[i];
        if (!mapped_ptr(unit,0x144)) continue;
        u32 id = *(const u32 *)(unit+0x20);
        if (pass ? los_ground_optical_strength(id) > 0 : id == last_id) { last_id = id; last_at = i; return unit; }
    }
    const u8 *first = (const u8 *)list[0];
    if (!mapped_ptr(first,0x144)) return 0;
    last_id = *(const u32 *)(first+0x20); last_at = 0;
    return first;
}
