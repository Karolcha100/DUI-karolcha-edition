/* Exercise the actual installers/cache code with read-only game-address pages
 * and failing Windows APIs. Destructor routing executes native wrappers/thunks
 * with mocked cleanup/free functions; other game callbacks are not executed. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <asm/ldt.h>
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
BOOL WINAPI VirtualFree(void *p, u32 n, u32 kind) { (void)p; (void)n; (void)kind; return 1; }
void WINAPI Sleep(u32 ms) { (void)ms; }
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
u32 WINAPI GetSystemDirectoryA(char *path, u32 cap) { (void)path; (void)cap; return 0; }
u32 WINAPI GetFileAttributesA(const char *path) { (void)path; return 0x20; }
BOOL WINAPI MoveFileExA(const char *from, const char *to, u32 flags) { (void)from; (void)to; (void)flags; return 1; }
u32 WINAPI GetModuleFileNameW(HANDLE h, unsigned short *path, u32 cap) { (void)h; (void)path; (void)cap; return 0; }
u32 WINAPI GetShortPathNameW(const unsigned short *a, unsigned short *b, u32 n) { (void)a; (void)b; (void)n; return 0; }
int WINAPI WideCharToMultiByte(u32 cp, u32 flags, const unsigned short *s, int n, char *out, int cap, const char *def, BOOL *used)
{ (void)cp; (void)flags; (void)s; (void)n; (void)out; (void)cap; (void)def; (void)used; return 0; }
static u32 test_ms = 1000;
u32 WINAPI GetTickCount(void) { return test_ms; }
static char saved[3][64];
static int save_works = 1;
BOOL WINAPI WritePrivateProfileStringA(const char *section, const char *key, const char *value, const char *path)
{
    assert(strstr(path,"dui.ini"));
    snprintf(saved[0],64,"%s",section); snprintf(saved[1],64,"%s",key); snprintf(saved[2],64,"%s",value);
    return save_works;
}
BOOL WINAPI QueryPerformanceCounter(long long *t) { *t = 1000000; return 1; }
BOOL WINAPI QueryPerformanceFrequency(long long *t) { *t = 1000000; return 1; }
BOOL WINAPI IsBadReadPtr(const void *p, u32 n) { (void)n; return (u32)p < 0x10000; }
static void *tls_value;
u32 WINAPI TlsAlloc(void) { return 1; }
void *WINAPI TlsGetValue(u32 i) { (void)i; return tls_value; }
BOOL WINAPI TlsSetValue(u32 i, void *v) { (void)i; tls_value = v; return 1; }
u32 WINAPI GetCurrentThreadId(void) { return 1; }
HANDLE WINAPI CreateThread(void *a, u32 b, u32 (WINAPI *run)(void *), void *c, u32 d, u32 *e) { (void)a; (void)b; (void)run; (void)c; (void)d; (void)e; return 0; }
HANDLE WINAPI CreateEventA(void *a, BOOL b, BOOL c, const char *d) { (void)a; (void)b; (void)c; (void)d; return 0; }
BOOL WINAPI SetEvent(HANDLE h) { (void)h; return 1; }
u32 WINAPI WaitForSingleObject(HANDLE h, u32 ms) { (void)h; (void)ms; return 0; }
BOOL WINAPI CloseHandle(HANDLE h) { (void)h; return 1; }
BOOL WINAPI ReadFile(HANDLE h, void *b, u32 n, u32 *r, void *o) { (void)h; (void)b; (void)n; (void)o; *r = 0; return 0; }
static const char *folder_files[] = {"radar.wav","folder.wav","bell.wav","b?d.wav"};
static u32 folder_count, folder_at, folder_made;
static void folder_next(u32 *f) { memset(f,0,320); f[0] = !strcmp(folder_files[folder_at],"folder.wav") ? 0x10 : 0x20; strcpy((char *)f+44,folder_files[folder_at++]); }
HANDLE WINAPI FindFirstFileA(const char *p, void *f) { assert(strstr(p,"sounds\\*.wav")); folder_at = 0; if (!folder_count) return (HANDLE)-1; folder_next(f); return (HANDLE)7; }
BOOL WINAPI FindNextFileA(HANDLE h, void *f) { assert(h == (HANDLE)7); if (folder_at >= folder_count) return 0; folder_next(f); return 1; }
BOOL WINAPI FindClose(HANDLE h) { assert(h == (HANDLE)7); return 1; }
BOOL WINAPI CreateDirectoryA(const char *p, void *a) { (void)a; assert(strstr(p,"sounds")); folder_made++; return 1; }
HANDLE WINAPI CreateFileA(const char *p, u32 a, u32 b, void *c, u32 d, u32 e, HANDLE f) { (void)p; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return (HANDLE)-1; }
BOOL WINAPI GlobalMemoryStatusEx(si_memory *m) { (void)m; return 0; }
void WINAPI GetNativeSystemInfo(si_system *s) { (void)s; }
BOOL WINAPI DeleteFileA(const char *p) { (void)p; return 1; }

static const u32 sites[] = {0xC95E00,0xCA04C0};
static const u8 prefixes[2][5] = {{0x51,0x56,0x57,0x8B,0xF1}, {0x56,0xFF,0x74,0x24,0x08}};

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
    orig_pm_damage_update = 0; orig_pm_damage_publish = 0;
    assert(validate_game_image());
}

static void unchanged(void)
{
    for (u32 i = 0; i < 2; i++) assert(!memcmp((void *)sites[i],prefixes[i],5));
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
    patch_begin("test"); install_panel_damage();
    assert(!patch_commit() && alloc_calls == 1); unchanged();
    for (u32 failure = 1; failure <= 2; failure++) {
        fixture(); fail_protect = failure;
        patch_begin("test"); install_panel_damage(); assert(!patch_commit()); unchanged();
    }
    /* Both the trampoline flush and the post-write flush can fail safely. */
    for (u32 failure = 1; failure <= 2; failure++) {
        fixture(); fail_flush = failure;
        patch_begin("test"); install_panel_damage(); assert(!patch_commit()); unchanged();
    }
    fixture();
    patch_begin("test"); install_panel_damage();
    for (u32 i = 0; i < 2; i++) assert(!memcmp((void *)sites[i],prefixes[i],5));
    assert(patch_commit());
    assert(orig_pm_damage_update && orig_pm_damage_publish);
    for (u32 i = 0; i < 2; i++) assert(*(u8 *)sites[i] == 0xE9);
    assert(protect_calls == 4 && g_tramp_used == 64);

    fixture(); fail_protect = 3; /* restoration fails after all writes */
    patch_begin("restore failure"); install_panel_damage(); assert(patch_commit());
    /* Installed detours must retain their original-function trampolines. */
    assert(g_tramp_used == 64 && orig_pm_damage_update && *(u8 *)sites[0] == 0xE9);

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
    patch_begin("test"); install_panel_damage(); assert(!patch_commit());
    g_tramp_used = 0; unchanged();
}

