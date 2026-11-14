/* Read-only sim module access for the selected weapon status labels. */
typedef struct { const u8 *const *p; u32 n; } pm_sim_span;
typedef void (THISCALL *fn_sim_spans)(void *, pm_sim_span *, pm_sim_span *);

/* The native module accessor's two bounded spans (0xA73DE0 movement; 0xD89206 damage).
 * Its virtual +0x40 exposes current and pending arrays; it does not update the simulation. */
static const u8 *pm_sim_module(const u8 *unit, u32 key_offset)
{
    if (!readable(unit, 0x24)) return 0;
    const u8 *keys = *(const u8 *const *)0x0201E6A0;
    if (!readable(keys, key_offset + 4)) return 0;
    u32 key = *(const u32 *)(keys + key_offset);
    if (key >= 256) return 0;
    u8 *collection = ((u8 *const *)0x02026F10)[key];
    if (!readable(collection, 4)) return 0;
    const u32 *vt = *(const u32 *const *)collection;
    if (!readable(vt, 0x44) || vt[0x40 / 4] < IMAGE_LO || vt[0x40 / 4] >= IMAGE_HI) return 0;
    pm_sim_span spans[2] = {{0, 0}, {0, 0}};
    ((fn_sim_spans)vt[0x40 / 4])(collection, &spans[0], &spans[1]);
    u32 id = *(const u32 *)(unit + 0x20), index = id & 0xFFFF;
    for (u32 i = 0; i < 2; i++) {
        if (spans[i].n > 65536 || index >= spans[i].n || !readable(spans[i].p, (index + 1) * 4)) continue;
        const u8 *m = spans[i].p[index];
        if (readable(m, 0xC) && *(const u32 *)(m + 8) == id) return m;
    }
    return 0;
}

/* Same movement restriction predicate as the weapon manager, copied from its read-only getters.
 * -1 means unavailable; a missing/unknown module must not invent a MOVING label. */
static int pm_moving(const u8 *unit)
{
    const u8 *m = pm_sim_module(unit, 0xA8);
    if (!readable(m, 4)) return -1;
    const u32 *vt = *(const u32 *const *)m;
    if (!readable(vt, 0x70)) return -1;
    u32 get = vt[0x6C / 4];
    if (get == 0x005124C0) return 0;
    if (get == 0x00B17240 && readable(m, 0x125)) return (m[0x124] & 4) != 0;
    if (get == 0x00B17250 && readable(m, 0x174)) return *(const u32 *)(m + 0x170) == 7;
    if ((get == 0x00CE1E60 || get == 0x00CE1E40) && readable(m, 0x168)) {
        u32 st = *(const u32 *)(m + (get == 0x00CE1E60 ? 0x160 : 0x164));
        return get == 0x00CE1E60 ? st != 2 && st != 3 && st != 10 && st != 17 : st != 11 && st != 9;
    }
    return -1;
}

static int pm_unit_block(const u8 *unit)
{
    const u8 *m = pm_sim_module(unit, 0x38);
    if (!readable(m, 0x1D2) || *(const u32 *)m != 0x019B5B08) return -1;
    /* 0xC9FD4D compares stun damage to StunDamagesToGetStunned (+0x44), then 0xC9EFF0 sets +0x1C7. */
    if (m[0x1C7]) return PM_BLOCK_STUNNED;
    if (m[0x1C6] || m[0x1D1]) return PM_BLOCK_DISABLED;
    return PM_BLOCK_NONE;
}
