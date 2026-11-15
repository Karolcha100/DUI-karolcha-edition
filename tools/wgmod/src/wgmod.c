/*
 * wgmod: HUD tweaks for Wargame: Red Dragon (WarGame3.exe build 131544), loaded as a version.dll proxy.
 *
 * Morale number: the selected-unit panel shows the unit's suppression value instead of
 * CALM / WORRIED / SHAKEN / PANICKED, keeping the game's per-state colour.
 *
 * Airport countdown: planes refitting in the airport panel show the seconds until they're ready instead of
 * the sliding progress bar (see "Airport refit countdown" below).
 *
 * Label morale colour: the unit name on battlefield labels turns yellow / orange / red when the unit is worried /
 * shaken / panicked (see "Battlefield label morale colour" below).
 *
 * Instant weapon icons: the weapons-off order flips the selected unit's weapon buttons at once, like clicking
 * them does (see "Instant weapon icons" below).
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
#include "game_palette.h"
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
IMPORT u32 WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, u32, const char *);
IMPORT HANDLE WINAPI CreateFileA(const char *, u32, u32, void *, u32, u32, HANDLE);
IMPORT BOOL WINAPI WriteFile(HANDLE, const void *, u32, u32 *, void *);
IMPORT BOOL WINAPI CloseHandle(HANDLE);
IMPORT BOOL WINAPI DisableThreadLibraryCalls(HANDLE);
IMPORT void WINAPI OutputDebugStringA(const char *);
IMPORT HANDLE WINAPI GetModuleHandleA(const char *);
IMPORT u32 WINAPI GetTickCount(void);
IMPORT BOOL WINAPI QueryPerformanceCounter(long long *);
IMPORT BOOL WINAPI QueryPerformanceFrequency(long long *);

int _fltused = 0;

void *memset(void *d, int c, u32 n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, u32 n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
int memcmp(const void *a, const void *b, u32 n)
{
    const u8 *p = a, *q = b;
    for (; n--; p++, q++) if (*p != *q) return *p < *q ? -1 : 1;
    return 0;
}

#include "event_queue.h"
static void events_config(const char *path);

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
    char buf[96], *p = buf;
    const char *hex = "0123456789ABCDEF";
    while (*label && p < buf + sizeof buf - 12) *p++ = *label++;   /* room for 0x, 8 digits, \n, 0 */
    *p++ = '0'; *p++ = 'x';
    for (int i = 7; i >= 0; i--) *p++ = hex[(v >> (i * 4)) & 15];
    *p++ = '\n'; *p = 0;
    log_s(buf);
}

enum { MODE_RAW = 0, MODE_PERCENT = 1 };
static int g_mode = MODE_RAW;
static int g_countdown = 1;   /* [airport] countdown */
static int g_label_colour = 1;   /* [labels] morale_colour */
static int g_label_probe;        /* [labels] probe: label redesign step 1 test shapes (labels.h) */
static int g_label_dump;         /* [labels] dump: label field logger (labels.h) */
static int g_label_redesign;     /* [labels] redesign: the redesigned label status elements (labels.h) */
static int g_weapon_icons = 1;   /* [weapons] instant_icons */
static int g_los_overlay;        /* [los] enabled: sampled ground visibility */
static u32 g_los_overlay_cells = 512;
static u32 g_los_overlay_budget = 3000;
static u32 g_los_overlay_opacity = 100;
static u32 g_los_overlay_grid_metres = 100; /* [los] grid_m: hidden-ground grid spacing */
static int g_los_profile;        /* [los] profile: bounded query/render timing logs */
static int g_panel_redraw;      /* [panel] redraw (defined with the feature in panel.h) */
static int g_panel_batch = 1;   /* [panel] batch: one vertex batch per frame instead of one FillRect per rectangle */
static int g_panel_dump;        /* [panel] dump: log the selected unit's data and the sim ammo state (panel_dump.h) */
static int g_panel_detail_always;   /* [panel] fire_detail=1: fire detail above every weapon, not only engaged ones */
static u32 g_panel_scale = 125;     /* [panel] scale: percentage of the redesigned panel's original size */
static int g_rail_redraw;       /* [rail] redraw: right-side score/marker/player rail */
static char g_panel_font[64];   /* [panel] font: TTF next to version.dll for the panel text ("" = built-in) */
static char g_panel_font_face[64]; /* [panel] font_face: its family name, checked against what GDI picks */