static void label_checks(void)
{
    u8 *a=(u8 *)0x10000000, *b=a, *c;   /* three keys of one home slot */
    const u32 mask = POINTER_MAP_SLOTS-1, home = pointer_hash(a) & mask;
    do b += 16; while ((pointer_hash(b) & mask) != home);
    c = b;
    do c += 16; while ((pointer_hash(c) & mask) != home);
    void *la=(void *)0x30000000, *lb=(void *)0x30010000, *lc=(void *)0x30020000;
    static pointer_map map;
    pointer_map_put(&map,a,la); pointer_map_put(&map,b,lb); pointer_map_drop(&map,a,la);
    for (u32 i = 0; i < 100; i++) pointer_map_put(&map,b,lb);
    pointer_map_drop(&map,b,lb); pointer_map_put(&map,c,lc);
    assert(!pointer_map_get(&map,b) && pointer_map_get(&map,c) == lc);
    /* An older destructor must not clear a new label at the same key. */
    pointer_map_put(&map,b,lc); pointer_map_drop(&map,b,lb); assert(pointer_map_get(&map,b) == lc);
    memset(&map,0,sizeof map);
    pointer_map_put(&map,a,la); pointer_map_put(&map,b,lb); pointer_map_drop_value(&map,la);
    pointer_map_put(&map,b,lc); pointer_map_drop_value(&map,lc); pointer_map_put(&map,c,la);
    assert(!pointer_map_get(&map,b) && pointer_map_get(&map,c) == la);

    /* The stun timer runs on with the wall clock between sim ticks, by at most half a second. */
    long long saved = g_pd_freq, qpc;
    g_pd_freq = 1LL << 62;   /* no wall time passes */
    QueryPerformanceCounter(&qpc);
    lr_stun stun = {10,8,12,qpc};
    record_store(&g_lr_stun,la,0,&stun);
    assert(lr_stun_left(la) == .75f && lr_stun_left(lb) == -1);
    stun.qpc = qpc-(1LL << 62); record_store(&g_lr_stun,la,0,&stun);
    assert(lr_stun_left(la) == (6-.5f*g_lr_rate)/8);
    stun.now = 30; record_store(&g_lr_stun,la,0,&stun); assert(lr_stun_left(la) == 0);
    stun.dur = 0; record_store(&g_lr_stun,la,0,&stun); assert(lr_stun_left(la) == -1);
    g_pd_freq = saved;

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

    /* Vanilla's share of the feedback list: kept indices only, in list order, flags with them. */
    u8 list[64] = {0}, out[64];
    const u32 order[5] = {3, 7, 2, 0, 9};
    for (u32 i = 0; i < 5; i++) { *(u32 *)(list + 8 * i) = order[i]; list[8 * i + 4] = (u8)(10 + i); }
    assert(lr_keep_entries(list, 5, 1u << 7, out) == 1 && *(u32 *)out == 7 && out[4] == 11);
    assert(lr_keep_entries(list, 5, 1u << 7 | 1u << 2, out) == 2);
    assert(*(u32 *)out == 7 && *(u32 *)(out + 8) == 2 && out[12] == 12);
    assert(lr_keep_entries(list, 5, 1u << 5, out) == 0);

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

static void panel_damage_checks(void)
{
    fixture(); g_panel_redraw = 0;
    patch_begin("stock panel"); install_panel_redraw();
    assert(!g_patch_count && patch_commit()); unchanged();
    assert(!orig_pm_damage_update && !orig_pm_damage_publish);

    /* Change each dependency independently, including bytes past the original
     * five-byte hook prefixes. No capture hook may be staged on mismatch. */
    for (u32 i = 0; i < sizeof g_pm_damage_guards/sizeof g_pm_damage_guards[0]; i++) {
        fixture();
        u32 at = g_pm_damage_guards[i].at+g_pm_damage_guards[i].n/2;
        assert(!mprotect((void *)(at&~4095u),4096,PROT_READ|PROT_WRITE));
        *(u8 *)at ^= 1;
        assert(!mprotect((void *)(at&~4095u),4096,PROT_READ|PROT_EXEC));
        patch_begin("panel damage mismatch"); install_panel_damage();
        assert(!g_patch_count && !g_tramp_used && !alloc_calls && !protect_calls);
        assert(!orig_pm_damage_update && !orig_pm_damage_publish);
        assert(patch_commit()); unchanged();
    }
    fixture();
    u32 at = 0xBFEA80&~4095u;
    protections[(at-WG_IMAGE_BASE)/4096] = 1;
    assert(!mprotect((void *)at,4096,PROT_NONE));
    patch_begin("panel damage unreadable helper"); install_panel_damage();
    assert(!g_patch_count && !g_tramp_used && !alloc_calls && !protect_calls);
    assert(patch_commit());
    fixture();
    assert(!image_matches(&(wg_fingerprint){0xFFFFFFFC,8,0}));

    /* A rejected suppression dependency rolls back the entire redesigned panel. */
    orig_wpn_publish = 0; g_panel_redraw = 1;
    assert(!mprotect((void *)(0xBFEA80&~4095u),4096,PROT_READ|PROT_WRITE));
    *(u8 *)0xBFEA80 ^= 1;
    assert(!mprotect((void *)(0xBFEA80&~4095u),4096,PROT_READ|PROT_EXEC));
    patch_begin("panel damage dependency"); install_panel_redraw();
    assert(!g_panel_redraw && !patch_commit()); unchanged();
    assert(!memcmp((void *)0xDAF8F0,executable_image()+0xDAF8F0-WG_IMAGE_BASE,10));
    fixture();
}

/* Execute the real game's release/switch routines on synthetic UI nodes. No Windows focus APIs or game
 * allocation are involved; the native editor node uses no-op acquired/lost callbacks in this build. */
static void rail_editor_focus_checks(void)
{
    fixture();
    u8 flare[0x100] = {0}, editor[0xC0] = {0}, placement[0x10] = {0};
    u32 owner[8] = {0}, other[8] = {0}, child[8] = {0};
    u32 owner_vt[6] = {0}, child_vt[5] = {0};
    owner_vt[5] = 0x10C3C40;  /* native SetFocusedChild(node) */
    child_vt[4] = 0x731FE0;   /* native no-op lost-focus callback */
    owner[0] = (u32)owner_vt; child[0] = (u32)child_vt;
    *(u32 *)flare = RH_FLARE_VT;
    *(u8 **)(flare+0xD8) = editor;
    *(u8 **)(flare+0xE0) = placement;
    *(u32 *)(editor+0xB0) = 0x19FB0DC;
    *(u8 **)(editor+8) = flare+0x54;
    editor[0x26] = 1;
    g_rh_flare = flare; memset(&g_rh_model,0,sizeof g_rh_model);

    /* Reproduce state 4 + hidden + focused from the player log. SetState alone leaves focus intact. */
    *(u32 *)(flare+0xDC) = 3;
    *(u32 **)(editor+0xB4) = owner; owner[2] = (u32)(editor+0xB0); editor[0xBC] = 3;
    *(u32 **)(editor+0xB8) = child; child[1] = (u32)(editor+0xB0);
    RH_FLARE_STATE(flare,4);
    assert(!rh_editor() && owner[2] == (u32)(editor+0xB0) && *(u32 *)(editor+0xB4));
    rh_editor_unfocus();
    assert(!owner[2] && !*(u32 *)(editor+0xB4) && !*(u32 *)(editor+0xB8) && !child[1]);
    assert(!(editor[0xBC]&1));

    /* Visible custom typing retains focus and its request. Hidden/disabled/detached editors and marker
     * placement release it; an open LoS tool (scenario 4) does not. Placement and the editor's visible flag are preserved by the cleanup. */
    for (int scenario = 0; scenario < 7; scenario++) {
        *(u32 *)(flare+0xDC) = 3;
        *(u8 **)(editor+8) = flare+0x54;
        editor[0x26] = 1; editor[0x27] = 0; placement[0xC] = 0; g_rh_model.los = 0;
        *(u32 **)(editor+0xB4) = owner; owner[2] = (u32)(editor+0xB0); editor[0xBC] = 3;
        if (scenario == 1) editor[0x26] = 0;
        if (scenario == 2) editor[0x27] = 1;
        if (scenario == 3) *(u32 *)(editor+8) = 0;
        if (scenario == 4) g_rh_model.los = 1;
        if (scenario == 5) placement[0xC] = 1;
        if (scenario == 6) *(u32 *)(flare+0xDC) = 0;
        rh_editor_unfocus();
        int keeps = scenario == 0 || scenario == 4;
        assert(!!owner[2] == keeps && !!*(u32 *)(editor+0xB4) == keeps && !!(editor[0xBC]&1) == keeps);
        assert(placement[0xC] == (scenario == 5));
        assert(editor[0x26] == (scenario == 1 ? 0 : 1));
    }

    /* A pending request can outlive focus loss; clear it without dropping another widget's focus. */
    *(u32 *)(flare+0xDC) = 4; editor[0xBC] = 3;
    *(u32 *)(editor+0xB4) = 0; owner[2] = (u32)other; other[1] = (u32)owner;
    rh_editor_unfocus(); rh_editor_unfocus();
    assert(!(editor[0xBC]&1) && owner[2] == (u32)other && other[1] == (u32)owner);
    /* A different widget layout is never passed to the native release function. */
    *(u32 *)(editor+0xB0) = 0; editor[0xBC] = 3;
    rh_editor_unfocus(); assert(editor[0xBC] == 3 && owner[2] == (u32)other);
    g_rh_flare = 0; memset(&g_rh_model,0,sizeof g_rh_model);

    /* No rail hooks are staged when one of the new native focus dependencies differs. */
    static const u32 dependencies[] = {0x116DF45,0x19FB0DC,0x10C1D00,0x10C3C40,
                                      0x10C19D0,0x1176970,0x10C3700,0x10C54B0};
    for (u32 i = 0; i < sizeof dependencies/sizeof dependencies[0]; i++) {
        fixture(); g_rail_redraw = 1;
        u32 at = dependencies[i];
        assert(!mprotect((void *)(at&~4095u),4096,PROT_READ|PROT_WRITE));
        *(u8 *)at ^= 1;
        assert(!mprotect((void *)(at&~4095u),4096,PROT_READ|PROT_EXEC));
        patch_begin("rail focus dependency"); install_rail();
        assert(!g_patch_count && !g_tramp_used && !alloc_calls && !protect_calls && patch_commit());
    }
    puts("rail editor: native focus release, pending requests, visible typing, placement and dependency rejection pass");
    fixture();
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
    /* Ground captions take the map's applied rotation, and the world frame when the map does not rotate. */
    {
        static u8 widget[0x100], resource[0x60];
        *(u32 *)widget = MM_VT; *(float *)(widget+0xC4) = 1; *(u8 **)(widget+0x90) = resource;
        *(float *)(widget+0xD0) = 1.5707963f; resource[0x58] = 1;
        view_follow_minimap(widget);
        assert(g_view_right[0] > -1e-6f && g_view_right[0] < 1e-6f && g_view_right[1] < -.999999f);
        resource[0x58] = 0; view_follow_minimap(widget);
        assert(g_view_right[0] == 1 && g_view_right[1] == 0);
        resource[0x58] = 1; *(float *)(widget+0xC4) = 0; view_follow_minimap(widget); /* hidden: kept */
        assert(g_view_right[0] == 1 && g_view_right[1] == 0);
    }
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

static int zn_camp;
static void *THISCALL zn_mock(void *dico, void *out, u32 zone, int camp, int letter)
{
    assert(dico == (void *)1 && zone == 3 && letter == -1);
    zn_camp = camp;
    return out;
}

static void zone_name_checks(void)
{
    fixture(); g_zone_names = -1;
    for (int names = -1; names < 2; names++) {
        int camp = names < 0 ? 1 : names;        /* -1: whichever the game asks for */
        fixture(); g_zone_names = names;
        patch_begin("names"); install_zone_names(); assert(g_patch_count == 1 && patch_commit());
        u32 target = ZN_CALL+5+*(u32 *)(ZN_CALL+1);
        assert(target == (u32)zn_name);
        assert(!mprotect((void *)(0xCBBA30&~4095u),4096,PROT_READ|PROT_WRITE|PROT_EXEC));
        *(u8 *)0xCBBA30 = 0xE9;
        *(u32 *)(0xCBBA30+1) = (u32)zn_mock-0xCBBA30-5;
        int out;
        assert(((zn_name_fn)target)((void *)1,&out,3,names < 0 ? camp : !camp,-1) == &out && zn_camp == camp);
    }
    fixture();
    assert(!mprotect((void *)(0xCBBA30&~4095u),4096,PROT_READ|PROT_WRITE));
    *(u8 *)0xCBBA30 ^= 1;
    patch_begin("names dependency"); install_zone_names(); assert(!g_patch_count && patch_commit());
    g_zone_names = -1;
    fixture();
    puts("objective names: the game's own choice, either camp forced, dependency rejection passes");
}

static void executable_checks(void)
{
    /* Install the real feature groups against the shipped PE, without executing
     * its code. This catches interactions between fingerprints and staging. */
    fixture();
    orig_wpn_publish = 0;
    g_countdown = g_weapon_icons = g_panel_redraw = g_rail_redraw = g_events_enabled = 1;
    g_los_overlay = g_label_redesign = g_label_lock_tile = 1;
    install_game_features();
    assert(orig_pm_damage_update && orig_pm_damage_publish);
    assert(orig_damage_tick && *(u8 *)DAMAGE_TICK == 0xE9);
    assert(g_panel_dtor_ok && orig_icon_dtor && orig_set_refit_bar && orig_icon_draw);
    assert(g_los_overlay && orig_cursor_input && orig_cursor_feedback && orig_los_proxy_update && orig_los_proxy_destroy);
    assert(*(u8 *)0xBDFEF0 == 0xE9 && *(u8 *)0xBDE0D0 == 0xE9);
    assert(orig_los_battle_ctor && orig_los_battle_dtor && orig_los_armory_ctor);
    assert(*(u8 *)0x11E8A60 == 0xE9 && *(u8 *)0x11EA500 == 0xE9 && *(u8 *)0x12C9600 == 0xE9);
    assert(orig_wpn_publish && orig_panel_draw && g_wb_actions_enabled);
    assert(g_events_active && g_rail_redraw && g_label_redesign && orig_dmg_label && orig_crit_build);
    assert(!memcmp((void *)0x11DE900, executable_image()+0x11DE900-WG_IMAGE_BASE, 0x12C));
    assert(*(u8 *)0xC95E00 == 0xE9 && *(u8 *)0xCA04C0 == 0xE9);
    assert(orig_panel_destroy && *(u8 *)0x11D60A0 == 0xE9);
    assert(*(u32 *)(PANEL_VTABLE) == 0x11D6C50);
    assert(*(u32 *)(LP_LABEL_VT) == (u32)lr_label_dtor);
    assert(*(u32 *)(LR_FEEDBACK_VT+8) == (u32)lr_feedback_draw && *(u32 *)(LR_AIM_VT+8) == (u32)lr_aim_draw);
    assert(*(u32 *)(LP_ICON_VT+8) == (u32)lp_icon_draw && *(u32 *)(LR_TEXT_VT+8) == (u32)lr_text_draw);
    assert(*(u32 *)(RH_MAIN_VT+8) == (u32)rh_draw_main);
    assert(*(u32 *)(ST_LISTENER_VT) == (u32)st_menu_button);
    assert(*(u32 *)(MM_VT+8) == (u32)mm_draw_minimap);
    for (u32 i = 0; i < 3; i++)
        assert(g_income_calls[i]+5+*(u32 *)(g_income_calls[i]+1) ==
               (i == 2 ? (u32)income_format_shared : (u32)income_format));
    assert(INCOME_SPLIT_CALL+5+*(u32 *)(INCOME_SPLIT_CALL+1) == (u32)income_split_hook);
    assert(INCOME_MODULE_CALL+5+*(u32 *)(INCOME_MODULE_CALL+1) == (u32)income_module_hook);
    assert(*(u8 *)0xC95040 == 0xE9);
    /* The event log leaves the stock red notifications: minimap warnings, removal trails, own-loss effect. */
    assert(!memcmp((void *)0x120BA40, executable_image()+0x120BA40-WG_IMAGE_BASE, 6));
    assert(!memcmp((void *)0x120850B, executable_image()+0x120850B-WG_IMAGE_BASE, 5));
    assert(!memcmp((void *)0xC9C03A, executable_image()+0xC9C03A-WG_IMAGE_BASE, 5));
    /* LoS: SC_KEYMENU routed to the return-0 case; the rest of the table untouched. */
    assert(*(u8 *)0x7D1DC8 == 2 && *(u32 *)(0x7D1DB8+2*4) == 0x7D1CDA);
    assert(!memcmp((void *)0x7D1DC9, executable_image()+0x7D1DC9-WG_IMAGE_BASE, 0x70));
    for (u32 i = 0; i < WG_IMAGE_SIZE/4096; i++) assert(protections[i] == 0x20);
}

/* live.h: everything is installed whatever dui.ini says, follows it, and is switched afterwards without touching the
 * game's code again. */
static void live_checks(void)
{
    fixture();
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].kind == ST_TOGGLE) *g_st_rows[i].value = g_st_rows[i].when != ST_HOOKED;
    g_rule_on = 0;
    st_remember("",-1); live_begin();
    install_game_features(); live_end();
    u32 hooked = 0;
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].when == ST_HOOKED && g_st_rows[i].kind == ST_TOGGLE) {
        hooked++; assert(g_live_ok[i] && !*g_st_rows[i].value);
    }
    assert(hooked == 16 && !g_events_active && !g_uw[UW_BELL].ready && !g_uw[UW_EYES].ready && !g_panel_font[0]);
    assert(*(u32 *)(RH_MAIN_VT+8) == (u32)rh_draw_main && *(u32 *)(MM_VT+8) == (u32)mm_draw_minimap);
    static u8 code[WG_IMAGE_SIZE]; memcpy(code,(void *)0x401000,0x1400000);
    /* one by one: each moves only its own variable, and the event log needs the rail too */
    for (u32 i = 0; i < ST_ROWS; i++) {
        if (g_st_rows[i].when != ST_HOOKED || g_st_rows[i].kind != ST_TOGGLE) continue;
        g_st_want[i] = 1; live_apply();
        for (u32 k = 0; k < ST_ROWS; k++) if (g_st_rows[k].when == ST_HOOKED && g_st_rows[k].kind == ST_TOGGLE) assert(*g_st_rows[k].value == (k == i));
        assert(!g_events_active);
        g_st_want[i] = 0; live_apply(); assert(!*g_st_rows[i].value);
    }
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].when == ST_HOOKED && g_st_rows[i].kind == ST_TOGGLE) g_st_want[i] = 1;
    live_apply(); assert(g_events_active && g_uw[UW_BELL].ready && g_uw[UW_EYES].ready);
    /* a button switched off: nobody is watched with it, the other one stays */
    u32 id = 5; uw_toggle(UW_BELL,&id,1); uw_toggle(UW_EYES,&id,1);
    g_watch_bell = 0; live_apply(); assert(!g_uw[UW_BELL].ready && !g_uw[UW_BELL].count && g_uw[UW_EYES].ready && g_uw[UW_EYES].count == 1);
    g_watch_bell = 1; live_apply(); assert(g_uw[UW_BELL].ready);
    /* the ruler goes with its button, the rail and the tool */
    g_rule_on = 1; live_apply(); assert(g_rule_on); g_rail_ruler = 0; live_apply(); assert(!g_rule_on); g_rail_ruler = 1;
    /* a fault: that feature stays off whatever is clicked, one the player had off can still be switched on */
    u32 labels = 0, panel = 0;
    while (g_st_rows[labels].value != (u32 *)&g_label_redesign) labels++;
    while (g_st_rows[panel].value != (u32 *)&g_panel_redraw) panel++;
    g_st_want[panel] = 0; live_apply();
    g_feature_off[WF_LABELS] = 1; feature_disable(WF_LABELS);
    g_st_want[labels] = 0; live_apply(); g_st_want[labels] = g_st_want[panel] = 1; live_apply();
    assert(!g_label_redesign && g_panel_redraw && g_events_active);
    g_feature_off[WF_LABELS] = 0;
    /* objective names and the font follow their choices */
    g_st_objectives = 2; live_apply(); assert(g_zone_names == 1); g_st_objectives = 0; live_apply(); assert(g_zone_names == -1);
    assert(!memcmp(code,(void *)0x401000,0x1400000));
    fixture();
    puts("live switches: all installed, each on and off alone, faults stay off, game code untouched");
}

/* The self-test, over the real hooks' variables: every switch goes off and on, and all is as it was however it ends. */
static int ts_rounds(const void *root, int most)
{
    u32 from = 0, n = 0, handed = 0;
    for (int i = 0; i < most && g_ts.state != TS_SHOW && g_ts.state != TS_IDLE; i++) { test_ms += 100; handed += (u32)ts_frame(root,&from,&n); }
    return (int)handed;
}
static void self_test_checks(void)
{
    static u8 root[0x40]; static u32 kept[ST_ROWS], ran[ST_ROWS];
    test_ms += 100000;
    memset(&g_ts,0,sizeof g_ts); memset(&g_ts_found,0,sizeof g_ts_found); g_st.open = 0;
    for (u32 i = 0; i < ST_ROWS; i++) { g_live_ok[i] = g_st_rows[i].when == ST_HOOKED && g_st_rows[i].kind == ST_TOGGLE; if (g_st_rows[i].kind == ST_TOGGLE) *st_value(i) = i%3 != 0; }
    live_apply();
    for (u32 i = 0; i < ST_ROWS; i++) { kept[i] = *st_value(i); ran[i] = *g_st_rows[i].value; }
    u32 controls = g_los_controls;
    g_st_battle = 0; ts_arm(TS_QUICK); assert(g_ts.state == TS_IDLE);
    g_st_battle = 1; ts_arm(TS_QUICK); assert(g_ts.state == TS_ARMED); ts_arm(TS_QUICK); assert(g_ts.state == TS_IDLE);
    /* waits for the menu to close and for the units, then goes without them */
    ts_arm(TS_QUICK); g_st.open = 1; g_st.page = root; g_st.tick = test_ms; ts_rounds(root,3); assert(g_ts.state == TS_ARMED);
    g_st.open = 0; ts_rounds(root,15); assert(g_ts.state == TS_READY); while (g_ts.state != TS_FIND) ts_rounds(root,1);
    while (g_ts.state == TS_FIND) ts_rounds(root,1);
    assert(g_ts.state == TS_RUN && !g_ts.units && g_ts.at == -1);
    ts_rounds(root,30); assert(g_ts.at > 0);
    /* somewhere in the middle a setting differs; a fault in a step is that step's */
    while (g_ts.step[g_ts.at].what != TS_OFF) ts_rounds(root,1);
    u32 row = g_ts.step[g_ts.at].arg; assert(*st_value(row) != kept[row]);
    g_fault_ours++; while (g_ts.step[g_ts.at].what == TS_OFF) ts_rounds(root,1);
    assert(g_ts.problems == 1 && strstr(g_ts.said[0],g_st_rows[row].label) && *st_value(row) == kept[row]);
    assert(!ts_rounds(root,3000) && g_ts.state == TS_SHOW && g_ts.problems == 1);
    for (u32 i = 0; i < ST_ROWS; i++) assert(*st_value(i) == kept[i] && *g_st_rows[i].value == ran[i]);
    assert(g_los_controls == controls && !g_rule_on);
    /* a feature that cannot run is found; the menu in the middle puts everything back */
    u32 labels = 0; while (g_st_rows[labels].value != (u32 *)&g_label_redesign) labels++;
    g_live_ok[labels] = 0; g_st_want[labels] = 1; live_apply();
    ts_arm(TS_QUICK); ts_rounds(root,3000); assert(g_ts.state == TS_SHOW && g_ts.problems == 1 && strstr(g_ts.said[0],g_st_rows[labels].label));
    g_live_ok[labels] = 1; live_apply();
    for (u32 i = 0; i < ST_ROWS; i++) kept[i] = *st_value(i);
    ts_arm(TS_QUICK); while (g_ts.state != TS_RUN || g_ts.at < 0 || g_ts.step[g_ts.at].what != TS_OFF) ts_rounds(root,1);
    g_st.open = 1; g_st.tick = test_ms+100; ts_rounds(root,1); assert(g_ts.state == TS_IDLE);
    for (u32 i = 0; i < ST_ROWS; i++) assert(*st_value(i) == kept[i]);
    g_st.open = 0;
    /* and so does the end of the battle. With units: one helicopter and a group, each handed over, in the plan */
    ts_arm(TS_QUICK); while (g_ts.state != TS_RUN || g_ts.at < 0 || g_ts.step[g_ts.at].what != TS_OFF) ts_rounds(root,1);
    ts_hud(0,0); assert(g_ts.state == TS_IDLE); for (u32 i = 0; i < ST_ROWS; i++) assert(*st_value(i) == kept[i]);
    g_ts.units = g_ts.seeing = 3; ts_plan(); assert(g_ts.n < TS_STEPS && g_ts.step[0].what == TS_ALL && g_ts.step[1].what == TS_UNIT);
    u32 total = 0; for (int i = 0; i < g_ts.n; i++) total += g_ts.step[i].ms;
    u32 from, n; assert(ts_enter(&g_ts.step[0],&from,&n) && !from && n == 3 && ts_enter(&g_ts.step[3],&from,&n) && from == 1 && n == 1);
    for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].kind == ST_TOGGLE) *st_value(i) = 1;
    live_apply();
    /* Everything: waits for what the deck has and the map lacks, goes on when it is there or when told to; every number and choice
     * moves and is back at the end; orders nobody gives are not a problem. */
    for (u32 i = 0; i < ST_ROWS; i++) kept[i] = *st_value(i);
    memset(&g_ts,0,sizeof g_ts); memset(&g_dk,0,sizeof g_dk); g_dk.known = 1; g_dk.cards[DK_TANK] = 2; g_dk.cards[DK_PLANE] = 1;
    g_sk_strokes = 7; g_sk_on = 0;
    g_events_phase = 1; g_orders = 1; g_artillery = 1; g_air_ok = 1; memset(&g_od_published.h,0,sizeof g_od_published.h);
    /* the quick one only waits for the battle to start */
    ts_arm(TS_QUICK); ts_rounds(root,40); assert(g_ts.state == TS_NEED && ts_todo() == 1);
    g_events_phase = 2; ts_rounds(root,1); assert(g_ts.state == TS_READY); ts_rounds(root,100); assert(g_ts.state == TS_RUN && !g_ts.skipped && g_bench_on); ts_hud(0,0);
    /* the full one: the battle, the deck's two kinds, and a move order and a plane; neither helicopter nor artillery is in the deck */
    g_events_phase = 1; ts_arm(TS_FULL); ts_rounds(root,40); assert(g_ts.state == TS_NEED && ts_todo() == 5 && ts_item(TS_KIND0+DK_SUPPLY) == TS_LEFT && ts_item(TS_ASK_HELI) == TS_LEFT && ts_item(TS_ASK_FIRE) == TS_LEFT);
    g_od_published.h.orders = 3; g_od_published.h.tick = test_ms; ts_rounds(root,1); assert(ts_todo() == 5);       /* before the battle nothing counts */
    g_events_phase = 2; g_od_published.h.tick = test_ms+100; ts_rounds(root,1); assert(ts_todo() == 3 && ts_item(TS_ASK_MOVE) == TS_DONE);
    g_od_published.h.orders = g_od_published.h.rings = 0; g_od_published.h.air = 1; g_od_published.strip[0].look = LN_PLANE; g_od_published.h.tick = test_ms+100;
    ts_rounds(root,1); assert(ts_todo() == 2 && ts_item(TS_ASK_PLANE) == TS_DONE && ts_item(TS_ASK_MOVE) == TS_DONE);      /* what was seen once stays done */
    g_dk.map[DK_TANK] = 1; ts_rounds(root,5); assert(g_ts.state == TS_NEED && ts_todo() == 1);
    g_st.open = 1; g_st.page = root; g_st.tick = test_ms+100; ts_rounds(root,1); assert(g_ts.state == TS_NEED);      /* the menu is how to say so */
    dv_refresh(); assert(!strcmp(g_dv_say[DV_ALL],"START WITHOUT THE REST")); dv_press(DV_ALL); g_st.open = 0; test_ms += 1000;
    ts_rounds(root,110); assert(g_ts.state == TS_RUN && g_ts.skipped == TS_ITEMS-4);
    u32 low = 0, high = 0, all = 0; for (int i = 0; i < g_ts.n; i++) { low += g_ts.step[i].what == TS_LOW; high += g_ts.step[i].what == TS_HIGH; all += g_ts.step[i].ms; }
    assert(low == high && low > 25 && g_ts.n < TS_STEPS-1);
    while (g_ts.at < 0 || g_ts.step[g_ts.at].what != TS_HIGH) ts_rounds(root,1);
    { u32 r = g_ts.step[g_ts.at].arg; assert(*st_value(r) == ts_end(r,1)); }
    ts_rounds(root,9000); assert(g_ts.state == TS_SHOW && g_ts.skipped == TS_ITEMS-4);
    for (u32 i = 0; i < ST_ROWS; i++) assert(*st_value(i) == kept[i]);
    assert(!g_sk_on && !g_sk_down && !g_bench_on && g_los_controls == controls);
    /* all of them there: no waiting */
    g_dk.map[DK_PLANE] = 1; g_od_published.h.orders = 1; g_od_published.h.rings = 1; g_od_published.h.air = 2; g_od_published.strip[1].look = LN_PLANE; g_od_published.h.tick = test_ms+1100;
    ts_arm(TS_FULL); while (g_ts.state != TS_READY) { g_od_published.h.tick = test_ms; ts_rounds(root,1); } ts_rounds(root,100); assert(g_ts.state == TS_RUN); ts_hud(0,0);
    /* the smooth sight has no mesh in the published frame: its picture is what counts, and only the right unit's, and a fresh one */
    g_los_smooth = 1; g_los_authorized_id = 5; g_sm_front = 1; g_sm_picture[0].id = 5; g_sm_id = 5; g_sm_tick = test_ms; memset(&g_los_overlay_published.header,0,sizeof g_los_overlay_published.header);
    assert(ts_los_shown(test_ms)); g_sm_picture[0].id = 6; assert(!ts_los_shown(test_ms)); g_sm_picture[0].id = 5; g_sm_tick = test_ms-2000; assert(!ts_los_shown(test_ms));
    g_los_authorized_id = g_sm_id = 0xFFFFFFFFu; g_sm_front = 0; g_sm_tick = 0; memset(&g_od_published.h,0,sizeof g_od_published.h); g_events_phase = 0;
    /* the benchmark: its numbers, and everything as it was, also when it is broken off in the middle */
    ts_arm(TS_BENCH); while (g_ts.state != TS_RUN || g_ts.at != TS_OLDER) ts_rounds(root,1);
    assert(g_bench_on && g_los_pictures == 30 && *g_st_main[0] && (g_los_controls & LOS_CONTROL_FOLLOW_MOUSE));
    while (g_ts.at != TS_OFF_2) ts_rounds(root,1);
    assert(!*g_st_main[0] && !g_rail_redraw); ts_rounds(root,200); assert(g_ts.state == TS_SHOW);
    for (u32 i = 0; i < ST_ROWS; i++) assert(*st_value(i) == kept[i]);
    assert(!g_bench_on && g_los_controls == controls);
    memset(&g_ts_bench,0,sizeof g_ts_bench); for (int i = 0; i < 980; i++) ts_measure(5); for (int i = 0; i < 20; i++) ts_measure(21); ts_scene_done(0);
    assert(g_ts_bench.of[0].ms > 5.31f && g_ts_bench.of[0].ms < 5.33f && g_ts_bench.of[0].slow >= 21 && g_ts_bench.of[0].slow < 21.6f && g_ts_bench.of[0].fps > 187 && g_ts_bench.of[0].fps < 189);
    ts_arm(TS_BENCH); while (g_ts.state != TS_RUN || g_ts.at != TS_GRID) ts_rounds(root,1);
    assert(g_los_mode == LOS_GRID); ts_hud(0,0); for (u32 i = 0; i < ST_ROWS; i++) assert(*st_value(i) == kept[i]);
    printf("test everything: %d steps, at most %u seconds; benchmark %u seconds\n",g_ts.n,all/1000,TS_SCENES*65u/10);
    g_sk_strokes = 0; memset(&g_dk,0,sizeof g_dk);
    g_st_battle = 0; memset(&g_ts,0,sizeof g_ts);
    printf("self-test: %u seconds with units; every switch off and on, all back after the end, the menu and the battle's end\n",total/1000);
}

