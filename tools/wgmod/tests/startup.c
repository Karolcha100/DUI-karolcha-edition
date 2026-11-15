/* Exercise the actual installers/cache code with read-only game-address pages
 * and failing Windows APIs. Destructor routing executes native wrappers/thunks
 * with mocked cleanup/free functions; other game callbacks are not executed. */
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

static const u8 *executable_image(void)
{
    static u8 *image;
    if (image) return image;
    FILE *file = fopen("../../Wargame Red Dragon/WarGame3.exe","rb");
    assert(file);
    assert(!fseek(file,0,SEEK_END));
    long length = ftell(file); assert(length > 0);
    rewind(file);
    u8 *raw = malloc((u32)length); assert(raw);
    assert(fread(raw,1,(u32)length,file) == (u32)length); fclose(file);
    image = calloc(1,WG_IMAGE_SIZE); assert(image);
    u32 pe = *(u32 *)(raw+0x3C), opt = pe+24;
    assert(*(u32 *)(raw+opt+56) == WG_IMAGE_SIZE);
    memcpy(image,raw,*(u32 *)(raw+opt+60));
    u32 section = opt+*(unsigned short *)(raw+pe+20);
    for (u32 i = 0; i < *(unsigned short *)(raw+pe+6); i++, section += 40) {
        u32 va = *(u32 *)(raw+section+12), n = *(u32 *)(raw+section+16), off = *(u32 *)(raw+section+20);
        assert(off+n <= (u32)length && va+n <= WG_IMAGE_SIZE);
        memcpy(image+va,raw+off,n);
    }
    free(raw);
    return image;
}

