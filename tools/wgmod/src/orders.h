/* ------------------------------------------------------------------------------------------------ */
/* Visible unit orders: WARNO's order display, reimplemented for build 131544                       */
/*
 * RE and design: tools/re/order-display-notes.md. Each of the local player's selected units shows its current order
 * and its Shift-queued orders as lines on the ground: the current move follows the unit's real route, queued legs
 * are straight (the game only plans a route when an order starts). A unit that leaves the selection keeps its lines
 * for OD_HOLD_MS, then they fade over OD_FADE_MS (WARNO's StartFadeAlphaAfterTimeInSeconds 1 and
 * AlphaFadeDurationInSeconds 2). Each order type has WARNO's look (g_od_looks, from its OrderDisplay.ndf): colour,
 * arrowhead or reversed arrowhead or none, hatching, circles at the destination and start, and a line that fades in
 * from the unit.
 *
 * Threads, as the LoS overlay: the producer (od_update) runs inside the LoS cursor hooks on the IA thread, which
 * owns the sim objects it reads, and publishes values only (positions, colours) through a try-lock exchange. The
 * renderer (od_render) runs in the LoS render task and submits quads through the same line batch, under the same
 * render lock. No game pointer crosses threads and nothing is written to game memory.
 *
 * Sim state read (all lockstep state every client holds, hence the own-units-only rule):
 *  - module lookup: key [201E6A0]+k, collection [2026F10 + bank*404 + key*4], its virtual +40 fills two spans
 *    indexed by id & FFFF (0xB36D10 does exactly this for both modules below); a module's +8 is its owner's id;
 *  - TStateEngineModule (key +C8, vtable 19A26B4): +10 current order token, +18 its TOrderParameters (0xB71550);
 *  - TGroupableUnitModule (key +80, vtable 199B350): +1C/+20 the queue of group ids; [0] is the group being
 *    executed, [1..] the Shift orders, in order (0xB36D10 appends, 0xABE500 pops the front);
 *  - TGroupModule (key +88 in bank 1, vtable 199B3F8, indexed by group id): +88 token, +90 TOrderParameters;
 *  - TMouvementHandlerLandVehicle (key +A8, vtable 199F658): route waypoints, 0x34 bytes each, data +25C,
 *    count +260, index of the one being driven to +264, XY at +4 (0xB129C0, filled by 0xB15490);
 *  - TLinkTeamModule (key +98, vtable 199CB64): +10 the owning player's object id (0xAEA1A0 resolves it), the
 *    same TTeam the IA world [201D31C] gives as the viewing player at +64;
 *  - object ids resolve through the bank table at 2037D30 (+4 data, +8 count, 0x50 per bank, [20381F8] banks),
 *    as 0xB006D0; a unit's +20 is its id and +E4 (masked) its spatial module, position at +30;
 *  - order tokens are the u32 fields of [203AF20], named by its constructor 0xB66DA0 (Move +18, Attack +24 ...).
 * A target is drawn only while the local team sees it (visibility +28+16*team, as los_selection_identified), so an
 * attack line never tracks a unit that has gone out of sight.
 */

#include "sketch_state.h"
#include "log_level.h"
#include "text.h"
#include "line_style.h"
#include "sim_modules.h"
#include "unit_ids.h"

#define OD_MAX_UNITS      384     /* tracked units (selected, fading, or all own ones with [orders] always) */
#define OD_ALWAYS_SCAN_MS 250
#define OD_MAX_QUEUED     8       /* Shift orders drawn after the current one */
#define OD_MAX_WAY        4096    /* waypoints read of a route */
#define OD_MAX_PATH       512     /* route points per leg: the unit, then waypoints; od_thin leaves out the least of more */
#define OD_MAX_SAMPLES    2048    /* ground samples per leg */
#define OD_MAX_STRIPS     4096
#define OD_MAX_POINTS     65536
#define OD_MAX_TEXTS      64      /* artillery marker captions (artillery.h) */
#define OD_HOLD_MS        1000
#define OD_FADE_MS        2000
#define OD_PERIOD_MS      33      /* producer refresh */
#define OD_EXPIRY_MS      1000    /* the renderer drops a frame this old */
#define OD_QUERIES        384     /* new terrain heights per refresh; the rest come from the cache */
#define OD_FINE_QUERIES   256     /* of them, all that a line may use up between its every OD_COARSEth sample */
#define OD_COARSE         16      /* a power of 2 */
#define OD_CACHE_BITS     16
#define OD_CACHE          (1u << OD_CACHE_BITS)
/* Display choices in tactical metres (los_units_per_metre), not game rules. WARNO's sizes are kept as ratios: its
 * LineThickness 2000 is OD_HALF_WIDTH_M*2, CircleDestinationThickness 1000 half of that, CircleDestinationRadius
 * 2000 OD_RING_M (3000 and 4000 scale it). */
#define OD_SAMPLE_M       15.0f   /* ground sample spacing */
#define OD_HALF_WIDTH_M   2.5f
#define OD_RING_HALF_M    1.25f   /* a circle's stroke is half a line's (WARNO 1000 vs 2000) */
#define OD_ARROW_LENGTH_M 24.0f
#define OD_ARROW_HALF_M   9.0f
#define OD_REVERSE_HALF_M 14.0f  /* a reverse's point back, and are wider */
#define OD_RING_M         14.0f
#define OD_RING_SEGMENTS  18      /* 20 degrees: a whole step of los_overlay_ring_direction */
#define OD_CACHE_M        2.0f    /* height cache cell */
#define OD_ROUTE_SLACK_M  600.0f  /* a route ending further than this from the order's goal is not this order's */
#define OD_GRADIENT_M     177.0f  /* WARNO MaxDistanceBetweenColorsGRU 500, at its 2.83 GRU per metre */
#define OD_ALPHA_CURRENT  0xC0u   /* a line's full alpha, WARNO's ColorLineEnd 160 */
#define OD_ALPHA_QUEUED   0x8Cu
#define OD_WARNO_ALPHA    160u    /* the WARNO alpha OD_ALPHA_* stand for; its other alphas scale by it */
/* Share of its camera distance each drawn vertex moves toward the eye (view.h). Along the eye's ray it stays on the
 * same pixel, only nearer in depth: zoomed out, the game draws coarser terrain that rises above the true ground by
 * more than the fixed 26-unit lift, and covered stretches of a ribbon looked like dashes. */
#define OD_PULL           0.01f
#define OD_PULL_FAR_M     1500.0f /* beyond this the share grows with the distance, up to twice */
/* Lines keep a width on screen when the camera is far: 5 m are less than a pixel then, and broke up. Arrowheads, circles
 * and dashes grow with them (od_zoom). The producer runs 30 times a second; the renderer takes up the camera's own pace
 * (od_draw_line, od_draw_scaled). */
#define OD_MIN_HALF_PX    1.5f
#define OD_MIN_STROKE_PX  1.0f    /* half a circle's stroke */
#define OD_MAX_ZOOM       12.0f
/* A group's +D0 is its order's options (TOrderDescription-like block, ctor 0xB38390, serialised byte by byte by
 * 0xB3F470). The game's click feedback (0xD01130, Move case) picks FXFeedbackFastMove when byte +1 is 0 and
 * FXFeedbackMove otherwise, so byte +1 nonzero is a plain move. TMoveOrderParameters +14 (road policy, enum at
 * 0x1D85038: MustUseRoad 0, CannotUseRoad 1, MayUseRoad 2) does not tell them apart: a stack member's FollowFormation
 * had 2 under a Move and 1 under a Reverse (2026-12-13 test). */
#define OD_GROUP_OPTIONS  0xD0

/* Point states in an order frame: bits 0-7 are 1 when the ground height is known (as LoS points' state 1), bits 8-15
 * the vertex alpha when OD_POINT_ALPHA is set (otherwise the strip's), and OD_POINT_GAP leaves out the quad from this
 * left/right pair to the next. */
#define OD_POINT_ALPHA    0x01000000u
#define OD_POINT_GAP      0x02000000u

#define OD_VT_STATE_ENGINE 0x019A26B4u
#define OD_VT_GROUPABLE    0x0199B350u
#define OD_VT_GROUP        0x0199B3F8u
#define OD_VT_LAND_HANDLER 0x0199F658u
#define OD_VT_LINK_TEAM    0x0199CB64u
/* TOrderParameters classes (notes, Order parameters). */
#define OD_VT_DESTINATION  0x019A05A0u
#define OD_VT_TARGET       0x019A05D0u
#define OD_VT_DEST_TARGET  0x019BAC34u
#define OD_VT_MOVE         0x019BAC64u
#define OD_VT_ATTACK       0x019BABA4u
#define OD_VT_SHOOT        0x019BABD4u
#define OD_VT_LOAD         0x019BAC04u

static u32 *g_od_tokens = (u32 *)0x0203AF20;     /* -> the order token singleton */
static u8 *g_od_objects = (u8 *)0x02037D30;       /* object id bank table */
static u32 *g_od_object_banks = (u32 *)0x020381F8;

enum { OD_NONE, OD_MOVE, OD_QUICK_MOVE, OD_REVERSE, OD_HUNT, OD_ATTACK, OD_UNLOAD, OD_LOAD, OD_ALTITUDE, OD_EVACUATE,
       OD_SUPPLY, OD_OTHER, OD_STYLES };

/* How the renderer redraws a strip for the camera of its frame. OD_AS_IS: as it was laid out. OD_LINE: a ribbon whose width,
 * pattern and end follow the camera; each pair's distance to the tip is in back[]. OD_HEAD, OD_RING: an arrowhead, a circle,
 * which grow about `at`. look: LN_*. zoom: od_zoom at `at` when it was laid out; most: as large as there is room for. end: how
 * far before the tip a line stops, at `zoom`. half, px: half its width on the ground, and at least on screen. scale: its
 * pattern's (line_style.h), in world units. */
enum { OD_AS_IS, OD_LINE, OD_HEAD, OD_RING };
typedef struct { u32 start, pairs, colour; u8 kind, look, arrow; float at[3], zoom, most, end, half, px, scale; } od_strip;
/* strips [0,orders) are orders', [orders,rings) artillery's, [rings,air) aircraft's and the rest the ruler's; texts
 * [0,ring_texts) artillery's, [ring_texts,air_texts) aircraft's, the rest the ruler's */
typedef struct { u32 tick, strips, next, sequence, texts, orders, rings, ring_texts, air, air_texts, targets; } od_header;
/* How a caption is sized. base: world units per layout unit (the layout is the 14 px font's) before it grows; size: percent, in
 * base already; scaling: percent of the growth that it takes to stay readable, 0 leaves it a fixed size on the ground.
 * edge: how far from the marker's centre the text starts, which its growth leaves alone. */
typedef struct { float at[3], axes[4], base, edge; u32 size, scaling; } ar_caption;
/* px, tall: what c was laid out with; fit.base 0: it stays as it is (artillery.h). */
typedef struct { los_overlay_point c[4]; u32 plate, rgb[3]; char s[24]; u8 colour[24]; float px, tall; ar_caption fit; } od_text;
#define TG_MAX 64
/* An enemy that gets a square (targets.h): where the simulation has it, the ground there, and which follower knows its model. */
typedef struct { u32 id, slot; float at[3], ground, slope[2]; int known; } tg_mark;
typedef struct {
    od_header h;
    od_strip strip[OD_MAX_STRIPS];
    los_overlay_point p[OD_MAX_POINTS];    /* each strip: left/right pairs, state 1 = drawable */
    float back[OD_MAX_POINTS/2];           /* by pair: OD_LINE */
    od_text text[OD_MAX_TEXTS];
    tg_mark target[TG_MAX];
} od_frame;
static od_frame g_od_work, g_od_published, g_od_render;
static volatile u32 g_od_exchange;
static u32 g_od_sequence, g_od_last;

/* seen: last selected. kept: last found by the scan for [orders] always. unit: valid during one refresh only */
typedef struct { u32 id, seen, kept; const u8 *unit; } od_track;
static od_track g_od_track[OD_MAX_UNITS];
static u32 g_od_tracked;

typedef struct { u32 key; float z; u32 state; } od_height_entry;   /* state 1 terrain, 2 none (water/off map) */
static od_height_entry g_od_heights[OD_CACHE];
static const void *g_od_world;
static float g_od_units;
static u32 g_od_queries;
static view_lens g_od_lens;           /* the camera at this refresh */

/* One line per milestone, as los_log_once. */
enum { OD_DIAG_AHEAD, OD_DIAG_OTHER_ROUTE, OD_DIAG_PRODUCER, OD_DIAG_RENDER, OD_DIAG_OWN, OD_DIAG_DRAWN, OD_DIAG_ROUTE, OD_DIAG_QUEUE,
       OD_DIAG_QUEUE_MISSING, OD_DIAG_TARGET, OD_DIAG_FULL, OD_DIAG_MARKER, OD_DIAG_PULL, OD_DIAG_NO_PULL,
       OD_DIAG_QUEUE_UNIT, OD_DIAG_QUEUE_STACK, OD_DIAG_QUEUE_NO_STACK, OD_DIAG_PLACE, OD_DIAG_SLOT };
static volatile u32 g_od_diagnostics;
static void od_log_once(u32 stage, const char *message)
{
    if (first_time(&g_od_diagnostics,stage)) log_s(message);
}

