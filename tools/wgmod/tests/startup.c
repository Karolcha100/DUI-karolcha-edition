/* Exercise the actual installers/cache code with read-only game-address pages
 * and failing Windows APIs. No game callbacks are executed. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include "../src/wgmod.c"

static u32 mock_base = WG_IMAGE_BASE;
static u32 protections[WG_IMAGE_SIZE/4096];
static u32 protect_calls, fail_protect, flush_calls, fail_flush, alloc_calls;
static int fail_alloc;
static u32 unreadable_page;

HANDLE WINAPI GetModuleHandleA(const char *name) { (void)name; return (HANDLE)mock_base; }
void WINAPI OutputDebugStringA(const char *s) { (void)s; }
BOOL WINAPI WriteFile(HANDLE h, const void *p, u32 n, u32 *w, void *o)
{ (void)h; (void)p; (void)o; *w = n; return 1; }
HANDLE WINAPI GetCurrentProcess(void) { return (HANDLE)-1; }
void *WINAPI VirtualAlloc(void *p, u32 n, u32 kind, u32 protection)
{
    (void)p; (void)kind; (void)protection;
    alloc_calls++;
    if (fail_alloc) { fail_alloc = 0; return 0; }
    void *mem = mmap(0,n,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    return mem == MAP_FAILED ? 0 : mem;
}
u32 WINAPI VirtualQuery(const void *p, wg_memory_info *m, u32 size)
{
    u32 at = (u32)p, page = at&~4095u;
    if (size != sizeof *m || page < WG_IMAGE_BASE || page >= WG_IMAGE_BASE+WG_IMAGE_SIZE) return 0;
    memset(m,0,sizeof *m);
    m->base = page; m->size = 4096; m->allocation_base = WG_IMAGE_BASE;
    m->state = 0x1000; m->protect = protections[(page-WG_IMAGE_BASE)/4096];
    return sizeof *m;
}
BOOL WINAPI VirtualProtect(void *p, u32 n, u32 protection, u32 *old)
{
    u32 at = (u32)p;
    assert(!(at&4095) && n == 4096);
    if (++protect_calls == fail_protect) return 0;
    *old = protections[(at-WG_IMAGE_BASE)/4096];
    int prot = PROT_READ|PROT_EXEC;
    if (protection == 0x40) prot |= PROT_WRITE;
    assert(!mprotect(p,n,prot));
    protections[(at-WG_IMAGE_BASE)/4096] = protection;
    return 1;
}
BOOL WINAPI FlushInstructionCache(HANDLE h, const void *p, u32 n)
{ (void)h; (void)p; (void)n; return ++flush_calls != fail_flush; }
static short WINAPI fake_key(int key) { (void)key; return 0; }
void *WINAPI GetProcAddress(HANDLE h, const char *name) { (void)h; (void)name; return fake_key; }
HANDLE WINAPI LoadLibraryA(const char *name) { (void)name; return (HANDLE)1; }
u32 WINAPI GetTickCount(void) { return 1000; }
BOOL WINAPI QueryPerformanceCounter(long long *t) { *t = 1000000; return 1; }
BOOL WINAPI QueryPerformanceFrequency(long long *t) { *t = 1000000; return 1; }
BOOL WINAPI IsBadReadPtr(const void *p, u32 n) { (void)n; return (u32)p < 0x10000; }

static const u32 sites[] = {0x11DE900,0xC95E00,0xCA04C0};
static const u8 prefixes[3][5] = {{0x55,0x8B,0xEC,0x6A,0xFF}, {0x51,0x56,0x57,0x8B,0xF1}, {0x56,0xFF,0x74,0x24,0x08}};

static void fixture(void)
{
    assert(!mprotect((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_WRITE));
    memset((void *)WG_IMAGE_BASE,0,0x200);
    *(unsigned short *)WG_IMAGE_BASE = 0x5A4D;
    *(u32 *)(WG_IMAGE_BASE+0x3C) = 0x80;
    u8 *nt = (u8 *)(WG_IMAGE_BASE+0x80);
    *(u32 *)nt = 0x4550; *(unsigned short *)(nt+4) = 0x14C;
    *(unsigned short *)(nt+20) = 0xE0; *(unsigned short *)(nt+24) = 0x10B;
    *(u32 *)(nt+24+28) = WG_IMAGE_BASE; *(u32 *)(nt+24+56) = WG_IMAGE_SIZE;
    for (u32 i = 0; i < 3; i++) memcpy((void *)sites[i],prefixes[i],5);
    assert(!mprotect((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_EXEC));
    for (u32 i = 0; i < WG_IMAGE_SIZE/4096; i++) protections[i] = 0x20;
    protect_calls = fail_protect = flush_calls = fail_flush = alloc_calls = 0;
    fail_alloc = 0; mock_base = WG_IMAGE_BASE; unreadable_page = 0;
    g_tramp_used = 0;
    orig_set_morale = 0; orig_update_morale = 0; orig_publish_all = 0;
    assert(validate_game_image());
}

static void unchanged(void)
{
    for (u32 i = 0; i < 3; i++) assert(!memcmp((void *)sites[i],prefixes[i],5));
    assert(g_tramp_used == 0);
    for (u32 i = 0; i < WG_IMAGE_SIZE/4096; i++) assert(protections[i] == 0x20);
}

static void image_checks(void)
{
    fixture(); mock_base += 0x10000;
    assert(!validate_game_image() && !g_game_image_end);
    fixture();
    unreadable_page = WG_IMAGE_BASE+0x1000;
    protections[1] = 1;
    assert(!mprotect((void *)unreadable_page,4096,PROT_NONE));
    assert(!validate_game_image() && !g_game_image_end);
    assert(!bytes_match(unreadable_page,prefixes[0],5));
    fixture();
    assert(!bytes_match(0x50000000,prefixes[0],5));
    assert(!game_image_range(0xFFFFFFFC,8));
    assert(!mprotect((void *)WG_IMAGE_BASE,4096,PROT_READ|PROT_WRITE));
    *(u32 *)(WG_IMAGE_BASE+0x3C) = ~0u;
    assert(!validate_game_image());
    fixture();
    assert(!mprotect((void *)WG_IMAGE_BASE,4096,PROT_READ|PROT_WRITE));
    *(u32 *)(WG_IMAGE_BASE+0x80+24+56) = WG_IMAGE_SIZE-4096;
    assert(!validate_game_image());
}

static void patch_checks(void)
{
    fixture();
    /* A transient first allocation failure must never enable the publishers. */
    g_tramp_mem = 0; fail_alloc = 1;
    patch_begin("test"); install_morale();
    assert(!patch_commit() && alloc_calls == 1); unchanged();
    for (u32 failure = 1; failure <= 3; failure++) {
        fixture(); fail_protect = failure;
        patch_begin("test"); install_morale(); assert(!patch_commit()); unchanged();
    }
    /* Both the trampoline flush and the post-write flush can fail safely. */
    for (u32 failure = 1; failure <= 2; failure++) {
        fixture(); fail_flush = failure;
        patch_begin("test"); install_morale(); assert(!patch_commit()); unchanged();
    }
    fixture();
    patch_begin("test"); install_morale();
    for (u32 i = 0; i < 3; i++) assert(!memcmp((void *)sites[i],prefixes[i],5));
    assert(patch_commit());
    assert(orig_set_morale && orig_update_morale && orig_publish_all);
    for (u32 i = 0; i < 3; i++) assert(*(u8 *)sites[i] == 0xE9);
    assert(protect_calls == 6 && g_tramp_used == 96);

    fixture(); fail_protect = 4; /* restoration fails after all writes */
    patch_begin("restore failure"); install_morale(); assert(patch_commit());
    /* Installed detours must retain their original-function trampolines. */
    assert(g_tramp_used == 96 && orig_set_morale && *(u8 *)sites[0] == 0xE9);

    fixture();
    /* Shared vtable pages and a patch crossing a page boundary restore each
     * page's original protection exactly once. */
    patch_begin("test"); patch_u32(0x700FFC,123); patch_u32(0x700FFE,456); patch_u32(0x701008,789);
    assert(patch_commit() && protect_calls == 4);
    assert(protections[(0x700000-WG_IMAGE_BASE)/4096] == 0x20);
    assert(protections[(0x701000-WG_IMAGE_BASE)/4096] == 0x20);
    fixture(); fail_protect = 2;
    patch_begin("test"); patch_u32(sites[0],123); patch_u32(sites[1],456);
    assert(!patch_commit()); unchanged();
    fixture(); patch_begin("test");
    for (u32 i = 0; i <= PATCH_MAX; i++) patch_u32(0x700000+i*4,i);
    assert(!patch_commit()); unchanged();
    fixture(); g_tramp_used = 4096;
    patch_begin("test"); install_morale(); assert(!patch_commit());
    g_tramp_used = 0; unchanged();
}

