/* Bought units on their way to the map ([orders] incoming): from the moment a purchase is placed until its units appear,
 * a dashed arrow from the place they will enter at to where they were sent, in the player's side's colour (blue or red,
 * as the rail's score). Part of the order display (orders.h): same thread, same published frame, own units only.
 *
 * RE (tools/re/order-display-notes.md, "Bought units"): the ghost standing at the destination is a unit with a
 * TGhostManager module (key +7C, vtable 19B3F18), whose +3C is its TProductionRenfort (19AD28C) until that is delivered
 * (0xC6F8F0 sets and clears it). The production: +38 its order, whose +8 is the buying player's team object; +3C the
 * stack that will come; +48 where it was sent; +A4 where it enters. The game picks the entry at once, when the unit is
 * bought (0xBD6480 -> 0xBD7EB0), so it is only read here. The pathfinder runs when the unit sets off, so until then
 * there is no route and the arrow is straight.
 *
 * A client makes ghosts for its own side only (0xB7FF70), so nothing of the enemy's purchases is here to be read. */
#define IN_KEY_GHOST     0x7C
#define IN_VT_GHOST      0x019B3F18u
#define IN_VT_PRODUCTION 0x019AD28Cu
#define IN_MAX           64
#define IN_SCAN_MS       250
#define IN_BLUE          0x2F6BFFu
#define IN_RED           0xE02020u

static struct { u32 ghost, production, stack; } g_in[IN_MAX];
static u32 g_in_n, g_in_last;
static int g_in_ok;   /* the purchase code is the one the layouts come from (install_orders) */
static volatile int g_in_side = -1;   /* the local player's side as the rail shows it: 0 blue, 1 red, -1 unknown */

/* A ghost's production if it is player's, else 0. */
static const u8 *in_production(const u8 *ghost, const u8 *player)
{
    if (!mapped_ptr(ghost,0x54) || *(const u32 *)ghost != IN_VT_GHOST) return 0;
    const u8 *p = (const u8 *)*(const u32 *)(ghost+0x3C);
    if (!mapped_ptr(p,0xB4) || *(const u32 *)p != IN_VT_PRODUCTION) return 0;
    const u8 *order = (const u8 *)*(const u32 *)(p+0x38);
    return mapped_ptr(order,0x10) && (const u8 *)*(const u32 *)(order+8) == player ? p : 0;
}

/* The ghosts to follow, one per purchase (each of its units has one). */
static void in_scan(const u8 *player, u32 tick)
{
    module_span spans[2];
    if (g_in_last && tick-g_in_last < IN_SCAN_MS) return;
    g_in_last = tick | 1; g_in_n = 0;
    if (!module_spans(module_collection(0,IN_KEY_GHOST),spans)) return;
    for (u32 s = 0; s < 2; s++) {
        if (spans[s].n > 65536 || !mapped_ptr((const void *)spans[s].p,spans[s].n*4)) continue;
        const u32 *list = (const u32 *)spans[s].p;
        for (u32 i = 0; i < spans[s].n && g_in_n < IN_MAX; i++) {
            const u8 *ghost = (const u8 *)list[i], *p = ghost ? in_production(ghost,player) : 0;
            u32 k = 0;
            if (!p) continue;
            while (k < g_in_n && g_in[k].production != (u32)p) k++;
            if (k < g_in_n) continue;
            g_in[g_in_n].ghost = *(const u32 *)(ghost+8);
            g_in[g_in_n].stack = *(const u32 *)(p+0x3C);
            g_in[g_in_n++].production = (u32)p;
        }
    }
}

/* Whether unit id belongs to a stack that has not come yet: its own orders are not drawn, they start off the map. */
static int in_waiting(u32 id)
{
    if (!g_in_n) return 0;
    const u8 *company = sim_module(0,OD_KEY_COMPANY_UNIT,id,OD_VT_COMPANY_UNIT);
    u32 stack = mapped_ptr(company,0x14) ? *(const u32 *)(company+0x10) : 0xFFFFFFFFu;
    for (u32 i = 0; i < g_in_n; i++) if (g_in[i].stack != 0xFFFFFFFFu && (g_in[i].stack == id || g_in[i].stack == stack)) return 1;
    return 0;
}

static void in_draw(od_frame *f, const u8 *player)
{
    static u32 logged, last;
    static const od_look look = {0,1,1,0,1,110,0,0,2};
    for (u32 i = 0; i < g_in_n; i++) {
        const u8 *p = in_production(sim_module(0,IN_KEY_GHOST,g_in[i].ghost,IN_VT_GHOST),player);
        if (!p) continue;
        float from[3], to[3], path[2][2];
        memcpy(from,p+0xA4,12); memcpy(to,p+0x48,12);
        if (!los_finite(from[0]) || !los_finite(from[1]) || !los_finite(to[0]) || !los_finite(to[1])) continue;
        if (!(od_length(to[0]-from[0],to[1]-from[1]) > g_od_units*OD_ARROW_LENGTH_M)) continue;
        path[0][0] = from[0]; path[0][1] = from[1]; path[1][0] = to[0]; path[1][1] = to[1];
        od_emit_path(f,path,2,los_finite(to[2]) ? to[2] : 0,OD_ALPHA_CURRENT << 24 | (g_in_side == 1 ? IN_RED : IN_BLUE),&look,1,0);
        if (logged < 12 && g_in[i].stack > last) {   /* each purchase once: stacks are numbered upwards */
            logged++; last = g_in[i].stack;
            sbuf b = SBUF(200);
            sb_s(&b,"dui: orders: bought units' way in, stack "); sb_x(&b,g_in[i].stack);
            sb_s(&b,", from "); sb_f(&b,from[0]/g_od_units,0); sb_s(&b,","); sb_f(&b,from[1]/g_od_units,0);
            sb_s(&b," to "); sb_f(&b,to[0]/g_od_units,0); sb_s(&b,","); sb_f(&b,to[1]/g_od_units,0); sb_s(&b," m");
            sb_log(&b);
        }
    }
}

static void in_forget(void) { g_in_n = g_in_last = 0; }

static const wg_fingerprint g_in_guards[] = {
    /* A production's order, team, destination and entry: worked out and stored when it is made. */
    {0xBD7EDD,0x52,0x099F9CC4u},
    /* Creation: the class, the entry unset, the stacks, then the call that fills it in. */
    {0xBD657F,0x58,0xC02D41FCu},
    /* The ghost's production set and cleared; its key in the module table; the delivery that clears it. */
    {0xC6F8F0,0x2C,0xE9ABB012u}, {0xBD6F29,0x2F,0xE01C8705u}, {0xBDF18E,0x7,0xFB164036u},
    /* Moving a ghost moves the destination. */
    {0xBD5333,0x56,0x32C408F1u},
    /* Ghosts are made for the local player's side only. */
    {0xBD6EAD,0x20,0x8A068F19u}, {0xB7FF70,0x63,0x3124AA1Du},
    /* Both vtables. */
    {0x19AD28C,0x50,0x682F071Bu}, {0x19B3F18,0x54,0x26A8FC35u},
};