/* Object id -> object, as 0xB006D0. */
static const u8 *od_object(u32 id)
{
    u32 bank = id >> 16, index = id & 0xFFFF;
    if (id == 0xFFFFFFFFu || bank >= 15 || bank >= *g_od_object_banks) return 0;
    const u8 *entry = g_od_objects+bank*0x50;
    const u32 *data = (const u32 *)*(const u32 *)(entry+4);
    if (index >= *(const u32 *)(entry+8) || !mapped_ptr(data+index,4)) return 0;
    const u8 *object = (const u8 *)data[index];
    return mapped_ptr(object,0x24) ? object : 0;
}

static int od_unit_position(const u8 *unit, u32 id, float out[3])
{
    if (!mapped_ptr(unit,0xE8) || *(const u32 *)(unit+0x20) != id) return 0;
    const u8 *spatial = (const u8 *)(*(const u32 *)(unit+0xE4) & ~3u);
    if (!mapped_ptr(spatial,0x3C)) return 0;
    memcpy(out,spatial+0x30,12);
    return los_finite(out[0]) && los_finite(out[1]) && los_finite(out[2]);
}

/* The team object of the player who owns unit id, or 0. */
static const u8 *od_owner(u32 id)
{
    const u8 *link = sim_module(0,0x98,id,OD_VT_LINK_TEAM);
    return mapped_ptr(link,0x14) ? od_object(*(const u32 *)(link+0x10)) : 0;
}

/* A target's position while the local team sees it. */
static int od_target_position(u32 id, u32 team, float out[3])
{
    const u8 *unit = od_object(id);
    if (!unit || team >= 25 || !od_unit_position(unit,id,out) || !mapped_ptr(unit,0x144)) return 0;
    const u8 *visibility = (const u8 *)(*(const u32 *)(unit+0x140) & ~3u);
    if (!mapped_ptr(visibility,0x28+25*16)) return 0;
    u8 state = visibility[0x28+team*16];
    return state == 1 || state == 2;
}

/* The aim point of target id: a ground target's position (an object without a team, as a fire position's), or a
 * unit's while the local team sees it. */
static int od_aim_point(u32 target, u32 team, float out[3], u32 *unit_target)
{
    const u8 *o = od_object(target);
    *unit_target = 0;
    if (!o || !od_unit_position(o,target,out)) return 0;
    if (sim_module(0,0x98,target,OD_VT_LINK_TEAM)) { *unit_target = 1; return od_target_position(target,team,out); }
    return 1;
}

/* Each order's look, from WARNO's OrderDisplay.ndf (TOrderDisplayDrawInfo per EOrderType). Default colours are the nearest
 * game_palette.h entries to WARNO's: light blue (128,187,255) cyan, quick move's dark blue (0,119,255) the palette's
 * steel blue, reverse dark violet, not from
 * the palette (the user's request, 2026-12-30; WARNO's very light blue was hard to tell from a move's cyan), hunt's orange (255,153,51) orange, attack
 * red (240,0,0) red, unload green (150,209,79) green, load light green (204,255,153) the HUD's pale green, evacuate
 * gold (255,204,0) gold. WARNO's purple for an order it has no entry for is not in the palette: gray. */
typedef struct {
    u32 color;          /* CO_* (colors.h) */
    u8 line;            /* a line from where the order starts (WARNO: ColorLineStart/End given) */
    u8 arrow;           /* 1 arrowheads at its end, 2 reversed (ReverseArrow), 0 none unless chosen; how many: line_style.h */
    u8 route;           /* the current order follows the unit's planned route (DisplayWaypoints) */
    u8 start_alpha;     /* ColorLineStart alpha, of OD_WARNO_ALPHA at the line's end */
    u8 circle_alpha;    /* ColorCircleDestination alpha; 0 no circle at the destination */
    u8 circle_start;    /* MustDrawCircleStart: also one where the order starts */
    u8 radius;          /* CircleDestinationRadius in thousands */
    u8 look;            /* LN_*: pattern, width and so on */
} od_look;
static const od_look g_od_looks[OD_STYLES] = {
    [OD_MOVE]       = {CO_MOVE,   1,1,1, 50,  0,0,2,LN_MOVE},
    [OD_QUICK_MOVE] = {CO_FAST, 1,1,1, 50,  0,0,2,LN_FAST},
    [OD_REVERSE]    = {CO_REVERSE,   1,2,1, 50,  0,0,2,LN_REVERSE},
    [OD_HUNT]       = {CO_HUNT,   1,1,1, 50,  0,0,2,LN_HUNT},
    [OD_ATTACK]     = {CO_ATTACK,  1,0,0, 50,180,0,2,LN_ATTACK},
    [OD_UNLOAD]     = {CO_UNLOAD,  1,0,1, 50,160,0,2,LN_UNLOAD},   /* in place: the circle alone */
    [OD_LOAD]       = {CO_LOAD,   1,0,1, 50,225,1,2,LN_LOAD},
    [OD_ALTITUDE]   = {CO_ALTITUDE,   1,0,1, 50,220,0,3,LN_PLAIN},
    [OD_EVACUATE]   = {CO_EVACUATE,  0,0,0,  0,160,0,4,LN_PLAIN},
    [OD_SUPPLY]     = {CO_SUPPLY, 1,1,1, 50,  0,0,2,LN_SUPPLY},   /* WARNO's move look, in the game's supply yellow */
    [OD_OTHER]      = {CO_OTHER,   1,1,1, 50,  0,0,2,LN_OTHER},
};

/* Token -> style, and its name for the log. WARNO draws SupplyUnit as a move and has no entry for AskForSupply or
 * GoGetSupply; all three take the supply yellow of the LoS supply ring and the refilling icons instead. */
static const struct { unsigned short offset; u8 style; const char *name; } g_od_tokens_map[] = {
    {0x10,OD_NONE,"None"}, {0x14,OD_NONE,"DoNothing"}, {0x1C,OD_NONE,"Stop"}, {0x20,OD_NONE,"StandBy"},
    {0x18,OD_MOVE,"Move"}, {0x2C,OD_MOVE,"FollowFormation"}, {0x68,OD_MOVE,"EnterDistrict"},
    {0x6C,OD_MOVE,"AirplanePatrol"}, {0x5C,OD_SUPPLY,"SupplyUnit"}, {0x60,OD_SUPPLY,"AskForSupply"},
    {0x64,OD_SUPPLY,"GoGetSupply"},
    {0x58,OD_REVERSE,"Reverse"}, {0x4C,OD_HUNT,"MoveAndAttack"},
    {0x24,OD_ATTACK,"Attack"}, {0x28,OD_ATTACK,"Attack2"}, {0x30,OD_ATTACK,"Shoot"},
    {0x70,OD_ATTACK,"AirplaneAttack"}, {0x88,OD_ATTACK,"AirplaneShoot"},
    {0x3C,OD_UNLOAD,"UnloadFromTransport"},
    {0x74,OD_LOAD,"LoadIntoTransport"}, {0x78,OD_LOAD,"LoadUnit"}, {0x7C,OD_LOAD,"GenericLoadUnit"},
    {0x40,OD_ALTITUDE,"Land"}, {0x44,OD_ALTITUDE,"GoUp"}, {0x48,OD_ALTITUDE,"GoDown"},
    {0x84,OD_EVACUATE,"AirplaneEvacuate"},
};
#define OD_TOKEN_MOVE   0x18
#define OD_TOKEN_FOLLOW 0x2C
#define OD_TOKEN_NONE   0x10
#define OD_TOKEN_UNLOAD 0x3C
/* A group's order id (+8C, the enum at 0x1D85488..0x1D855A8), from which its init rebuilds the token at +88. */
#define OD_GROUP_ORDER_ID  0x8C
#define OD_ORDER_ID_UNLOAD 0x0E

/* The token at field offset of the singleton, or 0 when it cannot be read. */
static u32 od_token(u32 offset)
{
    const u8 *tokens = (const u8 *)*g_od_tokens;
    return mapped_ptr(tokens,0x8C) ? *(const u32 *)(tokens+offset) : 0;
}

/* The order token of a group (mapped to OD_GROUP_OPTIONS+2). The game's id -> token switch (0xD2DB70) has no case for
 * UnloadFromTransport, so an unload's group holds the None token; its order id still says what it is. */
static u32 od_group_token(const u8 *g)
{
    u32 token = *(const u32 *)(g+0x88);
    if (*(const u32 *)(g+OD_GROUP_ORDER_ID) == OD_ORDER_ID_UNLOAD && token == od_token(OD_TOKEN_NONE)) {
        u32 unload = od_token(OD_TOKEN_UNLOAD);
        if (unload) return unload;
    }
    return token;
}

static u32 od_style(u32 token, u32 *offset, const char **name)
{
    *offset = 0; *name = "an unmapped";
    const u8 *tokens = (const u8 *)*g_od_tokens;
    if (!mapped_ptr(tokens,0x8C)) return OD_NONE;
    for (u32 i = 0; i < sizeof g_od_tokens_map/sizeof g_od_tokens_map[0]; i++)
        if (*(const u32 *)(tokens+g_od_tokens_map[i].offset) == token) {
            *offset = g_od_tokens_map[i].offset; *name = g_od_tokens_map[i].name;
            return g_od_tokens_map[i].style;
        }
    return OD_OTHER;
}

typedef struct { u32 has_dest, target; int road; float dest[3]; } od_params;
static void od_read_params(const u8 *p, od_params *out)
{
    memset(out,0,sizeof *out);
    out->target = 0xFFFFFFFFu;
    out->road = -1;
    if (!mapped_ptr(p,0x18)) return;
    u32 dest = 0, target = 0;
    switch (*(const u32 *)p) {
    case OD_VT_MOVE: out->road = *(const int *)(p+0x14); dest = 4; break;
    case OD_VT_DESTINATION: dest = 4; break;
    case OD_VT_TARGET: case OD_VT_ATTACK: case OD_VT_SHOOT: target = 4; break;
    case OD_VT_DEST_TARGET: target = 4; dest = 8; break;
    case OD_VT_LOAD: dest = 4; target = 0x10; break;
    default: return;
    }
    if (target) out->target = *(const u32 *)(p+target);
    if (dest) {
        memcpy(out->dest,p+dest,12);
        out->has_dest = los_finite(out->dest[0]) && los_finite(out->dest[1]);   /* +inf = unset */
    }
}

/* Each distinct order seen (type, the stack's type a follower shows, parameter class, road policy, options byte +1)
 * once, so a test run shows what the game sends. */
static struct { u32 token, look, vt; int road, fast; } g_od_seen[48];
static u32 g_od_seen_count;
/* look_name: the order a follower shows (its stack's), or 0 when it shows its own. options1: the group's options byte
 * +1, -1 when the order has no group. */
static const char *const g_od_style_names[OD_STYLES] = {"none","move","quick move","reverse","hunt","attack","unload",
                                                       "load","altitude","evacuate","supply","other (gray)"};
static void od_log_order(u32 token, u32 look, const char *name, const char *look_name, const u8 *params, int road,
                         int options1, u32 style, int queued)
{
    u32 vt = mapped_ptr(params,4) ? *(const u32 *)params : 0;
    if (g_od_seen_count == sizeof g_od_seen/sizeof g_od_seen[0]) return;
    for (u32 i = 0; i < g_od_seen_count; i++)
        if (g_od_seen[i].token == token && g_od_seen[i].look == look && g_od_seen[i].vt == vt &&
            g_od_seen[i].road == road && g_od_seen[i].fast == options1) return;
    g_od_seen[g_od_seen_count].token = token; g_od_seen[g_od_seen_count].look = look;
    g_od_seen[g_od_seen_count].vt = vt; g_od_seen[g_od_seen_count].road = road;
    g_od_seen[g_od_seen_count++].fast = options1;
    sbuf b = SBUF(224);
    sb_s(&b,"dui: orders: "); sb_s(&b,queued ? "queued " : ""); sb_s(&b,name);
    sb_s(&b," order (token "); sb_x(&b,token); sb_s(&b,")");
    if (look_name) { sb_s(&b," following its stack's "); sb_s(&b,look_name); }
    sb_s(&b,", parameters "); sb_x(&b,vt);
    if (road >= 0) { sb_s(&b,", road policy "); sb_i(&b,road & 7); }
    if (options1 >= 0) { sb_s(&b,", options +1 = "); sb_i(&b,options1 > 9 ? 9 : options1); }
    sb_s(&b,", drawn as "); sb_s(&b,g_od_style_names[style < OD_STYLES ? style : OD_OTHER]); sb_log(&b);
}

/* Ground height at (x,y) through a cell cache: 1 terrain, 2 none, 0 not known yet (query budget spent). */
static u32 od_height(float x, float y, float *z)
{
    if (!los_finite(x) || !los_finite(y)) return 2;
    float q = g_od_units*OD_CACHE_M, fx = x/q, fy = y/q;
    int qx = (int)(fx+(fx >= 0 ? .5f : -.5f)), qy = (int)(fy+(fy >= 0 ? .5f : -.5f));
    if (qx < -32000 || qx > 32000 || qy < -32000 || qy > 32000) return 2;
    u32 key = ((u32)(qx+32768) << 16 | (u32)(qy+32768)) + 1;
    u32 h = (key*2654435761u) >> (32-OD_CACHE_BITS), slot = OD_CACHE;
    for (u32 i = 0; i < 8; i++) {
        od_height_entry *e = &g_od_heights[(h+i) & (OD_CACHE-1)];
        if (e->key == key) { *z = e->z; return e->state; }
        if (!e->key) { slot = (h+i) & (OD_CACHE-1); break; }
    }
    if (g_od_queries >= OD_QUERIES) return 0;
    if (slot == OD_CACHE) slot = (h+(g_od_queries & 7)) & (OD_CACHE-1);
    g_od_queries++;
    od_height_entry *e = &g_od_heights[slot];
    e->key = key;
    e->state = los_ground_height(x,y,&e->z) ? 1 : 2;
    if (e->state == 2) e->z = 0;
    *z = e->z;
    return e->state;
}

