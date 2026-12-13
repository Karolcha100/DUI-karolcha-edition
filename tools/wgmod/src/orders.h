/* ------------------------------------------------------------------------------------------------ */
/* Visible unit orders: WARNO's order display, reimplemented for build 131544                       */
/*
 * RE and design: tools/re/order-display-notes.md. Each of the local player's selected units shows its current order
 * and its Shift-queued orders as lines on the ground: the current move follows the unit's real route, queued legs
 * are straight (the game only plans a route when an order starts). A unit that leaves the selection keeps its lines
 * for OD_HOLD_MS, then they fade over OD_FADE_MS (WARNO's StartFadeAlphaAfterTimeInSeconds 1 and
 * AlphaFadeDurationInSeconds 2).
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

#define OD_MAX_UNITS      128     /* tracked units (selected or fading) */
#define OD_MAX_QUEUED     8       /* Shift orders drawn after the current one */
#define OD_MAX_PATH       130     /* route points per leg: the unit, then waypoints */
#define OD_MAX_SAMPLES    1024    /* ground samples per leg */
#define OD_MAX_STRIPS     4096
#define OD_MAX_POINTS     65536
#define OD_MAX_TEXTS      64      /* artillery marker captions (artillery.h) */
#define OD_HOLD_MS        1000
#define OD_FADE_MS        2000
#define OD_PERIOD_MS      33      /* producer refresh */
#define OD_EXPIRY_MS      1000    /* the renderer drops a frame this old */
#define OD_QUERIES        256     /* new terrain heights per refresh; the rest come from the cache */
#define OD_CACHE          16384   /* power of two */
/* Display choices in tactical metres (los_units_per_metre), not game rules. */
#define OD_SAMPLE_M       15.0f   /* ground sample spacing, also the hunt dash length */
#define OD_HALF_WIDTH_M   2.5f
#define OD_ARROW_LENGTH_M 24.0f
#define OD_ARROW_HALF_M   9.0f
#define OD_RING_M         14.0f
#define OD_RING_SEGMENTS  18      /* 20 degrees: a whole step of los_overlay_ring_direction */
#define OD_CACHE_M        2.0f    /* height cache cell */
#define OD_ROUTE_SLACK_M  600.0f  /* a route ending further than this from the order's goal is not this order's */
#define OD_ALPHA_CURRENT  0xC0u
#define OD_ALPHA_QUEUED   0x8Cu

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

enum { OD_NONE, OD_MOVE, OD_REVERSE, OD_HUNT, OD_ATTACK, OD_LOAD, OD_SUPPLY, OD_OTHER };

typedef struct { u32 start, pairs, colour, dashed; } od_strip;
typedef struct { u32 tick, strips, next, sequence, texts; } od_header;
typedef struct { los_overlay_point c[4]; u32 plate, rgb[3]; char s[24]; u8 colour[24]; } od_text;
typedef struct {
    od_header h;
    od_strip strip[OD_MAX_STRIPS];
    los_overlay_point p[OD_MAX_POINTS];    /* each strip: left/right pairs, state 1 = drawable */
    od_text text[OD_MAX_TEXTS];
} od_frame;
static od_frame g_od_work, g_od_published, g_od_render;
static volatile u32 g_od_exchange;
static u32 g_od_sequence, g_od_last;

typedef struct { u32 id, seen; const u8 *unit; } od_track;   /* unit: valid during one refresh only */
static od_track g_od_track[OD_MAX_UNITS];
static u32 g_od_tracked;

typedef struct { u32 key; float z; u32 state; } od_height_entry;   /* state 1 terrain, 2 none (water/off map) */
static od_height_entry g_od_heights[OD_CACHE];
static const void *g_od_world;
static float g_od_units;
static u32 g_od_queries;

/* One line per milestone, as los_log_once. */
enum { OD_DIAG_PRODUCER, OD_DIAG_RENDER, OD_DIAG_OWN, OD_DIAG_DRAWN, OD_DIAG_ROUTE, OD_DIAG_QUEUE,
       OD_DIAG_QUEUE_MISSING, OD_DIAG_TARGET, OD_DIAG_FULL };
