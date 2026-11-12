/*
 * wgmod: HUD tweaks for Wargame: Red Dragon (WarGame3.exe build 131544), loaded as a version.dll proxy.
 *
 * Morale number: the selected-unit panel shows the unit's suppression value instead of
 * CALM / WORRIED / SHAKEN / PANICKED, keeping the game's per-state colour.
 *
 * How it works (addresses are fixed: the exe has no ASLR):
 *   sim side   TModernWarfareDamageModule (IA)            UI side   selection panel
 *     +0x00C  bridge (IA->UI snapshot publisher)          0x11DE900 SetMoraleState(this, state)
 *     +0x190  suppression damage (float)                    this+0xB0 cockpit style guide
 *     +0x1B0  morale state 0..3                             this+0xC0 text widget
 *   0xC95E00  UpdateMoraleFromSuppression(module)
 *   0xCA04C0  PublishAll(module, ...)    -> snapshot+0x20 = state
 *   0xBFEA80  GetEffectiveMaxSuppression(module) -> float
 *
 * The UI only ever receives the 0..3 state, so after the game publishes we overwrite the snapshot's
 * state field with a packed value (marker | max | suppression | state). The UI hook unpacks it, lets the
 * original set colour + word, then replaces the text with the number. The panel is the only reader of
 * that field (checked: all users of the damage snapshot type id 0xB12880).
 */

typedef unsigned int u32;
typedef unsigned char u8;
typedef int BOOL;
typedef void *HANDLE;

#define WINAPI __attribute__((stdcall))
#define THISCALL __attribute__((thiscall))
#define IMPORT __declspec(dllimport)

IMPORT HANDLE WINAPI LoadLibraryA(const char *);
IMPORT void *WINAPI GetProcAddress(HANDLE, const char *);
IMPORT u32 WINAPI GetSystemDirectoryA(char *, u32);
IMPORT BOOL WINAPI VirtualProtect(void *, u32, u32, u32 *);
IMPORT void *WINAPI VirtualAlloc(void *, u32, u32, u32);
IMPORT BOOL WINAPI FlushInstructionCache(HANDLE, const void *, u32);
IMPORT HANDLE WINAPI GetCurrentProcess(void);
IMPORT u32 WINAPI GetModuleFileNameA(HANDLE, char *, u32);
IMPORT u32 WINAPI GetPrivateProfileIntA(const char *, const char *, int, const char *);
IMPORT HANDLE WINAPI CreateFileA(const char *, u32, u32, void *, u32, u32, HANDLE);
IMPORT BOOL WINAPI WriteFile(HANDLE, const void *, u32, u32 *, void *);
IMPORT BOOL WINAPI CloseHandle(HANDLE);
IMPORT BOOL WINAPI DisableThreadLibraryCalls(HANDLE);
IMPORT void WINAPI OutputDebugStringA(const char *);

int _fltused = 0;

void *memset(void *d, int c, u32 n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, u32 n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }

/* ------------------------------------------------------------------------------------------------ */
/* Logging and config                                                                                */

static char g_dir[260];
static HANDLE g_log = (HANDLE)-1;

static u32 slen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }
static void scat(char *d, const char *s) { d += slen(d); while ((*d++ = *s++)); }

static void log_s(const char *s)
{
    u32 w;
    OutputDebugStringA(s);
    if (g_log != (HANDLE)-1) WriteFile(g_log, s, slen(s), &w, 0);
}

static void log_hex(const char *label, u32 v)
{
    char buf[64], *p = buf;
    const char *hex = "0123456789ABCDEF";
    while (*label) *p++ = *label++;
    *p++ = '0'; *p++ = 'x';
    for (int i = 7; i >= 0; i--) *p++ = hex[(v >> (i * 4)) & 15];
    *p++ = '\n'; *p = 0;
    log_s(buf);
}

enum { MODE_RAW = 0, MODE_PERCENT = 1 };
static int g_mode = MODE_RAW;

static void load_config(HANDLE self)
{
    char path[300];
    GetModuleFileNameA(self, g_dir, sizeof g_dir);
    for (int i = (int)slen(g_dir) - 1; i >= 0 && g_dir[i] != '\\' && g_dir[i] != '/'; i--) g_dir[i] = 0;

    path[0] = 0; scat(path, g_dir); scat(path, "wgmod.log");
    g_log = CreateFileA(path, 0x40000000 /*GENERIC_WRITE*/, 1 /*SHARE_READ*/, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0);

    path[0] = 0; scat(path, g_dir); scat(path, "wgmod.ini");
    g_mode = (int)GetPrivateProfileIntA("morale", "display", MODE_RAW, path);
    log_hex("wgmod: morale display mode = ", (u32)g_mode);
}

/* ------------------------------------------------------------------------------------------------ */
/* version.dll proxy: every export jumps to the real system DLL                                      */