static void income_unchanged(void)
{
    for (u32 i = 0; i < 3; i++)
        assert(!memcmp((void *)g_income_calls[i], executable_image()+g_income_calls[i]-WG_IMAGE_BASE, 5));
    assert(!memcmp((void *)INCOME_SPLIT_CALL, executable_image()+INCOME_SPLIT_CALL-WG_IMAGE_BASE, 5));
    assert(!memcmp((void *)INCOME_MODULE_CALL, executable_image()+INCOME_MODULE_CALL-WG_IMAGE_BASE, 5));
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

static float damage_max = 800;
static u8 damage_ui[3][0x24];
static float THISCALL damage_max_mock(void *mod) { (void)mod; return damage_max; }
static void *THISCALL damage_module_mock(void *unit, u32 key)
{ (void)unit; return key == 1 ? damage_ui[0] : 0; }
static u32 damage_updates, damage_publishes;
static void THISCALL damage_update_mock(void *mod)
{ damage_updates++; *(float *)((u8 *)mod + 0x190) = 200.25f; }
static void THISCALL damage_publish_mock(void *mod, void *arg)
{ assert(mod && arg == mod); damage_publishes++; }

static void panel_damage_snapshot_checks(void)
{
    fixture();
    patch_begin("panel damage mocks");
    income_mock_at(0xBFEA80, damage_max_mock);
    income_mock_at(0x131B2E0, damage_module_mock);
    assert(patch_commit());
    memset(g_pm_damage_heads,0,sizeof g_pm_damage_heads); g_pm_damage.gen = 0;
    u8 mod[0x1B4] = {0}, bridge[0x24] = {0}, unit[8] = {0}, keys[0x1A4] = {0};
    *(void **)(mod+0xC) = bridge;
    for (u32 i = 0; i < 3; i++) {
        *(void **)(bridge+0x18+4*i) = damage_ui[i];
        *(u32 *)(damage_ui[i]+0x20) = 1;
    }
    *(int *)(mod+0x1B0) = 1;
    *(u32 *)(keys+PM_KEY_DAMAGE) = 1;
    pm_damage_data d;
    assert(!record_find(&g_pm_damage,damage_ui[0],&d) && !record_find(&g_pm_damage,0,&d));
    orig_pm_damage_update = damage_update_mock;
    orig_pm_damage_publish = damage_publish_mock;
    hk_pm_damage_update(mod);
    assert(damage_updates == 1);
    for (u32 i = 0; i < 3; i++) {
        assert(record_find(&g_pm_damage,damage_ui[i],&d) && d.supp == 201 && d.max == 800);
        assert(*(u32 *)(damage_ui[i]+0x20) == 1); /* no packed game state */
    }
    pm_model model = {0};
    pm_unit_read(&model,0,unit,keys,0,1);
    assert(model.u[0].has_morale && model.u[0].morale == 1 && model.u[0].supp == 201 && model.u[0].supp_max == 800);
    model.enemy = 1;
    pm_unit_read(&model,0,unit,keys,0,1);
    assert(model.u[0].morale == 1 && model.u[0].supp == -1);

    *(float *)(mod+0x190) = 0;
    hk_pm_damage_publish(mod,mod);
    assert(damage_publishes == 1 && record_find(&g_pm_damage,damage_ui[0],&d) && !d.supp);
    /* In-flight bridge rotation preserves the prior complete buffer set. */
    *(void **)(bridge+0x18) = damage_ui[1];
    *(float *)(mod+0x190) = 0.01f;
    pm_damage_capture(mod);
    assert(record_find(&g_pm_damage,damage_ui[0],&d) && d.supp == 1);
    damage_max = 4000.4f; *(float *)(mod+0x190) = 1133.5f;
    pm_damage_capture(mod);
    assert(record_find(&g_pm_damage,damage_ui[0],&d) && d.supp == 1134 && d.max == 4000);
    damage_max = 10000; *(float *)(mod+0x190) = 40000;
    pm_damage_capture(mod);
    assert(record_find(&g_pm_damage,damage_ui[0],&d) && d.supp == 32767 && d.max == 8191);
    damage_max = 0; *(float *)(mod+0x190) = -1;
    pm_damage_capture(mod);
    assert(record_find(&g_pm_damage,damage_ui[0],&d) && !d.supp && d.max == 1);

    /* A reused native buffer selects the newest copy; a busy slot is never read. */
    u8 bridge2[0x24] = {0};
    for (u32 i = 0; i < 3; i++) *(void **)(bridge2+0x18+4*i) = damage_ui[i];
    *(void **)(mod+0xC) = bridge2;
    damage_max = 800; *(float *)(mod+0x190) = 42;
    pm_damage_capture(mod);
    assert(record_find(&g_pm_damage,damage_ui[0],&d) && d.supp == 42);
    for (u32 i = 0; i < PM_DAMAGE_SLOTS; i++) if (g_pm_damage_heads[i].key) g_pm_damage_heads[i].seq |= 1;
    assert(!record_find(&g_pm_damage,damage_ui[0],&d));
    memset(g_pm_damage_heads,0,sizeof g_pm_damage_heads);
    model.enemy = 0;
    pm_unit_read(&model,0,unit,keys,0,1);
    assert(model.u[0].morale == 1 && model.u[0].supp == -1);
    /* Calm and never suppressed: zero, not "unknown". The damage tick then supplies the copy. */
    *(u32 *)(damage_ui[0]+0x20) = 0;
    pm_unit_read(&model,0,unit,keys,0,1);
    assert(!model.u[0].morale && !model.u[0].supp && model.u[0].supp_max == 1);
    *(u32 *)(damage_ui[0]+0x20) = 1;
    orig_damage_tick = damage_publish_mock; g_label_redesign = 0; g_panel_redraw = 1;
    hk_damage_tick(mod,mod);
    assert(damage_publishes == 2 && record_find(&g_pm_damage,damage_ui[0],&d) && d.supp == 42);
    memset(g_pm_damage_heads,0,sizeof g_pm_damage_heads);

    /* Full probe runs evict the oldest entry and never inherit its values. */
    u32 h = pointer_hash(bridge2) & (PM_DAMAGE_SLOTS-1);
    g_pm_damage.gen = 100;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h+i)&(PM_DAMAGE_SLOTS-1);
        record_head *e = &g_pm_damage_heads[k];
        e->key = (void *)(0x30000000+16*i); e->gen = 90+i;
        e->alias[0] = (void *)(0x31000000+16*i); g_pm_damage_values[k].supp = 999;
    }
    pm_damage_capture(mod);
    assert(g_pm_damage_heads[h].key == bridge2 && record_find(&g_pm_damage,damage_ui[0],&d) && d.supp == 42);
    assert(!record_find(&g_pm_damage,(void *)0x31000000,&d));
    fixture();
    puts("panel suppression: copied values, stock states, enemy filtering, bridge rotation, reuse and eviction pass");
}

static u32 income_publishes;
static void THISCALL income_publish_mock(void *module) { (void)module; income_publishes++; }
static u32 income_vtable[0x60/4];
static u8 income_ui[3][0x60], income_bridge[0x24], income_mod[0x50];

/* Runs the native 0xC1D9F0 division through the redirect, then formats the shared income. */
static const char *income_shared_text(u32 total, int players, u32 shown_extra, const void *ui)
{
    static char text[16];
    *(u32 *)(income_mod+0x48) = total;
    income_split_hook(income_mod, players);
    u32 share = *(u32 *)(income_mod+0x4C);
    for (u32 i = 0; i < 3; i++) *(u32 *)(income_ui[i]+0x5C) = share;
    g_income_ui = ui;
    u32 format_refs = 1, format[4] = {2,0,(u32)&format_refs,0}, out[4];
    int value = (int)(share + shown_extra);
    assert(income_format_shared(out, format, &value) == out);
    u32 *obj = (u32 *)out[3];
    memcpy(text, (char *)obj[8]+4, slen((char *)obj[8]+4)+1);
    TextDtor(out);
    return text;
}

static void *THISCALL income_module_mock(void *proxy, u32 key)
{ (void)proxy; return key == 1 ? income_ui[0] : 0; }

static void income_split_checks(void)
{
    memset(g_income_split_heads, 0, sizeof g_income_split_heads); g_income_split.gen = 0;
    for (u32 i = 0; i < sizeof income_vtable/4; i++) income_vtable[i] = (u32)income_publish_mock;
    memset(income_mod, 0, sizeof income_mod);
    *(u32 **)income_mod = income_vtable;
    *(void **)(income_mod+0xC) = income_bridge;
    for (u32 i = 0; i < 3; i++) *(void **)(income_bridge+0x18+4*i) = income_ui[i];
    assert(!__builtin_strcmp(income_shared_text(7,2,0,income_ui[0]),"3.5"));
    assert(*(u32 *)(income_mod+0x4C) == 3 && *(u32 *)(income_mod+0x48) == 3 && income_publishes == 1);
    assert(!__builtin_strcmp(income_shared_text(7,2,0,income_ui[2]),"3.5"));   /* any of the bridge's buffers */
    assert(!__builtin_strcmp(income_shared_text(7,2,2,income_ui[1]),"5.5"));   /* stock mode-2 addition kept */
    assert(!__builtin_strcmp(income_shared_text(7,3,0,income_ui[0]),"2.3"));
    assert(!__builtin_strcmp(income_shared_text(8,3,0,income_ui[0]),"2.7"));
    assert(!__builtin_strcmp(income_shared_text(14,2,0,income_ui[0]),"7.0"));
    assert(!__builtin_strcmp(income_shared_text(1,2,0,income_ui[0]),"0.5"));
    assert(!__builtin_strcmp(income_shared_text(199,20,0,income_ui[0]),"10.0")); /* 9.95 rounds up with carry */
    assert(!__builtin_strcmp(income_shared_text(0,0,0,income_ui[0]),"0.0"));   /* no players: native zero */
    assert(!__builtin_strcmp(income_shared_text(7,2,0,income_ui[0]+4),"3.0"));  /* unknown module */
    assert(!__builtin_strcmp(income_shared_text(7,2,0,0),"3.0"));
    /* A UI copy that is behind the sim (different share) keeps the whole number it shows. */
    *(u32 *)(income_mod+0x48) = 9; income_split_hook(income_mod, 2);
    *(u32 *)(income_ui[0]+0x5C) = 3; g_income_ui = income_ui[0];
    { u32 refs = 1, format[4] = {2,0,(u32)&refs,0}, out[4]; int value = 3;
      income_format_shared(out, format, &value);
      assert(!__builtin_strcmp((char *)((u32 *)out[3])[8]+4,"3.0")); TextDtor(out); }
    /* During buffer rotation the last complete set is kept. */
    *(void **)(income_bridge+0x1C) = 0;
    assert(!__builtin_strcmp(income_shared_text(5,2,0,income_ui[1]),"2.5"));
    *(void **)(income_bridge+0x1C) = income_ui[1];
    /* The module lookup redirect remembers what ProdMenu::Update read. */
    g_income_ui = 0;
    patch_begin("income module mock");
    income_mock_at(0x131B2E0, income_module_mock);
    assert(patch_commit());
    assert(income_module_hook((void *)1, 1) == income_ui[0] && g_income_ui == income_ui[0]);
    assert(!income_module_hook((void *)1, 2) && !g_income_ui);
    puts("income: exact shared income captured from the native division, rounded, matched and rejected as expected");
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
    fixture(); fail_protect = 1; /* every redirect must install, or none */
    patch_begin("income protection failure"); install_income();
    assert(!patch_commit()); income_unchanged();
    fixture(); fail_flush = 1;
    patch_begin("income flush failure"); install_income();
    assert(!patch_commit()); income_unchanged();

    fixture();
    for (u32 i = 0; i < sizeof g_income_split_guards/sizeof g_income_split_guards[0]; i++) {
        fixture();
        u32 at = g_income_split_guards[i].at, page = at&~4095u;
        assert(!mprotect((void *)page,4096,PROT_READ|PROT_WRITE));
        *(u8 *)at ^= 1;
        assert(!mprotect((void *)page,4096,PROT_READ|PROT_EXEC));
        patch_begin("income without split"); install_income();
        assert(g_patch_count == 3 && patch_commit());
        for (u32 j = 0; j < 3; j++)
            assert(g_income_calls[j]+5+*(u32 *)(g_income_calls[j]+1) == (u32)income_format);
        assert(!memcmp((void *)INCOME_SPLIT_CALL, executable_image()+INCOME_SPLIT_CALL-WG_IMAGE_BASE, 5));
        assert(!memcmp((void *)INCOME_MODULE_CALL, executable_image()+INCOME_MODULE_CALL-WG_IMAGE_BASE, 5));
    }
    fixture();
    patch_begin("income"); install_income(); assert(g_patch_count == 5 && patch_commit());
    g_income_ui = 0;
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
        assert(fn == (site == 2 ? income_format_shared : income_format));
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
    income_split_checks();
    fixture();
    puts("income: all three calls, signed values, retained text ownership, dependency rejection and rollback pass");
}

