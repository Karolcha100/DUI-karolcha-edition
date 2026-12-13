/* Fault log (crash_log.h): which faults it reports, the line it writes and that it never swallows an exception. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
typedef unsigned int u32;
typedef unsigned char u8;
typedef int BOOL;
typedef void *HANDLE;
#define WINAPI
#define IMPORT
#define IMAGE_LO 0x00400000u
#define IMAGE_HI 0x02268000u
static char logged[4096];
static int lines;
static void log_s(const char *s) { strcat(logged,s); lines++; }
static int mapped_ptr(const void *p, u32 n) { (void)n; return p != 0; }
void *AddVectoredExceptionHandler(u32 first, long (*handler)(void *)) { (void)first; (void)handler; return (void *)1; }
#include "../src/crash_log.h"

static int failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); failed = 1; } } while (0)

int main(void)
{
    u8 *page = mmap(0,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    u32 *stack = (u32 *)page;
    u8 context[716];
    fault_record record;
    fault_pointers pointers = {&record,context};
    g_fault_self = 0x6A490000; g_fault_self_size = 0x1B8E000; g_fault_self_stamp = 0x6B1E5851;
    memset(&record,0,sizeof record);
    memset(context,0,sizeof context);
    memset(stack,0,4096);
    stack[3] = 0x6A4A8903; stack[7] = 0x12345678; stack[9] = 0x6A4A1000;
    *(u32 *)(context+FAULT_CTX_ESP) = (u32)(unsigned long)stack;
    *(u32 *)(context+FAULT_CTX_EAX) = 0x84CE15EE;

    /* The 2026-12-13 crash. */
    record.code = 0xC0000005u; record.parameters = 2; record.information[0] = 0; record.information[1] = 0x84CE162Au;
    *(u32 *)(context+FAULT_CTX_EIP) = 0x6A4A8983;
    CHECK(fault_handler(&pointers) == 0);
    CHECK(lines == 1);
    CHECK(strstr(logged,"wgmod: FAULT 0xC0000005 in version.dll build 0x6B1E5851 at 0x6A4A8983 (map address 0x10018983)"));
    CHECK(strstr(logged,", read of 0x84CE162A"));
    CHECK(strstr(logged," eax 0x84CE15EE"));
    CHECK(strstr(logged,"callers: 0x10018903 0x10011000"));
    CHECK(!strstr(logged,"0x12345678"));

    /* In the game's image: reported with its RVA, and capped at 4. */
    *(u32 *)(context+FAULT_CTX_EIP) = 0x00C95E00;
    record.information[0] = 1;
    for (int i = 0; i < 6; i++) fault_handler(&pointers);
    CHECK(lines == 5);
    CHECK(strstr(logged,"in WarGame3.exe, wgmod build 0x6B1E5851 at 0x00C95E00 (RVA 0x00895E00), write to"));

    /* Elsewhere (a handled IsBadReadPtr probe in kernelbase) and other codes are ignored. */
    *(u32 *)(context+FAULT_CTX_EIP) = 0x76CC1234;
    fault_handler(&pointers);
    record.code = 0x80000003u; *(u32 *)(context+FAULT_CTX_EIP) = 0x6A4A8983;
    fault_handler(&pointers);
    CHECK(lines == 5);
    CHECK(!g_fault_busy);
    if (!failed) printf("crash log: faults in the DLL and the game are described once each, others ignored, never handled: pass\n");
    return failed;
}
