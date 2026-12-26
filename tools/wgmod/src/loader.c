/* version.dll: the file the game loads by itself (WarGame3.exe imports VERSION.dll). It forwards the version
 * exports to the system DLL, refuses to start beside an install from before the rename to Dostoyevsky UI, and
 * loads the mod, dui.dll, from its own folder. Without dui.dll the game runs unmodified. */
#include "runtime.h"
#include "version_proxy.h"

IMPORT u32 WINAPI GetFileAttributesW(const unsigned short *);
IMPORT HANDLE WINAPI LoadLibraryW(const unsigned short *);
IMPORT void WINAPI FatalAppExitA(u32, const char *);

/* The settings file every old install has beside the exe. The old version.dll itself is this file's name, so
 * installing has already replaced it. */
#define LEGACY_FILE "wgmod.ini"

/* This folder's file `name` in path, whose folder part is n long. */
static const unsigned short *beside(unsigned short *path, u32 n, const char *name)
{
    do path[n++] = (u8)*name; while (*name++);
    return path;
}

BOOL WINAPI DllMain(HANDLE self, u32 reason, void *reserved)
{
    (void)reserved;
    if (reason != 1 /*DLL_PROCESS_ATTACH*/) return 1;
    DisableThreadLibraryCalls(self);
    if (!load_real_version()) return 0;
    /* Wide: the game's folder may have a name the system's ANSI code page cannot spell. */
    unsigned short path[300];
    u32 n = GetModuleFileNameW(self, path, 260);
    if (!n || n >= 260) return 1;
    while (n && path[n-1] != '\\' && path[n-1] != '/') n--;
    if (GetFileAttributesW(beside(path, n, LEGACY_FILE)) != 0xFFFFFFFFu) {
        FatalAppExitA(0, "Dostoyevsky UI: files from the old version of the mod are still installed.\n\n"
                         "Delete " LEGACY_FILE " from the game folder and start the game again. Copy any settings "
                         "you changed into dui.ini first. wgmod.log and wgmod.fault can be deleted too.");
        return 0;
    }
    if (!LoadLibraryW(beside(path, n, "dui.dll"))) log_s("dui: could not load dui.dll\n");
    return 1;
}