/* Half a stroke's width at a point: `half`, or what `pixels` need there. */
static float od_half(float x, float y, float z, float half, float pixels)
{
    float need = view_pixel(&g_od_lens,x,y,z)*pixels;
    return !(need > half) ? half : need > half*OD_MAX_ZOOM ? half*OD_MAX_ZOOM : need;
}

/* How many times larger an arrowhead or circle at a point is drawn, to go with a line's width there. */
static float od_zoom(float x, float y, float z)
{
    float half = g_od_units*OD_HALF_WIDTH_M;
    return od_half(x,y,z,half,OD_MIN_HALF_PX)/half;
}

static int od_room(const od_frame *f, u32 pairs)
{
    if (f->h.strips < OD_MAX_STRIPS && f->h.next+pairs*2 <= OD_MAX_POINTS) return 1;
    od_log_once(OD_DIAG_FULL,"dui: orders: frame full; some order lines dropped\n");
    return 0;
}

/* A new strip of this kind, laid out at the camera's zoom there. */
static od_strip *od_new_strip(od_frame *f, u32 pairs, u32 colour, u32 kind, u32 look, float x, float y, float z, float zoom)
{
    od_strip *s = &f->strip[f->h.strips++];
    memset(s,0,sizeof *s);
    s->start = f->h.next; s->pairs = pairs; s->colour = colour; s->kind = (u8)kind; s->look = (u8)look;
    s->at[0] = x; s->at[1] = y; s->at[2] = z; s->zoom = zoom; s->most = OD_MAX_ZOOM;
    return s;
}

static void od_point(los_overlay_point *p, float x, float y, float z, int known)
{ p->position[0] = x; p->position[1] = y; p->position[2] = z; p->state = known ? 1u : 0u; }

static float od_length(float x, float y) { return wg_sqrt(x*x+y*y); }

/* A circle of radius_m (centre of its stroke) around (x,y). Over water a point takes the height of the last ground
 * before it, as od_emit_path's; with none at all base_z. */
static void od_emit_ring(od_frame *f, float x, float y, float base_z, float radius_m, u32 colour, u32 look)
{
    u32 pairs = OD_RING_SEGMENTS+1;
    if (!od_room(f,pairs)) return;
    const ln_look *l = ln_of(look);
    float zoom = od_zoom(x,y,base_z), r = g_od_units*radius_m*zoom*ln_grow(l), w = od_half(x,y,base_z,g_od_units*OD_RING_HALF_M,OD_MIN_STROKE_PX)*ln_width(l);
    od_new_strip(f,pairs,ln_alpha(l,colour >> 24) << 24 | (colour & 0xFFFFFF),OD_RING,look,x,y,base_z,zoom);
    float at[OD_RING_SEGMENTS+1][3], last = base_z;
    u32 state[OD_RING_SEGMENTS+1], first = pairs;
    for (u32 i = 0; i < pairs; i++) {
        los_overlay_ring_direction((i%OD_RING_SEGMENTS)*(LOS_OVERLAY_RING/OD_RING_SEGMENTS),&at[i][0],&at[i][1]);
        at[i][2] = 0;
        state[i] = od_height(x+at[i][0]*r,y+at[i][1]*r,&at[i][2]);
        if (state[i] == 1 && first == pairs) { first = i; last = at[i][2]; }
    }
    for (u32 i = 0; i < pairs; i++) {
        float dx = at[i][0], dy = at[i][1], z = at[i][2];
        if (state[i] == 1) last = z; else z = last;
        int known = state[i] != 0 || first < pairs;      /* not looked up yet: as the ground beside it */
        od_point(&f->p[f->h.next++],x+dx*(r-w),y+dy*(r-w),z,known);
        od_point(&f->p[f->h.next++],x+dx*(r+w),y+dy*(r+w),z,known);
    }
}

/* A ground-draped ribbon along path[0..n-1] in look's style: its alpha rises from look->start_alpha at the start to the
 * colour's own over OD_GRADIENT_M (WARNO's ColorLineStart -> ColorLineEnd), and the end has
 * arrowheads (1; 2: reversed ones), as many as its look has, or stops trim_m short of it (where a circle takes the arrowhead's place). Samples
 * are anchored at each segment's far end, so a unit driving along a segment leaves its samples (and their cached
 * heights) where they are; the renderer counts dashes from the end for the same reason. */
static void od_emit_path(od_frame *f, float (*path)[2], u32 n, float base_z, u32 colour, const od_look *look,
                         int arrow, float trim_m)
{
    static float c[OD_MAX_SAMPLES][3], along[OD_MAX_SAMPLES];
    static u8 known[OD_MAX_SAMPLES];
    const ln_look *ln = ln_of(look->look);
    float units = g_od_units, step = units*OD_SAMPLE_M, w = units*OD_HALF_WIDTH_M, size = ln_grow(ln), tall = size*(float)ln->head/100;     /* of a circle, of an arrowhead */
    colour = ln_alpha(ln,colour >> 24) << 24 | (colour & 0xFFFFFF);
    float tip[2] = {path[n-1][0],path[n-1][1]}, dir[2] = {0,0};
    float zoom = od_zoom(tip[0],tip[1],base_z), wanted = zoom, most = OD_MAX_ZOOM, head = units*OD_ARROW_LENGTH_M*zoom*tall, end = 0;
    trim_m *= zoom*size;  /* the circle there grows as much */
    u32 heads = arrow ? ln->heads : 0;
    if (!heads) arrow = 0;
    /* A route's last waypoints can lie closer together than the arrowheads are long: those take their place (user, 2027-01-01: one
     * tank of three had a single head, its route ended in a short leg). */
    float room = arrow ? head*(float)heads*1.2f : units*trim_m;
    while (n > 2 && !(od_length(tip[0]-path[n-2][0],tip[1]-path[n-2][1]) > room)) {
        path[n-2][0] = tip[0]; path[n-2][1] = tip[1]; n--;
    }
    if (arrow || trim_m > 0) {
        float dx = path[n-1][0]-path[n-2][0], dy = path[n-1][1]-path[n-2][1], l = od_length(dx,dy);
        if (arrow && !(l > head*(float)heads*1.2f)) {              /* a way this short: smaller ones, down to half, then fewer */
            float fits = l/(units*OD_ARROW_LENGTH_M*(float)heads*1.2f);
            zoom = fits/tall;
            if (zoom < 1) { zoom = 1; if (tall > fits) tall = fits > tall/2 ? fits : tall/2; }
            head = units*OD_ARROW_LENGTH_M*zoom*tall;
        }
        while (heads > 1 && !(l > head*(float)heads)) heads--;
        float al = arrow ? head*(float)heads : units*trim_m;
        if (l > al) {
            end = al;
            most = l*(arrow ? .999f : .9f)/al*zoom;      /* and no further back than the leg's start */
            if (arrow && most > l/(1.2f*(float)heads*units*OD_ARROW_LENGTH_M*tall) && most > zoom) most = l/(1.2f*(float)heads*units*OD_ARROW_LENGTH_M*tall);
            if (most < zoom) most = zoom;
            if (most > OD_MAX_ZOOM) most = OD_MAX_ZOOM;
            dir[0] = dx/l; dir[1] = dy/l;
            path[n-1][0] = tip[0]-dir[0]*al; path[n-1][1] = tip[1]-dir[1]*al;
        } else arrow = 0;
    }
    /* Far away, or with very many lines, every second or fourth sample does. */
    if (wanted >= 3 || f->h.next > OD_MAX_POINTS/2) step *= 2;
    if (f->h.next > OD_MAX_POINTS/4*3) step *= 2;
    /* A line longer than the samples reach is sampled more coarsely, not cut short. */
    float total = 0, reach = step*(float)(OD_MAX_SAMPLES-n-2);
    for (u32 i = 0; i+1 < n; i++) total += od_length(path[i+1][0]-path[i][0],path[i+1][1]-path[i][1]);
    if (total > reach) step *= total/reach;
    u32 m = 0;
    for (u32 i = 0; i+1 < n && m < OD_MAX_SAMPLES; i++) {
        float ax = path[i][0], ay = path[i][1], bx = path[i+1][0], by = path[i+1][1];
        float dx = bx-ax, dy = by-ay, l = od_length(dx,dy);
        if (!(l > units*.01f)) continue;
        if (!m) { c[m][0] = ax; c[m][1] = ay; m++; }
        u32 k = (u32)(l/step);
        if ((float)k*step >= l-units) k = k ? k-1 : 0;    /* no sample within a metre of the start */
        for (; k >= 1 && m+1 < OD_MAX_SAMPLES; k--) {
            c[m][0] = bx-dx/l*step*(float)k; c[m][1] = by-dy/l*step*(float)k; m++;
        }
        c[m][0] = bx; c[m][1] = by; m++;
    }
    if (m < 2 || !od_room(f,m)) return;
    /* Heights. Ground with no terrain (water) takes the nearest terrain height before it on this ribbon, else the
     * first one after it, else (all water) base_z, the unit's height. Heights not looked up yet (the budget) lie between
     * their neighbours', so a line has no holes while they come in; every OD_COARSEth is asked for first, and other lines'
     * details leave a share of the budget to it. */
    for (u32 pass = 0; pass < 2; pass++) for (u32 i = 0; i < m; i++) {
        int coarse = !(i & (OD_COARSE-1)) || i == m-1;
        if (coarse == (int)pass) continue;
        u32 spent = g_od_queries;
        if (pass && spent < OD_QUERIES && spent >= OD_FINE_QUERIES) g_od_queries = OD_QUERIES;
        known[i] = (u8)od_height(c[i][0],c[i][1],&c[i][2]);
        if (pass && spent < OD_QUERIES && spent >= OD_FINE_QUERIES) g_od_queries = spent;
    }
    u32 first = m, before = m;
    for (u32 i = 0; i < m; i++) {
        if (known[i] == 1 && first == m) first = i;
        along[i] = i ? along[i-1]+od_length(c[i][0]-c[i-1][0],c[i][1]-c[i-1][1]) : 0;
    }
    float last = first < m ? c[first][2] : base_z;
    for (u32 i = 0; i < m; i++) {
        if (known[i] == 1) last = c[i][2];
        else if (known[i] == 2) c[i][2] = last;
        else continue;
        for (u32 k = before < m ? before+1 : 0; k < i; k++) {
            float t = before < m && along[i] > along[before] ? (along[k]-along[before])/(along[i]-along[before]) : 1;
            c[k][2] = before < m ? c[before][2]+(c[i][2]-c[before][2])*t : c[i][2];
        }
        before = i;
    }
    for (u32 i = 0; i < m; i++) {
        if (before < m && i > before) c[i][2] = c[before][2];
        known[i] = before < m;
    }
    u32 full = colour >> 24, low = full*look->start_alpha/OD_WARNO_ALPHA;
    float ramp = units*OD_GRADIENT_M;
    if (ramp > along[m-1]/2) ramp = along[m-1]/2;       /* a short line reaches its colour too */
    od_strip *s = od_new_strip(f,m,colour,OD_LINE,look->look,tip[0],tip[1],c[m-1][2],zoom);
    s->most = most; s->end = end; s->half = w*ln_width(ln); s->px = OD_MIN_HALF_PX*ln_width(ln); s->scale = units; s->arrow = (u8)arrow;
    for (u32 i = 0; i < m; i++) {
        f->back[f->h.next/2] = end+along[m-1]-along[i];
        const float *a = c[i ? i-1 : 0], *b = c[i+1 < m ? i+1 : m-1];
        float tx = b[0]-a[0], ty = b[1]-a[1], l = od_length(tx,ty);
        float wide = od_half(c[i][0],c[i][1],c[i][2],w,OD_MIN_HALF_PX)*ln_width(ln);
        float nx = l > 0 ? -ty/l*wide : 0, ny = l > 0 ? tx/l*wide : 0;
        float t = along[i] < ramp ? along[i]/ramp : 1;
        u32 alpha = low+(u32)((float)(full-low)*t+.5f), state = OD_POINT_ALPHA | alpha << 8;
        od_point(&f->p[f->h.next],c[i][0]+nx,c[i][1]+ny,c[i][2],known[i]);
        f->p[f->h.next++].state |= state;
        od_point(&f->p[f->h.next],c[i][0]-nx,c[i][1]-ny,c[i][2],known[i]);
        f->p[f->h.next++].state |= state;
    }
    if (!arrow) return;
    /* Forward: wide at the ribbon's end, the point at the tip. Reversed (Reverse): each head's point is nearer the unit
     * and its wide side nearer the tip, so the heads point back at the unit. */
    float hw = units*zoom*tall*(arrow == 2 ? OD_REVERSE_HALF_M : OD_ARROW_HALF_M), nx = -dir[1]*hw, ny = dir[0]*hw;
    float from[3] = {path[n-1][0],path[n-1][1],c[m-1][2]};
    int from_ok = known[m-1];
    for (u32 k = 1; k <= heads && od_room(f,2); k++) {
        float left = head*(float)(heads-k), to[3] = {tip[0]-dir[0]*left,tip[1]-dir[1]*left,from[2]}, z;
        u32 st = od_height(to[0],to[1],&z);
        if (st == 1) to[2] = z;
        const float *wide = arrow == 2 ? to : from, *point = arrow == 2 ? from : to;
        int ok = from_ok;
        s = od_new_strip(f,2,colour,OD_HEAD,look->look,tip[0],tip[1],from[2],zoom);
        s->most = most; s->arrow = arrow == 1 && k == 1; s->half = w*ln_width(ln); s->px = OD_MIN_HALF_PX*ln_width(ln);
        od_point(&f->p[f->h.next++],wide[0]+nx,wide[1]+ny,wide[2],ok);
        od_point(&f->p[f->h.next++],wide[0]-nx,wide[1]-ny,wide[2],ok);
        od_point(&f->p[f->h.next++],point[0],point[1],point[2],ok);
        od_point(&f->p[f->h.next++],point[0],point[1],point[2],ok);
        from[0] = to[0]; from[1] = to[1]; from[2] = to[2];
    }
}