static void fixture(void)
{
    assert(!mprotect((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_WRITE));
    memcpy((void *)WG_IMAGE_BASE,executable_image(),WG_IMAGE_SIZE);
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
    u32 pe = *(u32 *)(WG_IMAGE_BASE+0x3C);
    *(u32 *)(WG_IMAGE_BASE+pe+24+56) = WG_IMAGE_SIZE-4096;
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

    /* Low-fuel blinking is independent of resupply. The cached widget count may be stale. */
    union { u32 align; u8 bytes[0x140]; } feedback = {0};
    *(u32 *)(feedback.bytes + 0xF0) = 1;
    feedback.bytes[0xB4] = 1;
    for (int refilling = 0; refilling < 2; refilling++) {
        int have[8] = {0}, refill[8] = {0};
        feedback.bytes[0xB5] = refilling;
        lr_feedback_state(feedback.bytes, have, refill);
        assert(have[0] && refill[0] == refilling);
        for (u32 i = 1; i < 8; i++) assert(!have[i]);
    }
    *(u32 *)(feedback.bytes + 0xF0) = 0;
    *(u32 *)(feedback.bytes + 0x114) = 1;
    int have[8] = {0}, refill[8] = {0};
    lr_feedback_state(feedback.bytes, have, refill);
    assert(!have[0]);  /* removal takes effect even while vanilla's widget still exists */

    /* Every resource tile draws black glyphs on white (low) or yellow (resupplying). */
    int batch = g_panel_batch;
    g_panel_batch = 1;
    for (u32 index = 0; index < 7; index++) {
        if (index == 2) continue;
        for (int refilling = 0; refilling < 2; refilling++) {
            pdraw d = {0};
            g_pb_n = 0;
            lr_tile(&d, 0, 0, 17, index, refilling);
            assert(g_pb_n > 2 && g_pb[0].argb == 0xFF000000);
            assert(g_pb[1].argb == (refilling ? 0xFFCDD700 : 0xFFD6D6D6));
            for (u32 i = 2; i < g_pb_n; i++) assert(g_pb[i].argb == 0xFF000000);
        }
    }
    g_pb_n = 0;
    g_panel_batch = batch;

    /* Reject incompatible native layouts at both corrected field boundaries. */
    const u32 fields[] = {0x11B5B8E, 0x11B5CD4};
    for (u32 i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        fixture();
        assert(lr_checks());
        u32 page = fields[i] & ~4095u;
        assert(!mprotect((void *)page, 4096, PROT_READ|PROT_WRITE));
        *(u8 *)fields[i] ^= 1;
        assert(!mprotect((void *)page, 4096, PROT_READ|PROT_EXEC));
        assert(!lr_checks());
    }
    fixture();
}

static void morale_checks(void)
{
    /* Change each dependency independently, including bytes past the original
     * five-byte hook prefixes. No writer or UI hook may be staged on mismatch. */
    for (u32 i = 0; i < sizeof g_morale_guards/sizeof g_morale_guards[0]; i++) {
        fixture();
        u32 at = g_morale_guards[i].at+g_morale_guards[i].n/2;
        assert(!mprotect((void *)(at&~4095u),4096,PROT_READ|PROT_WRITE));
        *(u8 *)at ^= 1;
        assert(!mprotect((void *)(at&~4095u),4096,PROT_READ|PROT_EXEC));
        patch_begin("morale mismatch"); install_morale();
        assert(!g_patch_count && !g_tramp_used && !alloc_calls && !protect_calls);
        assert(!orig_set_morale && !orig_update_morale && !orig_publish_all);
        assert(patch_commit()); unchanged();
    }
    fixture();
    u32 at = 0xBFEA80&~4095u;
    protections[(at-WG_IMAGE_BASE)/4096] = 1;
    assert(!mprotect((void *)at,4096,PROT_NONE));
    patch_begin("morale unreadable helper"); install_morale();
    assert(!g_patch_count && !g_tramp_used && !alloc_calls && !protect_calls);
    assert(patch_commit());
    fixture();
    assert(!image_matches(&(wg_fingerprint){0xFFFFFFFC,8,0}));
}

static void feature_dependency_checks(void)
{
    /* LOS, rail and events share the range-checked fingerprint API. A changed
     * or unreadable dependency must reject installation before any patch or
     * allocation; unreadable pages must never reach the hash byte loop. */
    static const u32 helpers[] = {0xB3B860,0x10C5290,0xBFEDE0};
    for (u32 feature = 0; feature < 3; feature++) for (int unreadable = 0; unreadable < 2; unreadable++) {
        fixture();
        g_los_overlay = g_rail_redraw = g_events_enabled = 1;
        g_events_active = 0;
        u32 at = helpers[feature], page = at&~4095u;
        if (unreadable) {
            protections[(page-WG_IMAGE_BASE)/4096] = 1;
            assert(!mprotect((void *)page,4096,PROT_NONE));
        } else {
            assert(!mprotect((void *)page,4096,PROT_READ|PROT_WRITE));
            *(u8 *)at ^= 1;
            assert(!mprotect((void *)page,4096,PROT_READ|PROT_EXEC));
        }
        patch_begin("feature dependency rejection");
        if (feature == 0) install_los();
        else if (feature == 1) install_rail();
        else assert(!install_events());
        assert(!g_patch_count && !g_tramp_used && !alloc_calls && !protect_calls);
        assert(!g_events_active && patch_commit());
    }
    fixture();
}

static void minimap_checks(void)
{
    fixture(); g_minimap_compass = 0;
    patch_begin("minimap disabled"); install_minimap();
    assert(!g_patch_count && patch_commit());
    assert(*(u32 *)(MM_VT+8) == 0x120DF10);
    g_minimap_compass = 1;
    const u32 dependencies[] = {0x120DF10,0x1210100,0x531870,0x10D7860};
    for (u32 i = 0; i < sizeof dependencies/sizeof dependencies[0]; i++) for (int unreadable = 0; unreadable < 2; unreadable++) {
        fixture();
        u32 at = dependencies[i], page = at&~4095u;
        if (unreadable) {
            protections[(page-WG_IMAGE_BASE)/4096] = 1;
            assert(!mprotect((void *)page,4096,PROT_NONE));
        } else {
            assert(!mprotect((void *)page,4096,PROT_READ|PROT_WRITE));
            *(u8 *)at ^= 1;
            assert(!mprotect((void *)page,4096,PROT_READ|PROT_EXEC));
        }
        patch_begin("minimap dependency rejection"); install_minimap();
        assert(!g_patch_count && !g_tramp_used && !alloc_calls && !protect_calls);
        assert(patch_commit() && *(u32 *)(MM_VT+8) == 0x120DF10);
    }
    for (int failure = 0; failure < 3; failure++) {
        fixture();
        if (failure == 1) fail_protect = 1;
        if (failure == 2) fail_flush = 1;
        /* This feature uses shared rendering without requiring the redesigned panel or rail. */
        g_panel_redraw = g_rail_redraw = 0;
        patch_begin("standalone minimap"); install_minimap();
        assert(g_patch_count == 1 && *(u32 *)(MM_VT+8) == 0x120DF10);
        assert(patch_commit() == !failure);
        assert(*(u32 *)(MM_VT+8) == (failure ? 0x120DF10 : (u32)mm_draw_minimap));
        for (u32 i = 0; i < WG_IMAGE_SIZE/4096; i++) assert(protections[i] == 0x20);
    }
    fixture();
}

static u8 *panel_destroy_target;
static u32 panel_destroy_calls, panel_free_calls;
static void THISCALL panel_destroy_mock(void *panel)
{
    assert(panel == panel_destroy_target);
    /* Clear BEFORE native cleanup: neither its children nor its allocation
     * need remain readable after this point. */
    assert(!g_panel && !g_wb_panel && !g_wb_ncontrol && !g_wb_nspot);
    assert(!g_wb_pressed.button && !g_pl_click.name);
    panel_destroy_calls++;
}
static void __attribute__((cdecl)) panel_free_mock(void *panel, u32 size)
{
    assert(panel == panel_destroy_target && size == 0x1A8 && panel_destroy_calls);
    assert(!g_panel && !g_wb_panel);
    panel_free_calls++;
}
static void panel_destroy_checks(void)
{
    fixture();
    g_panel_redraw = g_weapon_icons = 1;
    patch_begin("panel destructor"); install_panel_dtor();
    assert(patch_commit() && g_panel_dtor_ok && orig_panel_destroy);
    /* Keep the real deleting wrappers and this-adjusting thunks. Only native
     * cleanup and free are mocked, so routing, return value and flags are real. */
    orig_panel_destroy = panel_destroy_mock;
    u8 jump[5] = {0xE9};
    *(u32 *)(jump+1) = (u32)panel_free_mock-0x1805FC0-5;
    patch_begin("mock panel free"); patch_bytes(0x1805FC0,jump,sizeof jump);
    assert(patch_commit());
    static u8 panel[0x1A8];
    panel_destroy_target = panel;
    *(u32 *)panel = PANEL_VTABLE;
    *(u32 *)(panel+0x68) = 0x1A01250;
    *(u32 *)(panel+0xB8) = 0x1A01264;
    static const u32 offsets[] = {0,0x68,0xB8};
    for (u32 i = 0; i < 3; i++) for (int flags = 0; flags < 2; flags++) {
        g_panel = g_wb_panel = panel;
        g_wb_ncontrol = g_wb_nspot = 1;
        g_wb_pressed.button = panel; g_pl_click.name = 1;
        u32 before = panel_destroy_calls, freed = panel_free_calls;
        void *subobject = panel+offsets[i];
        assert(((fn_dtor)(*(u32 **)subobject)[0])(subobject,flags) == panel);
        assert(panel_destroy_calls == before+1 && panel_free_calls == freed+(u32)flags);
    }
    /* Direct calls to the shared non-deleting body must clear bindings too. */
    g_panel = g_wb_panel = panel;
    ((fn_void)0x11D60A0)(panel);
    assert(panel_destroy_calls == 7 && panel_free_calls == 3);

    fixture(); fail_alloc = 1; g_tramp_mem = 0;
    patch_begin("panel destructor allocation failure"); install_panel_dtor();
    assert(!patch_commit() && !g_panel_dtor_ok);
    assert(!memcmp((void *)0x11D60A0,executable_image()+0x11D60A0-WG_IMAGE_BASE,10));
    assert(*(u32 *)PANEL_VTABLE == 0x11D6C50);
    fixture();
}

static void root_input_dependency_checks(void)
{
    /* The redrawn panel's weapon/supply cells are clicked through the rail's root input hook. With the panel in
     * but that hook rejected (a rail-only helper changed), the cells must go back to the game's own buttons
     * rather than stay bound and dead. */
    fixture();
    orig_wpn_publish = 0; orig_panel_draw = 0;
    g_wb_actions_enabled = g_rh_input_ok = g_panel_dtor_ok = 0;
    g_countdown = g_los_overlay = g_label_redesign = 0;
    g_weapon_icons = g_panel_redraw = g_rail_redraw = g_events_enabled = 1;
    assert(!mprotect((void *)(0x11DE2A0&~4095u),4096,PROT_READ|PROT_WRITE));
    *(u8 *)0x11DE2A0 ^= 1;      /* the flare SetState the rail calls; nothing in the panel depends on it */
    assert(!mprotect((void *)(0x11DE2A0&~4095u),4096,PROT_READ|PROT_EXEC));
    install_game_features();
    assert(orig_panel_draw && g_panel_dtor_ok && *(u32 *)(PANEL_VTABLE+12) == (u32)hk_panel_input);
    assert(*(u32 *)(RH_MAIN_VT+12) == 0x10D4F00 && !g_rh_input_ok && !g_wb_actions_enabled);
    fixture();
}

static void executable_checks(void)
{
    /* Install the real feature groups against the shipped PE, without executing
     * its code. This catches interactions between fingerprints and staging. */
    fixture();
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
    assert(orig_panel_destroy && *(u8 *)0x11D60A0 == 0xE9);
    assert(*(u32 *)(PANEL_VTABLE) == 0x11D6C50);
    assert(*(u32 *)(LP_LABEL_VT) == (u32)lr_label_dtor);
    assert(*(u32 *)(RH_MAIN_VT+8) == (u32)rh_draw_main);
    assert(*(u32 *)(MM_VT+8) == (u32)mm_draw_minimap);
    for (u32 i = 0; i < 3; i++)
        assert(g_income_calls[i]+5+*(u32 *)(g_income_calls[i]+1) == (u32)income_format);
    assert(*(u8 *)0xC95040 == 0xE9 && *(u8 *)0x120BA40 == 0xE9);
    for (u32 i = 0; i < WG_IMAGE_SIZE/4096; i++) assert(protections[i] == 0x20);
}

static void income_unchanged(void)
{
    for (u32 i = 0; i < 3; i++)
        assert(!memcmp((void *)g_income_calls[i], executable_image()+g_income_calls[i]-WG_IMAGE_BASE, 5));
}

static u32 income_allocations, income_frees, income_string_frees, income_fallbacks;
static int income_oom;
static void *__attribute__((cdecl)) income_alloc_mock(u32 n)
{
    assert(n == 0x44);
    income_allocations++;
    return income_oom ? 0 : malloc(n);
}
static void *THISCALL income_string_mock(void *out, void *string)
{
    /* Model the interned string's ownership, retaining the input independently
     * of income_format's stack. The native copy/text/destructor code stays real. */
    char *copy = malloc(4+slen(string)+1); assert(copy);
    *(u32 *)copy = 1;
    memcpy(copy+4, string, slen(string)+1);
    *(void **)out = copy;
    return out;
}
static void THISCALL income_string_release_mock(void *value)
{
    u32 *string = *(u32 **)value;
    if (string && !--*string) { free(string); income_string_frees++; }
}
static void __attribute__((cdecl)) income_free_mock(void *obj, u32 n)
{ assert(n == 0x44); free(obj); income_frees++; }
static void *__attribute__((cdecl)) income_fallback_mock(void *out, void *format, const int *value)
{
    assert(format && *value == 79);
    income_fallbacks++;
    *(u32 *)out = 0x1234;
    return out;
}
static void income_mock_at(u32 at, void *fn)
{
    u8 jump[5] = {0xE9};
    *(u32 *)(jump+1) = (u32)fn-at-5;
    patch_bytes(at, jump, sizeof jump);
}

static void income_checks(void)
{
    fixture(); g_income_decimals = 0;
    patch_begin("income off"); install_income();
    assert(!g_patch_count && patch_commit()); income_unchanged();
    g_income_decimals = 1;
    for (u32 i = 0; i < sizeof g_income_guards/sizeof g_income_guards[0]; i++) {
        fixture();
        u32 at = g_income_guards[i].at, page = at&~4095u;
        assert(!mprotect((void *)page,4096,PROT_READ|PROT_WRITE));
        *(u8 *)at ^= 1;
        assert(!mprotect((void *)page,4096,PROT_READ|PROT_EXEC));
        patch_begin("income dependency"); install_income();
        assert(!g_patch_count && patch_commit());
        income_unchanged();
    }
    fixture(); fail_protect = 1; /* all three calls share one page */
    patch_begin("income protection failure"); install_income();
    assert(!patch_commit()); income_unchanged();
    fixture(); fail_flush = 1;
    patch_begin("income flush failure"); install_income();
    assert(!patch_commit()); income_unchanged();

    fixture();
    patch_begin("income"); install_income(); assert(g_patch_count == 3 && patch_commit());
    patch_begin("income engine mocks");
    income_mock_at(0x528A20, income_alloc_mock);
    income_mock_at(0x4E6B00, income_string_mock);
    income_mock_at(0x4F9270, income_string_release_mock);
    income_mock_at(0x4F92A0, income_string_release_mock);
    income_mock_at(0x1805FC0, income_free_mock);
    income_mock_at(0x1184CB0, income_fallback_mock);
    assert(patch_commit());
    static const int values[] = {0,7,79,10000,-7,2147483647,(-2147483647-1)};
    static const char *expected[] = {"0.0","7.0","79.0","10000.0","-7.0","2147483647.0","-2147483648.0"};
    for (u32 site = 0; site < 3; site++) for (u32 i = 0; i < sizeof values/sizeof values[0]; i++) {
        income_fn_format fn = (income_fn_format)(g_income_calls[site]+5+*(u32 *)(g_income_calls[site]+1));
        assert(fn == income_format);
        u32 format_string_refs = 1;
        u32 format[4] = {2,0,(u32)&format_string_refs,0}, out[4], held[4];
        int value = values[i];
        assert(fn(out, format, &value) == out);
        u32 *obj = (u32 *)out[3];
        assert(out[0] == 4 && obj[0] == INCOME_VT_TEXT_STRING && obj[1] == 1);
        assert(obj[2] == INCOME_VT_ARG_TEXT && obj[7] == INCOME_VT_ARG_STRING);
        assert(!memcmp(&obj[3],format,sizeof format) && format_string_refs == 2);
        for (int j = 9; j < 17; j++) assert(obj[j] == VT_ARG_NONE);
        assert(!__builtin_strcmp((char *)obj[8]+4,expected[i]));
        /* Retain the result as a widget would, then destroy the caller's text.
         * Real native copy / refcount / deleting destructor routines execute.
         * The formatted argument and copied format must survive until held dies. */
        IncomeTextCopy(held,out);
        TextDtor(out);
        memset(format,0,sizeof format); value = 0;
        assert(obj[1] == 1 && format_string_refs == 2);
        assert(!__builtin_strcmp((char *)obj[8]+4,expected[i]));
        TextDtor(held);
        assert(format_string_refs == 1);
    }
    assert(income_allocations == 21 && income_frees == 21 && income_string_frees == 21);
    income_oom = 1;
    int value = 79; u32 format[4] = {0}, out[4] = {0};
    assert(income_format(out,format,&value) == out && out[0] == 0x1234);
    assert(income_fallbacks == 1 && income_frees == 21);
    income_oom = 0;
    fixture();
    puts("income: all three calls, signed values, retained text ownership, dependency rejection and rollback pass");
}

int main(void)
{
    assert(sizeof(void *) == 4);
    assert(mmap((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_WRITE,
                MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0) == (void *)WG_IMAGE_BASE);
    image_checks(); patch_checks(); label_checks(); morale_checks(); feature_dependency_checks(); minimap_checks();
    panel_destroy_checks(); root_input_dependency_checks(); executable_checks();
    income_checks();
    puts("startup: image rejection, atomic patches, rollback, feature dependencies and all panel destructor paths pass");
    return 0;
}
