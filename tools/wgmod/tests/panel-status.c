/* Exercise the native 32-bit module spans, identity checks and status offsets without running the game. */
#define main panel_render_main
#include "panel.c"
#undef main
#include <sys/mman.h>

/* Permit the host's non-PIE callback address in the otherwise identical image-address check. */
#undef IMAGE_HI
#define IMAGE_HI 0x10000000u
#include "../src/panel_status.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL panel status line %d: %s\n", __LINE__, #x); fails++; } } while (0)
static const u8 *current[4], *pending[4];
static u32 current_n = 4, pending_n = 4;
static void spans(void *collection, pm_sim_span *a, pm_sim_span *b)
{
    (void)collection;
    a->p = current; a->n = current_n;
    b->p = pending; b->n = pending_n;
}

int main(void)
{
    CHECK(sizeof(void *) == 4);
    void *image = mmap((void *)0x01900000, 0x00800000, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (image == MAP_FAILED) { perror("map status tables"); return 1; }
    static u8 keys[0x220], unit[0x30], module[0x200];
    static u32 collection_vt[18], motion_vt[28];
    static const u32 *collection = collection_vt;
    *(u8 **)0x0201E6A0 = keys;
    *(u32 *)(keys + 0x38) = 1; *(u32 *)(keys + 0xA8) = 1;
    ((void **)0x02026F10)[1] = &collection;
    collection_vt[0x40/4] = (u32)spans;
    *(u32 *)(unit + 0x20) = *(u32 *)(module + 8) = 0x10002;
    current[2] = module;
    CHECK(pm_sim_module(unit, 0x38) == module);
    current[2] = 0; pending[2] = module;
    CHECK(pm_sim_module(unit, 0x38) == module);
    pending_n = 2;
    CHECK(!pm_sim_module(unit, 0x38));
    pending_n = 4;
    *(u32 *)(module + 8) = 0x20002;   /* recycled slot, different generation */
    CHECK(!pm_sim_module(unit, 0x38));
    CHECK(pm_unit_block(unit) == -1);
    *(u32 *)(module + 8) = 0x10002;

    *(u32 *)module = 0x019B5B08;
    CHECK(pm_unit_block(unit) == PM_BLOCK_NONE);
    module[0x1C7] = 1;
    CHECK(pm_unit_block(unit) == PM_BLOCK_STUNNED);
    module[0x1D1] = 1;
    CHECK(pm_unit_block(unit) == PM_BLOCK_STUNNED);
    module[0x1C7] = 0;
    CHECK(pm_unit_block(unit) == PM_BLOCK_DISABLED);
    module[0x1D1] = 0; module[0x1C6] = 1;
    CHECK(pm_unit_block(unit) == PM_BLOCK_DISABLED);

    *(u32 **)module = motion_vt;
    motion_vt[0x6C/4] = 0x00B17250;
    *(u32 *)(module + 0x170) = 7;
    CHECK(pm_moving(unit) == 1);
    *(u32 *)(module + 0x170) = 0;
    CHECK(pm_moving(unit) == 0);
    motion_vt[0x6C/4] = 0x00CE1E60;
    const u32 still[] = {2, 3, 10, 17};
    for (u32 i = 0; i < sizeof still / sizeof still[0]; i++) {
        *(u32 *)(module + 0x160) = still[i];
        CHECK(pm_moving(unit) == 0);
    }
    *(u32 *)(module + 0x160) = 4;
    CHECK(pm_moving(unit) == 1);
    motion_vt[0x6C/4] = 0;
    CHECK(pm_moving(unit) == -1);
    *(u32 *)(keys + 0xA8) = 256;
    CHECK(pm_moving(unit) == -1);
    munmap(image, 0x00800000);
    if (!fails) puts("panel status: current/pending modules, recycled IDs, stun/disable priority and movement predicates pass");
    return fails != 0;
}