static volatile u32 g_od_diagnostics;
static void od_log_once(u32 stage, const char *message)
{
    u32 bit = 1u << stage;
    if (!(g_od_diagnostics & bit) && !(__sync_fetch_and_or(&g_od_diagnostics,bit) & bit)) log_s(message);
}

static int od_code_ptr(u32 p) { return p >= 0x00400000u && p < 0x02268000u; }

/* A module of object `id`, or 0: exactly 0xB36D10's lookup, then its class and owner. */
typedef struct { u32 p, n; } od_span;
typedef void (THISCALL *fn_od_spans)(void *, od_span *, od_span *);
static const u8 *od_module(u32 bank, u32 key_offset, u32 id, u32 vtable)
{
    const u8 *keys = (const u8 *)*g_los_module_descriptor;
    if (!heap_ptr(keys) || id == 0xFFFFFFFFu) return 0;
    u32 key = *(const u32 *)(keys+key_offset);
    if (key >= 256) return 0;
    void *collection = (void *)g_los_module_tables[bank*0x101+key];
    if (!heap_ptr(collection)) return 0;
    u32 vt = *(const u32 *)collection;
    if (!od_code_ptr(vt) || !od_code_ptr(((const u32 *)vt)[0x40/4])) return 0;
    od_span spans[2] = {{0,0},{0,0}};
    ((fn_od_spans)((const u32 *)vt)[0x40/4])(collection,&spans[0],&spans[1]);
    u32 index = id & 0xFFFF;
    const u8 *m = 0;
    for (u32 i = 0; i < 2 && !m; i++)
        if (index < spans[i].n && spans[i].n <= 65536 && heap_ptr((const void *)spans[i].p))
            m = (const u8 *)((const u32 *)spans[i].p)[index];
    if (!heap_ptr(m) || *(const u32 *)m != vtable || *(const u32 *)(m+8) != id) return 0;
    return m;
}

/* Object id -> object, as 0xB006D0. */
static const u8 *od_object(u32 id)
{
    u32 bank = id >> 16, index = id & 0xFFFF;
    if (id == 0xFFFFFFFFu || bank >= 15 || bank >= *g_od_object_banks) return 0;
    const u8 *entry = g_od_objects+bank*0x50;
    const u32 *data = (const u32 *)*(const u32 *)(entry+4);
    if (index >= *(const u32 *)(entry+8) || !heap_ptr(data)) return 0;
    const u8 *object = (const u8 *)data[index];
    return heap_ptr(object) ? object : 0;
}

static int od_unit_position(const u8 *unit, u32 id, float out[3])
{
    if (!heap_ptr(unit) || *(const u32 *)(unit+0x20) != id) return 0;
    const u8 *spatial = (const u8 *)(*(const u32 *)(unit+0xE4) & ~3u);
    if (!heap_ptr(spatial)) return 0;
    memcpy(out,spatial+0x30,12);
    return los_finite(out[0]) && los_finite(out[1]) && los_finite(out[2]);
}

/* The unit belongs to the viewing player (world+64). */
static int od_owned(u32 id, const u8 *player)
{
    const u8 *link = od_module(0,0x98,id,OD_VT_LINK_TEAM);
    return link && od_object(*(const u32 *)(link+0x10)) == player;
}

/* A target's position while the local team sees it. */
static int od_target_position(u32 id, u32 team, float out[3])
{
    const u8 *unit = od_object(id);
    if (!unit || team >= 25 || !od_unit_position(unit,id,out)) return 0;
    const u8 *visibility = (const u8 *)(*(const u32 *)(unit+0x140) & ~3u);
    if (!heap_ptr(visibility)) return 0;
    u8 state = visibility[0x28+team*16];
    return state == 1 || state == 2;
}