/* Leaves out points of way[0..n-1] that lie within a metre of the line without them, or within 2, 4 ... until at most `most`
 * are left. From the end back, so that a unit on its way does not change the choice ahead of it. */
static float g_od_way[OD_MAX_WAY+2][2];
static u32 od_thin(float (*way)[2], u32 n, u32 most)
{
    for (float off = g_od_units; n > most && off < g_od_units*1e6f; off *= 2) {
        u32 to = n-1, from = n-1;       /* kept so far: way[to..n-1]; from: where the first of them was */
        while (from > 0) {
            u32 next = from-1;
            /* as far back as the line from `from` still passes everything skipped, 32 points at most */
            while (next > 0 && from-next < 32) {
                float dx = way[next-1][0]-way[from][0], dy = way[next-1][1]-way[from][1], l = od_length(dx,dy);
                int fits = l > 0;
                for (u32 k = next; fits && k < from; k++) {
                    float px = way[k][0]-way[from][0], py = way[k][1]-way[from][1];
                    float side = (px*dy-py*dx)/l, along = (px*dx+py*dy)/l;
                    if (side > off || side < -off || along < -off || along > l+off) fits = 0;
                }
                if (!fits) break;
                next--;
            }
            to--; way[to][0] = way[next][0]; way[to][1] = way[next][1];     /* to >= next: behind all that is still read */
            from = next;
        }
        n -= to;
        for (u32 i = 0; i < n; i++) { way[i][0] = way[to+i][0]; way[i][1] = way[to+i][1]; }
    }
    return n;
}

/* The remaining route of the unit's move towards goal: [start, waypoints being driven ... last]; 0 if none. */
static u32 od_route(u32 id, const float start[2], const float goal[2], float (*path)[2])
{
    const u8 *h = sim_module(0,0xA8,id,OD_VT_LAND_HANDLER);
    if (!mapped_ptr(h,0x268)) return 0;
    const u8 *wp = (const u8 *)*(const u32 *)(h+0x25C);
    u32 n = *(const u32 *)(h+0x260);
    int cur = *(const int *)(h+0x264);
    /* A stale count must not walk megabytes past a valid pointer. */
    if (!n || n > OD_MAX_WAY || cur < 0 || (u32)cur >= n || !mapped_ptr(wp,n*0x34)) return 0;
    const float *end = (const float *)(wp+(n-1)*0x34+4);
    float slack = g_od_units*OD_ROUTE_SLACK_M;
    if (!los_finite(end[0]) || !los_finite(end[1])) return 0;
    if (!(od_length(end[0]-goal[0],end[1]-goal[1]) <= slack)) {
        od_log_once(OD_DIAG_OTHER_ROUTE,"dui: orders: a planned route ends elsewhere than its order; a straight line instead\n");
        return 0;
    }
    u32 k = 0;
    g_od_way[k][0] = start[0]; g_od_way[k][1] = start[1]; k++;
    for (u32 i = (u32)cur; i < n; i++) {
        const float *w = (const float *)(wp+i*0x34+4);
        if (!los_finite(w[0]) || !los_finite(w[1])) continue;
        g_od_way[k][0] = w[0]; g_od_way[k][1] = w[1]; k++;
    }
    static u32 longest = 128;
    if (k > longest*2) {
        longest = k;
        sbuf b = SBUF(100);
        sb_s(&b,"dui: orders: a long route, points "); sb_u(&b,k); sb_log(&b);
    }
    k = od_thin(g_od_way,k,OD_MAX_PATH-1);
    if (k >= OD_MAX_PATH) return 0;
    memcpy(path,g_od_way,k*sizeof path[0]);
    od_log_once(OD_DIAG_ROUTE,"dui: orders: following a unit's planned route\n");
    return k;
}

/* An order that only marks a place, queued after a movement line: an unload where the unit will stand, or an aircraft's
 * evacuate (no destination in either). Its circle replaces that line's arrowhead; returns its style, else 0. */
static u32 od_end_marker(u32 token, const u8 *params)
{
    u32 offset;
    const char *name;
    u32 style = od_style(token,&offset,&name);
    if (style == OD_ALTITUDE) return style;
    if (style != OD_UNLOAD && style != OD_EVACUATE) return 0;
    od_params p;
    od_read_params(params,&p);
    return p.has_dest || p.target != 0xFFFFFFFFu ? 0 : style;
}

/* place: the unit's slot in a queued group (od_group_slot), else the group's position (TGroupModule +BC, XYZ, filled
 * from its creation property 0x4B, the order's click point, by the group's init 0xAC1A70 through 0xAB7800). A queued Move has no parameters (+90 null) until it starts,
 * so this is its destination; has_place 0 for the current order and when it is unset (+inf).
 * look: the token whose look is drawn, token itself unless the unit follows its stack (od_unit). options1: the
 * group's options byte +1 (OD_GROUP_OPTIONS; 0 a fast move), -1 when no group is known for the order. */
typedef struct { u32 token, look, alpha; const u8 *params; int current, has_place, options1; float place[3]; u32 leg; } od_order;
static u32 od_planned(u32 id, u32 leg, const float from[2], const float to[2], int fast, float (*path)[2]);     /* queued.h */

/* The first few such orders' own idea of a destination, for the notes. */
static void od_altitude_say(u32 id, const od_params *p, const od_order *o, const float *at)
{
    static u32 last, said;
    if (said >= 8 || id == last) return;
    last = id; said++;
    sbuf b = SBUF(220);
    sb_s(&b,"dui: orders: land/climb order of "); sb_x(&b,id); sb_s(&b,o->current ? ", current" : ", queued"); sb_s(&b,", metres from it: destination ");
    if (p->has_dest) sb_f(&b,od_length(p->dest[0]-at[0],p->dest[1]-at[1])/g_od_units,0); else sb_s(&b,"unset");
    sb_s(&b,", click ");
    if (o->has_place) sb_f(&b,od_length(o->place[0]-at[0],o->place[1]-at[1])/g_od_units,0); else sb_s(&b,"unset");
    sb_log(&b);
}

/* Where an order of this style takes the unit from `end`, or what it is aimed at: 0 nowhere known, 1 goal, 2 it happens
 * in place (goal = end). Shared by the lines on the ground and the helicopters' dashes (aircraft.h). */
static int od_goal(const od_order *o, const od_params *p, u32 style, u32 team, const float end[2], float goal[2])
{
    float target[3];
    u32 unit_target;
    /* Landing, climbing and descending happen where the helicopter is. What such an order carries as a destination or click
     * point is no place to go to: drawn, the line ran to the edge of the map (user, 2026-12-31). */
    if (style == OD_ALTITUDE) { goal[0] = end[0]; goal[1] = end[1]; return 2; }
    if (p->target != 0xFFFFFFFFu && od_aim_point(p->target,team,target,&unit_target)) {
        goal[0] = target[0]; goal[1] = target[1];
        od_log_once(OD_DIAG_TARGET,"dui: orders: drawing an order to a visible target\n");
        return 1;
    }
    if (p->has_dest) { goal[0] = p->dest[0]; goal[1] = p->dest[1]; return 1; }
    /* Unload where it stands. An evacuate shows only as the circle ending the line before it (cap). */
    if (style == OD_UNLOAD) { goal[0] = end[0]; goal[1] = end[1]; return 2; }
    /* A queued movement without parameters goes to the unit's slot, else its group's click point. */
    if (o->has_place && style != OD_ATTACK && style != OD_LOAD && style != OD_EVACUATE) {
        goal[0] = o->place[0]; goal[1] = o->place[1];
        od_log_once(OD_DIAG_PLACE,"dui: orders: a queued order without parameters goes to its slot or click point\n");
        return 1;
    }
    return 0;
}

/* One order of unit id, from end (where the previous one leaves the unit), which it advances; alpha is the line's
 * full alpha (WARNO's 160). cap is the next order's marker style (od_end_marker) and cap_alpha its alpha: a line with
 * an arrowhead ends in that order's circle instead, and 1 is returned. marked: this order is such a circle, already
 * drawn by the previous one. */
static int od_leg(od_frame *f, u32 id, const od_order *o, float end[2], float base_z, u32 team, u32 cap, u32 cap_alpha,
                  int marked)
{
    static float path[OD_MAX_PATH][2];
    u32 offset, own_offset, alpha = o->alpha;
    const char *name, *own_name;
    u32 style = od_style(o->look,&offset,&name);
    od_style(o->token,&own_offset,&own_name);
    if (style == OD_NONE) return 0;
    od_params p;
    od_read_params(o->params,&p);
    if (offset == OD_TOKEN_MOVE && o->options1 == 0) style = OD_QUICK_MOVE;
    od_log_order(o->token,o->look,own_name,o->look != o->token ? name : 0,o->params,p.road,o->options1,style,
                 !o->current);
    if (marked) return 0;
    const od_look *look = &g_od_looks[style];
    float goal[2];
    int where = od_goal(o,&p,style,team,end,goal), in_place = where == 2;
    if (style == OD_ALTITUDE) od_altitude_say(id,&p,o,end);
    if (!where) return 0;
    u32 colour = co_argb(alpha,look->color), n = 0;
    /* The land handler keeps the last move's route after it ends: an order in place has none of its own. */
    if (look->line && o->current && look->route && !in_place) n = od_route(id,end,goal,path);
    if (look->line && !o->current && look->route && !in_place && od_length(goal[0]-end[0],goal[1]-end[1]) > g_od_units*OD_ARROW_LENGTH_M)
        n = od_planned(id,o->leg,end,goal,style == OD_QUICK_MOVE,path);
    if (!n) {
        path[0][0] = end[0]; path[0][1] = end[1];
        path[1][0] = goal[0]; path[1][1] = goal[1];
        n = 2;
    }
    float last[2] = {path[n-1][0],path[n-1][1]};
    int away = od_length(last[0]-end[0],last[1]-end[1]) > g_od_units*3 || n > 2;
    int capped = 0;
    if (look->line && away) {
        const od_look *marker = &g_od_looks[cap];
        float cap_radius = OD_RING_M*(float)marker->radius/2;
        capped = cap && look->arrow;
        od_emit_path(f,path,n,base_z,colour,look,capped ? 0 : look->arrow ? look->arrow : 1,capped ? cap_radius : 0);
        od_log_once(OD_DIAG_DRAWN,"dui: orders: order line drawn\n");
        if (capped) {
            u32 a = cap_alpha*marker->circle_alpha/OD_WARNO_ALPHA;
            od_emit_ring(f,last[0],last[1],base_z,cap_radius,co_argb(a > 255 ? 255 : a,marker->color),marker->look);
            od_log_once(OD_DIAG_MARKER,"dui: orders: a queued unload/evacuate ends the line before it\n");
        }
    }
    if (look->circle_alpha) {
        /* An unload with somewhere to go is WARNO's UnloadAtPosition, whose circle is stronger (225). */
        u32 circle = look->circle_alpha == 160 && style == OD_UNLOAD && away ? 225 : look->circle_alpha;
        u32 a = alpha*circle/OD_WARNO_ALPHA;
        u32 rc = co_argb(a > 255 ? 255 : a,look->color);
        float radius = OD_RING_M*(float)look->radius/2;
        if (look->circle_start && away) od_emit_ring(f,end[0],end[1],base_z,radius,rc,look->look);
        od_emit_ring(f,last[0],last[1],base_z,radius,rc,look->look);
    }
    /* An attack leaves the unit where it is (it closes in only as far as it must). */
    if (style != OD_ATTACK) { end[0] = last[0]; end[1] = last[1]; }
    return capped;
}

/* Queue diagnostics (queued orders were not drawn in a test and nothing said why): why a unit's groupable module was
 * not found, once, with the values that failed; and each change of a unit's queue, capped, with every group's id and
 * order token, so one test shows what the game keeps there. */