static void label_checks(void)
{
    void *a=(void *)0x10000000, *b=(void *)0x10010000, *c=(void *)0x10020000;
    void *la=(void *)0x30000000, *lb=(void *)0x30010000, *lc=(void *)0x30020000;
    memset(g_xmap,0,sizeof g_xmap);
    xmap_put(a,la); xmap_put(b,lb); xmap_drop(a,la);
    for (u32 i = 0; i < 100; i++) xmap_put(b,lb);
    xmap_drop(b,lb); xmap_put(c,lc);
    assert(!xmap_get(b) && xmap_get(c) == lc);
    /* An older destructor must not clear a new label at the same key. */
    xmap_put(b,lc); xmap_drop(b,lb); assert(xmap_get(b) == lc);
    memset(g_lr_emap,0,sizeof g_lr_emap);
    lr_emap_put(a,la); lr_emap_put(b,lb); lr_emap_forget(la);
    lr_emap_put(b,lc); lr_emap_forget(lc); lr_emap_put(c,la);
    assert(!lr_emap_get(b));
}

static void executable_checks(void)
{
    /* Install the real feature groups against the shipped PE, without executing
     * its code. This catches interactions between fingerprints and staging. */
    FILE *file = fopen("../../Wargame Red Dragon/WarGame3.exe","rb");
    assert(file);
    assert(!fseek(file,0,SEEK_END));
    long length = ftell(file); assert(length > 0);
    rewind(file);
    u8 *raw = malloc((u32)length); assert(raw);
    assert(fread(raw,1,(u32)length,file) == (u32)length); fclose(file);
    fixture();
    assert(!mprotect((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_WRITE));
    memset((void *)WG_IMAGE_BASE,0,WG_IMAGE_SIZE);
    u32 pe = *(u32 *)(raw+0x3C), opt = pe+24;
    assert(*(u32 *)(raw+opt+56) == WG_IMAGE_SIZE);
    memcpy((void *)WG_IMAGE_BASE,raw,*(u32 *)(raw+opt+60));
    u32 section = opt+*(unsigned short *)(raw+pe+20);
    for (u32 i = 0; i < *(unsigned short *)(raw+pe+6); i++, section += 40) {
        u32 va = *(u32 *)(raw+section+12), n = *(u32 *)(raw+section+16), off = *(u32 *)(raw+section+20);
        assert(off+n <= (u32)length && va+n <= WG_IMAGE_SIZE);
        memcpy((void *)(WG_IMAGE_BASE+va),raw+off,n);
    }
    free(raw);
    assert(!mprotect((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_EXEC));
    assert(validate_game_image());
    orig_wpn_publish = 0;
    g_countdown = g_weapon_icons = g_panel_redraw = g_rail_redraw = g_events_enabled = 1;
    g_los_overlay = g_label_redesign = 1;
    install_game_features();
    assert(orig_set_morale && orig_update_morale && orig_publish_all);
    assert(g_panel_dtor_ok && orig_icon_dtor && orig_set_refit_bar && orig_icon_draw);
    assert(g_los_overlay && orig_cursor_feedback && orig_los_proxy_update && orig_los_proxy_destroy);
    assert(orig_wpn_publish && orig_panel_draw && g_wb_actions_enabled);
    assert(g_events_active && g_rail_redraw && g_label_redesign && orig_dmg_label && orig_crit_build);
    assert(*(u8 *)0x11DE900 == 0xE9 && *(u8 *)0xC95E00 == 0xE9 && *(u8 *)0xCA04C0 == 0xE9);
    assert(*(u32 *)(PANEL_VTABLE) == (u32)hk_panel_dtor);
    assert(*(u32 *)(LP_LABEL_VT) == (u32)lr_label_dtor);
    assert(*(u32 *)(RH_MAIN_VT+8) == (u32)rh_draw_main);
    assert(*(u8 *)0xC95040 == 0xE9 && *(u8 *)0x120BA40 == 0xE9);
    for (u32 i = 0; i < WG_IMAGE_SIZE/4096; i++) assert(protections[i] == 0x20);
}

int main(void)
{
    assert(sizeof(void *) == 4);
    assert(mmap((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_WRITE,
                MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0) == (void *)WG_IMAGE_BASE);
    image_checks(); patch_checks(); label_checks(); executable_checks();
    puts("startup: image rejection, protected-page failures, atomic hooks, rollback and label lifetime checks pass");
    return 0;
}