/* Each [labels] part off leaves vanilla's element and installs none of its hooks; stun stripes need the crit line. */
static void label_option_checks(void)
{
    fixture();
    orig_crit_build = orig_dmg_label = 0; orig_dmg_unit = 0;
    g_label_redesign = g_label_stun_stripes = 1;
    g_label_tiles = g_label_lock_tile = g_label_crit_line = g_label_morale_ring = 0;
    patch_begin("labels"); install_labels(); assert(patch_commit());
    assert(g_label_redesign && !g_label_stun_stripes);
    assert(!orig_crit_build && !orig_dmg_unit && !orig_dmg_label);
    assert(*(u32 *)(LR_FEEDBACK_VT + 8) == LR_FEEDBACK_DRAW && *(u32 *)(LR_AIM_VT + 8) == LR_AIM_DRAW);
    assert(*(u32 *)(LP_ICON_VT + 8) == LP_ICON_DRAW && *(u32 *)(LR_CRITS_VT + 8) == LR_CRITS_DRAW);
    assert(*(u32 *)(LR_TEXT_VT + 8) == LR_TEXT_DRAW);
    assert(!memcmp((void *)DAMAGE_TICK, executable_image() + DAMAGE_TICK - WG_IMAGE_BASE, 6));
    assert(!memcmp((void *)LR_CRIT_BUILD, executable_image() + LR_CRIT_BUILD - WG_IMAGE_BASE, 5));
    assert(*(u32 *)LP_LABEL_VT == (u32)lr_label_dtor && *(u32 *)(LP_LABEL_VT + 0x14) == (u32)lp_update);
    assert(LP_PLATE_CALL1 + 5 + *(u32 *)(LP_PLATE_CALL1 + 1) == (u32)lp_plate_draw);

    /* The crit line alone: its hook, not the stun ones. */
    fixture();
    orig_crit_build = orig_dmg_label = 0; orig_dmg_unit = 0;
    g_label_crit_line = 1;
    patch_begin("labels"); install_labels(); assert(patch_commit());
    assert(orig_crit_build && !orig_dmg_unit && *(u32 *)(LR_CRITS_VT + 8) == (u32)lr_crits_draw);
    assert(*(u32 *)(LR_TEXT_VT + 8) == (u32)lr_text_draw);   /* ROUT and evacuation move to the line */

    g_label_tiles = g_label_lock_tile = g_label_crit_line = g_label_morale_ring = g_label_stun_stripes = 1;
    fixture();
}

static void THISCALL crit_build_stub(void *mod, void *out) { (void)mod; (void)out; }

/* The sim hook's effect class -> word kind, with the Token overrides for Optical failure and Track / transaxial hit. */
static void label_crit_kind_checks(void)
{
    static const struct { u32 vt, lo, hi; float mult; u32 kind; } c[] = {
        {0x019B2660, 0, 0, 0, 3},                           /* LimitVision: BLIND */
        {0x019B26A8, 0x13793342u, 0xD7u, 0, 3},             /* Optical failure: BLIND, not -ID */
        {0x019B26A8, 0xDE4CD0CAu, 0x35C4u, 0, 10},          /* another ReduceIdentification (Radar malfunctioning): -ID */
        {0x019B25D0, 0x13793346u, 0xD7u, 0.5f, 2},          /* Track / transaxial hit: TURRET, not SLOW */
        {0x019B25D0, 0xDE4CD087u, 0x35C4u, 0.5f, 1},        /* helicopter Transaxial hit: SLOW */
        {0x019B25D0, 0x13793348u, 0xD7u, 0, LR_CRIT_IMMOB}, /* Lost track / transaxial broke: IMMOB */
    };
    enum { N = sizeof c / sizeof c[0] };
    u8 *mod = calloc(1, 0x100), *eff = calloc(N, 0x40);
    u32 *list = calloc(N, 8);
    assert(mod && eff && list && heap_ptr(mod) && heap_ptr(eff) && heap_ptr(list));
    for (u32 i = 0; i < N; i++) {
        u8 *e = eff + 0x40 * i;
        *(u32 *)e = c[i].vt; *(u32 *)(e + 0x18) = c[i].lo; *(u32 *)(e + 0x1C) = c[i].hi;
        *(u32 *)(e + 0x20) = 100 + i; memcpy(e + 0x2C, &c[i].mult, 4);
        list[2 * i + 1] = (u32)e;
    }
    *(u32 **)(mod + 0x7C) = list; *(u32 *)(mod + 0x80) = N;
    lr_fn_2 saved = orig_crit_build;
    orig_crit_build = crit_build_stub;
    memset((void *)g_lr_crit_kind, 0, sizeof g_lr_crit_kind);
    lr_crit_build(mod, 0);
    for (u32 i = 0; i < N; i++) assert(g_lr_crit_kind[100 + i] == c[i].kind);
    assert(!__builtin_strcmp(lr_crit_word[10], "-ID"));
    orig_crit_build = saved;
    memset((void *)g_lr_crit_kind, 0, sizeof g_lr_crit_kind);
    free(mod); free(eff); free(list);
}

/* The crit line's words: evacuation alone in white, else ROUT / STUNROUT first in red, then crit words in red, or
 * orange for those that only hamper the unit. */
static void label_line_checks(void)
{
    static u8 l[0x200];
    static u32 crits[4 * 3];
    char text[LR_LINE_MAX][24];
    u32 col[LR_LINE_MAX];
    memset(l, 0, sizeof l); memset((void *)g_lr_crit_kind, 0, sizeof g_lr_crit_kind);
    g_lr_crit_kind[5] = 1; g_lr_crit_kind[6] = LR_CRIT_IMMOB; g_lr_crit_kind[7] = 1;
    u32 e[3][4] = {{5, 0, 0, 0}, {6, 0, 0, 0}, {7, 0, 0, 0}};
    float t = 22.2f; memcpy(&e[0][2], &t, 4); e[0][3] = 1;   /* SLOW, 23 s left */
    memcpy(crits, e, sizeof e);
    *(u32 *)(l + LP_L_CRITS) = 3 | 0x08000000; *(u32 **)(l + LP_L_CRITS + 4) = crits;

    int stripes = g_label_stun_stripes;
    g_label_stun_stripes = 0;   /* without stripes, ROUT / STUNROUT go on the line */
    assert(lr_line_text(l, text, col) == 2 && col[0] == GP_TEXT_3 && col[1] == GP_TEXT_6);   /* SLOW orange, IMMOB red */
    assert(!__builtin_strcmp(text[0], "SLOW 23s") && !__builtin_strcmp(text[1], "IMMOB"));   /* the second SLOW folds into the first */
    l[LR_L_ROUTED] = 1;
    assert(lr_line_text(l, text, col) == 3 && !__builtin_strcmp(text[0], "ROUT") && !__builtin_strcmp(text[1], "SLOW 23s"));
    assert(col[0] == GP_TEXT_6 && col[1] == GP_TEXT_3 && col[2] == GP_TEXT_6);
    l[LR_L_STUNNED] = 1;
    assert(lr_line_text(l, text, col) == 3 && !__builtin_strcmp(text[0], "STUNROUT"));
    *(u32 *)(l + LP_L_CRITS) = 0;
    assert(lr_line_text(l, text, col) == 1 && !__builtin_strcmp(text[0], "STUNROUT"));   /* routed with no crits */
    g_label_stun_stripes = 1;   /* with stripes, rout is on the plate instead */
    assert(lr_line_text(l, text, col) == 0);
    *(u32 *)(l + LP_L_CRITS) = 3 | 0x08000000;
    assert(lr_line_text(l, text, col) == 2 && !__builtin_strcmp(text[0], "SLOW 23s"));
    *(u32 *)(l + LP_L_CRITS) = 0;
    l[LR_L_ROUTED] = l[LR_L_STUNNED] = 0;
    assert(lr_line_text(l, text, col) == 0);

    /* Stripes: stunned white with the timer; ROUT and STUNROUT red at full width. */
    float f; u32 sc;
    assert(!lr_stripes(l, 0.5f, &f, &sc));
    l[LR_L_STUNNED] = 1;
    assert(lr_stripes(l, 0.5f, &f, &sc) && f == 0.5f && sc == GP_BLOCK_21);
    assert(lr_stripes(l, -1, &f, &sc) && f == 1);   /* no stun record yet: full */
    l[LR_L_ROUTED] = 1;
    assert(lr_stripes(l, 0.25f, &f, &sc) && f == 1 && sc == 0xFF54544Bu);
    l[LR_L_STUNNED] = 0;
    assert(lr_stripes(l, -1, &f, &sc) && f == 1 && sc == 0xFF54544Bu);
    g_label_stun_stripes = 0;
    assert(!lr_stripes(l, -1, &f, &sc));
    l[LR_L_ROUTED] = 0;

    static const char *const evac[5] = {0, "BINGO", "WINCHESTER", "CRIT", "EVAC"};
    *(u32 *)(l + LP_L_CRITS) = 3 | 0x08000000; l[LR_L_ROUTED] = 1;
    for (u32 r = 1; r <= 4; r++) {
        *(u32 *)(l + LR_L_EVAC) = r;
        assert(lr_line_text(l, text, col) == 1 && col[0] == GP_TEXT_15 && !__builtin_strcmp(text[0], evac[r]));
    }
    *(u32 *)(l + LR_L_EVAC) = 5;   /* 5 or more: no evacuation */
    assert(lr_line_text(l, text, col) == 3 && col[0] == GP_TEXT_6 && col[1] == GP_TEXT_3);

    /* The status slot with the crit line: evacuation and ROUT always hidden; STUNNED only without stripes. */
    for (g_label_stun_stripes = 0; g_label_stun_stripes < 2; g_label_stun_stripes++) {
        assert(lr_status_hidden(LR_TEXT_EVAC, 1, 0, 0) && lr_status_hidden(LR_TEXT_STATUS, 1, 1, 1));
        assert(lr_status_hidden(LR_TEXT_STATUS, 1, 0, 0));   /* stale text after recovery */
        assert(lr_status_hidden(LR_TEXT_STATUS, 1, 0, 1) == g_label_stun_stripes);
        assert(!lr_status_hidden(LR_TEXT_EVAC, 0, 0, 0));
        assert(lr_status_hidden(LR_TEXT_STATUS, 0, 1, 0) == g_label_stun_stripes);   /* rout: red stripes */
        assert(lr_status_hidden(LR_TEXT_STATUS, 0, 0, 1) == g_label_stun_stripes);
    }
    g_label_stun_stripes = stripes;
    memset((void *)g_lr_crit_kind, 0, sizeof g_lr_crit_kind);
}

static void panel_texture_dependency_checks(void)
{
    /* Reject a different native drawer layout/call before enabling texture submission. */
    const u32 sites[] = {0x11F931A, 0x11F982F, 0x11F98B6};
    fixture(); g_pi_size = 0; g_pi_draw = 0;
    install_panel_textures();
    assert(g_pi_size && g_pi_draw);
    for (u32 i = 0; i < sizeof sites / sizeof sites[0]; i++) {
        fixture(); g_pi_size = 0; g_pi_draw = 0;
        u32 page = sites[i] & ~4095u;
        assert(!mprotect((void *)page,4096,PROT_READ|PROT_WRITE));
        *(u8 *)sites[i] ^= 1;
        assert(!mprotect((void *)page,4096,PROT_READ|PROT_EXEC));
        install_panel_textures();
        assert(!g_pi_size && !g_pi_draw);
    }
    fixture();
    puts("panel textures: native drawer layout and submission dependency rejection pass");
}

static int follow_native_calls, follow_native_consumed;
static short WINAPI follow_held_key(int key)
{ return key == 0xA4 ? (short)0x8000 : 0; }
static void THISCALL follow_native_input(void *root, void *input, u8 *event)
{
    (void)root; (void)input; follow_native_calls++;
    if (follow_native_consumed) event[0x33] = 1;
}

/* A feature switched off in the middle of a match hands back what it replaced. */
static int off_native_draws, off_icon_draws, off_children, off_sounds, off_hq, off_spaces;
static void THISCALL off_main_draw(void *root, void *ctx) { (void)root; (void)ctx; assert(!g_rh_replacing); off_native_draws++; }
static void THISCALL off_children_draw(void *w, void *ctx) { (void)w; (void)ctx; off_children++; }
static void THISCALL off_icon_draw(void *w, void *ctx) { (void)w; (void)ctx; off_icon_draws++; }
static void THISCALL off_sound(void *hud, void *key) { (void)hud; (void)key; off_sounds++; }
static int THISCALL off_hq_mock(void *m, void *a, void *b, void *c, void *d, int e, void *f)
{ (void)m; (void)a; (void)b; (void)c; (void)d; (void)f; assert(e == 5); off_hq++; return 7; }
static void THISCALL off_space(void *history) { (void)history; off_spaces++; }
static void feature_off_checks(void)
{
    fixture();
    patch_begin("feature off mocks");
    income_mock_at(LR_CRITICON_DRAW,off_icon_draw); income_mock_at(0x10C4B90,off_children_draw);
    income_mock_at(0xA954B0,off_hq_mock);
    assert(patch_commit());
    /* Merged labels' stun icon: ours to hide only while the stripes show it. */
    static u8 icon[LR_CRITICON_KIND+4];
    *(u32 *)(icon+LR_CRITICON_KIND) = LR_CRITICON_STUN;
    g_label_redesign = 1; lr_criticon_draw(icon,0); assert(!off_icon_draws);
    g_label_redesign = 0; lr_criticon_draw(icon,0); assert(off_icon_draws == 1);
    g_label_redesign = 1; g_label_stun_stripes = 0; lr_criticon_draw(icon,0); assert(off_icon_draws == 2); g_label_stun_stripes = 1;
    g_label_crit_line = 0; lr_criticon_draw(icon,0); assert(off_icon_draws == 3); g_label_crit_line = 1;
    /* The game's sounds, HQ speech and Space. */
    events_key_original = off_sound; events_space_original = off_space;
    g_events_active = 1;
    events_silent_key(0,0); events_space(0); assert(!events_no_hq(0,0,0,0,0,5,0));
    assert(!off_sounds && !off_spaces && !off_hq);
    feature_disable(WF_RAIL);   /* the log goes with the rail */
    events_silent_key(0,0); events_space(0); assert(events_no_hq(0,0,0,0,0,5,0) == 7);
    assert(off_sounds == 1 && off_spaces == 1 && off_hq == 1);
    /* The rail: the native draw runs once, and nothing is replaced. */
    fn_panel_draw saved_draw = rh_main_draw; rh_input_fn saved_input = rh_main_input;
    rh_main_draw = off_main_draw; rh_main_input = follow_native_input; follow_native_consumed = 0;
    g_feature_off[WF_RAIL] = 1; g_rh_visible = g_rh_pressed = 1;
    rh_draw_main(0,0);
    assert(off_native_draws == 1 && !off_children && !g_rh_visible && !g_rh_pressed);
    /* The same when the player switches it off. */
    int had_rail = g_rail_redraw;
    g_feature_off[WF_RAIL] = 0; g_rail_redraw = 0; g_rh_visible = g_rh_pressed = 1;
    rh_draw_main(0,0);
    assert(off_native_draws == 2 && !off_children && !g_rh_visible && !g_rh_pressed);
    g_rail_redraw = had_rail; g_feature_off[WF_RAIL] = 1;
    /* The bottom panel: with it off the game draws its own, and no click of ours is left behind. */
    fn_panel_draw saved_panel = orig_panel_draw; int had_panel = g_panel_redraw;
    orig_panel_draw = off_main_draw; g_panel_redraw = 0; g_pl_hits.shown = 1; g_wb_ncontrol = 1;
    hk_panel_draw(0,0);
    assert(off_native_draws == 3 && !g_pl_hits.shown && !g_wb_ncontrol);
    orig_panel_draw = saved_panel; g_panel_redraw = had_panel;
    /* The bottom panel still gets its input: the mouse for hover, and presses on its weapon cells. */
    u8 event[0x40] = {0};
    *(float *)(event+0x20) = 150; *(float *)(event+0x24) = 60; *(int *)(event+0x38) = 1;
    static u8 panel[P_SHOWN+4]; panel[P_SHOWN] = 1;
    g_wb_actions_enabled = g_pl_hits.shown = 1; g_wb_panel = panel; g_wb_tick = GetTickCount();
    g_wb_ncontrol = 1; memset(&g_wb_control[0],0,sizeof g_wb_control[0]); pl_set(g_wb_control[0].r,100,50,200,70);
    g_ui_mouse_ok = 0;
    rh_input_main(0,0,event);
    assert(event[0x33] && g_ui_mouse_ok && g_ui_mouse[0] == 150);
    /* With the panel off as well, nothing of ours takes the press. */
    g_feature_off[WF_PANEL] = 1; event[0x33] = 0; rh_input_main(0,0,event); assert(!event[0x33]);
    g_feature_off[WF_RAIL] = g_feature_off[WF_PANEL] = 0;
    g_wb_actions_enabled = g_pl_hits.shown = g_wb_ncontrol = 0; g_wb_panel = 0;
    rh_main_draw = saved_draw; rh_main_input = saved_input;
    fixture();
    puts("features off mid-match: stun icon, sounds, HQ, Space, native HUD and panel input pass");
}