static void od_queue_why(const char *what, u32 id)
{
    static u32 logged;
    if (logged >= 2) return;
    module_span spans[2];
    module_spans(module_collection(0,0x80),spans);
    const u8 *m = module_of(0,0x80,id);
    logged++;
    sbuf b = SBUF(224);
    sb_s(&b,"dui: orders: no queue module for "); sb_s(&b,what); sb_s(&b," "); sb_x(&b,id);
    sb_s(&b,": key "); sb_x(&b,module_key(0x80));
    sb_s(&b,", spans "); sb_x(&b,spans[0].n); sb_s(&b,"/"); sb_x(&b,spans[1].n);
    sb_s(&b,", module "); sb_x(&b,(u32)m);
    if (mapped_ptr(m,12)) {
        sb_s(&b," vtable "); sb_x(&b,*(const u32 *)m);
        sb_s(&b," owner "); sb_x(&b,*(const u32 *)(m+8));
    }
    sb_log(&b);
}

static void od_queue_log(u32 id, const u8 *queue, u32 current)
{
    /* 40 lines and 16 units were spent before a test reached its unloads (2026-12-13 log). */
    static struct { u32 id, count; } seen[48];
    static u32 units, lines;
    if (lines >= 160) return;
    u32 count = *(const u32 *)(queue+0x20);
    const u32 *group = (const u32 *)*(const u32 *)(queue+0x1C);
    u32 i = 0;
    while (i < units && seen[i].id != id) i++;
    if (i < units && seen[i].count == count) return;
    if (i == units) { if (units == sizeof seen/sizeof seen[0]) return; seen[units++].id = id; }
    seen[i].count = count;
    lines++;
    sbuf b = SBUF(224);
    sb_s(&b,"dui: orders: unit "); sb_x(&b,id); sb_s(&b," state "); sb_x(&b,current);
    sb_s(&b,", queue "); sb_x(&b,count); sb_s(&b,":");
    for (u32 k = 0; k < count && k < 4 && mapped_ptr(group+k,4); k++) {
        const u8 *g = sim_module(1,0x88,group[k],OD_VT_GROUP);
        sb_s(&b," "); sb_x(&b,group[k]);
        sb_s(&b,g ? "=" : "=missing"); if (mapped_ptr(g,0x8C)) sb_x(&b,*(const u32 *)(g+0x88));
        if (mapped_ptr(g,OD_GROUP_OPTIONS+2)) {
            sb_s(&b,"/"); sb_u(&b,g[OD_GROUP_OPTIONS+1] > 9 ? 9 : g[OD_GROUP_OPTIONS+1]);
            sb_s(&b,"/"); sb_x(&b,*(const u32 *)(g+OD_GROUP_ORDER_ID));
        }
    }
    sb_log(&b);
}

/* The order queue a unit's Shift orders go to. The 2026-12-12 test found no groupable module on a selected unit (its
 * slot empty in a collection that has one): a unit follows its stack's orders (its state engine runs FollowFormation),
 * so the queue is looked for on the stack too, the company id at TCompanyUnitModule +10 (artillery.h). */
#define OD_VT_COMPANY_UNIT  0x019B2350u
#define OD_KEY_COMPANY_UNIT 0x148
static const u8 *od_queue(u32 id)
{
    const u8 *queue = sim_module(0,0x80,id,OD_VT_GROUPABLE);
    if (queue) { od_log_once(OD_DIAG_QUEUE_UNIT,"dui: orders: the order queue is the unit's own\n"); return queue; }
    const u8 *company = sim_module(0,OD_KEY_COMPANY_UNIT,id,OD_VT_COMPANY_UNIT);
    u32 stack = mapped_ptr(company,0x14) ? *(const u32 *)(company+0x10) : 0xFFFFFFFFu;
    queue = stack != 0xFFFFFFFFu ? sim_module(0,0x80,stack,OD_VT_GROUPABLE) : 0;
    if (queue) { od_log_once(OD_DIAG_QUEUE_STACK,"dui: orders: the order queue is the unit's stack's\n"); return queue; }
    od_queue_why("unit",id);
    if (stack != 0xFFFFFFFFu) od_queue_why("its stack",stack);
    else od_log_once(OD_DIAG_QUEUE_NO_STACK,"dui: orders: a unit without a queue has no stack either\n");
    return 0;
}

/* Where a group sends unit id: its slot, filled when the group is created, queued or not (0xABC100): records at +70,
 * count +74, 0x1C bytes each, unit id +0, XYZ +4. After a right-click drag the slots start at the press point while
 * +BC is the release point. 0 when the group has no slot for the unit. */
static int od_group_slot(const u8 *g, u32 id, float place[3])
{
    const u8 *r = (const u8 *)*(const u32 *)(g+0x70);
    u32 n = *(const u32 *)(g+0x74);
    if (!n || n > 256 || !mapped_ptr(r,n*0x1C)) return 0;
    for (; n; n--, r += 0x1C) {
        if (*(const u32 *)r != id) continue;
        memcpy(place,r+4,12);
        if (!los_finite(place[0]) || !los_finite(place[1])) return 0;
        od_log_once(OD_DIAG_SLOT,"dui: orders: a queued order goes to the unit's own slot\n");
        return 1;
    }
    return 0;
}

/* Unit id's share of a queued order (not the front one); its alpha is the caller's. 0 when the group is not found. */
static int od_queued_order(u32 group, u32 id, od_order *o)
{
    const u8 *g = sim_module(1,0x88,group,OD_VT_GROUP);
    if (!mapped_ptr(g,OD_GROUP_OPTIONS+2)) { od_log_once(OD_DIAG_QUEUE_MISSING,"dui: orders: a queued order's group was not found\n"); return 0; }
    o->token = o->look = od_group_token(g);
    o->params = (const u8 *)*(const u32 *)(g+0x90);
    o->options1 = g[OD_GROUP_OPTIONS+1];
    if (!od_group_slot(g,id,o->place)) memcpy(o->place,g+0xBC,12);
    o->has_place = los_finite(o->place[0]) && los_finite(o->place[1]);
    o->leg = group;      /* the order's own id: it keeps its route as those before it are done */
    o->current = 0;
    return 1;
}

static void od_unit(od_frame *f, const u8 *unit, u32 id, u32 alpha, u32 team)
{
    float position[3];
    if (!od_unit_position(unit,id,position)) return;
    float end[2] = {position[0],position[1]};
    od_order orders[OD_MAX_QUEUED+1];
    u32 n = 0;
    const u8 *se = sim_module(0,0xC8,id,OD_VT_STATE_ENGINE);
    if (!mapped_ptr(se,0x1C)) se = 0;
    const u8 *queue = od_queue(id);
    if (!mapped_ptr(queue,0x24)) queue = 0;
    const u32 *group = queue ? (const u32 *)*(const u32 *)(queue+0x1C) : 0;
    u32 count = queue ? *(const u32 *)(queue+0x20) : 0;
    if (count > 256 || !mapped_ptr(group,count*4)) count = 0;
    if (queue) od_queue_log(*(const u32 *)(queue+8),queue,se ? *(const u32 *)(se+0x10) : 0xFFFFFFFFu);
    /* queue[0] is the group being executed. A stack member runs FollowFormation to its slot in the stack's order
     * (2026-12-13 log: FollowFormation under a Move group and under a Reverse group), so it takes the look of that
     * order, its destination still its own slot. Only movement looks: an attack or load drawn to a formation slot
     * would point at the wrong place. */
    const u8 *front = count ? sim_module(1,0x88,group[0],OD_VT_GROUP) : 0;
    if (!mapped_ptr(front,OD_GROUP_OPTIONS+2)) front = 0;
    if (se) {
        u32 token = *(const u32 *)(se+0x10), look = token, front_token = front ? od_group_token(front) : 0;
        if (front && token == od_token(OD_TOKEN_FOLLOW) && token) {
            u32 offset;
            const char *name;
            u32 style = od_style(front_token,&offset,&name);
            if (style == OD_MOVE || style == OD_REVERSE || style == OD_HUNT || style == OD_SUPPLY || style == OD_UNLOAD)
                look = front_token;
        }
        orders[n].token = token; orders[n].look = look;
        orders[n].params = (const u8 *)*(const u32 *)(se+0x18);
        orders[n].options1 = front && look == front_token ? front[OD_GROUP_OPTIONS+1] : -1;
        orders[n].current = 1; orders[n].has_place = 0; orders[n++].alpha = alpha*OD_ALPHA_CURRENT/255;
    }
    for (u32 i = 1; i < count && i <= OD_MAX_QUEUED; i++) {
        if (!od_queued_order(group[i],id,&orders[n])) continue;
        od_log_once(OD_DIAG_QUEUE,"dui: orders: drawing queued (Shift) orders\n");
        orders[n++].alpha = alpha*OD_ALPHA_QUEUED/255;
    }
    int marked = 0;
    for (u32 i = 0; i < n; i++) {
        u32 cap = i+1 < n ? od_end_marker(orders[i+1].token,orders[i+1].params) : 0, offset;
        const char *name;
        /* a second landing in the same place: one circle */
        if (i && od_style(orders[i].token,&offset,&name) == OD_ALTITUDE && od_style(orders[i-1].token,&offset,&name) == OD_ALTITUDE) marked = 1;
        marked = od_leg(f,id,&orders[i],end,position[2],team,cap,cap ? orders[i+1].alpha : 0,marked);
    }
}

/* selected: else found by od_track_all. */
static void od_track_unit(const u8 *unit, u32 tick, const u8 *player, int selected)
{
    if (!mapped_ptr(unit,0x24)) return;
    u32 id = *(const u32 *)(unit+0x20);
    for (u32 i = 0; i < g_od_tracked; i++)
        if (g_od_track[i].id == id) {
            if (selected) g_od_track[i].seen = tick; else g_od_track[i].kept = tick;
            g_od_track[i].unit = unit; return;
        }
    if (g_od_tracked == OD_MAX_UNITS || !player || od_owner(id) != player) return;
    od_log_once(OD_DIAG_OWN,"dui: orders: own unit selected\n");
    od_track *t = &g_od_track[g_od_tracked++];
    t->id = id; t->unit = unit;
    t->seen = selected ? tick : tick-(OD_HOLD_MS+OD_FADE_MS);
    t->kept = selected ? tick-(OD_HOLD_MS+OD_FADE_MS) : tick;
}

#include "artillery.h"
#include "aircraft.h"
static int g_ct_ok;   /* the scan's code is the one contacts.h comes from */
#include "contacts.h"
#include "incoming.h"
#include "queued.h"
#include "ruler.h"

#include "los_mark.h"
static int od_add_quad(void *batch, const los_overlay_point *p, const u32 *colour, u32 *quads);
#include "targets.h"

/* [orders] always: every own unit is tracked, found through its stack module as ar_scan does. */
static u32 g_od_last_all;
static void od_track_all(u32 tick, const u8 *player)
{
    module_span spans[2];
    if (tick-g_od_last_all < OD_ALWAYS_SCAN_MS) return;
    g_od_last_all = tick;
    if (!module_spans(module_collection(0,OD_KEY_COMPANY_UNIT),spans)) return;
    for (u32 s = 0; s < 2; s++) {
        if (spans[s].n > 65536 || !mapped_ptr((const void *)spans[s].p,spans[s].n*4)) continue;
        const u32 *list = (const u32 *)spans[s].p;
        for (u32 i = 0; i < spans[s].n; i++) {
            const u8 *cm = (const u8 *)list[i];
            if (!mapped_ptr(cm,0x14) || *(const u32 *)cm != OD_VT_COMPANY_UNIT) continue;
            const u8 *unit = od_object(*(const u32 *)(cm+8));
            if (unit) od_track_unit(unit,tick,player,0);
        }
    }
}

static void od_copy_frame(od_frame *to, const od_frame *from)
{
    to->h = from->h;
    memcpy(to->strip,from->strip,from->h.strips*sizeof from->strip[0]);
    memcpy(to->p,from->p,from->h.next*sizeof from->p[0]);
    memcpy(to->back,from->back,from->h.next/2*sizeof from->back[0]);
    memcpy(to->text,from->text,from->h.texts*sizeof from->text[0]);
    memcpy(to->target,from->target,from->h.targets*sizeof from->target[0]);
}

static void od_publish(u32 tick)
{
    od_frame *f = &g_od_work;
    f->h.tick = tick;
    f->h.sequence = ++g_od_sequence;
    if (!__sync_bool_compare_and_swap(&g_od_exchange,0,1)) return;   /* the renderer is copying: next refresh */
    od_copy_frame(&g_od_published,f);
    __sync_lock_release(&g_od_exchange);
}

/* Whom a fault in the steps the producers share is counted against: a feature that is on. */
#define OD_OWNER (g_orders ? WF_ORDERS : g_artillery ? WF_ARTILLERY : g_air_ok ? WF_AIRCRAFT : WF_RULER)

/* What the producer found this round. The guarded steps below hand it on through memory: a block that faults is
 * left from the middle, so it cannot assign locals the code after it reads (fault_guard.h). */
static struct { const u8 *world, *player; u32 team; } g_od_round;

/* Forgets everything that belongs to one match. The next can have its world at the same address, so an absent player
 * and a sim clock that went back mean a new one as well. */
static int g_od_clock;
static void sk_forget(void);      /* sketch.h */
static void od_match_over(void) { sk_forget(); g_ct_enemies = 0; g_od_world = g_ar_world = 0; g_od_tracked = 0; g_od_clock = 0; air_forget(); in_forget(); qr_forget(); }

