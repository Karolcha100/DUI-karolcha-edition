/* The DEV tab ([dev] in dui.ini, shown with [dev] tab): what its rows set and what its buttons say. dev.h and selftest.h do the
 * work; DEV-README.txt, in the package, tells players what each row does. Pure: no game, no windows.h. Requires u32, u8. */
#ifndef WGMOD_DEV_STATE_H
#define WGMOD_DEV_STATE_H

#include "log_level.h"

static int g_dev_tab;           /* [dev] tab */
/* Without the DEV tab the picture of hidden ground always reaches as far as anybody spots, and one thread works it out: a shorter one
 * hides ground that matters, more threads are for trying out. 0, to the spotting range of the unit itself, is a picture of its own kind and always allowed. With it both can be set, and stand out in red on the page. */
#define DV_RANGE_LEAST 3500u
#define DV_THREADS     1u
static void dv_limit(u32 *range, u32 *threads) { if (!g_dev_tab) { if (*range && *range < DV_RANGE_LEAST) *range = DV_RANGE_LEAST; *threads = DV_THREADS; } }

static int g_dev_frames;        /* [dev] frames: frame times on the battle's screen */
static int g_dev_sync;          /* [dev] sync_code: the sync code on the battle's screen */
static const char *const g_log_names[] = {"SMALL","NORMAL","FULL"}, *const g_log_ini[] = {"small","normal","full"};

/* A deck with every kind of unit the full test wants, for the game's own import in the armoury: US, no specialisation, 17 cards, 26
 * of 60 activation points, only units with a place in the shipped game. Its format and contents: tools/re/deck-notes.md. */
#define DV_DECK_CODE "@AM+AicckBG0SAmJIlgxck+JPyoQkCJDCQUk4JfilEpKKyAs0"

enum { DV_SELFTEST, DV_ALL, DV_BENCH, DV_DECK, DV_SYSTEM, DV_BUTTONS };
static u32 g_dv_button[DV_BUTTONS];             /* the rows' values; never change */
static char g_dv_say[DV_BUTTONS][40];           /* on the button */
static u8 g_dv_can[DV_BUTTONS], g_dv_lit[DV_BUTTONS];

/* Kinds of units the full test wants, by the descriptor's Factory: the deck's categories. */
enum { DK_TANK, DK_INFANTRY, DK_HELICOPTER, DK_RECON, DK_SUPPORT, DK_SUPPLY, DK_PLANE, DK_KINDS };
static const u8 g_dk_factory[DK_KINDS] = {9,6,11,10,13,3,7};
static const char *const g_dk_names[DK_KINDS] = {"TANK","INFANTRY","HELICOPTER","RECON","ARTILLERY (SUPPORT)","SUPPLY","PLANE"};
static u32 g_dk_row[DK_KINDS];
static char g_dk_say[DK_KINDS][80];             /* "M1A2: 4 IN YOUR DECK, 1 ON THE MAP" */
#endif