/* The native widgets, then the ruler, as in rh_input_main; whether the event was taken. */
static int rh_input_ours_off(u8 *event)
{
    follow_native_input(0,0,event);
    rh_rule_input(event);
    return event[0x33];
}
static void los_root_input_checks(void)
{
    /* Click tracking must work with both replacement HUDs disabled. */
    fixture(); g_los_overlay = 1; g_panel_redraw = g_rail_redraw = g_rh_input_ok = 0;
    patch_begin("standalone LOS root input"); install_rail();
    assert(g_patch_count == 1 && patch_commit() && g_rh_input_ok);
    assert(*(u32 *)(RH_MAIN_VT+12) == (u32)rh_input_main);
    rh_input_fn saved_input = rh_main_input;
    rh_main_input = follow_native_input;
    g_los_battle = (void *)1;
    g_los_key_state = follow_held_key; g_los_controls = LOS_CONTROL_HELD | LOS_CONTROL_MESH;
    g_rh_visible = g_wb_actions_enabled = 0;
    u8 event[0x40] = {0};
    *(int *)(event+0x38) = 1;
    rh_input_main(0,0,event);
    assert(follow_native_calls == 1 && (los_controls_raw() & LOS_FOLLOW_CLICK));
    assert(los_controls_raw() & LOS_CONTROL_FOLLOW_MOUSE);
    /* Native UI consumption is observed after forwarding, with no event edits
     * by LoS; a consumed press leaves tracking alone. A release and a right
     * press do not publish a left click. */
    g_los_controls = LOS_CONTROL_HELD | LOS_CONTROL_MESH;
    follow_native_consumed = 1;
    rh_input_main(0,0,event);
    assert(follow_native_calls == 2 && event[0x33] &&
           !(los_controls_raw() & (LOS_FOLLOW_CLICK | LOS_CONTROL_FOLLOW_MOUSE)));
    *(int *)(event+0x38) = 2; rh_input_main(0,0,event);
    *(int *)(event+0x38) = 0; *(int *)(event+0x3C) = 1; rh_input_main(0,0,event);
    assert(follow_native_calls == 4 && !(los_controls_raw() & LOS_FOLLOW_CLICK));
    /* The ruler: free presses are its points and stop there, a drag gives both, the HUD's stay the HUD's, right clicks
     * and plain movement pass. Off, or with the rail gone, it takes nothing. */
#define ruler(b,x,ui) (memset(event,0,sizeof event), *(int *)(event+0x38) = (b), *(float *)(event+0x20) = (x), \
        follow_native_consumed = (ui), rh_input_ours_off(event))
    g_los_controls = 0; g_rule_on = 1; g_rh_visible = 1;
    u32 marks = g_rule_marks;
    assert(ruler(1,100,0) && g_rule_marks == marks+1 && g_ui_mouse_field);
    assert(ruler(2,103,0) && g_rule_marks == marks+1);
    assert(!ruler(0,200,0) && ruler(1,200,0) && ruler(2,400,0) && g_rule_marks == marks+3);
    ruler(1,100,1); assert(g_rule_marks == marks+3 && !g_ui_mouse_field);
    ruler(2,900,0); assert(g_rule_marks == marks+3 && !event[0x33]);
    memset(event,0,sizeof event); *(int *)(event+0x3C) = 1; rh_rule_input(event); assert(!event[0x33]);
    g_rule_on = 0; assert(!ruler(1,100,0) && g_rule_marks == marks+3);
    g_rule_on = 1; g_rh_visible = 0; assert(!ruler(1,100,0)); g_rule_on = 0;
#undef ruler
    /* Drawing: a free press starts a stroke and stops there, its release ends it wherever; the HUD's stay the HUD's. */
#define draws(b,ui) (memset(event,0,sizeof event), *(int *)(event+0x38) = (b), follow_native_consumed = (ui), \
        rh_input_ours_off(event), rh_draw_input(event), (int)event[0x33])
    g_sk_on = 1; g_rh_visible = 1;
    u32 presses = g_sk_press;
    assert(draws(1,0) && g_sk_down && g_sk_press == presses+1);
    assert(!draws(0,0) && g_sk_down);
    draws(2,1); assert(!g_sk_down);
    draws(1,1); assert(!g_sk_down && g_sk_press == presses+1);
    assert(!draws(2,0));
    draws(1,0); assert(g_sk_down); g_rh_visible = 0; assert(!draws(0,0) && !g_sk_down); g_rh_visible = 1;
    /* one of the two tools at a time; the toolbox's buttons */
    g_rule_on = 1; g_sk_on = 0; rh_action(RH_DRAW); assert(g_sk_on && !g_rule_on);
    rh_action(RH_MARKER); rh_action(RH_INK0+3); assert(g_sk_tool == SK_MARKER && g_sk_ink == 3);
    { u32 undo = g_sk_undo, clear = g_sk_clear; rh_action(RH_UNDO); rh_action(RH_CLEAR); assert(g_sk_undo == undo+1 && g_sk_clear == clear+1); }
    rh_action(RH_RULER); assert(g_rule_on && !g_sk_on); rh_action(RH_RULER);
    /* width and opacity are those of the tool in use, and stop at their ends */
    g_sk_tool = SK_MARKER; rh_action(RH_THICK); rh_action(RH_FAINT); assert(g_draw_width[1] == 125 && g_draw_opacity[1] == 40 && g_draw_width[0] == 100);
    g_sk_tool = SK_PEN; for (int i = 0; i < 30; i++) { rh_action(RH_THIN); rh_action(RH_STRONG); } assert(g_draw_width[0] == 50 && g_draw_opacity[0] == 100);
    g_draw_width[0] = g_draw_width[1] = 100; g_draw_opacity[0] = 95; g_draw_opacity[1] = 45;
    /* the shortcuts: only with DRAW on, Ctrl and without Alt; the release of a taken press is taken too */
    { u32 undo = g_sk_undo, redo = g_sk_redo;
    g_sk_on = 0; assert(!sk_key(4,'Z',2) && !sk_key(0x10,'Z',2)); g_sk_on = 1;
    assert(!sk_key(4,'Z',0) && !sk_key(0x10,'Z',0) && !sk_key(4,'Z',6) && !sk_key(4,'W',2) && g_sk_undo == undo);
    assert(sk_key(4,'Z',2) && sk_key(8,'Z',2) && g_sk_undo == undo+2 && sk_key(8,'Z',0) && sk_key(0x10,'Z',0) && !sk_key(0x10,'Z',0));
    assert(sk_key(4,'Z',3) && sk_key(0x10,'Z',3) && g_sk_redo == redo+1 && g_sk_undo == undo+2); }
    g_sk_on = 1; live_apply(); assert(g_sk_on); g_rail_draw = 0; live_apply(); assert(!g_sk_on); g_rail_draw = 1;
    g_sk_tool = g_sk_ink = 0; g_rh_visible = 0;
#undef draws
    follow_native_consumed = 0;
    g_los_controls = 0; rh_main_input = saved_input;
    fixture();
    puts("LOS root input: standalone hook, native forwarding, UI consumption and mouse transitions pass");
}

/* The options page: its hooks run for real over a made-up page, container and style; the game functions they reach are
 * replaced by the mocks below. */
static u32 st_native_draws, st_native_inputs, st_native_buttons, st_fills;
static void THISCALL st_mock_draw(void *w, void *ctx) { (void)w; assert(ctx); st_native_draws++; }
static void THISCALL st_mock_input(void *w, void *in, u8 *event) { (void)w; (void)in; (void)event; st_native_inputs++; }
static void THISCALL st_mock_button(void *l, void *b, u32 id) { (void)l; (void)b; (void)id; st_native_buttons++; }
static void THISCALL st_mock_fill(void *drawer, void *ctx, const float *r, const u8 *c, int layer)
{ (void)drawer; (void)ctx; (void)r; (void)c; assert(layer == -1); st_fills++; }
static u32 st_wavs; static char st_wav[300];
static int WINAPI st_mock_wav(const char *p, void *m, u32 f) { (void)m; (void)f; st_wavs++; strcpy(st_wav,p); return 1; }
static float THISCALL st_mock_scale(void *so) { (void)so; return 1; }

static void divert(u32 at, void *to)
{
    u32 page = at&~4095u;
    assert(!mprotect((void *)page,8192,PROT_READ|PROT_WRITE|PROT_EXEC));
    *(u8 *)at = 0xE9; *(u32 *)(at+1) = (u32)to-at-5;
}

static void st_mouse(u8 *w, const float *r, int phase, int modal)
{
    u8 event[0x40] = {0};
    *(float *)(event+0x20) = (r[0]+r[2])/2+277; *(float *)(event+0x24) = (r[1]+r[3])/2+283;   /* on the screen */
    *(int *)(event+0x38) = phase; event[0x2C] = (u8)modal;
    ((st_input_fn)(*(void ***)w)[3])(w,0,event);
}
static void st_click(u8 *w, const float *r) { st_mouse(w,r,1,0); st_mouse(w,r,2,0); }
/* A move to page coordinates with the button held or not, or the release there; and the wheel over a rectangle. */
static void st_move(u8 *w, float x, float y, int phase, int held)
{
    u8 event[0x40] = {0};
    *(float *)(event+0x20) = x+277; *(float *)(event+0x24) = y+283;
    *(int *)(event+0x38) = phase; event[0x2E] = (u8)held;
    ((st_input_fn)(*(void ***)w)[3])(w,0,event);
}
static int st_turn(u8 *w, const float *r, int wheel)
{
    u8 event[0x40] = {0};
    *(float *)(event+0x20) = (r[0]+r[2])/2+277; *(float *)(event+0x24) = (r[1]+r[3])/2+283; *(int *)(event+0x28) = wheel;
    ((st_input_fn)(*(void ***)w)[3])(w,0,event);
    return *(int *)(event+0x28);
}
static void st_frame(u8 *w) { static u8 ctx[0x80]; ((fn_panel_draw)(*(void ***)w)[2])(w,ctx); }