/* The match's world, the local player and team; forgets tracked ids when the match or the distance scale changed.
 * Leaves g_od_round.player 0 when there is nothing to show. */
static void od_round_begin(void)
{
    const u8 *world = (const u8 *)*g_los_terrain_manager;
    float units = los_units_per_metre();
    const u8 *player = mapped_ptr(world,0x68) ? (const u8 *)*(const u32 *)(world+0x64) : 0;
    if (!mapped_ptr(player,0x60) || !(units > 0)) return;
    int clock = ar_ticks();
    if (clock >= 0) {
        if (clock < g_od_clock) od_match_over();
        g_od_clock = clock;
    }
    if (world != g_od_world || units != g_od_units) {
        /* A new match (or distance scale): heights and tracked ids belong to the old one. */
        memset(g_od_heights,0,sizeof g_od_heights);
        g_od_world = world; g_od_units = units; g_od_tracked = 0;
    }
    g_od_round.world = world;
    g_od_round.team = *(const u32 *)(player+0x5C);
    g_od_round.player = player;
}

/* The selected units join the tracked ones; every tracked unit's orders are emitted. */
static void od_orders(void *cursor, od_frame *f, u32 tick)
{
    const u8 *player = g_od_round.player;
    u32 team = g_od_round.team;
    for (u32 i = 0; i < g_od_tracked; i++) g_od_track[i].unit = 0;
    const u8 *selected = (const u8 *)*(const u32 *)((const u8 *)cursor+0x3C);
    if (mapped_ptr(selected,0x34)) {
        const u32 *list = (const u32 *)*(const u32 *)(selected+0x2C);
        u32 count = *(const u32 *)(selected+0x30);
        if (count <= 4096 && mapped_ptr(list,count*4))
            for (u32 i = 0; i < count; i++) od_track_unit((const u8 *)list[i],tick,player,1);
    }
    if (g_orders_always) od_track_all(tick,player);
    qr_begin();
    if (g_orders_targets && g_tg_ok) tg_update(f,team,tick); else tg_forget();
    if (g_orders_incoming && g_in_ok) { in_scan(player,tick); in_draw(f,player); } else g_in_n = 0;
    for (u32 i = 0; i < g_od_tracked;) {
        od_track *t = &g_od_track[i];
        u32 age = tick-t->seen;
        int kept = g_orders_always && tick-t->kept <= 4*OD_ALWAYS_SCAN_MS;
        const u8 *unit = t->unit ? t->unit : od_object(t->id);
        if ((age >= OD_HOLD_MS+OD_FADE_MS && !kept) || !unit || od_owner(t->id) != player) {   /* or given away */
            *t = g_od_track[--g_od_tracked]; continue; }
        u32 alpha = age <= OD_HOLD_MS ? 255 : age >= OD_HOLD_MS+OD_FADE_MS ? 0 : 255-(age-OD_HOLD_MS)*255/OD_FADE_MS;
        u32 rest = 255*g_orders_always_opacity/100;
        if (kept && alpha < rest) alpha = rest;   /* a deselected unit fades to this, not away */
        if (!in_waiting(t->id)) od_unit(f,unit,t->id,alpha,team);
        i++;
    }
}

static void sk_update(const u8 *cursor);
static const float *los_mouse(const void *cursor);      /* los.h */

/* IA thread, inside the LoS cursor hooks: rebuild the order lines of the tracked units. Orders and artillery are
 * guarded apart (a faulting one is skipped, or switched off, without the other), and publishing is not guarded:
 * it only copies our own buffers under the exchange flag. */
static void (*g_od_round_also)(void);      /* selftest.h: with the round's player known */
static void (*g_od_also)(void);   /* selection_sim.h's share of this thread; guards itself */
static void od_update(void *cursor)
{
    if (g_od_also) g_od_also();
    int aircraft = g_air_ok && (g_air_bombs || g_air_path || g_air_heli_path || g_air_alert);
    int contacts = g_ct_ok && g_uw[UW_EYES].count;
    u32 mark_of = los_mark_unit();
    g_mk_wanted = mark_of != 0xFFFFFFFFu || (g_orders && g_tg_n);
    u32 tick = GetTickCount();
    if (mark_of != 0xFFFFFFFFu) { WG_GUARD(WF_RULER) { los_mark_track(mark_of,tick); } }
    int drawing = g_sk_ok && (g_sk_on || g_sk_strokes);
    if (drawing) { WG_GUARD(WF_DRAW) { sk_update(cursor); } }
    if (!g_orders && !g_artillery && !aircraft && !contacts && !g_rule_on && !drawing) return;
    if (tick-g_od_last < OD_PERIOD_MS) return;
    g_od_last = tick;
    od_log_once(OD_DIAG_PRODUCER,"dui: orders: producer reached\n");
    od_frame *f = &g_od_work;
    f->h.strips = f->h.next = f->h.texts = f->h.orders = f->h.rings = f->h.ring_texts = f->h.air = f->h.air_texts = f->h.targets = 0;
    view_lens_get(&g_od_lens,tick);
    g_od_queries = 0;   /* one budget per refresh, shared by both producers */
    g_od_round.player = 0;
    WG_GUARD(OD_OWNER) { od_round_begin(); }
    if (!g_od_round.player) { od_match_over(); tg_forget(); od_publish(tick); return; }
    if (g_od_round_also) g_od_round_also();
    if (g_orders) { WG_GUARD(WF_ORDERS) { od_orders(cursor,f,tick); } }
    else { g_od_tracked = 0; tg_forget(); }
    f->h.orders = f->h.strips;
    if (g_artillery) {
        WG_GUARD(WF_ARTILLERY) { ar_update(f,g_od_round.world,g_od_round.player,g_od_round.team,tick); }
    }
    f->h.rings = f->h.strips; f->h.ring_texts = f->h.texts;
    if (aircraft) {
        WG_GUARD(WF_AIRCRAFT) { air_update(f,g_od_round.world,g_od_round.player,g_od_round.team,tick); }
    }
    f->h.air = f->h.strips; f->h.air_texts = f->h.texts;
    WG_GUARD(WF_RULER) { rule_update(f,cursor,tick); }
    od_publish(tick);
    if (contacts) { WG_GUARD(WF_CONTACTS) { ct_update(g_od_round.player,g_od_round.team,tick); } }
}

/* Render thread: the eye od_render took for this frame's quads; g_od_pull 0 draws without the pull. */
static float g_od_eye[3];
static int g_od_pull;

static float od_pull(const float *v)
{
    float d[3] = {g_od_eye[0]-v[0],g_od_eye[1]-v[1],g_od_eye[2]-v[2]};
    float far = wg_sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]), from = g_od_units*OD_PULL_FAR_M;
    return !(from > 0) || !(far > from) ? OD_PULL : far > 2*from ? 2*OD_PULL : OD_PULL*far/from;
}

/* One quad with its own vertex colours, otherwise as los_overlay_add_quad (same buffer, lift and flush), pulled
 * toward the eye by OD_PULL. */
static int od_add_quad(void *batch, const los_overlay_point *p, const u32 *colour, u32 *quads)
{
    for (u32 i = 0; i < 4; i++) {
        float v[3] = {p[i].position[0],p[i].position[1],p[i].position[2]+26};
        if (g_od_pull) {
            float pull = od_pull(v);
            for (u32 k = 0; k < 3; k++) v[k] += (g_od_eye[k]-v[k])*pull;
        }
        los_mesh_point(&g_los_overlay_vertices[*quads*4+i],v[0],v[1],v[2],colour[i]);
    }
    return los_overlay_quad_added(batch,quads);
}

/* The camera of the frame being drawn: how big a pixel is at a point, and whether a stretch is off the screen. */
typedef struct { view_lens lens; float clip[16]; int cull; } od_sight;
static od_sight g_od_sight;
static u32 g_od_pieces;            /* quads of patterns and borders in this frame */
#define OD_JOIN 24                 /* samples in one stretch at most */
#define OD_JOIN_PX .6f             /* and how far off it they may lie */
#define OD_MAX_PIECES 60000        /* more: the rest of the lines are solid and without borders */

static void od_sight_get(od_sight *o, u32 now)
{
    view_lens_get(&o->lens,now);
    o->cull = o->lens.ok;
    for (u32 i = 0; i < 16; i++) o->clip[i] = g_view_clip[i];
}
/* Both points past the same edge of the screen, with a margin for the line's width and the camera's next step. */
static int od_out_of_sight(const od_sight *o, const float *a, const float *b)
{
    if (!o->cull) return 0;
    u32 out[2];
    for (u32 k = 0; k < 2; k++) {
        const float *p = k ? b : a, *m = o->clip;
        float x = p[0]*m[0]+p[1]*m[4]+p[2]*m[8]+m[12], y = p[0]*m[1]+p[1]*m[5]+p[2]*m[9]+m[13], w = p[0]*m[3]+p[1]*m[7]+p[2]*m[11]+m[15], most = (w > 0 ? w : 0)*1.3f;
        out[k] = (u32)(x < -most) | (u32)(x > most) << 1 | (u32)(y < -most) << 2 | (u32)(y > most) << 3 | (u32)(w <= 0) << 4;
    }
    return (out[0] & out[1]) != 0;
}
/* Half a line's width at a point now; 0 when the camera is not known. */
static float od_half_now(const od_strip *s, const float *at)
{
    float need = view_pixel(&g_od_sight.lens,at[0],at[1],at[2])*s->px;
    return !g_od_sight.lens.ok ? 0 : !(need > s->half) ? s->half : need > s->half*OD_MAX_ZOOM ? s->half*OD_MAX_ZOOM : need;
}
/* How much larger than laid out the strip's end is to be now. */
static float od_regrow(const od_strip *s)
{
    if (!g_od_sight.lens.ok || !(s->zoom > 0)) return 1;
    float half = g_od_units*OD_HALF_WIDTH_M, need = view_pixel(&g_od_sight.lens,s->at[0],s->at[1],s->at[2])*OD_MIN_HALF_PX/half;
    if (!(need > 1)) need = 1;
    if (need > s->most) need = s->most;
    float grow = need/s->zoom;
    return grow > .2f && grow < 5 ? grow : 1;
}

/* A cross-section of a ribbon: its middle, the unit vector to its left, half its width, its strength. */
typedef struct { float at[3], n[2], half; u32 alpha; } od_section;
static void od_side(const od_section *s, float off, los_overlay_point *o)
{ o->position[0] = s->at[0]+s->n[0]*off; o->position[1] = s->at[1]+s->n[1]*off; o->position[2] = s->at[2]; o->state = 1; }

/* The quad between two sections, from left offset l to right offset r in each (left is positive). */
static int od_between(void *batch, const od_section *a, const od_section *b, float la, float ra, float lb, float rb, u32 rgb, u32 *quads)
{
    los_overlay_point p[4];
    u32 colour[4] = {a->alpha << 24 | rgb,a->alpha << 24 | rgb,b->alpha << 24 | rgb,b->alpha << 24 | rgb};
    od_side(a,la,&p[0]); od_side(a,ra,&p[1]); od_side(b,lb,&p[2]); od_side(b,rb,&p[3]);
    g_od_pieces++;
    return od_add_quad(batch,p,colour,quads);
}
/* A section moved along the line, for the border past a piece's end: from b away from a. */
static od_section od_past(const od_section *a, const od_section *b, float by)
{
    od_section o = *b;
    float d[3] = {b->at[0]-a->at[0],b->at[1]-a->at[1],b->at[2]-a->at[2]}, l = od_length(d[0],d[1]);
    for (u32 i = 0; i < 3 && l > 0; i++) o.at[i] += d[i]/l*by;
    return o;
}

/* One piece between two sections, a dot as an octagon; borders along its sides, and past its ends where they are its own. */
static int od_draw_piece(void *batch, const od_strip *s, const ln_look *ln, const od_section *a, const od_section *b, int dot, int own_a, int own_b, u32 *quads)
{
    u32 rgb = s->colour & 0xFFFFFF;
    if (dot) {
        od_section m[4] = {*a,*a,*a,*b};
        float w[4] = {a->half*.45f,a->half,a->half,a->half*.45f}, e = a->half*(float)ln->border/100;
        for (u32 k = 1; k < 3; k++) for (u32 i = 0; i < 3; i++) m[k].at[i] = a->at[i]+(b->at[i]-a->at[i])*(k > 1 ? .72f : .28f);
        for (u32 k = 0; k < 3; k++) {
            if (!od_between(batch,&m[k],&m[k+1],w[k],-w[k],w[k+1],-w[k+1],rgb,quads)) return 0;
            if (e > 0 && (!od_between(batch,&m[k],&m[k+1],w[k]+e,w[k],w[k+1]+e,w[k+1],ln->rgb & 0xFFFFFF,quads) ||
                          !od_between(batch,&m[k],&m[k+1],-w[k],-w[k]-e,-w[k+1],-w[k+1]-e,ln->rgb & 0xFFFFFF,quads))) return 0;
        }
        if (!(e > 0)) return 1;
        od_section before = od_past(b,a,e), after = od_past(a,b,e);
        return od_between(batch,&before,a,w[0],-w[0],w[0]+e,-w[0]-e,ln->rgb & 0xFFFFFF,quads) && od_between(batch,b,&after,w[0]+e,-w[0]-e,w[0],-w[0],ln->rgb & 0xFFFFFF,quads);
    }
    if (!od_between(batch,a,b,a->half,-a->half,b->half,-b->half,rgb,quads)) return 0;
    if (!ln->border) return 1;
    float ea = a->half*(float)ln->border/100, eb = b->half*(float)ln->border/100;
    rgb = ln->rgb & 0xFFFFFF;
    if (!od_between(batch,a,b,a->half+ea,a->half,b->half+eb,b->half,rgb,quads) || !od_between(batch,a,b,-a->half,-a->half-ea,-b->half,-b->half-eb,rgb,quads)) return 0;
    if (own_a) { od_section e = od_past(b,a,ea); if (!od_between(batch,&e,a,a->half+ea,-a->half-ea,a->half+ea,-a->half-ea,rgb,quads)) return 0; }
    if (own_b) { od_section e = od_past(a,b,eb); if (!od_between(batch,b,&e,b->half+eb,-b->half-eb,b->half+eb,-b->half-eb,rgb,quads)) return 0; }
    return 1;
}