#define VERSION_EXPORTS(X) \
    X(GetFileVersionInfoA) X(GetFileVersionInfoByHandle) X(GetFileVersionInfoExA) X(GetFileVersionInfoExW) \
    X(GetFileVersionInfoSizeA) X(GetFileVersionInfoSizeExA) X(GetFileVersionInfoSizeExW) X(GetFileVersionInfoSizeW) \
    X(GetFileVersionInfoW) X(VerFindFileA) X(VerFindFileW) X(VerInstallFileA) X(VerInstallFileW) \
    X(VerLanguageNameA) X(VerLanguageNameW) X(VerQueryValueA) X(VerQueryValueW)

#define X(n) void *p_##n; \
    __attribute__((naked)) void n(void) { __asm__ volatile("jmpl *_p_" #n); }
VERSION_EXPORTS(X)
#undef X

static int load_real_version(void)
{
    char path[300];
    u32 n = GetSystemDirectoryA(path, 260);
    if (!n) return 0;
    path[n] = 0;
    scat(path, "\\version.dll");
    HANDLE h = LoadLibraryA(path);
    if (!h) { log_s("wgmod: could not load system version.dll\n"); return 0; }
#define X(n) p_##n = GetProcAddress(h, #n);
    VERSION_EXPORTS(X)
#undef X
    return 1;
}

/* ------------------------------------------------------------------------------------------------ */
/* Hooking                                                                                           */

static u8 *g_tramp_mem;
static u32 g_tramp_used;

/* Replace the first 5 bytes at `at` with a jmp to `to`; return a trampoline that runs the original. */
static void *hook5(u32 at, const u8 expect[5], void *to)
{
    u8 *p = (u8 *)at;
    for (int i = 0; i < 5; i++)
        if (p[i] != expect[i]) { log_hex("wgmod: unexpected bytes, not hooking ", at); return 0; }

    if (!g_tramp_mem) g_tramp_mem = VirtualAlloc(0, 4096, 0x3000 /*COMMIT|RESERVE*/, 0x40 /*RWX*/);
    if (!g_tramp_mem) return 0;
    u8 *t = g_tramp_mem + g_tramp_used;
    g_tramp_used += 16;
    memcpy(t, p, 5);
    t[5] = 0xE9;
    *(u32 *)(t + 6) = (at + 5) - (u32)(t + 10);

    u32 old;
    VirtualProtect(p, 5, 0x40, &old);
    p[0] = 0xE9;
    *(u32 *)(p + 1) = (u32)to - (at + 5);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    log_hex("wgmod: hooked ", at);
    return t;
}

/* ------------------------------------------------------------------------------------------------ */
/* Game functions and layout                                                                         */

#define DMG_BRIDGE      0x00C
#define DMG_SUPPRESSION 0x190
#define DMG_STATE       0x1B0
#define SNAP_STATE      0x020
#define PANEL_TEXT      0x0C0

typedef void(THISCALL *fn_void)(void *);
typedef void(THISCALL *fn_void_int)(void *, int);
typedef void(THISCALL *fn_void_ptr)(void *, void *);
typedef float(THISCALL *fn_float)(void *);
typedef void *(THISCALL *fn_ptr)(void *);
typedef void *(THISCALL *fn_ptr_ptr)(void *, void *);
typedef void *(__attribute__((cdecl)) *fn_alloc)(u32);

#define GetEffectiveMaxSuppression ((fn_float)0x00BFEA80)
#define GameAlloc                  ((fn_alloc)0x00528A20)
#define FmtStringCtor              ((fn_ptr_ptr)0x004E6B00)  /* (this, const char *) */
#define TextFromParametric         ((fn_ptr_ptr)0x007310B0)  /* (text*, obj*) */
#define WidgetSetText              ((fn_ptr_ptr)0x010E6300)  /* (widget, text*) */
#define TextDtor                   ((fn_void)0x00732230)

#define VT_PARAMETRIC_TEXT_INT 0x019FBE74  /* TParametricLocalisedText<char[3], int, ...> */
#define VT_ARG_CHAR3           0x019FB104  /* TArgForLocalisedFormat<char[3]> */
#define VT_ARG_INT             0x019FBE5C  /* TArgForLocalisedFormat<int> */
#define VT_ARG_NONE            0x0197E9B4  /* TArgForLocalisedFormat<NotAParameter> */
#define STR_PERCENT1           0x019313C4  /* "%1" */

/* packed snapshot state: bit30 marker | bits17-29 max | bits2-16 value | bits0-1 state */
#define PACK_MARK 0x40000000u

static u32 pack(int state, float supp, float max)
{
    if (supp < 0) supp = 0;
    if (max < 1) max = 1;
    u32 s = (u32)supp; if ((float)s < supp) s++;          /* ceil: only 0 when fully recovered */
    u32 m = (u32)(max + 0.5f);
    if (s > 0x7FFF) s = 0x7FFF;
    if (m > 0x1FFF) m = 0x1FFF;
    return PACK_MARK | (m << 17) | (s << 2) | ((u32)state & 3);
}

/* Last packed value published per damage module, to avoid republishing every regen tick. */
#define CACHE_SIZE 4096
static struct { void *mod; u32 val; } g_cache[CACHE_SIZE];

static u32 *cache_slot(void *mod)
{
    u32 h = ((u32)mod >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (CACHE_SIZE - 1);
        if (g_cache[k].mod == mod || g_cache[k].mod == 0) { g_cache[k].mod = mod; return &g_cache[k].val; }
    }
    u32 k = h & (CACHE_SIZE - 1);
    g_cache[k].mod = mod;
    return &g_cache[k].val;
}

static void publish_packed(u8 *mod, int force)
{
    void **bridge = *(void ***)(mod + DMG_BRIDGE);
    if (!bridge) return;
    int state = *(int *)(mod + DMG_STATE);
    if (state < 0 || state > 3) return;
    u32 v = pack(state, *(float *)(mod + DMG_SUPPRESSION), GetEffectiveMaxSuppression(mod));
    u32 *slot = cache_slot(mod);
    if (!force && *slot == v) return;
    *slot = v;
    fn_ptr get_writable = (fn_ptr)(*(void ***)bridge)[0x20 / 4];
    u8 *snap = get_writable(bridge);
    if (snap) *(u32 *)(snap + SNAP_STATE) = v;
}

/* sim side */
static fn_void orig_update_morale;
static void THISCALL hk_update_morale(void *mod)
{
    orig_update_morale(mod);
    publish_packed(mod, 0);
}

static fn_void_ptr orig_publish_all;  /* (module, arg) ret 4 */
static void THISCALL hk_publish_all(void *mod, void *arg)
{
    orig_publish_all(mod, arg);
    publish_packed(mod, 1);
}

/* UI side */
static void set_widget_int(void *widget, int value)
{
    u32 *obj = GameAlloc(0x38);
    if (!obj) return;
    obj[0] = VT_PARAMETRIC_TEXT_INT;
    obj[1] = 0;
    obj[2] = VT_ARG_CHAR3;
    FmtStringCtor(&obj[3], (void *)STR_PERCENT1);
    obj[4] = VT_ARG_INT;
    obj[5] = (u32)value;
    for (int i = 6; i < 14; i++) obj[i] = VT_ARG_NONE;

    u32 text[8] = {0};
    TextFromParametric(text, obj);
    WidgetSetText(widget, text);
    TextDtor(text);
}

static fn_void_int orig_set_morale;
static void THISCALL hk_set_morale(void *panel, int packed)
{
    u32 p = (u32)packed;
    if ((p & 0xC0000000u) != PACK_MARK) { orig_set_morale(panel, packed); return; }

    int state = (int)(p & 3);
    int value = (int)((p >> 2) & 0x7FFF);
    int max = (int)((p >> 17) & 0x1FFF);
    orig_set_morale(panel, state);

    if (g_mode == MODE_PERCENT && max > 0) value = (value * 100 + max - 1) / max;
    void *widget = *(void **)((u8 *)panel + PANEL_TEXT);
    if (widget) set_widget_int(widget, value);
}

/* ------------------------------------------------------------------------------------------------ */

static void install(void)
{
    static const u8 b_update[5] = {0x51, 0x56, 0x57, 0x8B, 0xF1};   /* push ecx; push esi; push edi; mov esi,ecx */
    static const u8 b_publish[5] = {0x56, 0xFF, 0x74, 0x24, 0x08};  /* push esi; push [esp+8] */
    static const u8 b_setmor[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};   /* push ebp; mov ebp,esp; push -1 */

    /* All three or nothing: a half-installed mod would show raw packed values. */
    const u8 *checks[3] = {b_update, b_publish, b_setmor};
    const u32 addrs[3] = {0xC95E00, 0xCA04C0, 0x11DE900};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 5; j++)
            if (((u8 *)addrs[i])[j] != checks[i][j]) {
                log_hex("wgmod: game build mismatch at ", addrs[i]);
                log_s("wgmod: morale number disabled (expected WarGame3.exe build 131544)\n");
                return;
            }

    orig_set_morale = (fn_void_int)hook5(0x11DE900, b_setmor, (void *)hk_set_morale);
    orig_update_morale = (fn_void)hook5(0xC95E00, b_update, (void *)hk_update_morale);
    orig_publish_all = (fn_void_ptr)hook5(0xCA04C0, b_publish, (void *)hk_publish_all);
    log_s("wgmod: morale number enabled\n");
}

BOOL WINAPI DllMain(HANDLE self, u32 reason, void *reserved)
{
    (void)reserved;
    if (reason == 1 /*DLL_PROCESS_ATTACH*/) {
        DisableThreadLibraryCalls(self);
        load_config(self);
        if (!load_real_version()) return 0;
        install();
    }
    return 1;
}
