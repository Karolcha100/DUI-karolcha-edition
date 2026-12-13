/* Selected-unit panel: copied suppression values keyed by the native damage bridge's buffers.
 * The sim hooks run after state recomputation and initial publication, including for unarmed units.
 * Native snapshots keep their ordinary 0..3 state; the stock panel needs no label hook.
 * Requires game_api.h and patch.h. Installed in the panel's patch transaction only.
 */
#ifndef WGMOD_PANEL_DAMAGE_H
#define WGMOD_PANEL_DAMAGE_H

#define PM_DAMAGE_SLOTS 4096
#define PM_DAMAGE_BARRIER() __asm__ volatile("" ::: "memory")
#define PM_MaxSuppression ((fn_float)0x00BFEA80)

typedef struct {
    const void *buf[3];
    u32 gen;
    int supp, max;
} pm_damage_data;
typedef struct { const void *volatile bridge; volatile u32 seq; pm_damage_data d; } pm_damage_slot;
static pm_damage_slot g_pm_damage[PM_DAMAGE_SLOTS];
static volatile u32 g_pm_damage_gen;

/* Sim thread only. No game pointer is dereferenced by the reader. */
static void pm_damage_capture(const u8 *mod)
{
    const u8 *b = *(const u8 *const *)(mod + 0xC);   /* lint: ok the sim thread owns mod and this component */
    if (!b) return;
    int state = *(const int *)(mod + 0x1B0);
    if (state < 0 || state > 3) return;
    float supp = *(const float *)(mod + 0x190), max = PM_MaxSuppression((void *)mod);
    /* Reject non-finite/out-of-range floats before integer conversion. */
    if (!(supp >= 0)) supp = 0;
    if (supp > 32767) supp = 32767;
    if (!(max >= 1)) max = 1;
    if (max > 8191) max = 8191;
    pm_damage_data d = {{0}, 0, (int)supp, (int)(max + 0.5f)};
    if ((float)d.supp < supp) d.supp++; /* only fully recovered units show zero */
    for (u32 i = 0; i < 3; i++) d.buf[i] = *(const void *const *)(b + 0x18 + 4 * i);

    u32 h = ((u32)b >> 4) * 2654435761u & (PM_DAMAGE_SLOTS - 1), k = ~0u, empty = ~0u;
    u32 oldest = h, gen = g_pm_damage_gen;
    int age = 0;
    for (u32 i = 0; i < 16; i++) {
        u32 j = (h + i) & (PM_DAMAGE_SLOTS - 1);
        if (g_pm_damage[j].bridge == b) { k = j; break; }
        if (!g_pm_damage[j].bridge) { if (empty == ~0u) empty = j; continue; }
        int a = (int)(gen - g_pm_damage[j].d.gen);
        if (a > age) { age = a; oldest = j; }
    }
    if (k == ~0u) k = empty != ~0u ? empty : oldest;
    pm_damage_slot *e = &g_pm_damage[k];
    u32 q = e->seq;
    if ((q & 1) || __sync_val_compare_and_swap(&e->seq, q, q + 1) != q) return;
    PM_DAMAGE_BARRIER();
    /* Buffer rotation may be in progress: preserve the last complete set for this bridge. */
    int complete = d.buf[0] && d.buf[1] && d.buf[2] && d.buf[0] != d.buf[1] &&
                   d.buf[1] != d.buf[2] && d.buf[0] != d.buf[2];
    if (!complete && e->bridge == b) memcpy(d.buf, e->d.buf, sizeof d.buf);
    d.gen = __sync_add_and_fetch(&g_pm_damage_gen, 1);
    e->bridge = b;
    e->d = d;
    PM_DAMAGE_BARRIER();
    e->seq = q + 2;
}

/* UI thread: the newest copy wins if an old buffer address was reused by another unit. */
static int pm_damage_find(const void *data, pm_damage_data *out)
{
    if (!data) return 0;
    int found = 0;
    for (u32 k = 0; k < PM_DAMAGE_SLOTS; k++) {
        const pm_damage_slot *e = &g_pm_damage[k];
        if (!e->bridge) continue;
        for (u32 tries = 0; tries < 8; tries++) {
            u32 q = e->seq;
            if (q & 1) { __asm__ volatile("pause"); continue; }
            PM_DAMAGE_BARRIER();
            pm_damage_data d = e->d;
            PM_DAMAGE_BARRIER();
            if (e->seq != q) continue;
            if ((d.buf[0] == data || d.buf[1] == data || d.buf[2] == data) &&
                (!found || (int)(d.gen - out->gen) > 0)) { *out = d; found = 1; }
            break;
        }
    }
    return found;
}

static fn_void orig_pm_damage_update;
static void THISCALL hk_pm_damage_update(void *mod)
{
    orig_pm_damage_update(mod);
    WG_GUARD(WF_PANEL) { pm_damage_capture(mod); }
}
static fn_void_ptr orig_pm_damage_publish;
static void THISCALL hk_pm_damage_publish(void *mod, void *arg)
{
    orig_pm_damage_publish(mod, arg);
    WG_GUARD(WF_PANEL) { pm_damage_capture(mod); }
}

static const wg_fingerprint g_pm_damage_guards[] = {
    {0xC95E00,0xB6,0xACD068C1u}, /* suppression update and state offsets */
    {0xCA04C0,0x37,0x928E86E3u}, /* initial publish and bridge offset */
    {0xBFEA80,0xE9,0x1208AF4Du}, /* effective max suppression */
    {0xA64240,0x13,0x4EDBDCA6u}, /* bridge buffer layout */
    {0x19B6054,0x28,0xD7FB9AA2u}, /* damage bridge vtable */
};

static int install_panel_damage(void)
{
    static const u8 b_update[5] = {0x51, 0x56, 0x57, 0x8B, 0xF1};
    static const u8 b_publish[5] = {0x56, 0xFF, 0x74, 0x24, 0x08};
    for (u32 i = 0; i < sizeof g_pm_damage_guards / sizeof g_pm_damage_guards[0]; i++)
        if (!image_matches(&g_pm_damage_guards[i])) {
            log_s("wgmod: panel suppression disabled (build/layout fingerprint mismatch)\n");
            return 0;
        }
    orig_pm_damage_update = (fn_void)hook(0xC95E00, b_update, 5, (void *)hk_pm_damage_update);
    orig_pm_damage_publish = (fn_void_ptr)hook(0xCA04C0, b_publish, 5, (void *)hk_pm_damage_publish);
    return orig_pm_damage_update && orig_pm_damage_publish;
}

#endif