/* The section at share t of the way from pair i to pair j; past the last one (t > 1) where the arrowhead has shrunk. */
static void od_section_at(const od_frame *f, const od_strip *s, u32 i, u32 j, float t, od_section *o)
{
    const los_overlay_point *ends[2] = {&f->p[s->start+i*2],&f->p[s->start+j*2]};
    float half[2], n[2][2];
    for (u32 k = 0; k < 2; k++) {
        float x = ends[k][0].position[0]-ends[k][1].position[0], y = ends[k][0].position[1]-ends[k][1].position[1], l = od_length(x,y);
        half[k] = l/2; n[k][0] = l > 0 ? x/l : 0; n[k][1] = l > 0 ? y/l : 0;
    }
    float u = t < 0 ? 0 : t > 1 ? 1 : t;
    for (u32 k = 0; k < 3; k++) {
        float a = (ends[0][0].position[k]+ends[0][1].position[k])*.5f, b = (ends[1][0].position[k]+ends[1][1].position[k])*.5f;
        o->at[k] = a+(b-a)*t;
    }
    for (u32 k = 0; k < 2; k++) o->n[k] = n[0][k]+(n[1][k]-n[0][k])*u;
    o->half = od_half_now(s,o->at);
    if (!(o->half > 0)) o->half = half[0]+(half[1]-half[0])*u;
    float a0 = (float)(ends[0]->state & OD_POINT_ALPHA ? ends[0]->state >> 8 & 0xFF : s->colour >> 24), a1 = (float)(ends[1]->state & OD_POINT_ALPHA ? ends[1]->state >> 8 & 0xFF : s->colour >> 24);
    o->alpha = (u32)(a0+(a1-a0)*u+.5f);
}

/* A ribbon for this frame: its width on the ground as the camera asks, its end where the arrowhead, just as large, begins, and
 * its pattern cut out of it. */
static int od_draw_line(void *batch, const od_frame *f, const od_strip *s, u32 *quads)
{
    const ln_look *ln = ln_of(s->look);
    float grow = od_regrow(s), end = s->end*grow, zoom = s->zoom*grow;
    ln_pattern pattern;
    int plain = g_od_pieces >= OD_MAX_PIECES, cut = !plain && ln_pattern_of(ln,s->scale,2*s->half,&pattern);
    ln_look bare = *ln;
    if (plain) bare.border = 0;
    /* Samples lie 15 m apart, to follow the ground. Those that lie on one line, as far as the screen can show, make one stretch. */
    const float *back = &f->back[s->start/2];
    for (u32 i = 0, j; i+1 < s->pairs; i = j) {
        const los_overlay_point *p = &f->p[s->start+i*2], *q = p+2;
        j = i+1;
        if ((p[0].state & 0xFF) != 1 || (p[1].state & 0xFF) != 1 || (q[0].state & 0xFF) != 1 || (q[1].state & 0xFF) != 1) continue;
        float off = view_pixel(&g_od_sight.lens,p[0].position[0],p[0].position[1],p[0].position[2])*OD_JOIN_PX;
        if (off > 0) {
            float at[3], step[3], a0 = (float)(p->state >> 8 & 0xFF), rate;
            for (u32 k = 0; k < 3; k++) { at[k] = (p[0].position[k]+p[1].position[k])*.5f; step[k] = (q[0].position[k]+q[1].position[k])*.5f-at[k]; }
            float l0 = back[j]-back[i];
            rate = l0 != 0 ? ((float)(q->state >> 8 & 0xFF)-a0)/l0 : 0;
            while (l0 != 0 && j+1 < s->pairs && j-i < OD_JOIN && (q[2].state & 0xFF) == 1 && (q[3].state & 0xFF) == 1) {
                float way = (back[j+1]-back[i])/l0, fits = 1;
                for (u32 k = 0; k < 3; k++) { float d = (q[2].position[k]+q[3].position[k])*.5f-at[k]-step[k]*way; if (d > off || d < -off) fits = 0; }
                float d = (float)(q[2].state >> 8 & 0xFF)-a0-rate*way*l0;
                if (!(fits > 0) || d > 6 || d < -6) break;
                j++; q += 2;
            }
        }
        if (od_out_of_sight(&g_od_sight,p[0].position,q[0].position)) continue;
        /* back counts from the tip, whichever end of the strip that is */
        float ua = back[i], ub = back[j], lo = ua < ub ? ua : ub, hi = ua < ub ? ub : ua, l = ub-ua;
        int first = !i, last = j+1 == s->pairs, tail = ua < ub ? first : last, start = ua < ub ? last : first;
        if (!(hi > end) || l == 0) continue;
        if (tail || lo < end) lo = end;
        if (!(hi > lo)) continue;
        if (!cut) {
            float t0 = ((ua < ub ? lo : hi)-ua)/l, t1 = ((ua < ub ? hi : lo)-ua)/l;
            od_section a, b;
            od_section_at(f,s,i,j,t0,&a); od_section_at(f,s,i,j,t1,&b);
            int far = start, near = tail && !s->arrow && !(s->end > 0);
            if (!od_draw_piece(batch,s,&bare,&a,&b,0,ua < ub ? near : far,ua < ub ? far : near,quads)) return 0;
            continue;
        }
        float period = ln_period(&pattern,zoom);
        for (int n = (int)((lo-end)/period); (float)n*period < hi-end; n++) for (u32 k = 0; k < 2*pattern.pieces; k++) {
            float from, to, strong = ln_piece(&pattern,zoom,n,k,&from,&to);
            from += end; to += end;
            if (!(strong > .02f) || to <= lo || from >= hi) continue;
            int own_lo = from >= lo, own_hi = to <= hi, dot = pattern.dot[k%pattern.pieces];
            if (dot) {          /* whole, by the stretch its middle is on */
                float middle = (from+to)/2;
                if (middle < lo || middle >= hi) continue;
            } else {
                if (from < lo) from = lo;
                if (to > hi) to = hi;
            }
            od_section a, b;
            od_section_at(f,s,i,j,((ua < ub ? from : to)-ua)/l,&a); od_section_at(f,s,i,j,((ua < ub ? to : from)-ua)/l,&b);
            a.alpha = (u32)((float)a.alpha*strong); b.alpha = (u32)((float)b.alpha*strong);
            if (!od_draw_piece(batch,s,ln,&a,&b,dot,ua < ub ? own_lo : own_hi,ua < ub ? own_hi : own_lo,quads)) return 0;
        }
    }
    return 1;
}

/* A quad from any four points round, turned to face up as the ribbons do. */
static int od_add_up(void *batch, const float *a, const float *b, const float *c, const float *d, u32 colour, u32 *quads)
{
    los_overlay_point p[4];
    const float *v[4] = {a,b,d,c};
    float up = (b[0]-a[0])*(d[1]-a[1])-(b[1]-a[1])*(d[0]-a[0]);
    if (up < 0) { v[0] = b; v[1] = a; v[2] = c; v[3] = d; }
    for (u32 i = 0; i < 4; i++) { memcpy(p[i].position,v[i],12); p[i].state = 1; }
    u32 colours[4] = {colour,colour,colour,colour};
    g_od_pieces++;
    return od_add_quad(batch,p,colours,quads);
}

/* The border of a triangle, `off` wide: its corners moved out along both their sides. open: the line comes in through the first
 * side, half[+off] to either side of its middle. */
static int od_draw_outline(void *batch, float corner[3][3], float off, float open, u32 colour, u32 *quads)
{
    float out[3][3];
    for (u32 i = 0; i < 3; i++) {
        const float *at = corner[i], *to = corner[(i+1)%3], *from = corner[(i+2)%3];
        float ux = to[0]-at[0], uy = to[1]-at[1], vx = from[0]-at[0], vy = from[1]-at[1], ul = od_length(ux,uy), vl = od_length(vx,vy);
        if (!(ul > 0 && vl > 0)) return 1;
        ux /= ul; uy /= ul; vx /= vl; vy /= vl;
        float sine = ux*vy-uy*vx; if (sine < 0) sine = -sine;
        float by = sine > .2f ? off/sine : off*5;
        out[i][0] = at[0]-(ux+vx)*by; out[i][1] = at[1]-(uy+vy)*by; out[i][2] = at[2];
    }
    for (u32 i = 0; i < 3; i++) {
        float *a = corner[i], *b = corner[(i+1)%3], *oa = out[i], *ob = out[(i+1)%3];
        if (i || !(open > 0)) { if (!od_add_up(batch,a,b,ob,oa,colour,quads)) return 0; continue; }
        float l = od_length(b[0]-a[0],b[1]-a[1]), ol = od_length(ob[0]-oa[0],ob[1]-oa[1]), t = .5f-open/l, ot = .5f-open/ol, m[4][3];
        if (!(t > 0)) continue;
        for (u32 k = 0; k < 3; k++) {
            m[0][k] = a[k]+(b[k]-a[k])*t; m[1][k] = oa[k]+(ob[k]-oa[k])*ot;
            m[2][k] = a[k]+(b[k]-a[k])*(1-t); m[3][k] = oa[k]+(ob[k]-oa[k])*(1-ot);
        }
        if (!od_add_up(batch,a,m[0],m[1],oa,colour,quads) || !od_add_up(batch,m[2],b,ob,m[3],colour,quads)) return 0;
    }
    return 1;
}

/* An arrowhead or a circle, as large as the camera asks for now. */
static int od_draw_scaled(void *batch, const od_frame *f, const od_strip *s, u32 *quads)
{
    const ln_look *ln = ln_of(s->look);
    float grow = od_regrow(s), half = od_half_now(s,s->at);
    int border = ln->border && g_od_pieces < OD_MAX_PIECES;
    for (u32 i = 0; i+1 < s->pairs; i++) {
        los_overlay_point p[4];
        memcpy(p,&f->p[s->start+i*2],sizeof p);
        if ((p[0].state & 0xFF) != 1 || (p[1].state & 0xFF) != 1 || (p[2].state & 0xFF) != 1 || (p[3].state & 0xFF) != 1) continue;
        for (u32 k = 0; k < 4; k++) for (u32 c = 0; c < 2; c++) p[k].position[c] = s->at[c]+(p[k].position[c]-s->at[c])*grow;
        u32 colour[4] = {s->colour,s->colour,s->colour,s->colour}, edge = (s->colour & 0xFF000000) | (ln->rgb & 0xFFFFFF);
        if (od_out_of_sight(&g_od_sight,p[0].position,p[2].position) && od_out_of_sight(&g_od_sight,p[1].position,p[3].position)) continue;
        if (!od_add_quad(batch,p,colour,quads)) return 0;
        if (!border) continue;
        if (s->kind == OD_HEAD) {
            float corner[3][3], off = (half > 0 ? half : s->half)*(float)ln->border/100;
            for (u32 k = 0; k < 3; k++) memcpy(corner[k],p[k].position,12);
            if (!od_draw_outline(batch,corner,off,s->arrow == 1 ? (half > 0 ? half : s->half)+off : 0,edge,quads)) return 0;
            continue;
        }
        od_section a, b;     /* a circle's stroke: inside and outside */
        for (u32 k = 0; k < 2; k++) {
            od_section *o = k ? &b : &a;
            const float *l = p[k*2].position, *r = p[k*2+1].position;
            float x = l[0]-r[0], y = l[1]-r[1], w = od_length(x,y);
            o->at[0] = (l[0]+r[0])/2; o->at[1] = (l[1]+r[1])/2; o->at[2] = (l[2]+r[2])/2; o->n[0] = w > 0 ? x/w : 0; o->n[1] = w > 0 ? y/w : 0; o->half = w/2; o->alpha = s->colour >> 24;
        }
        float ea = a.half*(float)ln->border/50, eb = b.half*(float)ln->border/50;       /* the stroke is half a line's */
        if (!od_between(batch,&a,&b,a.half+ea,a.half,b.half+eb,b.half,edge & 0xFFFFFF,quads) || !od_between(batch,&a,&b,-a.half,-a.half-ea,-b.half,-b.half-eb,edge & 0xFFFFFF,quads)) return 0;
    }
    return 1;
}

