/* Fault logging. The game writes its own minidump on a crash, but wgmod.log said nothing about it; this vectored
 * handler adds one line per access violation (and other fatal codes) raised in this DLL or in WarGame3.exe: the code,
 * where, what was touched, the registers, and the stack words that point into this DLL (an approximate call chain).
 * It only logs: the exception goes on to the game's handlers unchanged. Faults elsewhere (IsBadReadPtr's own probes
 * run in kernelbase and are handled there) are ignored, so a handled probe never reaches the log. Map an address as
 * `address - base + 0x10000000` against build/version.map of the same build (the line carries the build's timestamp).
 * Requires runtime.h and game_api.h. */
#ifndef WGMOD_CRASH_LOG_H
#define WGMOD_CRASH_LOG_H

IMPORT void *WINAPI AddVectoredExceptionHandler(u32 first, long (WINAPI *handler)(void *));

typedef struct { u32 code, flags; void *chained; u32 address, parameters, information[15]; } fault_record;
typedef struct { fault_record *record; u8 *context; } fault_pointers;
#define FAULT_CTX_EDI 0x9C
#define FAULT_CTX_ESI 0xA0
#define FAULT_CTX_EBX 0xA4
#define FAULT_CTX_EDX 0xA8
#define FAULT_CTX_ECX 0xAC
#define FAULT_CTX_EAX 0xB0
#define FAULT_CTX_EBP 0xB4
#define FAULT_CTX_EIP 0xB8
#define FAULT_CTX_ESP 0xC4

static u32 g_fault_self, g_fault_self_size, g_fault_self_stamp;
static volatile u32 g_fault_ours, g_fault_game, g_fault_busy;

static u32 fault_image_size(u32 base) { return base ? *(const u32 *)(base+*(const u32 *)(base+0x3C)+24+56) : 0; }

static void fault_hex(char **p, u32 v)
{
    const char *hex = "0123456789ABCDEF";
    *(*p)++ = '0'; *(*p)++ = 'x';
    for (int i = 7; i >= 0; i--) *(*p)++ = hex[(v >> (i*4)) & 15];
}
static void fault_text(char **p, const char *s) { while (*s) *(*p)++ = *s++; }

/* The first code that stops the process unless something handles it. */
static int fault_fatal(u32 code)
{
    return code == 0xC0000005u || code == 0xC000001Du || code == 0xC0000094u || code == 0xC00000FDu ||
           code == 0xC0000096u || code == 0xC0000025u;
}

static long WINAPI fault_handler(void *pointers)
{
    const fault_pointers *e = pointers;
    if (!e || !e->record || !e->context || !fault_fatal(e->record->code)) return 0;
    u32 eip = *(const u32 *)(e->context+FAULT_CTX_EIP);
    int ours = eip-g_fault_self < g_fault_self_size, game = !ours && eip-IMAGE_LO < IMAGE_HI-IMAGE_LO;
    if (!ours && !game) return 0;
    if (ours ? g_fault_ours >= 16 : g_fault_game >= 4) return 0;
    if (__sync_lock_test_and_set(&g_fault_busy,1)) return 0;
    if (ours) g_fault_ours++; else g_fault_game++;
    char line[640], *p = line;
    fault_text(&p,"wgmod: FAULT ");
    fault_hex(&p,e->record->code);
    fault_text(&p,ours ? " in version.dll build " : " in WarGame3.exe, wgmod build ");
    fault_hex(&p,g_fault_self_stamp);
    fault_text(&p," at ");
    fault_hex(&p,eip);
    fault_text(&p,ours ? " (map address " : " (RVA ");
    fault_hex(&p,ours ? eip-g_fault_self+0x10000000u : eip-IMAGE_LO);
    fault_text(&p,")");
    if (e->record->code == 0xC0000005u && e->record->parameters >= 2) {
        fault_text(&p,e->record->information[0] == 0 ? ", read of " : e->record->information[0] == 1 ? ", write to " : ", execute of ");
        fault_hex(&p,e->record->information[1]);
    }
    static const struct { u32 at; const char *name; } regs[] = {
        {FAULT_CTX_EAX," eax "},{FAULT_CTX_ECX," ecx "},{FAULT_CTX_EDX," edx "},{FAULT_CTX_EBX," ebx "},
        {FAULT_CTX_ESI," esi "},{FAULT_CTX_EDI," edi "},{FAULT_CTX_EBP," ebp "},{FAULT_CTX_ESP," esp "}};
    for (u32 i = 0; i < sizeof regs/sizeof regs[0]; i++) {
        fault_text(&p,regs[i].name);
        fault_hex(&p,*(const u32 *)(e->context+regs[i].at));
    }
    /* Stack words inside this DLL: return addresses, nearest first. */
    const u32 *stack = (const u32 *)*(const u32 *)(e->context+FAULT_CTX_ESP);
    u32 shown = 0;
    if (mapped_ptr(stack,64*4)) {
        fault_text(&p,"\n  callers:");
        for (u32 i = 0; i < 64 && shown < 8; i++)
            if (stack[i]-g_fault_self < g_fault_self_size) { *p++ = ' '; fault_hex(&p,stack[i]-g_fault_self+0x10000000u); shown++; }
    }
    *p++ = '\n'; *p = 0;
    log_s(line);
    __sync_lock_release(&g_fault_busy);
    return 0;   /* EXCEPTION_CONTINUE_SEARCH */
}

static void install_fault_log(HANDLE self)
{
    g_fault_self = (u32)self;
    g_fault_self_size = fault_image_size(g_fault_self);
    g_fault_self_stamp = *(const u32 *)(g_fault_self+*(const u32 *)(g_fault_self+0x3C)+8);
    if (!AddVectoredExceptionHandler(0,fault_handler)) log_s("wgmod: fault log unavailable\n");
}

#endif