static void options_page_checks(void)
{
    g_pf_baked = -1;      /* choosing the font on the page must not go looking for its file here */
    fixture();
    patch_begin("options page"); install_settings(); assert(g_patch_count == 2*ST_PAGES+1 && patch_commit());
    for (u32 i = 0; i < ST_PAGES; i++)
        assert(*(u32 *)(g_st_pages[i].vt+8) == (u32)st_page_draw && *(u32 *)(g_st_pages[i].vt+12) == (u32)st_page_input);
    assert(*(u32 *)ST_LISTENER_VT == (u32)st_menu_button);
    divert(0x1243220,(void *)st_mock_draw); divert(0x1243410,(void *)st_mock_draw);
    divert(0x10D4780,(void *)st_mock_input); divert(0x10C5290,(void *)st_mock_input);
    divert(ST_LISTENER,(void *)st_mock_button); divert(0x10DF610,(void *)st_mock_fill);
    /* the style's scale object needs a vtable inside the image: borrow an entry of the replaced listener's jump table */
    u32 vt = 0x1238FFC;
    assert(!mprotect((void *)(vt&~4095u),4096,PROT_READ|PROT_WRITE|PROT_EXEC));
    *(u32 *)vt = (u32)st_mock_scale;
    static u8 top[0x100], page[2][0x154], container[0x20], res[0x74], guide[0x14], parts[0x20], drawer[0x10];
    static u32 so, style;
    so = vt; style = (u32)guide;
    *(void **)(guide+0x10) = parts; *(void **)(parts+0x10) = drawer; *(void **)(parts+0x1C) = &so;
    *(void **)(res+0x70) = &style; *(void **)(container+0x1C) = res;
    /* page -> the picture's container -> its place on the screen -> the whole UI, as the game logged them */
    static u8 box[0x100], place[0x100];
    float screen_r[4] = {0,0,1920,1200}, box_r[4] = {0,0,919,725}, place_r[4] = {277,283,1196,1008};
    memcpy(top+0x14,screen_r,16); memcpy(box+0x14,box_r,16); memcpy(place+0x14,place_r,16);
    *(u32 *)box = ST_OFFSCREEN_VT; *(void **)(box+8) = place+0x54; *(void **)(place+8) = top+0x54;
    int batch = g_panel_batch; g_panel_batch = 0;
    g_panel_scale = 125; g_panel_detail_always = 0; g_minimap_compass = 1;
    st_remember("BOMBARD_.ttf",-1);
    u32 scale = 0, detail = 0, compass = 0, font = 0;
    for (u32 i = 0; i < ST_ROWS; i++) {
        if (!strcmp(g_st_rows[i].key,"scale")) scale = i;
        if (!strcmp(g_st_rows[i].key,"fire_detail")) detail = i;
        if (!strcmp(g_st_rows[i].key,"compass")) compass = i;
        if (!strcmp(g_st_rows[i].key,"font")) font = i;
    }
    for (u32 k = 0; k < ST_PAGES; k++) {
        u8 *w = page[0];
        memset(w,0,sizeof page[0]);
        *(u32 *)w = g_st_pages[k].vt; *(void **)(w+8) = box+0x54; *(void **)(w+g_st_pages[k].container) = container;
        float r[4] = {0,0,919,725}; memcpy(w+0x14,r,sizeof r);
        memset(&g_st,0,sizeof g_st);
        st_native_draws = st_native_inputs = st_native_buttons = st_fills = 0;
        st_frame(w); assert(st_native_draws == 1 && st_fills && g_st.drawn && !g_st.open);
        assert(g_st.at[0] == 277 && g_st.at[1] == 283 && g_st.l.tab[0] > 28 && g_st.l.tab[1] >= 28 && g_st.l.tab[2] <= 891);
        st_mouse(w,r,0,0); assert(st_native_inputs == 1);            /* closed: the page works as before */
        st_mouse(w,g_st.l.tab,1,1); st_mouse(w,g_st.l.tab,2,1);      /* a modal window has the mouse */
        assert(!g_st.open);
        u32 inputs = st_native_inputs;
        st_click(w,g_st.l.tab); assert(g_st.open && st_native_inputs == inputs);
        st_mouse(w,r,1,0); assert(st_native_inputs == inputs);       /* open, not drawn yet: nothing gets through */
        st_frame(w); assert(st_native_draws == 1 && g_st.drawn && g_st.l.open);
        assert(g_st.l.body[0] >= 28 && g_st.l.body[1] >= 28 && g_st.l.body[2] <= 891 && g_st.l.body[3] <= 697);
        /* the page on the screen itself: no offset, no frame around it */
        float seen[4], at[2];
        *(void **)(w+8) = top+0x54; assert(st_visible(w,1,seen,at) && !at[0] && !at[1] && seen[2] == 1920 && seen[3] == 1200);
        *(void **)(w+8) = box+0x54;
        /* a slider: nothing changes until it is let go, wherever that is; touch events in between do not move it */
        assert(g_st.l.s > 1.3f && g_st.l.scrolls > 0);
        for (int n = 0; n < 9; n++) st_turn(w,g_st.l.body,-120);
        const float *slide = g_st.l.track[scale]; assert(slide[2] > 0);
        saved[1][0] = 0;
        st_mouse(w,slide,1,0); assert(g_st.drag == ST_TRACK0+(int)scale);
        st_move(w,slide[2]+300,slide[1],0,1); assert(g_st.drag_step == 25 && g_panel_scale == 125 && !saved[1][0] && g_st.row == (int)scale);
        st_move(w,0,0,0,0); assert(g_st.drag_step == 25);
        st_frame(w); st_move(w,slide[2]+300,900,2,0); assert(!g_st.drag && g_panel_scale == 200 && !strcmp(saved[1],"scale") && !strcmp(saved[2],"200"));
        st_mouse(w,slide,1,0); st_move(w,-50,0,2,0); assert(g_panel_scale == 75 && !strcmp(saved[2],"75"));
        g_panel_scale = 125;
        /* a modal window ends a drag without a change */
        st_mouse(w,slide,1,0); st_mouse(w,slide,0,1); assert(!g_st.drag && g_panel_scale == 125);
        st_click(w,g_st.l.up[scale]); assert(g_panel_scale == 130 && !strcmp(saved[0],"panel") && !strcmp(saved[1],"scale") && !strcmp(saved[2],"130"));
        st_click(w,g_st.l.down[scale]); assert(g_panel_scale == 125 && !strcmp(saved[2],"125") && !g_st.unsaved);
        st_click(w,g_st.l.down[font]); assert(!strcmp(saved[1],"font") && !saved[2][0]);
        st_click(w,g_st.l.up[font]); assert(!strcmp(saved[2],"BOMBARD_.ttf"));
        for (int n = 0; n < 9; n++) st_turn(w,g_st.l.body,120);
        /* a ready-made one sets and saves all its parts, and is shown as chosen; the first puts them back */
        {
            u32 keep[ST_PRESET_PARTS]; for (u32 k = 0; k < ST_PRESET_PARTS; k++) keep[k] = *g_st_presets[k].value;
            saved[1][0] = 0; st_click(w,g_st.l.cell[2]); st_frame(w);
            assert(g_st_preset == 2 && g_los_precision == LOS_MEDIUM && g_los_pictures == 30 && g_los_range_m == 3500 && g_los_threads == 1 && !g_orders_always && saved[1][0]);
            st_click(w,g_st.l.cell[0]); st_frame(w); assert(g_st_preset == 0 && g_los_precision == LOS_HIGH && g_los_pictures == 100 && g_orders_always);
            saved[1][0] = 0; st_click(w,g_st.l.cell[0]); assert(!saved[1][0]);      /* nothing to change */
            for (u32 k = 0; k < ST_PRESET_PARTS; k++) *g_st_presets[k].value = keep[k];
            st_frame(w);
        }
        /* The Developer tab: what only it allows goes when it is switched off, and dui.ini gets what is in effect. */
        {
            u32 keep[2] = {g_los_range_m,g_los_threads}, tab = (u32)st_row_by((u32 *)&g_dev_tab);
            g_los_range_m = 2500; g_los_threads = 4; g_dev_tab = 1; st_frame(w);
            for (int n = 0; n < 9; n++) st_turn(w,g_st.l.body,-120);
            st_frame(w); st_click(w,g_st.l.up[tab]);
            assert(!g_dev_tab && g_los_range_m == 3500 && g_los_threads == 1 && !strcmp(saved[1],"threads") && !strcmp(saved[2],"1"));
            st_frame(w); for (int n = 0; n < 9; n++) st_turn(w,g_st.l.body,-120);
            st_frame(w); saved[1][0] = 0; st_click(w,g_st.l.up[tab]); assert(g_dev_tab && g_los_threads == 1 && !strcmp(saved[1],"threads"));
            for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].kind != ST_SOUND) g_st_default[i] = *st_value(i);
            g_los_threads = 3; g_st_default[tab] = 0; st_reset_tab(); assert(!g_dev_tab && g_los_threads == 1);
            g_los_range_m = keep[0]; g_los_threads = keep[1]; g_dev_tab = 0;
            st_frame(w); for (int n = 0; n < 9; n++) st_turn(w,g_st.l.body,120);
            st_frame(w);
        }
        /* a main switch's name on START opens its tab */
        u32 panel_row = (u32)st_row_of(ST_START,1); float name[4] = {g_st.l.row[panel_row][0],g_st.l.row[panel_row][1],g_st.l.row[panel_row][0]+20,g_st.l.row[panel_row][3]};
        st_click(w,name); assert(g_st.sub == ST_PANELS); st_frame(w); assert(g_st.l.shown == ST_PANELS && g_st.l.row[detail][2] > 0);
        /* RESET THIS TAB: two clicks on it, and nothing in between; only this tab's settings, each into dui.ini */
        for (u32 i = 0; i < ST_ROWS; i++) if (g_st_rows[i].kind != ST_SOUND) g_st_default[i] = *st_value(i);
        g_st_default[detail] = 1; g_st_default[scale] = 150; saved[1][0] = 0;
        st_click(w,g_st.l.defaults); assert(g_st_sure && !g_panel_detail_always && !saved[1][0]);
        st_click(w,g_st.l.sub[ST_PANELS]); st_frame(w); assert(!g_st_sure);
        st_click(w,g_st.l.defaults); st_click(w,g_st.l.defaults);
        assert(!g_st_sure && g_panel_detail_always == 1 && g_panel_scale == 125 && !strcmp(saved[1],"fire_detail") && !strcmp(saved[2],"1"));
        st_click(w,g_st.l.defaults); assert(!g_st_sure);      /* nothing left to reset */
        g_st_default[detail] = 0; g_panel_detail_always = 0; g_st_default[scale] = 125;
        /* the wheel: three rows a notch, cleared, and only over our page; fine wheels add up */
        assert(!g_st.l.scroll && !st_turn(w,g_st.l.body,-120) && g_st.l.scroll == 3 && !g_st.l.row[detail][2]);
        st_turn(w,g_st.l.body,-20); assert(g_st.l.scroll == 3); st_turn(w,g_st.l.body,-20); assert(g_st.l.scroll == 4);
        assert(st_turn(w,(float[4]){-90,-90,-80,-80},120) == 120 && g_st.l.scroll == 4);
        for (int n = 0; n < 9; n++) st_turn(w,g_st.l.body,-120);
        assert(g_st.l.scroll == g_st.l.scrolls); st_frame(w); assert(g_st.l.scroll == g_st.l.scrolls);
        st_turn(w,g_st.l.body,120); assert(g_st.l.scroll == g_st.l.scrolls-3);
        /* the bar: dragged to both ends */
        st_mouse(w,g_st.l.thumb,1,0); assert(g_st.drag == ST_SCROLL);
        st_move(w,0,5000,0,1); assert(g_st.l.scroll == g_st.l.scrolls);
        st_move(w,0,-5000,2,0); assert(!g_st.drag && !g_st.l.scroll);
        assert(st_native_inputs == inputs);
        save_works = 0; st_click(w,g_st.l.up[detail]); assert(g_panel_detail_always == 1 && !strcmp(saved[1],"fire_detail") && g_st.unsaved);
        save_works = 1; st_click(w,g_st.l.up[detail]); assert(!g_panel_detail_always && !g_st.unsaved);
        /* a feature with hooks: saved, and off and on again at once; one that could not be installed stays off */
        for (u32 i = 0; i < ST_ROWS; i++) g_live_ok[i] = g_st_rows[i].when == ST_HOOKED && *g_st_rows[i].value;
        for (int n = 0; n < 40 && !g_st.l.row[compass][2]; n++) st_turn(w,g_st.l.body,-40);
        st_click(w,g_st.l.up[compass]); assert(!g_minimap_compass && !strcmp(saved[1],"compass") && !strcmp(saved[2],"0"));
        st_click(w,g_st.l.up[compass]); assert(!strcmp(saved[2],"1") && g_minimap_compass == 1);
        g_live_ok[compass] = 0; st_click(w,g_st.l.up[compass]); st_click(w,g_st.l.up[compass]); assert(!strcmp(saved[2],"1") && !g_minimap_compass);
        g_live_ok[compass] = 1; live_apply(); assert(g_minimap_compass == 1);
        for (int n = 0; n < 9; n++) st_turn(w,g_st.l.body,120);
        assert(!g_st.l.scroll);
        /* another sub-tab; nothing gets through before its first draw */
        st_click(w,g_st.l.sub[ST_LOG]); assert(g_st.open && g_st.sub == ST_LOG && g_st.l.shown == ST_PANELS);
        st_mouse(w,r,1,0); assert(st_native_inputs == inputs);
        st_frame(w); assert(g_st.l.shown == ST_LOG && !g_st.l.up[scale][2]);
        /* ARROWS: a click opens one, or all; its cells are chosen and saved, each arrow a whole line in dui.ini; RESET brings all back */
        ln_defaults(g_ln);
        st_click(w,g_st.l.sub[ST_ARROWS]); st_frame(w); assert(g_st.l.shown == ST_ARROWS && !g_ln_open);
        u32 fast = 0, all = 0; while (g_st_rows[fast].value != &g_ln[LN_FAST].style) fast++; while (g_st_rows[all].value != &g_ln_all) all++;
        saved[1][0] = 0; st_click(w,g_st.l.up[fast]); st_frame(w); assert(g_ln_open == 2+LN_FAST && !saved[1][0] && g_st.l.cell[7][2] > 0 && !g_st.l.row[fast][2]);
        st_click(w,g_st.l.cell[LN_DASHED]); assert(g_ln[LN_FAST].style == LN_DASHED && g_ln[LN_MOVE].style == LN_SOLID && !strcmp(saved[0],"arrows") && !strcmp(saved[1],"fast_move") && !strcmp(saved[2],"dashed 1 100 100 100 25 ffffff") | !strcmp(saved[2],"dashed 1 100 100 100 25 FFFFFF"));
        st_click(w,g_st.l.cell[ST_LINE_CELLS+3]); assert(g_ln[LN_FAST].heads == 3 && !strncmp(saved[2],"dashed 3 100 100 100 25 ",24));
        st_click(w,g_st.l.back); st_frame(w); assert(!g_ln_open && g_st.l.row[fast][2] > 0);
        st_click(w,g_st.l.up[all]); st_frame(w); assert(g_ln_open == 1);
        st_click(w,g_st.l.cell[LN_DOTTED]); for (u32 k = 0; k < LN_COUNT; k++) assert(g_ln[k].style == LN_DOTTED && g_ln[k].width == 100 && g_ln[k].heads == (k == LN_FAST || k == LN_REVERSE ? 3 : k == LN_ATTACK || k == LN_UNLOAD || k == LN_LOAD ? 0 : 1));
        st_frame(w); st_click(w,g_st.l.defaults); st_click(w,g_st.l.defaults); for (u32 k = 0; k < LN_COUNT; k++) assert(!st_ln_changed(k));
        assert(!strcmp(saved[1],"helicopter_path") && !strcmp(saved[2],"dashed 1 100 100 100 50 000000"));
        st_click(w,g_st.l.sub[ST_LOG]); st_frame(w); assert(!g_ln_open);
        /* SOUNDS: the folder is read on the way in, a click chooses and plays, PLAY plays again and changes nothing */
        folder_count = 4; folder_made = 0;
        st_click(w,g_st.l.sub[ST_SOUNDS]); st_frame(w); assert(g_st.l.shown == ST_SOUNDS && folder_made == 1 && g_sd_files == 2);
        u32 plane = 0; while (g_st_rows[plane].value != &g_sd_choice[EQ_ENEMY_AIRCRAFT]) plane++;
        g_sd_choice[EQ_ENEMY_AIRCRAFT] = 0; sd_take(EQ_ENEMY_AIRCRAFT);
        g_events_wav_loaded = 1; g_events_play_wav = st_mock_wav; st_wavs = 0;
        st_click(w,g_st.l.track[plane]); assert(!st_wavs);                                    /* OFF */
        st_click(w,g_st.l.up[plane]); st_frame(w); assert(g_st.picking == EQ_ENEMY_AIRCRAFT+1 && g_st.l.pick == EQ_ENEMY_AIRCRAFT && !g_st.l.row[plane][2]);
        st_click(w,g_st.l.cell[SD_BUILT+1]); assert(st_wavs == 1 && strstr(st_wav,"sounds/radar.wav") && g_events_sound[EQ_ENEMY_AIRCRAFT].cue == ES_WAV);
        assert(!strcmp(saved[0],"event_sounds") && !strcmp(saved[1],"enemy_aircraft_spotted") && !strcmp(saved[2],"sounds/radar.wav"));
        saved[2][0] = 0; st_click(w,g_st.l.cell[SD_BUILT+1]); assert(st_wavs == 2 && !saved[2][0]);  /* again: heard, not saved */
        st_click(w,g_st.l.back); st_frame(w); assert(!g_st.picking && g_st.l.row[plane][2] && g_st.sub == ST_SOUNDS);
        st_click(w,g_st.l.track[plane]); assert(st_wavs == 3 && !saved[2][0] && !g_st.drag);
        st_click(w,g_st.l.up[plane]); st_frame(w); st_click(w,g_st.l.cell[0]); assert(!strcmp(saved[2],"0") && st_wavs == 3 && !g_events_sound[EQ_ENEMY_AIRCRAFT].cue);
        st_click(w,g_st.l.sub[ST_START]); st_frame(w); assert(g_st.l.shown == ST_START); for (int n = 0; n < 9; n++) st_turn(w,g_st.l.body,-120);
        st_mouse(w,g_st.l.up[scale],1,0); st_mouse(w,g_st.l.down[scale],2,0); assert(g_panel_scale == 125);   /* dragged off */
        assert(st_native_inputs == inputs);
        void *button_vt = *(void **)ST_LISTENER_VT;
        ((st_listener_fn)button_vt)(0,0,8); assert(g_st.open && st_native_buttons == 1);
        ((st_listener_fn)button_vt)(0,0,2); assert(!g_st.open && st_native_buttons == 2);
        st_frame(w); assert(st_native_draws == 2);
        st_click(w,g_st.l.tab); st_frame(w); st_click(w,g_st.l.tab); assert(!g_st.open);
        st_frame(w); assert(st_native_draws == 3);
        /* another page starts closed */
        st_click(w,g_st.l.tab); assert(g_st.open);
        memcpy(page[1],w,sizeof page[1]); st_frame(page[1]); assert(!g_st.open && st_native_draws == 4);
        /* without a style there is no tab, and an open page falls back to the native one */
        st_click(page[1],g_st.l.tab); assert(g_st.open);
        *(void **)(page[1]+g_st_pages[k].container) = 0;
        st_frame(page[1]); assert(!g_st.open && !g_st.drawn);
        st_frame(page[1]); assert(st_native_draws == 5);
        st_mouse(page[1],r,1,0); assert(st_native_inputs == inputs+1);
    }
    g_panel_batch = batch;
    static const u32 broken[] = {0x122C3E0,0x1238C80,0x1243410};
    for (u32 i = 0; i < 3; i++) {
        fixture();
        assert(!mprotect((void *)(broken[i]&~4095u),4096,PROT_READ|PROT_WRITE));
        *(u8 *)broken[i] ^= 1;
        patch_begin("options page dependency"); install_settings(); assert(!g_patch_count && patch_commit());
    }
    fixture();
    puts("options page: five pages, clicks, saving, native tabs, fallbacks and dependency rejection pass");
}

/* The left block's column as the game builds it (0x11C9820, 0x11C6660): every item in a cell of its own. And the holder
 * of the game's strip for a mixed selection, whose children are left out only while the panel stands in for them. */
