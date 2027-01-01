/* [arrows]: how each kind of arrow is drawn: its pattern, width, strength, arrowhead and border. Its colour is in colors.h.
 * The options page's ARROWS tab (settings_layout.h) edits them; the order display's renderer reads them in every frame, the
 * producers (orders.h, incoming.h, aircraft.h) for width and strength. Pure: no game, no windows.h. Requires u32, text.h. */
#ifndef WGMOD_LINE_STYLE_H
#define WGMOD_LINE_STYLE_H

#include "text.h"

enum { LN_SOLID, LN_DASHED, LN_DOTTED, LN_DASHDOT, LN_STYLES };
static const char *const g_ln_style_ini[LN_STYLES] = {"solid","dashed","dotted","dashdot"};

/* heads: arrowheads at the end, 0 to 3. width, opacity, head (their size): percent of the usual. border: percent of half the line's width on each side, 0 none. */
typedef struct { u32 style, heads, width, opacity, head, border, rgb; } ln_look;
#define LN_FIELDS 7
#define LN_HEADS  3

/* name, key in dui.ini, default as written there, name on the page. tests/check-config.py reads these lines. */
#define LN_LIST(X) \
    X(MOVE,"move","solid 1 100 100 100 50 000000","MOVE") \
    X(FAST,"fast_move","solid 1 100 100 100 25 FFFFFF","FAST MOVE") \
    X(REVERSE,"reverse","solid 3 100 100 100 50 000000","REVERSE") \
    X(HUNT,"attack_move","dashed 1 100 100 100 50 000000","ATTACK-MOVE") \
    X(ATTACK,"attack","solid 0 100 100 100 50 000000","ATTACK") \
    X(UNLOAD,"unload","solid 0 100 100 100 50 000000","UNLOAD") \
    X(LOAD,"load","solid 0 100 100 100 50 000000","LOAD") \
    X(SUPPLY,"supply","solid 1 100 100 100 50 000000","SUPPLY") \
    X(OTHER,"other","solid 1 100 100 100 50 000000","OTHER ORDERS") \
    X(BOUGHT,"bought","dashed 1 100 100 100 50 000000","BOUGHT UNITS") \
    X(PLANE,"plane_path","dotted 1 100 100 100 50 000000","PLANES") \
    X(HELICOPTER,"helicopter_path","dashed 1 100 100 100 50 000000","HELICOPTERS")

#define LN_ENUM(name,key,text,label) LN_##name,
enum { LN_LIST(LN_ENUM) LN_COUNT, LN_PLAIN = LN_COUNT };       /* PLAIN: not to be chosen (circles of landings) */
#define LN_KEY(name,key,text,label) key,
#define LN_TEXT(name,key,text,label) text,
#define LN_LABEL(name,key,text,label) label,
static const char *const g_ln_keys[LN_COUNT] = { LN_LIST(LN_KEY) };
static const char *const g_ln_default[LN_COUNT] = { LN_LIST(LN_TEXT) };
static ln_look g_ln[LN_COUNT+1] = {[LN_PLAIN] = {LN_SOLID,1,100,100,100,0,0}};

static const struct { u32 lo, hi; } g_ln_range[5] = {{0,LN_HEADS},{50,300},{10,100},{50,300},{0,100}};     /* heads, width, opacity, head, border */

/* "style heads width opacity head border colour", blanks or commas between; what is missing or wrong is taken from the default. */
static void ln_read(const char *s, ln_look *out)
{
    u32 *field = &out->style;
    for (u32 k = 0; k < LN_FIELDS; k++) {
        char word[16];
        u32 n = 0, v = 0, ok = 1;
        while (*s == ' ' || *s == ',' || *s == '\t') s++;
        if (!*s || *s == ';') return;
        for (; *s && *s != ' ' && *s != ',' && *s != '\t' && *s != ';'; s++) if (n < sizeof word-1) word[n++] = (char)(*s >= 'A' && *s <= 'Z' ? *s | 32 : *s);
        word[n] = 0;
        if (k == 0) {
            for (u32 i = 0; i < LN_STYLES; i++) {
                const char *a = word, *b = g_ln_style_ini[i];
                while (*a && *a == *b) { a++; b++; }
                if (*a == *b) field[0] = i;
            }
        } else if (k == LN_FIELDS-1) {
            for (u32 i = 0; i < n; i++) {
                u32 c = (u32)word[i], d = c-'0' < 10 ? c-'0' : c-'a' < 6 ? c-'a'+10 : 16;
                if (d > 15) ok = 0;
                v = v << 4 | (d & 15);
            }
            if (ok && n == 6) field[k] = v;
        } else {
            for (u32 i = 0; i < n; i++) { if ((u32)word[i]-'0' > 9 || n > 4) { ok = 0; break; } v = v*10+(u32)word[i]-'0'; }
            if (ok && v >= g_ln_range[k-1].lo && v <= g_ln_range[k-1].hi) field[k] = v;
        }
    }
}
static void ln_parse(const char *s, u32 kind, ln_look *out) { ln_read(g_ln_default[kind],out); ln_read(s,out); }