static void load_config(HANDLE self)
{
    char path[300];
    GetModuleFileNameA(self, g_dir, sizeof g_dir);
    for (int i = (int)slen(g_dir) - 1; i >= 0 && g_dir[i] != '\\' && g_dir[i] != '/'; i--) g_dir[i] = 0;

    path[0] = 0; scat(path, g_dir); scat(path, "wgmod.log");
    g_log = CreateFileA(path, 0x40000000 /*GENERIC_WRITE*/, 1 /*SHARE_READ*/, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0);

    path[0] = 0; scat(path, g_dir); scat(path, "wgmod.ini");
    events_config(path);
    g_mode = (int)GetPrivateProfileIntA("morale", "display", MODE_RAW, path);
    g_countdown = (int)GetPrivateProfileIntA("airport", "countdown", 1, path);
    g_label_colour = (int)GetPrivateProfileIntA("labels", "morale_colour", 1, path);
    g_label_probe = (int)GetPrivateProfileIntA("labels", "probe", 0, path);
    g_label_dump = (int)GetPrivateProfileIntA("labels", "dump", 0, path);
    g_label_redesign = (int)GetPrivateProfileIntA("labels", "redesign", 0, path);
    g_weapon_icons = (int)GetPrivateProfileIntA("weapons", "instant_icons", 1, path);
    g_los_overlay = (int)GetPrivateProfileIntA("los", "enabled", 0, path);
    g_los_overlay_cells = GetPrivateProfileIntA("los", "cells", 512, path);
    g_los_overlay_budget = GetPrivateProfileIntA("los", "budget_us", 3000, path);
    g_los_overlay_opacity = GetPrivateProfileIntA("los", "opacity", 100, path);
    g_los_overlay_grid_metres = GetPrivateProfileIntA("los", "grid_m", 100, path);
    g_los_profile = (int)GetPrivateProfileIntA("los", "profile", 0, path);
    g_panel_redraw = (int)GetPrivateProfileIntA("panel", "redraw", 0, path);
    g_panel_batch = (int)GetPrivateProfileIntA("panel", "batch", 1, path);
    g_panel_dump = (int)GetPrivateProfileIntA("panel", "dump", 0, path);
    g_panel_detail_always = (int)GetPrivateProfileIntA("panel", "fire_detail", 0, path) == 1;
    g_panel_scale = GetPrivateProfileIntA("panel", "scale", 125, path);
    if (g_panel_scale < 50 || g_panel_scale > 200) g_panel_scale = 125;
    g_rail_redraw = (int)GetPrivateProfileIntA("rail", "redraw", 1, path);
    GetPrivateProfileStringA("panel", "font", "bombard.ttf", g_panel_font, sizeof g_panel_font, path);
    GetPrivateProfileStringA("panel", "font_face", "Bombardier", g_panel_font_face, sizeof g_panel_font_face, path);
    if (g_los_overlay_cells < 16 || g_los_overlay_cells > 512 || (g_los_overlay_cells & 1))
        g_los_overlay_cells = 512;
    if (g_los_overlay_budget < 1000 || g_los_overlay_budget > 10000) g_los_overlay_budget = 3000;
    if (g_los_overlay_opacity < 1 || g_los_overlay_opacity > 100) g_los_overlay_opacity = 100;
    if (g_los_overlay_grid_metres > 1000) g_los_overlay_grid_metres = 100;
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

static int bytes_match(u32 at, const u8 *expect, u32 len)
{
    for (u32 i = 0; i < len; i++)
        if (((const u8 *)at)[i] != expect[i]) { log_hex("wgmod: game build mismatch at ", at); return 0; }
    return 1;
}

/* Replace the first `len` bytes at `at` (whole, position-independent instructions, len >= 5) with a jmp
 * to `to`; return a trampoline that runs those instructions and jumps back. */
static void *hook(u32 at, const u8 *expect, u32 len, void *to)
{
    u8 *p = (u8 *)at;
    if (len < 5 || len > 16 || !bytes_match(at, expect, len)) return 0;

    if (!g_tramp_mem) g_tramp_mem = VirtualAlloc(0, 4096, 0x3000 /*COMMIT|RESERVE*/, 0x40 /*RWX*/);
    if (!g_tramp_mem || g_tramp_used + 32 > 4096) return 0;
    u8 *t = g_tramp_mem + g_tramp_used;
    g_tramp_used += 32;
    memcpy(t, p, len);
    t[len] = 0xE9;
    *(u32 *)(t + len + 1) = (at + len) - (u32)(t + len + 5);

    u32 old;
    VirtualProtect(p, len, 0x40, &old);
    p[0] = 0xE9;
    *(u32 *)(p + 1) = (u32)to - (at + 5);
    for (u32 i = 5; i < len; i++) p[i] = 0x90;
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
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

/* Morale state per unit id, for the battlefield labels. The UI only receives a unit's damage data (and its morale)
 * while the unit is selected, so the labels can't read it there; the sim's morale module is updated for every unit.
 * Its bridge's UI data object carries the owner's TObjectId at +0x14 (every UI module data does), so each sim update
 * records id -> state here. Written only by the sim thread (state before key), read by the UI thread; entries are
 * never removed (a dead unit's label is gone with it). */
#define MDATA_OWNER_ID 0x014
#define MSTATE_SIZE 4096
static struct { volatile u32 key; volatile u32 state; } g_mstate[MSTATE_SIZE];   /* key = id + 1, 0 = empty */
static volatile u32 g_mstate_writes, g_mstate_nobridge;

static u32 mstate_hash(u32 id) { return (id ^ (id >> 16)) * 2654435761u; }

static void mstate_record(u8 *mod)
{
    u8 *bridge = *(u8 **)(mod + DMG_BRIDGE);
    u8 *data = (u32)bridge >= 0x10000u ? *(u8 **)(bridge + 0x1C) : 0;
    if ((u32)data < 0x10000u) { g_mstate_nobridge++; return; }
    u32 state = *(u32 *)(mod + DMG_STATE), key = *(u32 *)(data + MDATA_OWNER_ID) + 1;
    if (state > 3 || !key) return;
    u32 h = mstate_hash(key - 1);
    for (u32 i = 0; i < 32; i++) {
        u32 k = (h + i) & (MSTATE_SIZE - 1);
        if (g_mstate[k].key == key) { g_mstate[k].state = state; break; }
        if (g_mstate[k].key == 0) { g_mstate[k].state = state; g_mstate[k].key = key; break; }
    }
    g_mstate_writes++;
}

/* Morale state 0..3 of unit id; -1 if not recorded. */
static int mstate_get(u32 id)
{
    u32 key = id + 1, h = mstate_hash(id);
    for (u32 i = 0; i < 32; i++) {
        u32 k = (h + i) & (MSTATE_SIZE - 1);
        u32 kk = g_mstate[k].key;
        if (kk == key) return (int)g_mstate[k].state;
        if (kk == 0) return -1;
    }
    return -1;
}

/* sim side */
static fn_void orig_update_morale;
static void THISCALL hk_update_morale(void *mod)
{
    orig_update_morale(mod);
    mstate_record(mod);
    publish_packed(mod, 0);
}

static fn_void_ptr orig_publish_all;  /* (module, arg) ret 4 */
static void THISCALL hk_publish_all(void *mod, void *arg)
{
    orig_publish_all(mod, arg);
    mstate_record(mod);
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
/* Airport refit countdown                                                                           */
/*
 * Sim side, TModernWarfareTeamAirportModule keeps per-plane maps of remaining refuel / rearm / repair
 * steps (one step per 0.2 s logic tick) and publishes, per plane, ftol(max(steps) * 0.2) = whole
 * seconds until ready (airport snapshot record +0x10). The airport panel (TUIWargame2InGameHUDAirportMenu)
 * remembers the first value it saw (T0) and on every snapshot update calls
 *   0x120AFC0 SetRefitBar(icon, float T0, float done)      done = 1 - remaining / T0
 * on the plane's TUIWargame2InGameUnitIconComponent, which starts a UI-clock animation that the icon's
 *   0x120CF90 Draw(icon+8, ctx, ?, ?)
 * renders as a dark overlay plus a gradient sliding across the icon. That bar is drawn when
 * state (+0x584) == 3 "refitting" or while the bar animation runs (+0x654 "stopped" flag clear).
 *
 * We recover remaining = T0 * (1 - done) from SetRefitBar, and in Draw we hide the bar for that one call,
 * then paint the number with the same uniform-colour rectangle drawer the bar uses (a 5x7 pixel font, since
 * the icon has no text widget of its own).
 */

#define ICON_STATE        0x584   /* icon object offsets (the Draw `this` is icon + 8) */
#define ICON_BAR_STOPPED  0x654
#define ICON_RECT         (0x14 + 8)          /* x0, y0, x1, y1 */
#define ICON_BADGE_RECT   0x5D0               /* top-left badge, 31 x 20 at scale 1: gives the HUD scale */
#define ICON_RENDER       (0xC8 + 8)          /* -> [+4] -> [+0xC] = drawer set, [+0x10] = uniform drawer */
#define STATE_REFITTING   3

typedef void(THISCALL *fn_set_refit_bar)(void *icon, float t0, float done);
typedef void(THISCALL *fn_icon_draw)(void *icon8, void *ctx, void *a2, void *a3);
typedef void(THISCALL *fn_fill_rect)(void *drawer, void *ctx, const float *rect, const u8 *rgba, int layer);
#define FillRect ((fn_fill_rect)0x010DF610)   /* thiscall(drawer, ctx, rect*, bgra*, -1), ret 0x10 */

#define REFIT_SLOTS 64
static struct { void *icon; int secs; } g_refit[REFIT_SLOTS];

static int *refit_slot(void *icon, int create)
{
    u32 h = ((u32)icon >> 3) * 2654435761u;
    for (u32 i = 0; i < REFIT_SLOTS; i++) {
        u32 k = (h + i) & (REFIT_SLOTS - 1);
        if (g_refit[k].icon == icon) return &g_refit[k].secs;
        if (g_refit[k].icon == 0) {
            if (!create) return 0;
            g_refit[k].icon = icon;
            return &g_refit[k].secs;
        }
    }
    if (!create) return 0;
    u32 k = h & (REFIT_SLOTS - 1);   /* full (shouldn't happen: one slot per icon ever created) */
    g_refit[k].icon = icon;
    return &g_refit[k].secs;
}

static fn_set_refit_bar orig_set_refit_bar;
static void THISCALL hk_set_refit_bar(void *icon, float t0, float done)
{
    float rem = t0 * (1.0f - done);
    int *slot = refit_slot(icon, 1);
    if (slot) *slot = rem > 0 ? (int)(rem + 0.5f) : 0;
    orig_set_refit_bar(icon, t0, done);
}

/* 5x7 digits, one byte per row, bit 4 = leftmost column */
static const u8 g_font[10][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
};

static float snap(float v) { return (float)(int)(v + 0.5f); }

static void draw_countdown(u8 *icon, void *ctx, int secs)
{
    u8 *r1 = *(u8 **)(icon + ICON_RENDER);
    u8 *r2 = r1 ? *(u8 **)(r1 + 4) : 0;
    u8 *set = r2 ? *(u8 **)(r2 + 0xC) : 0;
    void *drawer = set ? *(void **)(set + 0x10) : 0;
    if (!drawer || !ctx) return;

    const float *r = (const float *)(icon + ICON_RECT);
    const float *badge = (const float *)(icon + ICON_BADGE_RECT);
    float s = (badge[2] - badge[0]) / 31.0f;
    if (!(s > 0.25f && s < 8.0f)) s = 1.0f;

    char dig[6];
    int n = 0;
    if (secs > 99999) secs = 99999;
    do { dig[n++] = (char)(secs % 10); secs /= 10; } while (secs && n < 6);

    float px = snap(2.0f * s);
    if (px < 1.0f) px = 1.0f;
    float pad = px, gap = px;
    float w = n * 5 * px + (n - 1) * gap + 2 * pad;
    float h = 7 * px + 2 * pad;
    float right = snap(r[2] - 4.0f * s), top = snap(r[1] + 4.0f * s);
    float left = right - w;

    static const u8 bg[4] = {0, 0, 0, 179}, fg[4] = {255, 255, 255, 255};   /* palette Block[29], Block[2] */
    float box[4] = {left, top, right, top + h};
    FillRect(drawer, ctx, box, bg, -1);

    for (int i = 0; i < n; i++) {
        const u8 *g = g_font[(int)dig[n - 1 - i]];
        float ox = left + pad + i * (5 * px + gap), oy = top + pad;
        for (int row = 0; row < 7; row++) {
            int start = -1;
            for (int c = 0; c <= 5; c++) {   /* one rect per horizontal run of lit pixels */
                int on = c < 5 && ((g[row] >> (4 - c)) & 1);
                if (on && start < 0) start = c;
                if (!on && start >= 0) {
                    float q[4] = {ox + start * px, oy + row * px, ox + c * px, oy + (row + 1) * px};
                    FillRect(drawer, ctx, q, fg, -1);
                    start = -1;
                }
            }
        }
    }
}

static fn_icon_draw orig_icon_draw;
static void THISCALL hk_icon_draw(void *icon8, void *ctx, void *a2, void *a3)
{
    u8 *icon = (u8 *)icon8 - 8;
    int *state = (int *)(icon + ICON_STATE);
    int *slot = refit_slot(icon, 0);
    if (*state != STATE_REFITTING) {
        if (slot) *slot = -1;     /* the next refit starts without a number until its first update */
        orig_icon_draw(icon8, ctx, a2, a3);
        return;
    }
    if (!slot || *slot < 0) { orig_icon_draw(icon8, ctx, a2, a3); return; }

    /* The game publishes whole seconds rounded down, but the panel never shows a refitting 0: its update
     * (0x11D0288) drops the icon out of state 3 the moment the published value reaches 0, so the published 1
     * is the last number we ever see. Show the value as is (3, 2, 1, ready); adding 1 ended the count on 2.
     * The one refitting 0 (snapshot +0xD set) is still under a second, so it shows 1. */
    int secs = *slot > 0 ? *slot : 1;
    u8 stopped = icon[ICON_BAR_STOPPED];
    *state = 0;
    icon[ICON_BAR_STOPPED] = 1;
    orig_icon_draw(icon8, ctx, a2, a3);
    *state = STATE_REFITTING;
    icon[ICON_BAR_STOPPED] = stopped;

    draw_countdown(icon, ctx, secs);
}

/* ------------------------------------------------------------------------------------------------ */
/* Battlefield label morale colour                                                                   */
/*
 * Each unit's battlefield label is a TGfxInstanceCompanyInfoLabel (L). Its vtable update, 0x9B4930, builds
 * L+0x1D8 = container C on first use, and [C] = X, the CompanyLabel element holder. X owns the name text
 * elements (CompanyLabel::TTextElement): X+0xC0 (colour slot 2) and X+0xFC (slot 3); 0x11B97E0 sets the name
 * on both. Every TTextElement draw asks
 *   0x11B7A60 GetElementColour(X, u32 *out, slot)
 * for its colour (0xAARRGGBB; slot 2 = white, or the team colour while hovered / selected).
 *
 * To find the unit behind X: L+0x48 = selection proxy, proxy+8 = the unit's TObjectId. The UI looks units up
 * by that id in the gameplay logic's unit map, reached through the in-game selection handler H: its base
 * constructor (0x98DE00) stores H in the global 0x201DF18 and the logic holder at H+0x15C, and its destructor
 * clears both. holder->vt[1]() = logic, logic+0x2C = map (exactly the sequence at 0x98E277 and 0x9B4F4D);
 * 0x131B350(map, id) = unit proxy, and 0x131B2E0(proxy, key) its UI-side modules: the label module's +0x48 must
 * be L, which checks the id. The proxy carries the damage module (the morale) only while the unit is selected
 * (seen in game: every label's proxy had only keys +0xA4 and +0x174), so the state comes from mstate_get(id),
 * which the sim's morale hooks fill for every unit.
 *
 * We remember X -> L in the update hook, then tint slots 2 and 3 in the colour hook.
 */

#define LBL_CONTAINER   0x1D8   /* label -> C; [C] = X */
#define LBL_SEL_PROXY   0x048   /* label -> selection proxy */
#define SELPROXY_ID     0x008   /* selection proxy -> TObjectId */
#define LBLMOD_LABEL    0x048   /* UI label module -> label */
#define SEL_HANDLER     0x0201DF18  /* TSelectionHandlerInGame* while a match is running, else 0 */
#define HANDLER_HOLDER  0x15C       /* selection handler -> logic holder */
#define LOGIC_MAP       0x02C       /* logic -> unit map */
/* Code image of WarGame3.exe: game objects live on the heap, never in here. */
#define IMAGE_LO        0x00400000u
#define IMAGE_HI        0x02268000u
#define MODULE_KEYS     0x02026170  /* +0x174 label key */
#define KEY_LABEL       0x174
#define SLOT_NAME       2
#define SLOT_NAME_ALT   3

typedef void *(THISCALL *fn_ptr_u32)(void *, u32);
typedef u32 *(THISCALL *fn_label_colour)(void *x, u32 *out, int slot);
#define UnitMapFind  ((fn_ptr_u32)0x0131B350)  /* (unit map, TObjectId) -> unit proxy */
#define ProxyModule  ((fn_ptr_u32)0x0131B2E0)  /* (unit proxy, module key) -> UI-side module */

#define XMAP_SIZE 4096
static struct { void *x; void *lbl; } g_xmap[XMAP_SIZE];

static void xmap_put(void *x, void *lbl)
{
    u32 h = ((u32)x >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (XMAP_SIZE - 1);
        /* lbl == 0: dropped by the label redesign's destructor hook (labels.h); reusable */
        if (g_xmap[k].x == x || g_xmap[k].x == 0 || g_xmap[k].lbl == 0) { g_xmap[k].x = x; g_xmap[k].lbl = lbl; return; }
    }
    u32 k = h & (XMAP_SIZE - 1);   /* crowded: entries of dead labels are the likely losers */
    g_xmap[k].x = x;
    g_xmap[k].lbl = lbl;
}

static u8 *xmap_get(void *x)
{
    u32 h = ((u32)x >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (XMAP_SIZE - 1);
        if (g_xmap[k].x == x) return g_xmap[k].lbl;
        if (g_xmap[k].x == 0) return 0;
    }
    return 0;
}

static int heap_ptr(const void *p)
{
    return (u32)p >= 0x10000u && ((u32)p < IMAGE_LO || (u32)p >= IMAGE_HI);
}

static void *unit_map(void)
{
    u8 *h = *(u8 **)SEL_HANDLER;
    void **holder = h ? *(void ***)(h + HANDLER_HOLDER) : 0;
    if (!heap_ptr(holder)) return 0;
    u8 *logic = ((fn_ptr)(*(void ***)holder)[1])(holder);
    if (!heap_ptr(logic)) return 0;
    void *map = *(void **)(logic + LOGIC_MAP);
    return heap_ptr(map) ? map : 0;   /* a pointer into the image means the chain is wrong: stay off */
}

/* Why names stay untinted: counted per colour call and logged a few times, so one match shows where the chain from
 * label holder X to the unit's morale breaks (the static checks all pass, yet no tint was ever seen in game). */
enum { LD_ANY, LD_CALLS, LD_UPDATES, LD_XMAP, LD_CONT, LD_SEL, LD_MAP, LD_UNIT, LD_LBLMOD, LD_NOSTATE, LD_CALM, LD_TINT,
       LD_N };
static u32 g_ld[LD_N];
static void label_diag_log(void)
{
    static const char *const nm[LD_N] = {"colour-calls", "name-calls", "updates", "xmap-miss", "container-miss", "no-sel", "no-map",
                                         "no-unit", "lblmod-miss", "no-state", "calm", "tinted"};
    char buf[400] = "wgmod: label colour diag";
    for (int i = 0; i < LD_N; i++) {
        char num[12], *q = num + 11;
        u32 v = g_ld[i];
        *q = 0;
        do *--q = (char)('0' + v % 10); while (v /= 10);
        scat(buf, " "); scat(buf, nm[i]); scat(buf, "="); scat(buf, q);
    }
    char num[12], *q = num + 11;
    u32 v = g_mstate_writes;
    *q = 0;
    do *--q = (char)('0' + v % 10); while (v /= 10);
    scat(buf, " sim-writes="); scat(buf, q);
    v = g_mstate_nobridge; q = num + 11;
    do *--q = (char)('0' + v % 10); while (v /= 10);
    scat(buf, " sim-nobridge="); scat(buf, q);
    scat(buf, "\n");
    log_s(buf);
}

/* Morale state 0..3 of the unit behind label holder X; -1 if unknown. Only the state: the game's panel shows no more
 * for an enemy (0x11DE900), and the label can't tell an enemy from an own unit. */
static int label_state(void *x)
{
    u8 *lbl = xmap_get(x);
    if (!lbl) { g_ld[LD_XMAP]++; return -1; }
    u8 *c = *(u8 **)(lbl + LBL_CONTAINER);
    if (!c || *(void **)c != x) { g_ld[LD_CONT]++; return -1; }
    u8 *sel = *(u8 **)(lbl + LBL_SEL_PROXY);
    if (!heap_ptr(sel)) { g_ld[LD_SEL]++; return -1; }
    void *map = unit_map();
    if (!map) { g_ld[LD_MAP]++; return -1; }
    u8 *unit = UnitMapFind(map, *(u32 *)(sel + SELPROXY_ID));
    if (!unit) { g_ld[LD_UNIT]++; return -1; }
    u8 *keys = *(u8 **)MODULE_KEYS;
    u8 *lm = ProxyModule(unit, *(u32 *)(keys + KEY_LABEL));
    if (!lm || *(u8 **)(lm + LBLMOD_LABEL) != lbl) { g_ld[LD_LBLMOD]++; return -1; }
    int st = mstate_get(*(u32 *)(sel + SELPROXY_ID));
    if (st < 0) g_ld[LD_NOSTATE]++;
    return st;
}

/* Calm: the game's colour; worried: the olive palette's yellow; shaken: orange; panicked: red. */
static u32 morale_tint(u32 base, int state)
{
    static const u32 stop[3] = {GP_BLOCK_30 >> 8, GP_TEXT_3 >> 8, GP_TEXT_6 >> 8};   /* RGB */
    return state < 1 || state > 3 ? base : (base & 0xFF000000u) | stop[state - 1];
}
static fn_void orig_label_update;
static void THISCALL hk_label_update(void *lbl)
{
    orig_label_update(lbl);
    if (++g_ld[LD_UPDATES] == 1 || g_ld[LD_UPDATES] == 5000) label_diag_log();
    u8 *c = *(u8 **)((u8 *)lbl + LBL_CONTAINER);
    if (c && *(void **)c) xmap_put(*(void **)c, lbl);
}

static fn_label_colour orig_label_colour;
static u32 *THISCALL hk_label_colour(void *x, u32 *out, int slot)
{
    u32 *ret = orig_label_colour(x, out, slot);
    if (++g_ld[LD_ANY] == 1) label_diag_log();
    if ((slot == SLOT_NAME || slot == SLOT_NAME_ALT) && !g_label_redesign) {   /* the redesign keeps names white */
        u32 n = ++g_ld[LD_CALLS];
        int st = label_state(x);
        if (st == 0) g_ld[LD_CALM]++;
        if (st > 0) { g_ld[LD_TINT]++; *out = morale_tint(*out, st); }
        if (n == 1 || n == 2000 || n == 100000 || n == 2000000) label_diag_log();
    }
    return ret;
}

/* ------------------------------------------------------------------------------------------------ */
/* Instant weapon icons for the weapons-off order                                                    */
/*
 * Both ways of switching weapons off end in 0xCFFA10 SendWeaponsActive(pairs*, off, unit_id*) (cdecl), which
 * queues a TNetworkActionDeactivateWeapon. The lockstep turn delays it about a second either way.
 *
 *  - Weapon button (TToggableWeaponButton B, in a TUIWargame2InGameHUDSelectedCompanyInfoPanelWeaponInfoComponent
 *    W): the click flips B+0xF8 at once (0x118B229), then the listener 0x11DCF00 (W+0xB0) bumps W+0x108 and
 *    sends with off = !B+0xF8. The panel refresh 0x11DEA30 copies the sim state into B+0xF8 only while
 *    W+0x108 == W+0x10C; one mismatch skips one refresh, so the icon holds until the sim catches up.
 *  - Weapons-off order (TUIWargame2InGameHUDRightCubeAction 0x11CE930): one call per selected unit with all its
 *    weapons (call site 0x11CEB15). Nothing on the panel changes until the sim reports back.
 *
 * We point that call site at a wrapper that sends as before, then does what a click would have done to each
 * weapon button of the same unit in the selected-unit panel P (TUIWargame2InGameHUDSelectedCompanyInfoPanel;
 * W list at P+0x124, count P+0x128). P comes from its update 0x11E0040 and is cleared by its destructor
 * (vtable slot 0). Per W: +0xFE and +0x104 set (the listener's own checks), +0xE8 clear (that kind of button
 * sends a different action), +0x100 = unit id, and its weapon pairs (+0xF4 data, +0xF8 count) overlap the
 * sent ones. UI only: the sent action is untouched.
 */

#define PANEL_VTABLE   0x01A01210
#define PANEL_WLIST    0x124
#define PANEL_WCOUNT   0x128
#define W_BUTTON       0x0D0
#define W_PAIRS        0x0F4
#define W_NPAIRS       0x0F8
#define W_READY        0x0FE
#define W_UNIT         0x100
#define W_TOGGLEABLE   0x104
#define W_OTHER_ACTION 0x0E8
#define W_PENDING      0x108
#define B_ON           0x0F8

typedef struct { u32 cap, unused; u32 *data; u32 count; } pair_vec;   /* (turret, weapon) pairs */
typedef void(__attribute__((cdecl)) *fn_send_weapons)(pair_vec *, int off, u32 *unit_id);
typedef void *(THISCALL *fn_dtor)(void *, int flags);
#define SendWeaponsActive ((fn_send_weapons)0x00CFFA10)
#define ButtonSetOn       ((fn_void_int)0x0118C960)
#define PanelDtor         ((fn_dtor)0x011D6C50)

static u8 *g_panel;

static fn_void orig_panel_update;
static void THISCALL hk_panel_update(void *panel)
{
    g_panel = panel;
    orig_panel_update(panel);
}

static void *THISCALL hk_panel_dtor(void *panel, int flags)
{
    if (panel == g_panel) g_panel = 0;
    return PanelDtor(panel, flags);
}

static int pairs_overlap(const u32 *a, u32 na, const pair_vec *v)
{
    for (u32 i = 0; i < na; i++)
        for (u32 j = 0; j < v->count; j++)
            if (a[2 * i] == v->data[2 * j] && a[2 * i + 1] == v->data[2 * j + 1]) return 1;
    return 0;
}

static void predict_weapon_icons(const pair_vec *v, int off, u32 unit)
{
    u8 *p = g_panel;
    if (!heap_ptr(p) || *(u32 *)p != PANEL_VTABLE || !v || !heap_ptr(v->data) || v->count > 256) return;
    u8 **list = *(u8 ***)(p + PANEL_WLIST);
    u32 n = *(u32 *)(p + PANEL_WCOUNT);
    if (!heap_ptr(list) || n > 64) return;

    for (u32 i = 0; i < n; i++) {
        u8 *w = list[i];
        if (!heap_ptr(w) || !w[W_READY] || !w[W_TOGGLEABLE] || w[W_OTHER_ACTION]) continue;
        if (*(u32 *)(w + W_UNIT) != unit) continue;
        u32 *pairs = *(u32 **)(w + W_PAIRS);
        u32 np = *(u32 *)(w + W_NPAIRS);
        if (!np || np > 64 || !heap_ptr(pairs) || !pairs_overlap(pairs, np, v)) continue;
        u8 *b = *(u8 **)(w + W_BUTTON);
        if (!heap_ptr(b)) continue;
        int on = !off;
        if (b[B_ON] == on) continue;            /* already showing it: a click couldn't happen here either */
        ButtonSetOn(b, on);
        (*(u32 *)(w + W_PENDING))++;
    }
}

static void __attribute__((cdecl)) hk_send_all_weapons(pair_vec *v, int off, u32 *unit_id)
{
    SendWeaponsActive(v, off, unit_id);
    if (unit_id) predict_weapon_icons(v, off, *unit_id);
}

/* ------------------------------------------------------------------------------------------------ */

#include "los.h"
#include "panel.h"

static void install_morale(void)
{
    static const u8 b_update[5] = {0x51, 0x56, 0x57, 0x8B, 0xF1};   /* push ecx; push esi; push edi; mov esi,ecx */
    static const u8 b_publish[5] = {0x56, 0xFF, 0x74, 0x24, 0x08};  /* push esi; push [esp+8] */
    static const u8 b_setmor[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};   /* push ebp; mov ebp,esp; push -1 */

    /* All three or nothing: a half-installed mod would show raw packed values. */
    if (!bytes_match(0xC95E00, b_update, 5) || !bytes_match(0xCA04C0, b_publish, 5) ||
        !bytes_match(0x11DE900, b_setmor, 5)) {
        log_s("wgmod: morale number disabled (expected WarGame3.exe build 131544)\n");
        return;
    }
    orig_set_morale = (fn_void_int)hook(0x11DE900, b_setmor, 5, (void *)hk_set_morale);
    orig_update_morale = (fn_void)hook(0xC95E00, b_update, 5, (void *)hk_update_morale);
    orig_publish_all = (fn_void_ptr)hook(0xCA04C0, b_publish, 5, (void *)hk_publish_all);
    log_s("wgmod: morale number enabled\n");
}

static void install_airport(void)
{
    if (!g_countdown) { log_s("wgmod: airport countdown off in wgmod.ini\n"); return; }

    static const u8 b_setbar[7] = {0x80, 0xB9, 0x54, 0x06, 0x00, 0x00, 0x00};       /* cmp byte [ecx+0x654],0 */
    static const u8 b_draw[8] = {0x83, 0xEC, 0x48, 0xA1, 0x18, 0x17, 0xDD, 0x01};   /* sub esp,0x48; mov eax,[cookie] */
    /* Offsets the hooks rely on, checked where Draw and the panel use them. */
    static const u8 c_state[9] = {0x8B, 0x87, 0x7C, 0x05, 0x00, 0x00, 0x83, 0xF8, 0x03}; /* mov eax,[edi+0x57c]; cmp eax,3 */
    static const u8 c_stop[7] = {0x80, 0xBF, 0x4C, 0x06, 0x00, 0x00, 0x00};        /* cmp byte [edi+0x64c],0 */
    static const u8 c_render[6] = {0x8B, 0x8F, 0xC8, 0x00, 0x00, 0x00};            /* mov ecx,[edi+0xc8] */
    static const u8 c_chain[9] = {0x8B, 0x41, 0x04, 0x8B, 0x40, 0x0C, 0x8B, 0x50, 0x0C}; /* [ecx+4] -> [+0xc] */
    static const u8 c_drawer[3] = {0x8B, 0x40, 0x10};                              /* mov eax,[eax+0x10] */
    static const u8 c_fill[5] = {0xE9, 0x4B, 0x82, 0xFF, 0xFF};                    /* FillRect thunk */
    static const u8 c_badge[8] = {0xF3, 0x0F, 0x11, 0x96, 0xD0, 0x05, 0x00, 0x00}; /* movss [esi+0x5d0],xmm2 */

    if (!bytes_match(0x120AFC0, b_setbar, 7) || !bytes_match(0x120CF90, b_draw, 8) ||
        !bytes_match(0x120D248, c_state, 9) || !bytes_match(0x120D253, c_stop, 7) ||
        !bytes_match(0x120CFB6, c_render, 6) || !bytes_match(0x120CFBC, c_chain, 9) ||
        !bytes_match(0x120CFCC, c_drawer, 3) || !bytes_match(0x10DF610, c_fill, 5) ||
        !bytes_match(0x120C5EF, c_badge, 8)) {
        log_s("wgmod: airport countdown disabled (expected WarGame3.exe build 131544)\n");
        return;
    }
    orig_set_refit_bar = (fn_set_refit_bar)hook(0x120AFC0, b_setbar, 7, (void *)hk_set_refit_bar);
    orig_icon_draw = (fn_icon_draw)hook(0x120CF90, b_draw, 8, (void *)hk_icon_draw);
    log_s("wgmod: airport countdown enabled\n");
}

static void install_label_colour(void)
{
    if (!g_label_colour) { log_s("wgmod: label morale colour off in wgmod.ini\n"); return; }

    static const u8 b_update[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};   /* push ebp; mov ebp,esp; push -1 */
    static const u8 b_colour[5] = {0x56, 0x8B, 0x74, 0x24, 0x08};   /* push esi; mov esi,[esp+8] */
    /* Offsets and helpers the hooks rely on, checked where the game itself uses them. */
    static const u8 c_cont[6] = {0x8B, 0xB7, 0xD8, 0x01, 0x00, 0x00};             /* mov esi,[edi+0x1d8] */
    static const u8 c_holder[2] = {0x89, 0x0B};                                    /* mov [ebx],ecx: [C] = X */
    static const u8 c_sel[4] = {0x83, 0x79, 0x48, 0x00};                           /* cmp dword [ecx+0x48],0 */
    static const u8 c_id[3] = {0x89, 0x41, 0x08};                                  /* mov [ecx+8],eax */
    static const u8 c_lblmod[3] = {0x8B, 0x40, 0x48};                              /* mov eax,[eax+0x48] */
    static const u8 c_logic[19] = {0x8B, 0x8F, 0x5C, 0x01, 0x00, 0x00, 0x85, 0xC9, 0x75, 0x04, 0x33, 0xC0,
                                   0xEB, 0x05, 0x8B, 0x01, 0xFF, 0x50, 0x04};    /* [h+0x15c]->vt[1]() */
    static const u8 c_map[4] = {0x8B, 0x41, 0x2C, 0xC3};                           /* mov eax,[ecx+0x2c]; ret */
    static const u8 c_hset[6] = {0x89, 0x3D, 0x18, 0xDF, 0x01, 0x02};             /* mov [0x201df18],edi */
    static const u8 c_hhold[6] = {0x89, 0x87, 0x5C, 0x01, 0x00, 0x00};            /* mov [edi+0x15c],eax */
    static const u8 c_hclr[10] = {0xC7, 0x05, 0x18, 0xDF, 0x01, 0x02, 0, 0, 0, 0}; /* dtor: global = 0 */
    static const u8 c_klbl[11] = {0xA1, 0x70, 0x61, 0x02, 0x02, 0x8B, 0x88, 0x74, 0x01, 0x00, 0x00}; /* label key */
    static const u8 c_find[10] = {0x51, 0x56, 0x8B, 0xF1, 0xF7, 0x06, 0xFF, 0xFF, 0xFF, 0x07};  /* UnitMapFind */
    static const u8 c_module[8] = {0x51, 0xF7, 0x41, 0x08, 0xFF, 0xFF, 0xFF, 0x07};  /* ProxyModule */
    static const u8 c_slot[12] = {0xFF, 0xB6, 0xB4, 0x00, 0x00, 0x00, 0x8B, 0x8E, 0xB0, 0x00, 0x00, 0x00}; /* text draw */
    static const u8 c_name[6] = {0x8B, 0x8E, 0xC0, 0x00, 0x00, 0x00};             /* name element X+0xc0 */
    static const u8 c_name2[6] = {0x8B, 0x8E, 0xFC, 0x00, 0x00, 0x00};            /* name element X+0xfc */
    static const u8 c_slot2[2] = {0x6A, 0x02}, c_slot3[2] = {0x6A, 0x03};          /* their colour slots */

    if (!bytes_match(0x9B4930, b_update, 5) || !bytes_match(0x11B7A60, b_colour, 5) ||
        !bytes_match(0x9B49F1, c_cont, 6) || !bytes_match(0x11B27D8, c_holder, 2) ||
        !bytes_match(0x9B45D1, c_sel, 4) || !bytes_match(0x98E30E, c_id, 3) ||
        !bytes_match(0x9B5016, c_lblmod, 3) ||
        !bytes_match(0x98E277, c_logic, 19) || !bytes_match(0x5C6AA0, c_map, 4) ||
        !bytes_match(0x98E069, c_hset, 6) || !bytes_match(0x98E057, c_hhold, 6) ||
        !bytes_match(0x98EDA3, c_hclr, 10) || !bytes_match(0xB17290, c_klbl, 11) || !bytes_match(0x131B350, c_find, 10) ||
        !bytes_match(0x131B2E0, c_module, 8) || !bytes_match(0x11BD8A6, c_slot, 12) ||
        !bytes_match(0x11B97E3, c_name, 6) || !bytes_match(0x11B984E, c_name2, 6) ||
        !bytes_match(0x11B19C7, c_slot2, 2) || !bytes_match(0x11B2173, c_slot3, 2)) {
        log_s("wgmod: label morale colour disabled (expected WarGame3.exe build 131544)\n");
        return;
    }
    orig_label_update = (fn_void)hook(0x9B4930, b_update, 5, (void *)hk_label_update);
    orig_label_colour = (fn_label_colour)hook(0x11B7A60, b_colour, 5, (void *)hk_label_colour);
    log_s("wgmod: label morale colour enabled\n");
}

static void patch_u32(u32 at, u32 value)
{
    u32 old;
    VirtualProtect((void *)at, 4, 0x40, &old);
    *(u32 *)at = value;
    VirtualProtect((void *)at, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, 4);
}

static void install_weapon_icons(void)
{
    if (!g_weapon_icons) { log_s("wgmod: instant weapon icons off in wgmod.ini\n"); return; }

    static const u8 b_update[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};   /* panel update: push ebp; mov ebp,esp; push -1 */
    static const u8 c_site[13] = {0x50, 0x8D, 0x45, 0xAC, 0x50, 0xE8, 0xF6, 0x0E, 0xB3, 0xFF, 0x83, 0xC4, 0x0C};
    static const u8 c_dtor[5] = {0x56, 0x8B, 0xF1, 0xE8, 0x48};     /* panel dtor */
    static const u8 c_vt0[4] = {0x50, 0x6C, 0x1D, 0x01};            /* panel vtable[0] = 0x11D6C50 */
    /* The click path we copy (listener this = W+0xB0): checks +0xFE, +0x104, +0xE8, bumps +0x108. */
    static const u8 c_click[30] = {0x56, 0x8B, 0xF1, 0x80, 0x7E, 0x54, 0x00, 0x74, 0x57, 0x80, 0x7E, 0x4E, 0x00,
                                   0x74, 0x51, 0xE8, 0x3C, 0x52, 0x33, 0xFF, 0x8B, 0x56, 0x50, 0x8D, 0x4E, 0x50,
                                   0x3B, 0x10, 0x74, 0x42};
    static const u8 c_click2[7] = {0xFF, 0x46, 0x58, 0x80, 0x7E, 0x38, 0x00};
    static const u8 c_send[7] = {0x8D, 0x46, 0x3C, 0x50, 0xE8, 0xB3, 0x2A};        /* pairs vector W+0xEC */
    /* Refresh: pairs W+0xF4, button W+0xD0, its B+0xF8, pending W+0x108. */
    static const u8 c_ref1[6] = {0x8B, 0xB7, 0xF4, 0x00, 0x00, 0x00};
    static const u8 c_ref2[6] = {0x8B, 0xB7, 0xD0, 0x00, 0x00, 0x00};
    static const u8 c_ref3[13] = {0x80, 0xBE, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x8B, 0x87, 0x08, 0x01, 0x00, 0x00};
    static const u8 c_list[12] = {0x8B, 0x86, 0x24, 0x01, 0x00, 0x00, 0x8B, 0x8E, 0x28, 0x01, 0x00, 0x00};
    static const u8 c_set[13] = {0x8A, 0x44, 0x24, 0x04, 0x88, 0x81, 0xF8, 0x00, 0x00, 0x00, 0xC2, 0x04, 0x00};
    static const u8 c_flip[7] = {0x80, 0xB9, 0x88, 0x00, 0x00, 0x00, 0x00};        /* click flips B+0x70+0x88 */
    static const u8 c_notify[8] = {0x38, 0x86, 0x88, 0x00, 0x00, 0x00, 0x0F, 0x94}; /* listener gets !B+0xF8 */

    if (!bytes_match(0x11E0040, b_update, 5) || !bytes_match(0x11CEB10, c_site, 13) ||
        !bytes_match(0x11D6C50, c_dtor, 5) || !bytes_match(PANEL_VTABLE, c_vt0, 4) ||
        !bytes_match(0x11DCF00, c_click, 30) || !bytes_match(0x11DCF1E, c_click2, 7) ||
        !bytes_match(0x11DCF54, c_send, 7) || !bytes_match(0x11DEB19, c_ref1, 6) ||
        !bytes_match(0x11DEB3A, c_ref2, 6) || !bytes_match(0x11DEB44, c_ref3, 13) ||
        !bytes_match(0x11E01AF, c_list, 12) || !bytes_match(0x118C960, c_set, 13) ||
        !bytes_match(0x118B229, c_flip, 7) || !bytes_match(0x11F5136, c_notify, 8)) {
        log_s("wgmod: instant weapon icons disabled (expected WarGame3.exe build 131544)\n");
        return;
    }
    orig_panel_update = (fn_void)hook(0x11E0040, b_update, 5, (void *)hk_panel_update);
    if (!orig_panel_update) return;
    patch_u32(PANEL_VTABLE, (u32)hk_panel_dtor);
    patch_u32(0x11CEB16, (u32)hk_send_all_weapons - (0x11CEB15 + 5));
    log_s("wgmod: instant weapon icons enabled\n");
}

#include "events.h"
#include "rail.h"
#include "labels.h"

BOOL WINAPI DllMain(HANDLE self, u32 reason, void *reserved)
{
    (void)reserved;
    if (reason == 1 /*DLL_PROCESS_ATTACH*/) {
        DisableThreadLibraryCalls(self);
        load_config(self);
        if (!load_real_version()) return 0;
        install_morale();
        install_airport();
        install_label_colour();
        install_weapon_icons();
        install_los();
        install_panel_dump();
        install_panel_redraw();
        install_rail();
        install_label_probe();
    }
    return 1;
}
