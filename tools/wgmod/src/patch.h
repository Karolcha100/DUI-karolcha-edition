/* Startup-only patch transactions. DllMain installs one feature at a time,
 * before game callbacks can run. No code/vtable write happens until every
 * trampoline and page protection in that feature has been prepared. */
#define WG_IMAGE_BASE 0x00400000u
#define WG_IMAGE_SIZE 0x01E68000u
typedef struct {
    u32 base, allocation_base, allocation_protect, size, state, protect, type;
} wg_memory_info; /* MEMORY_BASIC_INFORMATION, 32-bit */
_Static_assert(sizeof(wg_memory_info) == 28, "VirtualQuery ABI");
IMPORT u32 WINAPI VirtualQuery(const void *, wg_memory_info *, u32);

static u32 g_game_image_end;
static int mapped_readable(u32 at, u32 n)
{
    if (!n || at > ~0u-n) return 0;
    u32 end = at+n;
    while (at < end) {
        wg_memory_info m;
        if (VirtualQuery((const void *)at,&m,sizeof m) != sizeof m ||
            m.state != 0x1000 || (m.protect & 0x100) ||
            !(m.protect & (2|4|8|0x20|0x40|0x80)) || !m.size ||
            m.base > at || m.base > ~0u-m.size || m.base+m.size <= at) return 0;
        at = m.base+m.size;
    }
    return 1;
}

static int validate_game_image(void)
{
    g_game_image_end = 0;
    u32 base = (u32)GetModuleHandleA(0);
    if (base != WG_IMAGE_BASE || !mapped_readable(base,0x40) || *(const unsigned short *)base != 0x5A4D) return 0;
    u32 off = *(const u32 *)(base+0x3C);
    if (off > WG_IMAGE_SIZE-0x78 || !mapped_readable(base+off,0x78)) return 0;
    const u8 *nt = (const u8 *)(base+off);
    if (*(const u32 *)nt != 0x4550 || *(const unsigned short *)(nt+4) != 0x14C ||
        *(const unsigned short *)(nt+20) < 0x60 || *(const unsigned short *)(nt+24) != 0x10B ||
        *(const u32 *)(nt+24+28) != base || *(const u32 *)(nt+24+56) != WG_IMAGE_SIZE ||
        !mapped_readable(base,WG_IMAGE_SIZE)) return 0;
    g_game_image_end = base+WG_IMAGE_SIZE;
    return 1;
}

static int game_image_range(u32 at, u32 n)
{ return at >= WG_IMAGE_BASE && at < g_game_image_end && n <= g_game_image_end-at && mapped_readable(at,n); }

typedef struct { u32 at, n, hash; } wg_fingerprint;
static int image_matches(const wg_fingerprint *guard)
{
    if (!game_image_range(guard->at,guard->n)) return 0;
    u32 hash = 2166136261u;
    for (u32 i = 0; i < guard->n; i++)
        hash = (hash ^ ((const u8 *)guard->at)[i]) * 16777619u;
    if (hash == guard->hash) return 1;
    log_hex("dui: game dependency mismatch at ",guard->at);
    return 0;
}

/* Every fingerprint of a table; stops at (and logs) the first that differs. */
static int images_match(const wg_fingerprint *guards, u32 n)
{
    for (u32 i = 0; i < n; i++) if (!image_matches(&guards[i])) return 0;
    return 1;
}

static u8 *g_tramp_mem;
static u32 g_tramp_used;
#define PATCH_MAX 128
typedef struct { u32 at, n; u8 before[16], after[16]; } wg_patch;
typedef struct { u32 at, old; } wg_patch_page;
static wg_patch g_patches[PATCH_MAX];
static wg_patch_page g_patch_pages[PATCH_MAX*2];
static u32 g_patch_count, g_patch_start;
static int g_patch_active, g_patch_failed;
static const char *g_patch_name;

static void patch_begin(const char *name)
{
    g_patch_name = name;
    g_patch_count = 0; g_patch_start = g_tramp_used;
    g_patch_failed = 0; g_patch_active = 1;
}

static int bytes_match(u32 at, const u8 *expect, u32 len)
{
    if (!game_image_range(at,len)) return 0;
    if (memcmp((const void *)at,expect,len)) {
        log_hex("dui: game build mismatch at ",at); return 0;
    }
    return 1;
}

