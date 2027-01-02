/* [colors]: the colours of what the mod draws on the ground, RRGGBB in dui.ini, and the options page's COLORS tab
 * (settings_layout.h). Read on every use, so a change shows at once. How strong each thing is (its alpha) stays as designed.
 * Fast move, reverse and attack-move are the user's own (2027-01-01), picked once the ground showed true colours; before
 * that, reverse went from burnt orange (close to a hunt's) through pink (too bright) to a dull violet. Pure: no game, no windows.h. Requires u32; game_palette.h explains where the defaults come from. */
#ifndef WGMOD_COLORS_H
#define WGMOD_COLORS_H

#include "text.h"

/* name, key in dui.ini, default. tests/check-config.py and check-settings.py read these lines. */
#define CO_LIST(X) \
    X(MOVE,"move",0x75FFFF) \
    X(FAST,"fast_move",0x1E2894) \
    X(REVERSE,"reverse",0x9A3DFF) \
    X(HUNT,"attack_move",0xFFB000) \
    X(ATTACK,"attack",0xFF0000) \
    X(UNLOAD,"unload",0x7FFF75) \
    X(LOAD,"load",0x9FD099) \
    X(ALTITUDE,"altitude",0x75FFFF) \
    X(EVACUATE,"evacuate",0xFEA901) \
    X(SUPPLY,"supply",0xCDD700) \
    X(OTHER,"other",0xBABABA) \
    X(TARGET,"target",0xFF2020) \
    X(BOUGHT_BLUE,"bought_blue",0x2F6BFF) \
    X(BOUGHT_RED,"bought_red",0xE02020) \
    X(PLANE,"plane_path",0xFFFFFF) \
    X(HELICOPTER,"helicopter_path",0xFFFFFF) \
    X(BOMBS,"bombs",0xFF0000) \
    X(SALVO_OWN,"salvo_own",0x468CF0) \
    X(SALVO_ALLY,"salvo_ally",0x6EBE3C) \
    X(GRID,"los_hidden",0xFFFFFF) \
    X(EDGE,"los_edge",0xFFFFFF) \
    X(ARMOR,"los_armor",0xFFFFFF) \
    X(RESUPPLY,"los_supply",0xCDD700) \
    X(WEAPON_1,"los_weapon_1",0xFFFFFF) \
    X(WEAPON_2,"los_weapon_2",0xBABABA) \
    X(WEAPON_3,"los_weapon_3",0x878787) \
    X(POOR,"los_poor",0xFF5454) \
    X(MEDIUM,"los_medium",0xFFA845) \
    X(GOOD,"los_good",0x7FFF75) \
    X(BEST,"los_best",0x75FFFF) \
    X(RULER,"ruler",0xFFE060) \
    X(SIGHT_UNIT,"los_unit",0xFFE600) \
    X(SPOTS,"los_spotting",0xFF5454) \
    X(DRAW_1,"draw_1",0xFF2020) \
    X(DRAW_2,"draw_2",0xFFE600) \
    X(DRAW_3,"draw_3",0x1FD61F) \
    X(DRAW_4,"draw_4",0x1E8CFF) \
    X(DRAW_5,"draw_5",0xFFFFFF)

#define CO_ENUM(name,key,rgb) CO_##name,
enum { CO_LIST(CO_ENUM) CO_COUNT };
#define CO_KEY(name,key,rgb) key,
#define CO_RGB(name,key,rgb) rgb,
static const char *const g_co_keys[CO_COUNT] = { CO_LIST(CO_KEY) };
static const u32 g_co_default[CO_COUNT] = { CO_LIST(CO_RGB) };
static u32 g_co[CO_COUNT] = { CO_LIST(CO_RGB) };

static u32 co_argb(u32 alpha, u32 which) { return alpha << 24 | (g_co[which] & 0xFFFFFF); }

/* rgb, darker by part of 255 when that is below 0, else lighter by it. */
static u32 co_shade(u32 rgb, int part)
{
    u32 out = 0;
    for (u32 shift = 0; shift < 24; shift += 8) {
        int c = (int)(rgb >> shift & 255);
        c += part < 0 ? c*part/255 : (255-c)*part/255;
        out |= (u32)c << shift;
    }
    return out;
}

/* About how much light a colour is, 0 to 1. */
static float co_light(u32 rgb)
{
    float r = (float)(rgb >> 16 & 255)/255, g = (float)(rgb >> 8 & 255)/255, b = (float)(rgb & 255)/255;
    return .3f*r*r+.59f*g*g+.11f*b*b;
}

/* Six hex digits, a '#' before them allowed; anything else is the fallback. */
static u32 co_parse(const char *s, u32 fallback)
{
    u32 v = 0, n = 0;
    while (*s == ' ') s++;
    if (*s == '#') s++;
    for (; *s && *s != ' ' && *s != ';'; s++, n++) {
        u32 c = (u32)*s, d = c >= '0' && c <= '9' ? c-'0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32)-'a'+10 : 16;
        if (d > 15 || n == 6) return fallback;
        v = v << 4 | d;
    }
    return n == 6 ? v : fallback;
}
static void co_text(sbuf *b, u32 rgb) { sb_hex(b,rgb & 0xFFFFFF,6); }

/* What the tab offers: twelve hues and a gray, light, full and dark. Any other colour can be written into dui.ini. */
#define CO_COLUMNS 13
#define CO_SHADES  3
#define CO_CELLS   (CO_COLUMNS*CO_SHADES)
static const u32 g_co_cells[CO_CELLS] = {
    0xFF9C9C,0xFFC08A,0xFFD98A,0xFFF3A0,0xD4FF8A,0x9CFF9C,0x8AFFD4,0x9CFFFF,0x9CCBFF,0xA6A6FF,0xD3A0FF,0xFFA0DC,0xFFFFFF,
    0xFF2020,0xFF7A1A,0xFFB000,0xFFE600,0x9BE800,0x1FD61F,0x00D9A0,0x00D1FF,0x1E8CFF,0x3A4BFF,0x9A3DFF,0xFF35B5,0x9A9A9A,
    0x8C1010,0x8C430A,0x8C6400,0x8A7E00,0x527C00,0x0F6E14,0x007A5C,0x006F8A,0x124E96,0x1E2894,0x55208C,0x8C1A62,0x202020,
};

#endif
