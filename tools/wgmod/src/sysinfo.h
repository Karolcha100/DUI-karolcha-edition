/* dui-system.txt: what the computer is, for reports about speed or trouble. Written only when the player clicks for it twice on the DEV tab,
 * beside dui.dll, and sent nowhere.
 *
 * It has: the mod's version and the settings changed from the shipped ones, the processor's name, cores and threads, the memory's size, the
 * graphics card's name, memory and driver version, the screen's size and rate, the version of Windows and of Wine, and which graphics
 * libraries the game has loaded. It has no names of people or of the computer, no folders or files, no network addresses, no serial
 * numbers or ids, and nothing about other programs. Keep it so: DEV-README.txt and the row's hint promise it.
 *
 * UI thread, on a click. Everything but kernel32 is looked up when it is asked for. */
#ifndef WGMOD_SYSINFO_H
#define WGMOD_SYSINFO_H

typedef struct { u32 size, load; unsigned long long total, free, rest[5]; } si_memory;      /* MEMORYSTATUSEX */
typedef struct { u32 size; char name[32], string[128]; u32 flags; char id[128], key[128]; } si_display;    /* DISPLAY_DEVICEA */
typedef struct { u32 oem, page; void *lo, *hi; u32 mask, processors, type, granularity, level; } si_system;     /* SYSTEM_INFO */
IMPORT BOOL WINAPI GlobalMemoryStatusEx(si_memory *);
IMPORT void WINAPI GetNativeSystemInfo(si_system *);

typedef BOOL (WINAPI *si_devices_fn)(const char *, u32, si_display *, u32);
typedef BOOL (WINAPI *si_mode_fn)(const char *, u32, void *);
typedef int (WINAPI *si_open_fn)(HANDLE, const char *, u32, u32, HANDLE *);
typedef int (WINAPI *si_query_fn)(HANDLE, const char *, u32 *, u32 *, void *, u32 *);
typedef int (WINAPI *si_close_fn)(HANDLE);
typedef const char *(*si_wine_fn)(void);
typedef int (WINAPI *si_version_fn)(void *);

static HANDLE g_si_file;
static void si_line(sbuf *b) { u32 w; sb_s(b,"\r\n"); WriteFile(g_si_file,b->b,b->n,&w,0); sb_clear(b); }
static void *si_proc(const char *dll, const char *name) { HANDLE h = LoadLibraryA(dll); return h ? GetProcAddress(h,name) : 0; }

static void si_cpuid(u32 leaf, u32 sub, u32 *r)
{ __asm__ volatile("cpuid" : "=a"(r[0]),"=b"(r[1]),"=c"(r[2]),"=d"(r[3]) : "a"(leaf),"c"(sub)); }

/* The name as the processor gives it, without the blanks it is filled up with. */
static void si_processor(char *out)
{
    u32 r[4], n = 0;
    char name[49];
    out[0] = 0;
    si_cpuid(0x80000000u,0,r);
    if (r[0] < 0x80000004u) return;
    for (u32 i = 0; i < 3; i++) { si_cpuid(0x80000002u+i,0,r); memcpy(name+i*16,r,16); }
    name[48] = 0;
    for (const char *p = name; *p; p++) if (*p != ' ' || (n && out[n-1] != ' ')) out[n++] = *p;
    while (n && out[n-1] == ' ') n--;
    out[n] = 0;
}

static u32 si_megabytes(unsigned long long bytes) { return (u32)(bytes >> 20); }

/* The card's driver, from the registry key that Windows names for it; the key itself is not written down. */
static void si_driver(sbuf *b, const char *key)
{
    si_open_fn open = (si_open_fn)si_proc("advapi32.dll","RegOpenKeyExA");
    si_query_fn query = (si_query_fn)si_proc("advapi32.dll","RegQueryValueExA");
    si_close_fn close = (si_close_fn)si_proc("advapi32.dll","RegCloseKey");
    static const char before[] = "\\Registry\\Machine\\";
    HANDLE k = 0;
    if (!open || !query || !close) return;
    for (u32 i = 0; before[i]; i++) if (((u8)key[i] | 32) != ((u8)before[i] | 32)) return;
    if (open((HANDLE)0x80000002u,key+sizeof before-1,0,0x20019 /*KEY_READ*/,&k)) return;
    char text[64];
    u32 type = 0, n = sizeof text-1;
    memset(text,0,sizeof text);
    if (!query(k,"DriverVersion",0,&type,text,&n) && type == 1) { sb_s(b,", driver "); sb_s(b,text); }
    unsigned long long bytes = 0;
    n = sizeof bytes;
    if ((query(k,"HardwareInformation.qwMemorySize",0,&type,&bytes,&n) || !bytes)) { bytes = 0; n = 4; if (query(k,"HardwareInformation.MemorySize",0,&type,&bytes,&n)) bytes = 0; }
    if (bytes) { sb_s(b,", MB "); sb_u(b,si_megabytes(bytes)); }
    close(k);
}