static void patch_bytes(u32 at, const u8 *bytes, u32 n)
{
    if (!g_patch_active || g_patch_failed || !n || n > 16 || g_patch_count == PATCH_MAX ||
        !game_image_range(at,n)) { g_patch_failed = 1; return; }
    wg_patch *p = &g_patches[g_patch_count++];
    p->at = at; p->n = n;
    memcpy(p->before,(const void *)at,n); memcpy(p->after,bytes,n);
}

static void patch_u32(u32 at, u32 value) { patch_bytes(at,(const u8 *)&value,4); }

/* Points the 5-byte call at `at` (E8, checked by the caller's fingerprints) at another function. */
static void patch_call(u32 at, void *to) { patch_u32(at+1,(u32)to-at-5); }

static void patch_restore_pages(u32 count)
{
    while (count) {
        wg_patch_page *p = &g_patch_pages[--count];
        u32 ignored;
        if (!VirtualProtect((void *)p->at,4096,p->old,&ignored))
            log_hex("dui: could not restore page protection at ",p->at);
    }
}

static int patch_commit(void)
{
    u32 pages = 0;
    if (!g_patch_active) return 0;
    g_patch_active = 0;
    if (g_patch_failed) goto abort;
    if (g_tramp_used != g_patch_start &&
        !FlushInstructionCache(GetCurrentProcess(),g_tramp_mem+g_patch_start,g_tramp_used-g_patch_start)) goto abort;
    for (u32 i = 0; i < g_patch_count; i++) {
        const wg_patch *p = &g_patches[i];
        /* Check again before any write, including concurrent third-party changes. */
        if (!bytes_match(p->at,p->before,p->n)) goto abort;
        u32 last = (p->at+p->n-1)&~4095u;
        for (u32 at = p->at&~4095u; at <= last; at += 4096) {
            u32 j = 0;
            while (j < pages && g_patch_pages[j].at != at) j++;
            if (j < pages) continue;
            wg_patch_page *page = &g_patch_pages[pages];
            page->at = at;
            if (!VirtualProtect((void *)at,4096,0x40,&page->old)) {
                log_hex("dui: could not make patch page writable at ",at); goto abort;
            }
            pages++;
        }
    }
    for (u32 i = 0; i < g_patch_count; i++)
        memcpy((void *)g_patches[i].at,g_patches[i].after,g_patches[i].n);
    if (g_patch_count && !FlushInstructionCache(GetCurrentProcess(),0,0)) {
        /* Pages are still writable. Restore the original code before disabling
         * the feature; never report disabled with live detours left behind. */
        for (u32 i = g_patch_count; i; i--)
            memcpy((void *)g_patches[i-1].at,g_patches[i-1].before,g_patches[i-1].n);
        if (!FlushInstructionCache(GetCurrentProcess(),0,0))
            log_s("dui: instruction cache flush failed after patch rollback\n");
        goto abort;
    }
    patch_restore_pages(pages);
    if (g_patch_count) { log_s("dui: installed "); log_s(g_patch_name); log_s(" patches\n"); }
    return 1;
abort:
    patch_restore_pages(pages);
    g_tramp_used = g_patch_start;
    log_s("dui: disabled "); log_s(g_patch_name);
    log_s(": patch transaction aborted; game code unchanged\n");
    return 0;
}

/* Whole position-independent instructions only, len 5..16. A failed hook
 * poisons the transaction so callers cannot accidentally install half a group. */
static void *hook(u32 at, const u8 *expect, u32 len, void *to)
{
    if (!g_patch_active || g_patch_failed || len < 5 || len > 16 || !bytes_match(at,expect,len)) goto fail;
    if (!g_tramp_mem) g_tramp_mem = VirtualAlloc(0,4096,0x3000,0x40);
    if (!g_tramp_mem || g_tramp_used > 4096-32) goto fail;
    u8 *t = g_tramp_mem+g_tramp_used;
    memcpy(t,(const void *)at,len);
    t[len] = 0xE9;
    *(u32 *)(t+len+1) = at+len-(u32)(t+len+5);
    u8 jump[16]; memset(jump,0x90,len);
    jump[0] = 0xE9; *(u32 *)(jump+1) = (u32)to-at-5;
    patch_bytes(at,jump,len);
    if (g_patch_failed) goto fail;
    g_tramp_used += 32;
    return t;
fail:
    g_patch_failed = 1;
    return 0;
}