static u32 sl_updates, sl_children, sl_inputs;
static void THISCALL sl_mock_update(void *w) { (void)w; sl_updates++; }
static void THISCALL sl_mock_children(void *w, void *ctx) { (void)w; (void)ctx; sl_children++; }
static void THISCALL sl_mock_input(void *w, void *in, u8 *event) { (void)w; (void)in; (void)event; sl_inputs++; }
static void selection_checks(void)
{
    fixture(); g_selection = 1;
    static u8 column[0x100], cell[5][0x90], item[5][0x100];
    void **last = (void **)(column+0x5C);
    for (int i = 0; i < 5; i++) {
        *(u32 *)cell[i] = SL_CELL_VT;
        *(void **)(cell[i]+8) = column+0x54; *last = cell[i]+8; last = (void **)(cell[i]+0x10);
        *(void **)(item[i]+8) = cell[i]+0x54; *(void **)(cell[i]+0x5C) = item[i]+8; *(void **)(item[i]+0x10) = cell[i]+0x54;
    }
    *last = column+0x54;
    for (int i = 0; i < 5; i++) assert(sl_next_item(column,item[i]) == (i < 4 ? item[i+1] : 0));
    assert(sl_child(sl_child(column)) == item[0]);
    assert(!sl_sibling(column,item[2]) || sl_sibling(column,item[2]) != item[3]);   /* what the panel once went by */
    *(u32 *)cell[2] = 0; assert(!sl_next_item(column,item[2])); *(u32 *)cell[2] = SL_CELL_VT;

    divert(0x11F8CE0,(void *)sl_mock_update); divert(0x10C4B90,(void *)sl_mock_children); divert(0x10C5290,(void *)sl_mock_input);
    static u8 holder[0x100], event[0x40];
    g_sl_tick = 0; g_sl_strip_off = 0;
    *(void **)(holder+SL_H_STRIP) = item[0];
    sl_holder_draw(holder,event); sl_holder_input(holder,0,event);          /* the panel is not up: the strip stays */
    assert(sl_updates == 1 && sl_children == 1 && sl_inputs == 1 && !g_sl_strip_off);
    g_sl_strip_off = holder; sl_holder_input(holder,0,event); assert(sl_inputs == 1);
    *(void **)(holder+SL_H_STRIP) = 0; sl_holder_input(holder,0,event); assert(sl_inputs == 2);   /* the unit panel's turn */
    g_sl_strip_off = 0;
    fixture();
    puts("selection panel: list cells, and the game's strip kept or hidden pass");
}

/* The 3D view's list, moved by the game's own code: SetRect alone makes it forget the rectangle, sl_move_list does not. */
static void selection_view_checks(void)
{
    static u8 list[0x200], cell[0x200];
    static const float to[4] = {1500,200,1800,400};
    for (int fixed = 0; fixed < 2; fixed++) {
        memset(list,0,sizeof list); memset(cell,0,sizeof cell);
        *(u32 *)list = 0x19EA3B0; *(u32 *)cell = 0x19EA854;
        list[0x26] = cell[0x26] = 0xB;
        *(void **)(list+0x54) = list+0x54; *(void **)(list+0x58) = *(void **)(list+0x5C) = cell+8;   /* its one child */
        *(void **)(cell+8) = *(void **)(cell+0xC) = list+0x54;
        *(void **)(cell+0x54) = *(void **)(cell+0x58) = *(void **)(cell+0x5C) = cell+0x54;
        if (fixed) sl_move_list(list,to); else RH_SET_RECT(list,to);
        assert(!memcmp(list+0x14,to,16) && !(cell[0x26] & 8));          /* the cell will lay itself out at the new place */
        assert(!!(list[0x26] & 8) == fixed && !(list[0x26] & 0x10));
    }
    puts("selection panel: a moved 3D view keeps its rectangle");
}

/* A key press through the game's own Tab handler (0x9AB920, hooked) and its own bulk select (0x993030), with three units
 * in two stacks. That one links an exception record into fs:[0], so the process gets an fs segment to keep it in. */