static void si_graphics(sbuf *b)
{
    si_devices_fn devices = (si_devices_fn)si_proc("user32.dll","EnumDisplayDevicesA");
    si_mode_fn mode = (si_mode_fn)si_proc("user32.dll","EnumDisplaySettingsA");
    static si_display d;
    char last[128];
    last[0] = 0;
    for (u32 i = 0; devices && i < 16; i++) {
        memset(&d,0,sizeof d); d.size = sizeof d;
        if (!devices(0,i,&d,0)) break;
        if (!(d.flags & 1)) continue;           /* no screen on it */
        d.string[127] = d.key[127] = d.name[31] = 0;
        u32 same = 0;
        while (last[same] && last[same] == d.string[same]) same++;
        if (last[same] || d.string[same] || !i) { sb_s(b,"Graphics card: "); sb_s(b,d.string); si_driver(b,d.key); si_line(b); }
        memcpy(last,d.string,sizeof last);
        static u8 m[256];                       /* DEVMODEA: size at 36; width, height at 108, 112; rate at 120 */
        memset(m,0,sizeof m); *(unsigned short *)(m+36) = 156;
        if (mode && mode(d.name,0xFFFFFFFFu,m)) {
            sb_s(b,d.flags & 4 ? "Screen (main): " : "Screen: ");
            sb_u(b,*(u32 *)(m+108)); sb_s(b," x "); sb_u(b,*(u32 *)(m+112)); sb_s(b,", Hz "); sb_u(b,*(u32 *)(m+120)); si_line(b);
        }
    }
}

static void si_windows(sbuf *b)
{
    static u32 v[71];       /* OSVERSIONINFOW */
    si_version_fn version = (si_version_fn)si_proc("ntdll.dll","RtlGetVersion");
    si_wine_fn wine = (si_wine_fn)si_proc("ntdll.dll","wine_get_version");
    memset(v,0,sizeof v); v[0] = 276;
    if (version && !version(v)) { sb_s(b,"Windows: "); sb_u(b,v[1]); sb_s(b,"."); sb_u(b,v[2]); sb_s(b,", build "); sb_u(b,v[3]); si_line(b); }
    sb_s(b,"Wine or Proton: "); sb_s(b,wine ? wine() : "no"); si_line(b);
    static const char *const libraries[] = {"d3d9.dll","d3d11.dll","dxgi.dll","winevulkan.dll","vulkan-1.dll","opengl32.dll"};
    sb_s(b,"Graphics libraries loaded by the game:");
    for (u32 i = 0; i < sizeof libraries/sizeof *libraries; i++) if (GetModuleHandleA(libraries[i])) { sb_s(b," "); sb_s(b,libraries[i]); }
    si_line(b);
}

static void si_settings(sbuf *b)
{
    u32 n = 0;
    sb_s(b,"Settings changed from the shipped ones:"); si_line(b);
    for (u32 i = 0; i < ST_ROWS; i++) {
        const st_row *r = &g_st_rows[i];
        if (!r->section[0] || r->sub == ST_ARROWS || r->kind == ST_SOUND || !st_changed(i)) continue;     /* a sound's name is a file of the player's */
        sb_s(b,"  ["); sb_s(b,r->section); sb_s(b,"] "); sb_s(b,r->key); sb_s(b,"="); st_ini_text(b,i); si_line(b);
        n++;
    }
    if (!n) { sb_s(b,"  none"); si_line(b); }
}

/* 1 when the file is there. */
static int si_write(void)
{
    char path[300], name[49];
    path[0] = 0; scat(path,g_dir); scat(path,"dui-system.txt");
    g_si_file = CreateFileA(path,0x40000000,1,0,2 /*CREATE_ALWAYS*/,0x80,0);
    if (g_si_file == (HANDLE)-1) return 0;
    sbuf b = SBUF(500);
    sb_s(&b,"Dostoyevsky UI " WG_VERSION ": this computer, written because the button was clicked. Nothing of it was sent anywhere."); si_line(&b);
    si_processor(name);
    si_system s;
    memset(&s,0,sizeof s);
    GetNativeSystemInfo(&s);
    sb_s(&b,"Processor: "); sb_s(&b,name[0] ? name : "unknown"); sb_s(&b,", threads "); sb_u(&b,s.processors); si_line(&b);
    si_memory m;
    memset(&m,0,sizeof m); m.size = sizeof m;
    if (GlobalMemoryStatusEx(&m)) { sb_s(&b,"Memory: MB "); sb_u(&b,si_megabytes(m.total)); sb_s(&b,", free "); sb_u(&b,si_megabytes(m.free)); si_line(&b); }
    si_graphics(&b);
    si_windows(&b);
    if (g_los_load_us > 0) { sb_s(&b,"The mod's drawing on the ground in the last battle, ms a frame: "); sb_f(&b,g_los_load_us/1000,2); si_line(&b); }
    si_settings(&b);
    CloseHandle(g_si_file);
    log_s("dui: dev: dui-system.txt written\n");
    return 1;
}
#endif