static int od_draw_strip(void *batch, const od_frame *f, const od_strip *s, u32 *quads)
{
    if (s->kind == OD_LINE) return od_draw_line(batch,f,s,quads);
    if (s->kind != OD_AS_IS) return od_draw_scaled(batch,f,s,quads);
    for (u32 i = 0; i+1 < s->pairs; i++) {
        const los_overlay_point *p = &f->p[s->start+i*2];
        if (p[0].state & OD_POINT_GAP) continue;
        u32 colour[4];
        for (u32 k = 0; k < 4; k++) {
            u32 st = p[k].state;
            if ((st & 0xFF) != 1) goto next;
            colour[k] = st & OD_POINT_ALPHA ? ((st >> 8) & 0xFF) << 24 | (s->colour & 0xFFFFFF) : s->colour;
        }
        if (!od_add_quad(batch,p,colour,quads)) return 0;
    next:;
    }
    return 1;
}

/* What drawing costs, now and then: the arrows are worked out anew in every frame. */
static void od_render_cost(long long from)
{
    static u32 frames, most, lines, said; static long long sum;
    long long now = 0;
    QueryPerformanceCounter(&now);
    u32 us = los_elapsed_us(from,now);
    sum += us; if (us > most) most = us; if (g_od_pieces > lines) lines = g_od_pieces;
    if (++frames < 3000) return;
    if (said < 20 || g_log_level == LOG_FULL) {
        said++;
        sbuf b = SBUF(160);
        sb_s(&b,"dui: orders: drawing over 3000 frames: avg "); sb_u(&b,(u32)((u32)sum/3000)); sb_s(&b," us, max "); sb_u(&b,most); sb_s(&b," us, pieces at most "); sb_u(&b,lines);
        sb_log(&b);
    }
    frames = most = lines = 0; sum = 0;
}

/* The two rings of los_mark.h, laid out anew in every frame. The ground's shape under them comes from the copy of the world. */
static void od_draw_mark(void *batch)
{
    static float way[MK_SEGMENTS+1][2]; static int made;
    static u32 quads;
    if (!made) {
        way[0][0] = 1; way[0][1] = 0; made = 1;
        for (u32 i = 1; i <= MK_SEGMENTS; i++) { way[i][0] = way[i-1][0]*.994521895f-way[i-1][1]*.104528463f; way[i][1] = way[i-1][1]*.994521895f+way[i-1][0]*.104528463f; }
    }
    u32 now = GetTickCount(); float at[3], ground = 0, units = los_units_per_metre(); int grounded = 0;
    static mk_copy copy;
    if (!(units > 0) || !los_mark_place(&copy,g_los_authorized_id,now,at,&ground,&grounded)) return;
    g_od_pull = view_eye(g_od_eye,now); od_sight_get(&g_od_sight,now);
    int shape = g_world.ready && g_world.battle == g_los_battle;
    float middle = shape ? los_world_height(at[0],at[1]) : LOS_WORLD_NONE, base = at[2];
    if (middle >= LOS_WORLD_NONE) shape = 0;
    if (shape && !los_close(base,middle,units*4)) base = middle;             /* in the air: its place on the ground */
    else if (!shape && grounded && !los_close(base,ground,units*4)) base = ground;
    float pixel = view_pixel(&g_od_sight.lens,at[0],at[1],base), radius = los_mark_radius(pixel,units), grow = radius/(units*MK_RADIUS_M), half = units*OD_RING_HALF_M*grow;
    if (half < pixel*OD_MIN_STROKE_PX) half = pixel*OD_MIN_STROKE_PX;
    half *= (float)g_los_mark_width/100;
    if (half > radius/2) half = radius/2;
    u32 ink = co_argb(0xF0,CO_SIGHT_UNIT), colour[4] = {ink,ink,ink,ink};
    quads = 0;
    for (u32 ring = 0; ring < 2; ring++) {
        float r = radius+(float)ring*(units*MK_GAP_M*grow > 3*half ? units*MK_GAP_M*grow : 3*half);
        los_overlay_point p[4];
        for (u32 i = 0; i <= MK_SEGMENTS; i++) {
            p[0] = p[2]; p[1] = p[3];
            for (u32 k = 0; k < 2; k++) {
                float *q = p[2+k].position, z;
                q[0] = at[0]+way[i][0]*(r+(k ? half : -half)); q[1] = at[1]+way[i][1]*(r+(k ? half : -half)); q[2] = base;
                if (shape && (z = los_world_height(q[0],q[1])) < LOS_WORLD_NONE) q[2] += z-middle;
            }
            if (i && !od_add_quad(batch,p,colour,&quads)) return;
        }
    }
    if (quads) los_overlay_flush(batch,quads);
}

#include "sketch.h"

/* Render thread, in the LoS render task: draw the newest published lines, queued legs under current ones. */
static void od_render(void *batch)
{
    if ((!g_orders && !g_artillery && !g_air_ok && !g_rule_on && !sk_shown() && !od_sight_marked()) || !los_render_enter()) return;
    od_frame *f = &g_od_render;
    g_los_text = 0;     /* a fault may have left it on */
    /* A busy exchange keeps this thread's previous copy, as los_render_overlay. */
    if (__sync_bool_compare_and_swap(&g_od_exchange,0,1)) {
        if (f->h.sequence != g_od_published.h.sequence) od_copy_frame(f,&g_od_published);
        __sync_lock_release(&g_od_exchange);
    }
    if (sk_shown()) { WG_GUARD(WF_DRAW) { sk_render(batch); } }
    if ((f->h.strips || f->h.texts || f->h.targets) && GetTickCount()-f->h.tick <= OD_EXPIRY_MS) {
        od_log_once(OD_DIAG_RENDER,"dui: orders: render received order lines\n");
        g_od_pull = view_eye(g_od_eye,GetTickCount());
        od_sight_get(&g_od_sight,GetTickCount()); g_od_pieces = 0;
        long long started = 0; QueryPerformanceCounter(&started);
        od_log_once(g_od_pull ? OD_DIAG_PULL : OD_DIAG_NO_PULL,g_od_pull ?
            "dui: orders: lines pulled toward the camera eye\n" :
            "dui: orders: no camera eye yet, lines drawn without the pull\n");
        /* Orders' ribbons and artillery's rings and captions are guarded apart, rings under the ribbons; the busy flag is released below either way.
         * The count lives in memory: a block that faults is left from the middle. */
        static u32 quads;
        quads = 0;
        if (g_artillery) {
            WG_GUARD(WF_ARTILLERY) {
                for (u32 i = f->h.rings; i-- > f->h.orders;)
                    if (!od_draw_strip(batch,f,&f->strip[i],&quads)) { quads = 0; break; }
            }
        }
        if (g_orders) {
            WG_GUARD(WF_ORDERS) {
                for (u32 i = f->h.orders; i-- > 0;)
                    if (!od_draw_strip(batch,f,&f->strip[i],&quads)) { quads = 0; break; }
                if (!tg_draw(batch,f,&g_od_sight.lens,&quads)) quads = 0;
            }
        }
        if (g_artillery) {
            WG_GUARD(WF_ARTILLERY) {
                for (u32 i = 0; i < f->h.ring_texts; i++)
                    if (!ar_draw_text(batch,&f->text[i],&quads)) { quads = 0; break; }
            }
        }
        if (g_air_ok) {
            WG_GUARD(WF_AIRCRAFT) {
                u32 i = f->h.air, ok = 1;
                while (ok && i-- > f->h.rings) ok = (u32)od_draw_strip(batch,f,&f->strip[i],&quads);
                for (i = f->h.ring_texts; ok && i < f->h.air_texts; i++) ok = (u32)ar_draw_text(batch,&f->text[i],&quads);
                if (!ok) quads = 0;
            }
        }
        if (f->h.strips > f->h.air || f->h.texts > f->h.air_texts) {
            WG_GUARD(WF_RULER) {
                u32 i = f->h.strips, ok = 1;
                while (ok && i-- > f->h.air) ok = (u32)od_draw_strip(batch,f,&f->strip[i],&quads);
                for (i = f->h.air_texts; ok && i < f->h.texts; i++) ok = (u32)ar_draw_text(batch,&f->text[i],&quads);
                if (!ok) quads = 0;
            }
        }
        if (quads) { WG_GUARD(OD_OWNER) { los_overlay_flush(batch,quads); } }
        od_render_cost(started);
    }
    if (od_sight_marked()) { WG_GUARD(WF_RULER) { od_draw_mark(batch); } }
    __sync_lock_release(&g_los_overlay_render_busy);
}

/* Called from install_los once its hooks and render task are in: the orders reuse both. */
static void install_orders(void)
{
    if (!g_los_overlay) { g_orders = g_artillery = 0; log_s("dui: orders off (they need the LoS hooks: [los] enabled=1)\n"); return; }
    static const wg_fingerprint guards[] = {
        /* Token singleton constructor: names and field offsets. */
        {0xB66DF7,0x2A9,0x6DDC817Cu},
        /* State engine setter: token +10, revision +14, parameters +18. */
        {0xB71550,0x16,0xC96CBD05u},
        /* Queue append: group key +88 in bank 1, groupable +1C/+20, two-span lookup. */
        {0xB36D10,0x1A0,0x7551769Bu},
        /* Land route consumer: waypoint data +25C, index +264, 0x34 stride. */
        {0xB129C0,0x40,0xC08FBE57u},
        /* Object id resolution and the bank count loop. */
        {0xB006D0,0x27,0xAC4424CFu}, {0xAF868D,0x38,0xE856169Cu},
        /* LinkTeam module: constructor and owner resolution. */
        {0xAE0CBB,0x21,0xD4602CF0u}, {0xAEA1A0,0x22,0xB4117DB2u},
        /* TMoveOrderParameters copy and default constructors. */
        {0xCFA509,0x26,0x40306C80u}, {0xCFA775,0x28,0x1AC635C6u}
    };
    if (!images_match(guards,sizeof guards/sizeof guards[0])) {
        log_s("dui: orders disabled (order/route layout fingerprint mismatch)\n");
        g_orders = g_artillery = 0; return;
    }
    if (g_artillery && !images_match(g_ar_guards,sizeof g_ar_guards/sizeof g_ar_guards[0])) {
        log_s("dui: artillery markers disabled (ammunition/projectile layout fingerprint mismatch)\n");
        g_artillery = 0;
    }
    /* The aircraft markers also read stacks, weapons and the projectile queue through artillery's layouts. Checked even
     * while they are off: the options page switches them during a match. */
    g_air_ok = !WG_FEATURE_OFF(WF_AIRCRAFT) && images_match(g_ar_guards,sizeof g_ar_guards/sizeof g_ar_guards[0]) &&
        images_match(g_air_guards,sizeof g_air_guards/sizeof g_air_guards[0]);
    log_s(g_air_ok ? "dui: aircraft: bomb markers, flight paths and spotting ready\n" :
          "dui: aircraft markers disabled (switched off after faults, or an airplane/bomb layout fingerprint mismatch)\n");
    g_ct_ok = g_air_ok && !WG_FEATURE_OFF(WF_CONTACTS) && images_match(g_ct_guards,sizeof g_ct_guards/sizeof g_ct_guards[0]) &&
        images_match(g_id_guards,sizeof g_id_guards/sizeof g_id_guards[0]);
    if (!g_ct_ok) log_s("dui: contacts: the binoculars are off (faults, or a scanner layout fingerprint mismatch)\n");
    /* Turrets: the UI copy at +1B4, its active weapon and engaged flag as published, the target +120. */
    static const wg_fingerprint turrets[] = {
        {0x5BA420,0x7,0x040E5B35u}, {0xD8FD3E,0x24,0xA3DD7F97u}, {0xD891F1,0x7,0xE24CD590u}, {0xD90147,0x18,0x8135D367u}
    };
    g_tg_ok = images_match(g_ar_guards,sizeof g_ar_guards/sizeof g_ar_guards[0]) &&
        images_match(turrets,sizeof turrets/sizeof turrets[0]);
    if (!g_tg_ok) log_s("dui: orders: no squares around targets (turret layout fingerprint mismatch)\n");
    g_in_ok = images_match(g_in_guards,sizeof g_in_guards/sizeof g_in_guards[0]);
    if (!g_in_ok) log_s("dui: orders: bought units' way in is off (purchase layout fingerprint mismatch)\n");
    /* Camera chain for the ribbons' pull toward the eye (camera.h): HUD getter, Space descriptor, camera
     * layouts and the world-to-clip matrix at camera +10. Without them lines keep the fixed lift only. */
    static const wg_fingerprint camera[] = {
        {0xBB7F70,0x30,0x8EA9FF17u}, {0x19873E8,0x2C,0x80C2781Au}, {0x19444EC,0x40,0xA5958296u},
        {0x195A6F0,0x40,0x4B20B20Eu}, {0x5A4030,0x185,0x03BE612Bu}
    };
    g_view_camera_ok = images_match(camera,sizeof camera/sizeof camera[0]);
    if (!g_view_camera_ok) log_s("dui: orders: camera layout fingerprint mismatch, lines not pulled toward the eye\n");
    if (g_artillery) log_s("dui: artillery: own and allied stacks' salvo markers on\n");
    if (!g_orders) { if (!WG_FEATURE_OFF(WF_ORDERS)) log_s("dui: orders off in dui.ini\n"); return; }
    log_s(g_orders_always ? "dui: orders: all own units' current and queued orders shown\n" :
          "dui: orders: own units' current and queued orders shown while selected\n");
}