static u32 sl_t_teb[64];
static void sl_t_fs(void)
{
    struct user_desc d = {.entry_number = ~0u, .base_addr = (unsigned long)sl_t_teb, .limit = 0xFFFFF, .seg_32bit = 1, .limit_in_pages = 1, .useable = 1};
    assert(!syscall(SYS_set_thread_area,&d));
    unsigned short selector = (unsigned short)(d.entry_number*8+3);
    __asm__ volatile("movw %0, %%fs" : : "r"(selector));
}
static void *THISCALL sl_mock_alloc(void *array, u32 n) { (void)array; return malloc(n*4); }
static void sl_mock_free(void *zero, void *p) { (void)zero; free(p); }
static u8 sl_t_proxy[3][0x20], sl_t_team[0x20], sl_t_company[3][0x20], sl_t_map[0x40];
static u32 sl_t_loaded;                                                                  /* id of a unit out of reach */
static void *THISCALL sl_mock_find(void *m, u32 id) { (void)m; return id >= 0x11 && id < 0x14 ? sl_t_proxy[id-0x11] : 0; }
static void *THISCALL sl_mock_module(void *unit, u32 key)
{
    u32 i = (u32)((u8 *)unit-sl_t_proxy[0])/sizeof sl_t_proxy[0];
    return key == SL_KEY_TEAM ? sl_t_team : key == SL_KEY_COMPANY ? sl_t_company[i] : 0;
}
static u8 THISCALL sl_mock_selectable(void *h, void *unit) { (void)h; return unit != sl_t_proxy[sl_t_loaded-0x11]; }
static void THISCALL sl_mock_key_base(void *h, void *e, u8 *used) { (void)h; (void)e; (void)used; }
static void *THISCALL sl_mock_logic(void *holder);
static u8 sl_t_logic[0x40];
static void *THISCALL sl_mock_logic(void *holder) { (void)holder; return sl_t_logic; }
static void sl_t_press(u8 *handler, u32 key, int shift, int down, u8 *used)
{
    u8 event[0x10] = {0};
    event[2] = (u8)shift; *(u32 *)(event+4) = key; event[8] = (u8)down;
    *used = 0;
    ((sl_key_fn)(*(void ***)handler)[3])(handler,event,used);
}
/* A moving unit's tile, from the sim's modules to the card: its state engine follows the stack's Move. */
static struct { u32 vt, key; } sl_t_collection[4];
static u32 sl_t_modules[4][256], sl_t_collection_vt[0x11], sl_t_tables[0x202], sl_t_tokens[0x40];
static void THISCALL sl_mock_spans(void *self, module_span *a, module_span *b)
{ a->p = (u32)sl_t_modules[((u32 *)self)[1]]; a->n = 256; b->p = b->n = 0; }
static u8 *sl_t_put(u32 key, u32 id, u32 vtable)
{
    u8 *m = calloc(1,0x200);
    *(u32 *)m = vtable; *(u32 *)(m+8) = id; sl_t_modules[key][id & 0xFF] = (u32)m;
    return m;
}
static void selection_key_checks(void)
{
    fixture(); g_selection = 1; sl_t_fs();
    patch_begin("selection key"); install_selection(); assert(patch_commit()); assert(g_selection && orig_sl_key);
    divert(0x131B350,(void *)sl_mock_find); divert(0x131B2E0,(void *)sl_mock_module);
    divert(0x99E780,(void *)sl_mock_selectable); divert(0x99A090,(void *)sl_mock_key_base);
    divert(0x51F2E0,(void *)sl_mock_alloc); divert(0x528B40,(void *)sl_mock_free);
    static u8 handler[0x200], res[0x100], map48[0x100], bound[0x20], keys[0x200], local[0x20];
    static u32 committed[3] = {0x11,0x12,0x13};
    static void *logic_vt[2]; static void *holder[1]; static void **holder_p;
    logic_vt[1] = (void *)sl_mock_logic; holder[0] = logic_vt; holder_p = holder;
    *(u32 *)handler = SL_HANDLER_VT; *(void **)(handler+HANDLER_HOLDER) = holder_p;
    *(void **)(handler+0x160) = res; *(void **)(res+0x48) = map48; *(void **)(map48+0x68) = bound; *(u32 *)(bound+0xC) = 9;
#define pending (*(u32 **)(handler+0x54))      /* the game allocates it on the first select */
    *(u32 **)(handler+0x84) = committed; *(u32 *)(handler+0x88) = 3;
    *(void **)(sl_t_logic+LOGIC_MAP) = sl_t_map; *(void **)(sl_t_logic+0x28) = local; *(u32 *)(local+8) = 7;
    *(u32 *)(sl_t_team+0x18) = 7;
    for (u32 i = 0; i < 0x200; i += 4) *(u32 *)(keys+i) = i;
    *(u32 *)(sl_t_company[0]+0x18) = 0x50; *(u32 *)(sl_t_company[1]+0x18) = 0x50; *(u32 *)(sl_t_company[2]+0x18) = 0x51;
    sl_t_loaded = 0x11+3;
    assert(!mprotect((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_WRITE|PROT_EXEC));
    *(void **)SEL_HANDLER = handler; *(void **)PM_KEYS = keys;

    sl_game g;
    assert(sl_open(&g));
    sl_follow(&g);
    assert(g_sl.n == 3);
    /* the 3D view: only for one stack, whoever's it is */
    assert(!sl_one_stack(&g));
    *(u32 *)(handler+0x88) = 2; assert(sl_one_stack(&g));
    *(u32 *)(sl_t_team+0x18) = 8; assert(sl_one_stack(&g)); *(u32 *)(sl_t_team+0x18) = 7;
    *(u32 *)(handler+0x88) = 0; assert(!sl_one_stack(&g));
    *(u32 *)(handler+0x88) = 3;
    sl_action(SL_3D,0); assert(g_sl_view_on); sl_action(SL_3D,0); assert(!g_sl_view_on);
    g_start_3d = g_start_groups = 1; sl_reset(0); assert(g_sl_view_on && g_sl_tab == SL_GROUPS_TAB);
    g_start_3d = g_start_groups = 0; sl_reset(0); assert(!g_sl_view_on && g_sl_tab == SL_UNITS_TAB);
    sl_follow(&g); assert(g_sl.n == 3);
    sl_model *m = &g_sl_model;
    m->cards = 2; m->card[0].stack = 0x50; m->card[1].stack = 0x51; m->card[0].on = m->card[1].on = 1;
    g_sl_active = 1; g_sl_tick = GetTickCount();
    u8 used;
    sl_t_press(handler,'A',0,1,&used); assert(!used && !*(u32 *)(handler+0x58));
    sl_t_press(handler,9,0,1,&used);                                   /* the whole is picked: the first stack */
    assert(used && *(u32 *)(handler+0x58) == 2 && pending[0] == 0x11 && pending[1] == 0x12);
    sl_t_press(handler,9,0,0,&used);                                   /* letting go of the key */
    memcpy(committed,pending,8); *(u32 *)(handler+0x88) = 2; sl_follow(&g);
    assert(g_sl.n == 3);
    sl_t_press(handler,9,0,1,&used); assert(used && *(u32 *)(handler+0x58) == 1 && pending[0] == 0x13);
    sl_t_press(handler,9,1,1,&used); assert(used && *(u32 *)(handler+0x58) == 2 && pending[0] == 0x11);
    m->cards = 1;                                                      /* one stack: Tab stays the game's */
    u8 tab[0x10] = {0}; *(u32 *)(tab+4) = 9; tab[8] = 1;
    g_sl_todo.select = 0;
    u32 tool = g_los_controls; void *battle = g_los_battle; int overlay = g_los_overlay;
    g_los_controls = 0; g_los_step = 0; g_los_battle = 0;
    assert(!sl_tab(handler,tab) && !g_sl_todo.select && *(u32 *)(handler+0x58) == 2);
    assert(!g_los_step);
    /* with the line of sight tool kept open it goes to the stack's next unit, back with Shift, and the selection stays */
    g_los_battle = (void *)1; g_los_overlay = 1; g_los_controls = LOS_CONTROL_HELD | LOS_CONTROL_LATCHED | LOS_CONTROL_MESH;
    assert(sl_tab(handler,tab) && g_los_step == 1 && !g_sl_todo.select); tab[2] = 1; assert(sl_tab(handler,tab) && g_los_step == -1 && !g_sl_todo.select); tab[2] = 0;
    g_los_several = 0; g_los_step = 0; assert(!sl_tab(handler,tab) && !g_los_step); g_los_several = 1;
    g_los_controls = tool; g_los_battle = battle; g_los_overlay = overlay; g_los_step = 0;
    m->cards = 2; assert(sl_tab(handler,tab) && g_sl_todo.select == handler);

    /* The same from the key table alone, once per press, and not twice when the hook reports it as well. */
    static u8 adapter[0x18+1+256];
    static u8 *adapter_p = adapter;
    u8 *const *game_adapter = g_los_input_adapter;
    g_los_input_adapter = &adapter_p;
#define frame(ms) (test_ms += (ms), g_sl_tick = test_ms, g_sl_todo.select = 0, sl_tab_poll(), g_sl_todo.select == handler)
    assert(!frame(10));                                                /* not pressed */
    adapter[0x18+1+9] = 1; assert(!frame(10) && !frame(10));           /* the hook gets its chance first */
    int first = m->card[0].on;
    assert(frame(SL_TAB_MS) && m->card[0].on != first && !frame(500));
    g_sl_todo.select = 0; assert(sl_tab(handler,tab) && !g_sl_todo.select);
    adapter[0x18+1+9] = 0; assert(!frame(10));
    adapter[0x18+1+9] = 1; assert(sl_tab(handler,tab) && g_sl_todo.select == handler && !frame(10) && !frame(SL_TAB_MS));
    adapter[0x18+1+9] = 0; assert(!frame(10));
    adapter[0x18+1+9] = adapter[0x18+1+0xA4] = 1; assert(!frame(10) && !frame(SL_TAB_MS));   /* Alt+Tab */
    assert(!sl_shift()); adapter[0x18+1+0xA1] = 1; assert(sl_shift());
#undef frame
    g_los_input_adapter = game_adapter;

    static const float block[4] = {16,1088,442,1184}, row[4] = {16,1134,442,1184};      /* as measured in the game */
    float o[4];
    sl_bar_rect(block,row,1,o);
    assert(o[0] == 26 && o[1] == 1138 && o[2] == 432 && o[3] == 1180);
#undef pending

    enum { ENGINE = 1, QUEUE, GROUP };
    static u8 mkeys[0x200], clock[0xD8];
    static u32 front[1] = {0x10020};
    static void *mkeys_p = mkeys;
    memset(mkeys,0xFF,sizeof mkeys);
    *(u32 *)(mkeys+0xC8) = ENGINE; *(u32 *)(mkeys+0x80) = QUEUE; *(u32 *)(mkeys+0x88) = GROUP;
    sl_t_collection_vt[0x10] = 0x401000; divert(0x401000,(void *)sl_mock_spans);
    memcpy((void *)0x402000,sl_t_collection_vt,sizeof sl_t_collection_vt);
    for (u32 k = 1; k < 4; k++) { sl_t_collection[k].vt = 0x402000; sl_t_collection[k].key = k; }
    sl_t_tables[ENGINE] = (u32)&sl_t_collection[ENGINE]; sl_t_tables[QUEUE] = (u32)&sl_t_collection[QUEUE];
    sl_t_tables[0x101+GROUP] = (u32)&sl_t_collection[GROUP];
    g_module_keys = &mkeys_p; g_module_tables = sl_t_tables;
    for (u32 i = 0; i < 0x40; i++) sl_t_tokens[i] = i-3;
    static u32 tokens_p; tokens_p = (u32)sl_t_tokens; g_od_tokens = &tokens_p;
    u8 *engine[3];
    for (u32 i = 0; i < 6; i++) {
        /* the sim's ids are not the UI's: units 11..13 are 21..23 there, and its 11..13 are other, idle units */
        u32 id = i < 3 ? 0x21+i : 0x11+i-3, shown = i < 3 ? 0x11+i : 0x31+i;
        u8 *se = sl_t_put(ENGINE,id,OD_VT_STATE_ENGINE), *bridge = calloc(1,0x24), *data = calloc(1,0x1C);
        *(u32 *)(se+0x10) = 2; *(void **)(se+0xC) = bridge;
        *(u32 *)bridge = ID_STATE_BRIDGE_VT; *(void **)(bridge+0x1C) = data;
        *(u32 *)data = ID_STATE_DATA_VT; *(u32 *)(data+0x14) = shown;
        if (i >= 3) continue;
        engine[i] = se;
        u8 *q = sl_t_put(QUEUE,id,OD_VT_GROUPABLE); *(void **)(q+0x1C) = front; *(u32 *)(q+0x20) = 1;
    }
    u8 *group = sl_t_put(GROUP,front[0],OD_VT_GROUP);
    *(u32 *)(group+0x88) = 3; *(u32 *)(group+0x8C) = 4; group[OD_GROUP_OPTIONS+1] = 1;
    *(void **)SIM_CLOCK = clock; *(int *)(clock+0xD0) = 500;
    sl_watch();
    static const struct { u32 token, order; u8 fast; int state; } move[] = {
        {2,9,1,SL_IDLE}, {2,3,1,SL_MOVE}, {2,3,0,SL_FAST}, {8,3,1,SL_MOVE}, {8,3,0,SL_FAST}, {8,0x13,1,SL_REVERSE}, {8,0x10,1,SL_HUNT}, {3,3,1,SL_MOVE}, {3,3,0,SL_FAST}};
    for (u32 i = 0; i < sizeof move/sizeof move[0]; i++) {
        for (u32 k = 0; k < 3; k++) *(u32 *)(engine[k]+0x10) = move[i].token;
        *(u32 *)(group+0x88) = move[i].order; group[OD_GROUP_OPTIONS+1] = move[i].fast;
        test_ms += SL_ORDERS_MS;
        sl_order_hook();
        sl_order_rec r;
        assert(record_get(&g_sl_orders,sl_key(0x13),&r));
        assert(sl_move_state(&r) == move[i].state);
        sl_card card; sl_memory mem; sl_sim_rec engaged; float supply = -1;
        memset(&card,0,sizeof card); memset(&mem,0,sizeof mem); engaged.d.target = LR_NO_TARGET;
        sl_card_unit(&g,&card,&mem,&engaged,&supply,sl_own(&g,0x13),0x13,sim_now());
        assert(card.status.state == move[i].state);
    }
    /* a unit whose sim id went to another one is looked up again */
    assert(g_sl_link[2].shown == 0x13 && g_sl_link[2].sim == 0x23);
    sl_t_modules[ENGINE][0x23] = 0; *(u32 *)(engine[2]+8) = 0x25; sl_t_modules[ENGINE][0x25] = (u32)engine[2];
    test_ms += SL_ORDERS_MS; sl_order_hook();
    assert(g_sl_link[2].sim == 0x25 && g_sl_link[0].sim == 0x21);
    puts("selection panel: a unit's order, followed or its stack's, becomes its movement icon");
    fixture();
    puts("selection panel: Tab through the game's handler picks one stack after the other");
}

/* [debug] sync_log: the order of the units does not matter, any unit's smallest change does, one line per 10 s. */
static u32 sync_run(int swap, u32 nudge, int from)
{
    u32 a[5] = {0x44800000,0x44C00000,0x447A0000,0,0}, b[5] = {0xC4800000,0x43000000,0x447A0000,0x3F800000,0x41200000}, sum;
    a[1] += nudge;
    g_sync.tick = g_sync.last = -1; memset(g_sync.sum,0,sizeof g_sync.sum);
    if (swap) { sync_unit(from,b); sync_unit(from,a); } else { sync_unit(from,a); sync_unit(from,b); }
    sum = g_sync.sum[0]; assert(g_sync.sum[1] && g_sync.sum[2]);
    sync_unit(from+1,a);   /* the next step writes it, and adds nothing */
    assert(g_sync.last == from && g_sync.tick == -1 && !g_sync.sum[0] && !g_sync.sum[1]);
    return sum;
}
static void sync_checks(void)
{
    u32 base = sync_run(0,0,50);
    assert(base && base == sync_run(1,0,50) && base != sync_run(0,1,50));
    /* for the screen: a replay is the same as the battle before, until it is not; another battle is neither */
    memset(g_sync_seen,0,sizeof g_sync_seen); memset(&g_sync_view,0,sizeof g_sync_view);
    u32 none[3] = {0,0,0};
    for (int run = 0; run < 3; run++) for (int k = 1; k <= 20; k++) {
        u32 sum[3] = {(u32)k*77+(run == 2 ? 5 : run == 1 && k > 15),3,0};
        sync_compare(k*SYNC_TICKS,k < 3 ? none : sum,k == 1);
        if (k < 3) assert(!g_sync_view.code);
        if (run == 1 && k == 15) assert(g_sync_view.same == 13 && !g_sync_view.different);
        if (run == 1 && k == 20) assert(g_sync_view.different == 160 && g_sync_view.code);
    }
    assert(g_sync_view.other && !g_sync_view.same && !g_sync_view.different);
    puts("sync log: order-independent, sensitive to one bit, one number per step");
}

/* The right HUD off: the side, the allies' names and the screen's size are still found, and forgotten with the match. */
static u32 facts_record[9];
static u8 *THISCALL facts_local(void *game) { (void)game; static u8 me[0x60]; *(int *)(me+0x5C) = 4; return me; }
static void *facts_player(const u32 *id, void *ctx) { (void)id; (void)ctx; facts_record[8] = 4; return facts_record; }
static void *THISCALL facts_text(void *text, u32 *handle)
{
    static u32 node[9]; static const unsigned short name[] = {'A','n','n'};
    (void)text; memcpy(node+3,name,sizeof name); node[7] = 3; node[8] = 7; *handle = (u32)node; return handle;
}
static void THISCALL facts_release(void *handle) { (void)handle; }
static void facts_checks(void)
{
    static u8 score[0xF8], visual[0xEC], team[2][0xE0], list[0xCC], item[0xF4], data[0x30], world[0x48], ia[0x140], other[0x60];
    static u8 *teams[2] = {team[0],team[1]}, *items[1] = {item}, *ias[1] = {ia};
    static u32 pair[2];
    fixture();
    divert(0x70AC20,facts_local); divert(0x131B290,facts_player); divert(0x73D470,facts_text); divert(0x504300,facts_release);
    assert(!mprotect((void *)0x201D000,4096,PROT_READ|PROT_WRITE));
    *(u8 **)0x201D31C = world; *(u8 **)(world+0x40) = (u8 *)ias; *(u32 *)(world+0x44) = 1;
    *(u32 *)ia = RH_TEAM_VT; *(int *)(ia+0x5C) = 4; *(int *)(ia+0x13C) = RH_TEAM_PLAYING;
    *(u32 *)score = RH_SCORE_VT; *(u8 **)(score+0xC0) = visual; *(u8 **)(score+0xB4) = data; *(u8 **)(data+0x2C) = data;
    *(u32 *)(score+0xD0) = 1; *(u32 **)(score+0xD4) = pair; pair[1] = (u32)item;
    *(u32 *)visual = 0x1A00DCC; *(u8 ***)(visual+0xDC) = teams; *(u32 *)(visual+0xE0) = 2;
    *(u32 *)team[0] = *(u32 *)team[1] = 0x19FC3B0; *(u8 **)(team[1]+0xC0) = list;
    *(u32 *)list = 0x19FC364; *(u8 ***)(list+0xC4) = items; *(u32 *)(list+0xC8) = 1;
    *(u32 *)item = 0x19FC294;
    score[0x26] = item[0x26] = 1;
    ((float *)(score+0x14))[2] = 2560; ((float *)(score+0x14))[3] = 1440;
    fn_panel_draw saved = rh_main_draw; rh_main_draw = off_main_draw;
    rh_input_fn saved_input = rh_main_input; rh_main_input = follow_native_input;
    int had = g_rail_redraw, drawn = off_native_draws;
    g_rail_redraw = 0; g_rh_root = 0; g_in_side = -1; g_view_screen[0] = g_view_screen[1] = 0; test_ms += 5000;
    ar_team_name_put(7,"OLD");
    rh_draw_main(score,0);
    char name[AR_MAX_TAG+1];
    ar_team_name_get(7,name);
    assert(g_in_side == 1 && !name[0] && g_view_screen[0] == 2560 && g_view_screen[1] == 1440);
    ar_team_name_get(4,name); assert(!strcmp(name,"ANN"));
    assert(off_native_draws == drawn+1 && !g_rh_visible && !g_rh_score);
    g_in_side = 0; rh_draw_main(score,0); assert(g_in_side == 0);          /* not every frame */
    test_ms += 1000; rh_draw_main(score,0); assert(g_in_side == 1);
    rh_draw_main(other,0); assert(g_in_side == -1);                        /* another match */
    /* Without the draw hook the input has the size. */
    static u8 event[0x40]; g_view_screen[0] = 0; rh_input_main(score,0,event); assert(g_view_screen[0] == 2560);
    g_rail_redraw = had; g_rh_root = 0; rh_main_draw = saved; rh_main_input = saved_input;
    fixture();
    puts("right HUD off: side, names and screen size still known");
}

/* The turret that fires next lays smoke when the weapon it has in use does, its second one here. */
static void smoke_checks(void)
{
    static u8 module[0x28], turret[0x1D0], weapon[2][LR_W_SIZE], mounted[2][0x10], ammo[2][0x110];
    static u8 *turrets[1] = {turret}, *modules[2] = {0,module};
    u32 units[5] = {1,(u32)modules,2,0,0}; unsigned short id = 1;
    *(u8 ***)(module+0x20) = turrets; *(u32 *)(module+0x24) = 1;
    *(u8 **)(turret+LR_T_WEAPONS) = weapon[0]; *(u32 *)(turret+LR_T_WEAPONS+4) = 2;
    turret[LR_T_UI+0x14] = 0x80;
    for (u32 i = 0; i < 2; i++) { *(u8 **)(weapon[i]+0x14) = mounted[i]; *(u8 **)(mounted[i]+0xC) = ammo[i]; }
    *(u32 *)(ammo[1]+0x10C) = 1;
    for (u32 use = 0; use < 2; use++) {
        sl_sim_rec r; memset(&r,0,sizeof r);
        *(u8 **)(turret+0x80) = weapon[use]; sl_turret(units,&id,&r);
        assert(r.d.turret == (u32)turret && r.smoke == (int)use);
    }
    puts("selection panel: SMOKE follows the weapon in use");
}

/* Words in dui.ini, as a player may write them. */
static const char *ini_word = ""; static int ini_range = -1, ini_threads = -1, ini_dev = -1;
u32 WINAPI GetPrivateProfileIntA(const char *section, const char *key, int fallback, const char *path)
{
    (void)path;
    int set = !strcmp(key,"range_m") ? ini_range : !strcmp(key,"threads") ? ini_threads : !strcmp(section,"dev") && !strcmp(key,"tab") ? ini_dev : -1;
    return (u32)(set >= 0 ? set : fallback);
}
u32 WINAPI GetPrivateProfileStringA(const char *section, const char *key, const char *fallback, char *out, u32 cap, const char *path)
{
    (void)path;
    for (const char *w = ini_word; section && key && *w; w += strlen(w)+1) {       /* "section.key=value", ended by an empty one */
        u32 a = (u32)strlen(section), b = (u32)strlen(key);
        if (!strncmp(w,section,a) && w[a] == '.' && !strncmp(w+a+1,key,b) && w[a+1+b] == '=') fallback = w+a+b+2;
    }
    return (u32)snprintf(out,cap,"%s",fallback);
}
static void config_checks(void)
{
    ini_word = "los.mode=exact\0los.precision=low\0dev.log=full\0objectives.names=red\0";
    load_settings("dui.ini"); assert(g_los_mode == LOS_EXACT && g_los_precision == LOS_LOW && g_log_level == LOG_FULL && g_zone_names == 1);
    ini_word = "los.mode=EXACT\0los.precision=Medium\0dev.log=FULL\0objectives.names=Red\0";
    load_settings("dui.ini"); assert(g_los_mode == LOS_EXACT && g_los_precision == LOS_MEDIUM && g_log_level == LOG_FULL && g_zone_names == 1);
    ini_word = "los.mode=exactly\0los.precision=lo\0dev.log=\0objectives.names=0\0";
    load_settings("dui.ini"); assert(g_los_mode == LOS_SMOOTH && g_los_precision == LOS_HIGH && g_log_level == LOG_SMALL && g_zone_names == -1);
    ini_word = "los.mode=grid\0"; ini_range = 2500; ini_threads = 4;
    load_settings("dui.ini"); assert(g_los_range_m == 3500 && g_los_threads == 1);
    ini_range = 7000; load_settings("dui.ini"); assert(g_los_range_m == 7000 && g_los_threads == 1);
    ini_range = 0; load_settings("dui.ini"); assert(!g_los_range_m);
    ini_range = 2500; ini_dev = 1; load_settings("dui.ini"); assert(g_los_range_m == 2500 && g_los_threads == 4);
    ini_range = ini_threads = ini_dev = -1; ini_word = ""; load_settings("dui.ini"); assert(g_los_range_m == 3500 && g_los_threads == 1);
    puts("dui.ini: words in any case; a short range and more threads only with the DEV tab");
}

/* The copy of the map for LoS holds the largest maps seen whole: 17.7 x 26.5 km, either way round (match of 2027-01-02). */
static void world_size_checks(void)
{
    static const u32 maps[][2] = {{1284,1925},{1925,1284},{400,600},{3000,4000},{9000,500}};
    for (u32 i = 0; i < 5; i++) for (u32 least = 0; least < 2; least++) {
        u32 side[2], most = least ? LOS_WORLD_LEAST : LOS_WORLD_MOST;
        los_world_size(maps[i],most,side);
        assert(side[0]*side[1] <= most && side[0] <= maps[i][0] && side[1] <= maps[i][1]);
        if (i < 3 && !(least && i < 2)) assert(side[0] == maps[i][0] && side[1] == maps[i][1]);
        else assert(side[0]*side[1] > most*99/100);
    }
    /* Another thread may find one map's width with another's height: never a height outside of what there is. */
    static float room[16]; float *was = g_world_height;
    g_world_height = room; g_world_most = 16; g_world.low[0] = g_world.low[1] = 0;
    g_world.w = g_world.h = 4; assert(los_world_height(2.5f*LOS_WORLD_STEP,2.5f*LOS_WORLD_STEP) == 0);
    g_world.h = 5; assert(los_world_height(2.5f*LOS_WORLD_STEP,3.5f*LOS_WORLD_STEP) == LOS_WORLD_NONE);
    g_world_height = was; g_world_most = 0; memset(&g_world,0,sizeof g_world);
    puts("LoS map copy: whole for every map seen");
}

/* The replay writes what los_mesh_point and los_mesh_quad_indices would, whatever the order of colours. */
static u8 replay_vertices[64*4*sizeof(los_mesh_vertex)]; static unsigned short replay_short[64*6]; static u32 replay_long[64*6], replay_kind, replay_quads;
static los_recorded_quad replay_quad[130];
static void THISCALL replay_allocate(void *b, los_mesh_allocation *out, u32 v, u32 n, u32 a, u32 c)
{
    (void)b; (void)n; (void)a; (void)c; memset(replay_vertices,0xEE,sizeof replay_vertices);
    out->vertices = (u32)replay_vertices; out->short_indices = replay_kind; out->indices = replay_kind ? (u32)replay_short : (u32)replay_long; out->base_vertex = 7; out->handle = v/4;
}
static void THISCALL replay_commit(void *b, u32 n)
{
    (void)b; static const u32 order[6] = {0,3,1,0,2,3};
    for (u32 i = 0; i < n; i++, replay_quads++) for (u32 k = 0; k < 6; k++) {
        const los_recorded_quad *q = &replay_quad[replay_quads]; los_mesh_vertex v;
        if (k < 4) { los_mesh_point(&v,q->p[k][0],q->p[k][1],q->p[k][2]+26,q->colour); assert(!memcmp(&v,replay_vertices+(i*4+k)*sizeof v,sizeof v)); }
        assert((replay_kind ? replay_short[i*6+k] : replay_long[i*6+k]) == 7+i*4+order[k]);
    }
}
static void replay_checks(void)
{
    static float box[3][2][3]; static u32 vtable[3], batch[1]; static const u32 colours[4] = {0x80FFFFFF,0xC07A3D9C,0xFFFFC040,0x10000000};
    vtable[0] = (u32)replay_allocate; vtable[2] = (u32)replay_commit; batch[0] = (u32)vtable;
    for (u32 i = 0; i < 130; i++) { for (u32 k = 0; k < 12; k++) replay_quad[i].p[k/3][k%3] = (float)(i*17+k*5); replay_quad[i].colour = colours[i < 70 ? i/20 : i%4]; }
    g_view_eye_set = 0;
    for (u32 way = 0; way < 4; way++) {
        g_los_true_colours = way & 1; replay_kind = way >> 1; replay_quads = 0;
        assert(los_record_replay(batch,replay_quad,box,130) && replay_quads == 130);
    }
    g_los_true_colours = 1;
    puts("LoS replay: the same vertices and indices as one by one");
}

int main(void)
{
    assert(sizeof(void *) == 4);
    assert(mmap((void *)WG_IMAGE_BASE,WG_IMAGE_SIZE,PROT_READ|PROT_WRITE,
                MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0) == (void *)WG_IMAGE_BASE);
    image_checks(); patch_checks(); label_checks(); panel_damage_checks(); feature_dependency_checks(); minimap_checks();
    panel_destroy_checks(); root_input_dependency_checks(); executable_checks(); live_checks(); self_test_checks(); label_option_checks(); label_crit_kind_checks(); label_line_checks();
    panel_damage_snapshot_checks(); income_checks(); rail_editor_focus_checks(); los_root_input_checks();
    panel_texture_dependency_checks(); options_page_checks(); selection_checks(); selection_view_checks(); selection_key_checks(); zone_name_checks(); feature_off_checks(); facts_checks(); smoke_checks(); sync_checks(); config_checks(); world_size_checks(); replay_checks();
    puts("startup: image rejection, atomic patches, rollback, feature dependencies and all panel destructor paths pass");
    return 0;
}