static u32 od_style(u32 token)
{
    static const struct { unsigned short offset; u8 style; } map[] = {
        {0x10,OD_NONE}, {0x1C,OD_NONE}, {0x20,OD_NONE},                        /* None, Stop, StandBy */
        {0x18,OD_MOVE}, {0x2C,OD_MOVE}, {0x40,OD_MOVE}, {0x44,OD_MOVE},       /* Move, FollowFormation, Land, GoUp */
        {0x48,OD_MOVE}, {0x68,OD_MOVE}, {0x6C,OD_MOVE},                       /* GoDown, EnterDistrict, AirplanePatrol */
        {0x58,OD_REVERSE}, {0x4C,OD_HUNT},                                    /* Reverse, MoveAndAttack */
        {0x24,OD_ATTACK}, {0x28,OD_ATTACK}, {0x30,OD_ATTACK},                 /* Attack, Attack2, Shoot */
        {0x70,OD_ATTACK}, {0x88,OD_ATTACK},                                   /* AirplaneAttack, AirplaneShoot */
        {0x3C,OD_LOAD}, {0x74,OD_LOAD}, {0x78,OD_LOAD}, {0x7C,OD_LOAD},       /* Unload, LoadInto, LoadUnit, Generic */
        {0x5C,OD_SUPPLY}, {0x60,OD_SUPPLY}, {0x64,OD_SUPPLY},                 /* SupplyUnit, AskFor, GoGetSupply */
    };
    const u8 *tokens = (const u8 *)*g_od_tokens;
    if (!heap_ptr(tokens)) return OD_NONE;
    for (u32 i = 0; i < sizeof map/sizeof map[0]; i++)
        if (*(const u32 *)(tokens+map[i].offset) == token) return map[i].style;
    return OD_OTHER;
}

/* Palette colours (game_palette.h); dashed hunt lines, as WARNO's Hatched hunt. */
static u32 od_colour(u32 style)
{
    switch (style) {
    case OD_MOVE: return GP_TEXT_9 >> 8;        /* cyan */
    case OD_REVERSE: return GP_TEXT_15 >> 8;    /* white */
    case OD_HUNT: return GP_TEXT_3 >> 8;        /* orange */
    case OD_ATTACK: return GP_TEXT_6 >> 8;      /* red */
    case OD_LOAD: return GP_TEXT_12 >> 8;       /* green */
    case OD_SUPPLY: return GP_BLOCK_30 >> 8;    /* supply yellow, as its LoS ring */
    default: return GP_TEXT_4 >> 8;             /* gray */
    }
}

