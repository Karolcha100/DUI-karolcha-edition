/* The version.dll loader's startup decisions, against mocked Windows APIs: the old-install check and where dui.dll
 * is loaded from. The export forwarding itself is only exercised by the game. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/loader.c"

static const char *system_dir = "C:\\Windows\\System32";
static const char *present;   /* the one extra file that exists beside the loader */
static char loaded[4][300], fatal[512];
static u32 nloaded;

BOOL WINAPI DisableThreadLibraryCalls(HANDLE h) { (void)h; return 1; }
void WINAPI OutputDebugStringA(const char *s) { (void)s; }
BOOL WINAPI WriteFile(HANDLE h, const void *p, u32 n, u32 *w, void *o)
{ (void)h; (void)p; (void)o; *w = n; return 1; }
u32 WINAPI GetSystemDirectoryA(char *path, u32 cap) { (void)cap; strcpy(path, system_dir); return (u32)strlen(path); }
u32 WINAPI GetModuleFileNameA(HANDLE h, char *path, u32 cap)
{ (void)h; (void)cap; strcpy(path, "D:\\Wargame\\version.dll"); return (u32)strlen(path); }
HANDLE WINAPI LoadLibraryA(const char *name) { strcpy(loaded[nloaded++], name); return (HANDLE)1; }
void *WINAPI GetProcAddress(HANDLE h, const char *name) { (void)h; (void)name; return (void *)1; }
u32 WINAPI GetFileAttributesA(const char *path)
{ return present && !strcmp(path, present) ? 0x80u : 0xFFFFFFFFu; }
void WINAPI FatalAppExitA(u32 action, const char *text) { (void)action; strcpy(fatal, text); }

static void start(const char *file) { present = file; nloaded = 0; fatal[0] = 0; DllMain((HANDLE)1, 1, 0); }

int main(void)
{
    start(0);
    assert(!fatal[0] && nloaded == 2);
    assert(!strcmp(loaded[0], "C:\\Windows\\System32\\version.dll"));
    assert(!strcmp(loaded[1], "D:\\Wargame\\dui.dll"));

    start("D:\\Wargame\\wgmod.ini");
    assert(strstr(fatal, "Delete wgmod.ini") && nloaded == 1);   /* the mod is not loaded */

    start("D:\\Wargame\\dui.ini");
    assert(!fatal[0] && nloaded == 2);
    printf("loader: old install refused, dui.dll loaded from the loader's folder: pass\n");
    return 0;
}
