/* Drawing on the battlefield (sketch.h): what the rail's toolbox and the options page set, and what they ask the drawing for.
 * Pure: no game, no windows.h. Requires u32. */
#ifndef WGMOD_SKETCH_STATE_H
#define WGMOD_SKETCH_STATE_H

enum { SK_PEN, SK_MARKER };
#define SK_INKS 5                       /* CO_DRAW_1 and on, colors.h */

static int g_rail_draw = 1;             /* [rail] draw: the DRAW button */
static u32 g_draw_pen_width = 100;      /* [draw], percent */
static u32 g_draw_marker_width = 100, g_draw_marker_opacity = 100;

static int g_sk_ok = 1;                 /* 0 after faults */
/* UI thread writes, IA thread reads. The last three are counters: a change is a request. */
static volatile u32 g_sk_on, g_sk_tool, g_sk_ink, g_sk_down, g_sk_press, g_sk_undo, g_sk_clear;
/* IA thread writes: strokes there are, and no room for another. */
static volatile u32 g_sk_strokes, g_sk_full;

static void sk_off(void) { g_sk_on = g_sk_down = 0; }

#endif
