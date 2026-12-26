/* version.dll: the file the game loads by itself (WarGame3.exe imports VERSION.dll). It forwards the version
 * exports to the system DLL, refuses to start beside an install from before the rename to Dostoyevsky UI, and
 * loads the mod, dui.dll, from its own folder. Without dui.dll the game runs unmodified. */
#include "runtime.h"
#include "version_proxy.h"

IMPORT u32 WINAPI GetFileAttributesA(const char *);
IMPORT void WINAPI FatalAppExitA(u32, const char *);

/* The settings file every old install has beside the exe. The old version.dll itself is this file's name, so
 * installing has already replaced it. */
#define LEGACY_FILE "wgmod.ini"

BOOL WINAPI DllMain(HANDLE self, u32 reason, void *reserved)
{
    (void)reserved;
    if (reason != 1 /*DLL_PROCESS_ATTACH*/) return 1;
    DisableThreadLibraryCalls(self);
    if (!load_real_version()) return 0;
    char dir[260], path[300];
    u32 n = GetModuleFileNameA(self, dir, sizeof dir);
    if (!n || n >= sizeof dir) return 1;
    while (n && dir[n-1] != '\\' && dir[n-1] != '/') n--;
    dir[n] = 0;
    path[0] = 0; scat(path, dir); scat(path, LEGACY_FILE);
    if (GetFileAttributesA(path) != 0xFFFFFFFFu) {
        FatalAppExitA(0, "Dostoyevsky UI: files from the old version of the mod are still installed.\n\n"
                         "Delete " LEGACY_FILE " from the game folder and start the game again. Copy any settings "
                         "you changed into dui.ini first. wgmod.log and wgmod.fault can be deleted too.");
        return 0;
    }
    path[0] = 0; scat(path, dir); scat(path, "dui.dll");
    if (!LoadLibraryA(path)) log_s("dui: could not load dui.dll\n");
    return 1;
}