static inline void ln_defaults(ln_look *all) { for (u32 i = 0; i < LN_COUNT; i++) ln_read(g_ln_default[i],&all[i]); }

static void ln_text(sbuf *b, const ln_look *l)
{
    sb_s(b,g_ln_style_ini[l->style < LN_STYLES ? l->style : 0]);
    for (u32 k = 1; k < LN_FIELDS-1; k++) { sb_s(b," "); sb_u(b,(&l->style)[k]); }
    sb_s(b," "); sb_hex(b,l->rgb & 0xFFFFFF,6);
}
static int ln_same(const ln_look *a, const ln_look *b)
{
    for (u32 k = 0; k < LN_FIELDS; k++) if ((&a->style)[k] != (&b->style)[k]) return 0;
    return 1;
}

static const ln_look *ln_of(u32 kind) { return &g_ln[kind < LN_COUNT ? kind : LN_PLAIN]; }
static float ln_width(const ln_look *l) { return (float)l->width/100; }
/* Arrowheads, circles and the pattern go along with a wider line, half as much. */
static float ln_grow(const ln_look *l) { return (1+(float)l->width/100)/2; }
static u32 ln_alpha(const ln_look *l, u32 alpha) { return (alpha*l->opacity+50)/100; }

/* ---- the pattern ---- */

/* One period, in metres at a pattern of scale 1: pieces [from,to), a dot as long as the line is wide. */
typedef struct { float period, from[2], to[2]; u32 pieces; int dot[2]; } ln_pattern;
static int ln_pattern_of(const ln_look *l, float scale, float line, ln_pattern *o)
{
    float d = 45*scale*ln_grow(l), g = 30*scale*ln_grow(l), edge = line*(float)l->border/200;
    g += 2*edge;
    o->from[0] = 0; o->dot[0] = o->dot[1] = 0; o->pieces = 1;
    switch (l->style) {
    case LN_DASHED: o->to[0] = d; o->period = d+g; return 1;
    case LN_DOTTED: o->from[0] = line*.7f+edge; o->to[0] = o->from[0]+line; o->dot[0] = 1; o->period = line*2.4f+2*edge; return 1;     /* clear of the arrowhead */
    case LN_DASHDOT: {
        float gap = g*.6f > line*1.2f ? g*.6f : line*1.2f;
        o->to[0] = d; o->from[1] = d+gap; o->to[1] = d+gap+line; o->dot[1] = 1; o->pieces = 2; o->period = d+2*gap+line;
        return 1; }
    default: return 0;
    }
}

/* Seen from farther away the pattern has to grow, or it melts into a gray line. Growing it evenly would make the dashes far from
 * the arrowhead race along the line while the camera zooms. So it doubles instead, smoothly: every second period fades out as
 * the others grow to twice their length, in place. piece: the k-th of period n at zoom z (1 and up), as a stretch of the line
 * counted from the arrowhead; how strong it is, 0 to 1. */
static float ln_piece(const ln_pattern *p, float z, int n, u32 k, float *from, float *to)
{
    float level = 1;
    while (z >= level*2 && level < 64) level *= 2;
    float t = z/level-1, two = p->period*2*level, base = two*(float)n;
    if (t < 0) t = 0;
    u32 odd = k >= p->pieces;
    if (odd) k -= p->pieces;
    if (!odd) { *from = base+p->from[k]*level*(1+t); *to = base+p->to[k]*level*(1+t); return 1; }
    *from = base+(p->period+p->from[k])*level; *to = base+(p->period+p->to[k])*level;
    float grown = base+p->to[0]*level*(1+t);          /* the grown first piece may have got here */
    if (*from < grown) *from = grown;
    return *from < *to ? 1-t : 0;
}
static float ln_period(const ln_pattern *p, float z)
{
    float level = 1;
    while (z >= level*2 && level < 64) level *= 2;
    return p->period*2*level;
}
#endif
