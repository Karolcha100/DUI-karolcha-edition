/* One unit, two ids. The UI (selection, the unit panel) knows a unit by the id its own copy is filed under, such as
 * 0xC000002F; in the sim the same unit is another number altogether (2026-12-27 log). Every sim module with a UI copy
 * carries the UI's id in it, and the state engine is the one every unit has. For the sim side only.
 * Requires sim_modules.h. */
#ifndef WGMOD_UNIT_IDS_H
#define WGMOD_UNIT_IDS_H

#define ID_VT_STATE_ENGINE 0x019A26B4u
#define ID_STATE_BRIDGE_VT 0x019A2764u
#define ID_STATE_DATA_VT   0x01A12268u

/* The UI's id of the unit with state engine se, or ~0. Its bridge (+0C) has the sim's copy of what the UI is told at +1C,
 * made with the id the UI's unit is filed under (0xAF86E0 makes both from one). */
static u32 id_shown_by(const u8 *se)
{
    const u8 *bridge = mapped_ptr(se,0x1C) ? *(const u8 *const *)(se+0xC) : 0;
    if (!mapped_ptr(bridge,0x24) || *(const u32 *)bridge != ID_STATE_BRIDGE_VT) return ~0u;
    const u8 *data = *(const u8 *const *)(bridge+0x1C);
    return mapped_ptr(data,0x1C) && *(const u32 *)data == ID_STATE_DATA_VT ? *(const u32 *)(data+0x14) : ~0u;
}

/* The UI's id of sim unit id, or ~0. */
static u32 id_shown(u32 id) { return id_shown_by(sim_module(0,0xC8,id,ID_VT_STATE_ENGINE)); }

/* The sim's id of the unit the UI calls shown, or ~0. was: the last answer, tried first; without it every state engine
 * is gone through. */
static u32 id_in_sim(u32 shown, u32 was)
{
    if (shown == ~0u) return ~0u;
    if (was != ~0u && id_shown(was) == shown) return was;
    module_span spans[2];
    if (!module_spans(module_collection(0,0xC8),spans)) return ~0u;
    for (u32 s = 0; s < 2; s++)
        for (u32 k = 0; k < spans[s].n && k < 65536; k++) {
            const u8 *se = module_slot(&spans[s],k);
            if (mapped_ptr(se,0x1C) && *(const u32 *)se == ID_VT_STATE_ENGINE && id_shown_by(se) == shown) return *(const u32 *)(se+8);
        }
    return ~0u;
}

/* The state engine's bridge and the UI's unit id in what it carries. */
static const wg_fingerprint g_id_guards[] = {
    {0x19A2764,0x34,0xEDE427FAu}, {0xB6CD60,0x130,0xC979EF13u}, {0x131A680,0x77,0x31659298u}, {0xAF87F0,0x69,0x9A9D0B91u},
    {0x1A12268,0x4,0xF6AFAB25u}
};
#endif
