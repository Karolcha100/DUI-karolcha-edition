/* Drawing on the battlefield (sketch.h): what the rail's toolbox and the options page set, and what they ask the drawing for.
 * Pure: no game, no windows.h. Requires u32. */
#ifndef WGMOD_SKETCH_STATE_H
#define WGMOD_SKETCH_STATE_H

enum { SK_PEN, SK_MARKER };
#define SK_INKS 5                       /* CO_DRAW_1 and on, colors.h */

static int g_rail_draw = 1;             /* [rail] draw: the DRAW button */
/* [draw], percent, by tool; a stroke keeps what it was drawn with. */
static u32 g_draw_width[2] = {100,100}, g_draw_opacity[2] = {95,45};
#define SK_WIDTH_LEAST   50
#define SK_WIDTH_MOST    300
#define SK_WIDTH_STEP    25
#define SK_OPACITY_LEAST 10
#define SK_OPACITY_MOST  100
#define SK_OPACITY_STEP  5

static int g_sk_ok = 1;                 /* 0 after faults */
/* UI thread writes, IA thread reads. From press on they are counters: a change is a request. wipe: as clear, for good. */
static volatile u32 g_sk_on, g_sk_tool, g_sk_ink, g_sk_down, g_sk_press, g_sk_undo, g_sk_redo, g_sk_clear, g_sk_wipe;
/* IA thread writes: strokes there are, and no room for another. */
static volatile u32 g_sk_strokes, g_sk_full, g_sk_can_undo, g_sk_can_redo;

/* The next step of a setting, up or down. */
static u32 sk_step(u32 v, int up, u32 least, u32 most, u32 step)
{
    v = v/step*step;
    return up ? (v+step > most ? most : v+step) : v < least+step ? least : v-step;
}

/* Ctrl+Z and Ctrl+Shift+Z while DRAW is on. what: 4 pressed, 8 repeating, 0x10 let go; key: as Windows names it, so the letter
 * on the player's own keyboard; mods: 1 Shift, 2 Ctrl, 4 Alt. 1: the game is not to have this one. */
static int sk_key(u32 what, u32 key, u32 mods)
{
    static int taken;
    if (key != 'Z') return 0;
    if (what == 0x10) { int was = taken; taken = 0; return was; }
    if (what != 4 && what != 8) return 0;
    if (!g_sk_on || (mods & 6) != 2) { if (what == 4) taken = 0; return taken; }
    taken = 1;
    __sync_fetch_and_add(mods & 1 ? &g_sk_redo : &g_sk_undo,1);
    return 1;
}

static void sk_off(void) { g_sk_on = g_sk_down = 0; }

#endif