typedef struct { u32 has_dest, target; float dest[3]; } od_params;
static void od_read_params(const u8 *p, od_params *out)
{
    memset(out,0,sizeof *out);
    out->target = 0xFFFFFFFFu;
    if (!heap_ptr(p)) return;
    u32 dest = 0, target = 0;
    switch (*(const u32 *)p) {
    case OD_VT_DESTINATION: case OD_VT_MOVE: dest = 4; break;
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

/* Fast move is not told apart yet: log each distinct Move parameter set once, for in-game mapping. */
static u32 g_od_move_seen[8], g_od_move_logged;
static void od_log_move(const u8 *p)
{
    if (!heap_ptr(p) || *(const u32 *)p != OD_VT_MOVE || g_od_move_logged == 8) return;
    u32 v = p[0x10] | *(const u32 *)(p+0x14) << 8;
    for (u32 i = 0; i < g_od_move_logged; i++) if (g_od_move_seen[i] == v) return;
    g_od_move_seen[g_od_move_logged++] = v;
    log_hex("wgmod: orders: move parameters (byte +10 | int +14 << 8) ",v);
}

/* Ground height at (x,y) through a cell cache: 1 terrain, 2 none, 0 not known yet (query budget spent). */
static u32 od_height(float x, float y, float *z)
{
    if (!los_finite(x) || !los_finite(y)) return 2;
    float q = g_od_units*OD_CACHE_M, fx = x/q, fy = y/q;
    int qx = (int)(fx+(fx >= 0 ? .5f : -.5f)), qy = (int)(fy+(fy >= 0 ? .5f : -.5f));
    if (qx < -32000 || qx > 32000 || qy < -32000 || qy > 32000) return 2;
    u32 key = ((u32)(qx+32768) << 16 | (u32)(qy+32768)) + 1;
    u32 h = (key*2654435761u) >> 18, slot = OD_CACHE;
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
    *z = e->z;
    return e->state;
}

static int od_room(const od_frame *f, u32 pairs)
{
    if (f->h.strips < OD_MAX_STRIPS && f->h.next+pairs*2 <= OD_MAX_POINTS) return 1;
    od_log_once(OD_DIAG_FULL,"wgmod: orders: frame full; some order lines dropped\n");
    return 0;
}

static void od_point(los_overlay_point *p, float x, float y, float z, int known)
{ p->position[0] = x; p->position[1] = y; p->position[2] = z; p->state = known ? 1u : 0u; }

static float od_length(float x, float y)
{
    float squared = x*x+y*y, length;
    __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
    return length;
}

/* A target ring around (x,y). */
static void od_emit_ring(od_frame *f, float x, float y, u32 colour)
{
    u32 pairs = OD_RING_SEGMENTS+1;
    if (!od_room(f,pairs)) return;
    float r = g_od_units*OD_RING_M, w = g_od_units*OD_HALF_WIDTH_M;
    od_strip *s = &f->strip[f->h.strips++];
    s->start = f->h.next; s->pairs = pairs; s->colour = colour; s->dashed = 0;
    for (u32 i = 0; i < pairs; i++) {
        float dx, dy, z = 0;
        los_overlay_ring_direction((i%OD_RING_SEGMENTS)*(LOS_OVERLAY_RING/OD_RING_SEGMENTS),&dx,&dy);
        int known = od_height(x+dx*r,y+dy*r,&z) != 0;
        od_point(&f->p[f->h.next++],x+dx*(r-w),y+dy*(r-w),z,known);
        od_point(&f->p[f->h.next++],x+dx*(r+w),y+dy*(r+w),z,known);
    }
}

/* A ground-draped ribbon along path[0..n-1], with an arrowhead at its end. Samples are anchored at each segment's
 * far end, so a unit driving along a segment leaves its samples (and their cached heights) where they are. */
static void od_emit_path(od_frame *f, float (*path)[2], u32 n, float base_z, u32 colour, int dashed, int arrow)
{
    static float c[OD_MAX_SAMPLES][3];
    static u8 known[OD_MAX_SAMPLES];
    float units = g_od_units, step = units*OD_SAMPLE_M, w = units*OD_HALF_WIDTH_M;
    float tip[2] = {path[n-1][0],path[n-1][1]}, dir[2] = {0,0};
    if (arrow) {
        float dx = path[n-1][0]-path[n-2][0], dy = path[n-1][1]-path[n-2][1], l = od_length(dx,dy);
        float al = units*OD_ARROW_LENGTH_M;
        if (l > al) {
            dir[0] = dx/l; dir[1] = dy/l;
            path[n-1][0] = tip[0]-dir[0]*al; path[n-1][1] = tip[1]-dir[1]*al;
        } else arrow = 0;
    }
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
    if (m < 2 || !od_room(f,m+(arrow ? 2 : 0))) return;
    /* Heights. Ground with no terrain (water) takes the nearest terrain height before it on this ribbon, else the
     * first one after it, else (all water) base_z, the unit's height. */
    u32 first = m;
    for (u32 i = 0; i < m; i++) {
        known[i] = (u8)od_height(c[i][0],c[i][1],&c[i][2]);
        if (known[i] == 1 && first == m) first = i;
    }
    float last = first < m ? c[first][2] : base_z;
    for (u32 i = 0; i < m; i++) {
        if (known[i] == 1) last = c[i][2];
        else if (known[i] == 2) c[i][2] = last;
        known[i] = known[i] != 0;
    }
    od_strip *s = &f->strip[f->h.strips++];
    s->start = f->h.next; s->pairs = m; s->colour = colour; s->dashed = (u32)dashed;
    for (u32 i = 0; i < m; i++) {
        const float *a = c[i ? i-1 : 0], *b = c[i+1 < m ? i+1 : m-1];
        float tx = b[0]-a[0], ty = b[1]-a[1], l = od_length(tx,ty);
        float nx = l > 0 ? -ty/l*w : 0, ny = l > 0 ? tx/l*w : 0;
        od_point(&f->p[f->h.next++],c[i][0]+nx,c[i][1]+ny,c[i][2],known[i]);
        od_point(&f->p[f->h.next++],c[i][0]-nx,c[i][1]-ny,c[i][2],known[i]);
    }
    if (!arrow) return;
    float z = c[m-1][2], hw = units*OD_ARROW_HALF_M;
    u32 st = od_height(tip[0],tip[1],&z);
    int ok = known[m-1] && st != 0;
    if (st != 1) z = c[m-1][2];
    float bx = path[n-1][0], by = path[n-1][1], nx = -dir[1]*hw, ny = dir[0]*hw;
    s = &f->strip[f->h.strips++];
    s->start = f->h.next; s->pairs = 2; s->colour = colour; s->dashed = 0;
    od_point(&f->p[f->h.next++],bx+nx,by+ny,c[m-1][2],ok);
    od_point(&f->p[f->h.next++],bx-nx,by-ny,c[m-1][2],ok);
    od_point(&f->p[f->h.next++],tip[0],tip[1],z,ok);
    od_point(&f->p[f->h.next++],tip[0],tip[1],z,ok);
}

/* The remaining route of the unit's move towards goal: [start, waypoints being driven ... last]; 0 if none. */
static u32 od_route(u32 id, const float start[2], const float goal[2], float (*path)[2])
{
    const u8 *h = od_module(0,0xA8,id,OD_VT_LAND_HANDLER);
    if (!h) return 0;
    const u8 *wp = (const u8 *)*(const u32 *)(h+0x25C);
    u32 n = *(const u32 *)(h+0x260);
    int cur = *(const int *)(h+0x264);
    if (!heap_ptr(wp) || !n || n > 65536 || cur < 0 || (u32)cur >= n) return 0;
    const float *end = (const float *)(wp+(n-1)*0x34+4);
    float slack = g_od_units*OD_ROUTE_SLACK_M;
    if (!los_finite(end[0]) || !los_finite(end[1]) ||
        !(od_length(end[0]-goal[0],end[1]-goal[1]) <= slack)) return 0;
    u32 k = 0;
    path[k][0] = start[0]; path[k][1] = start[1]; k++;
    for (u32 i = (u32)cur; i < n; i++) {
        if (k == OD_MAX_PATH-1) i = n-1;     /* very long routes: keep the end */
        const float *w = (const float *)(wp+i*0x34+4);
        if (!los_finite(w[0]) || !los_finite(w[1])) continue;
        path[k][0] = w[0]; path[k][1] = w[1]; k++;
    }
    od_log_once(OD_DIAG_ROUTE,"wgmod: orders: following a unit's planned route\n");
    return k;
}

/* One order of unit id, from end (where the previous one leaves the unit), which it advances. */
static void od_leg(od_frame *f, u32 id, u32 token, const u8 *params, float end[2], float base_z, int current,
                   u32 alpha, u32 team)
{
    static float path[OD_MAX_PATH][2];
    u32 style = od_style(token);
    if (style == OD_NONE) return;
    od_params p;
    od_read_params(params,&p);
    if (style == OD_MOVE) od_log_move(params);
    float target[3], goal[2];
    int ring = style == OD_ATTACK;
    if (p.target != 0xFFFFFFFFu && od_target_position(p.target,team,target)) {
        goal[0] = target[0]; goal[1] = target[1];
        od_log_once(OD_DIAG_TARGET,"wgmod: orders: drawing an order to a visible target\n");
    } else if (p.has_dest) { goal[0] = p.dest[0]; goal[1] = p.dest[1]; }
    else return;
    u32 colour = alpha << 24 | od_colour(style), n = 0;
    if (current && !ring) n = od_route(id,end,goal,path);
    if (!n) {
        path[0][0] = end[0]; path[0][1] = end[1];
        path[1][0] = goal[0]; path[1][1] = goal[1];
        n = 2;
    }
    float last[2] = {path[n-1][0],path[n-1][1]};
    if (od_length(last[0]-end[0],last[1]-end[1]) > g_od_units*3 || n > 2) {
        od_emit_path(f,path,n,base_z,colour,style == OD_HUNT,!ring);
        od_log_once(OD_DIAG_DRAWN,"wgmod: orders: order line drawn\n");
    }
    if (ring) od_emit_ring(f,goal[0],goal[1],colour);
    /* An attack leaves the unit where it is (it closes in only as far as it must). */
    else { end[0] = last[0]; end[1] = last[1]; }
}

static void od_unit(od_frame *f, const u8 *unit, u32 id, u32 alpha, u32 team)
{
    float position[3];
    if (!od_unit_position(unit,id,position)) return;
    float end[2] = {position[0],position[1]};
    const u8 *se = od_module(0,0xC8,id,OD_VT_STATE_ENGINE);
    if (se) od_leg(f,id,*(const u32 *)(se+0x10),(const u8 *)*(const u32 *)(se+0x18),end,position[2],1,
                   alpha*OD_ALPHA_CURRENT/255,team);
    const u8 *queue = od_module(0,0x80,id,OD_VT_GROUPABLE);
    if (!queue) return;
    const u32 *group = (const u32 *)*(const u32 *)(queue+0x1C);
    u32 count = *(const u32 *)(queue+0x20);
    if (count < 2 || count > 256 || !heap_ptr(group)) return;
    for (u32 i = 1; i < count && i <= OD_MAX_QUEUED; i++) {
        const u8 *g = od_module(1,0x88,group[i],OD_VT_GROUP);
        if (!g) { od_log_once(OD_DIAG_QUEUE_MISSING,"wgmod: orders: a queued order's group was not found\n"); continue; }
        od_log_once(OD_DIAG_QUEUE,"wgmod: orders: drawing queued (Shift) orders\n");
        od_leg(f,id,*(const u32 *)(g+0x88),(const u8 *)*(const u32 *)(g+0x90),end,position[2],0,
               alpha*OD_ALPHA_QUEUED/255,team);
    }
}

static void od_track_unit(const u8 *unit, u32 tick, const u8 *player)
{
    if (!heap_ptr(unit)) return;
    u32 id = *(const u32 *)(unit+0x20);
    for (u32 i = 0; i < g_od_tracked; i++)
        if (g_od_track[i].id == id) { g_od_track[i].seen = tick; g_od_track[i].unit = unit; return; }
    if (g_od_tracked == OD_MAX_UNITS || !od_owned(id,player)) return;
    od_log_once(OD_DIAG_OWN,"wgmod: orders: own unit selected\n");
    od_track *t = &g_od_track[g_od_tracked++];
    t->id = id; t->seen = tick; t->unit = unit;
}

#include "artillery.h"

static void od_publish(u32 tick)
{
    od_frame *f = &g_od_work;
    f->h.tick = tick;
    f->h.sequence = ++g_od_sequence;
    if (!__sync_bool_compare_and_swap(&g_od_exchange,0,1)) return;   /* the renderer is copying: next refresh */
    los_overlay_copy(&g_od_published.h,&f->h,sizeof f->h);
    los_overlay_copy(g_od_published.strip,f->strip,f->h.strips*sizeof f->strip[0]);
    los_overlay_copy(g_od_published.p,f->p,f->h.next*sizeof f->p[0]);
    los_overlay_copy(g_od_published.text,f->text,f->h.texts*sizeof f->text[0]);
    __sync_lock_release(&g_od_exchange);
}

/* IA thread, inside the LoS cursor hooks: rebuild the order lines of the tracked units. */
static void od_update(void *cursor)
{
    if (!g_orders && !g_artillery) return;
    u32 tick = GetTickCount();
    if (tick-g_od_last < OD_PERIOD_MS) return;
    g_od_last = tick;
    od_log_once(OD_DIAG_PRODUCER,"wgmod: orders: producer reached\n");
    od_frame *f = &g_od_work;
    f->h.strips = f->h.next = f->h.texts = 0;
    const u8 *world = (const u8 *)*g_los_terrain_manager;
    float units = los_units_per_metre();
    const u8 *player = heap_ptr(world) ? (const u8 *)*(const u32 *)(world+0x64) : 0;
    if (!heap_ptr(player) || !(units > 0)) { g_od_tracked = 0; od_publish(tick); return; }
    if (world != g_od_world || units != g_od_units) {
        /* A new match (or distance scale): heights and tracked ids belong to the old one. */
        memset(g_od_heights,0,sizeof g_od_heights);
        g_od_world = world; g_od_units = units; g_od_tracked = 0;
    }
    u32 team = *(const u32 *)(player+0x5C);
    for (u32 i = 0; i < g_od_tracked; i++) g_od_track[i].unit = 0;
    const u8 *selected = (const u8 *)*(const u32 *)((const u8 *)cursor+0x3C);
    if (heap_ptr(selected)) {
        const u32 *list = (const u32 *)*(const u32 *)(selected+0x2C);
        u32 count = *(const u32 *)(selected+0x30);
        if (count <= 4096 && heap_ptr(list))
            for (u32 i = 0; i < count; i++) od_track_unit((const u8 *)list[i],tick,player);
    }
    g_od_queries = 0;
    if (!g_orders) g_od_tracked = 0;
    for (u32 i = 0; i < g_od_tracked;) {
        od_track *t = &g_od_track[i];
        u32 age = tick-t->seen;
        const u8 *unit = t->unit ? t->unit : od_object(t->id);
        if (age >= OD_HOLD_MS+OD_FADE_MS || !unit) { *t = g_od_track[--g_od_tracked]; continue; }
        u32 alpha = age <= OD_HOLD_MS ? 255 : 255-(age-OD_HOLD_MS)*255/OD_FADE_MS;
        od_unit(f,unit,t->id,alpha,team);
        i++;
    }
    ar_update(f,world,player,team,tick);
    od_publish(tick);
}

static int od_draw_strip(void *batch, const od_frame *f, const od_strip *s, u32 *quads)
{
    for (u32 i = 0; i+1 < s->pairs; i++) {
        if (s->dashed && (i & 1)) continue;
        const los_overlay_point *p = &f->p[s->start+i*2];
        if (p[0].state != 1 || p[1].state != 1 || p[2].state != 1 || p[3].state != 1) continue;
        if (!los_overlay_add_quad(batch,&p[0],&p[1],&p[2],&p[3],s->colour,quads)) return 0;
    }
    return 1;
}

/* Render thread, in the LoS render task: draw the newest published lines, queued legs under current ones. */
static void od_render(void *batch)
{
    if ((!g_orders && !g_artillery) || !__sync_bool_compare_and_swap(&g_los_overlay_render_busy,0,1)) return;
    od_frame *f = &g_od_render;
    /* A busy exchange keeps this thread's previous copy, as los_render_overlay. */
    if (__sync_bool_compare_and_swap(&g_od_exchange,0,1)) {
        if (f->h.sequence != g_od_published.h.sequence) {
            los_overlay_copy(&f->h,&g_od_published.h,sizeof f->h);
            los_overlay_copy(f->strip,g_od_published.strip,f->h.strips*sizeof f->strip[0]);
            los_overlay_copy(f->p,g_od_published.p,f->h.next*sizeof f->p[0]);
            los_overlay_copy(f->text,g_od_published.text,f->h.texts*sizeof f->text[0]);
        }
        __sync_lock_release(&g_od_exchange);
    }
    if ((f->h.strips || f->h.texts) && GetTickCount()-f->h.tick <= OD_EXPIRY_MS) {
        od_log_once(OD_DIAG_RENDER,"wgmod: orders: render received order lines\n");
        u32 quads = 0;
        for (u32 i = f->h.strips; i-- > 0;)
            if (!od_draw_strip(batch,f,&f->strip[i],&quads)) { quads = 0; break; }
        for (u32 i = 0; i < f->h.texts; i++)
            if (!ar_draw_text(batch,&f->text[i],&quads)) { quads = 0; break; }
        if (quads) los_overlay_flush(batch,quads);
    }
    __sync_lock_release(&g_los_overlay_render_busy);
}

/* Called from install_los once its hooks and render task are in: the orders reuse both. */
static void install_orders(void)
{
    if (!g_orders && !g_artillery) { log_s("wgmod: orders and artillery markers off in wgmod.ini\n"); return; }
    if (!g_los_overlay) { g_orders = g_artillery = 0; log_s("wgmod: orders off (they need the LoS hooks: [los] enabled=1)\n"); return; }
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
    for (u32 i = 0; i < sizeof guards/sizeof guards[0]; i++)
        if (!image_matches(&guards[i])) {
            log_s("wgmod: orders disabled (order/route layout fingerprint mismatch)\n");
            g_orders = g_artillery = 0; return;
        }
    if (g_artillery && !ar_guards_ok()) {
        log_s("wgmod: artillery markers disabled (ammunition/projectile layout fingerprint mismatch)\n");
        g_artillery = 0;
    }
    if (g_artillery) log_s("wgmod: artillery: own and allied stacks' salvo markers on\n");
    if (!g_orders) return;
    log_s("wgmod: orders: own units' current and queued orders shown while selected\n");
}
