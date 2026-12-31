/* The way of orders queued with Shift ([orders] queued_routes). The game plans a unit's route when an order starts, so a
 * queued one has none to read and its line used to be straight. The path finder is asked for it ahead of time instead, as for
 * bought units (incoming.h, in_ask): the same question the game will put, answered in our own memory, 0.1 to 0.2 ms each.
 *
 * Every leg is asked for once and kept: it starts where the leg before it ends, which stays put while the unit drives. Until
 * its turn comes, and where there is no answer (helicopters, planes), a leg stays straight. */
#define QR_SETS     256
#define QR_WAYS     4
#define QR_POINTS   126
#define QR_BUDGET_US 500      /* per refresh; a question is never cut short, so one more may run over */
#define QR_FROM_M   20.0f     /* a leg whose start moved less than this keeps its route (a unit that shifts in its place) */

typedef struct { u32 id, leg, fast, used, n; float from[2], to[2], p[QR_POINTS][2]; } qr_route;
static qr_route g_qr[QR_SETS*QR_WAYS];
static u32 g_qr_refresh = 1, g_qr_us;

static void qr_begin(void) { g_qr_refresh++; g_qr_us = 0; }
static void qr_forget(void) { for (u32 i = 0; i < QR_SETS*QR_WAYS; i++) g_qr[i].used = 0; }

/* The way of unit id's leg number `leg` in path, from and to included; 0 when it has none (yet). */
static u32 od_planned(u32 id, u32 leg, const float from[2], const float to[2], int fast, float (*path)[2])
{
    if (!g_orders_queued_routes || !g_in_ok) return 0;
    qr_route *set = &g_qr[((id*2654435761u ^ leg*40503u) >> 8)%QR_SETS*QR_WAYS], *r = 0, *spare = 0;
    float near = g_od_units*QR_FROM_M;
    for (u32 i = 0; i < QR_WAYS && !r; i++) {
        qr_route *w = &set[i];
        if (w->used && w->id == id && w->leg == leg) r = w;
        /* never one that is on screen: with more legs than room, the rest stay straight rather than take turns */
        else if ((!w->used || g_qr_refresh-w->used > 1) && (!spare || w->used < spare->used)) spare = w;
    }
    if (r && (r->fast != (u32)fast || !los_close(r->to[0],to[0],1) || !los_close(r->to[1],to[1],1) ||
              !los_close(r->from[0],from[0],near) || !los_close(r->from[1],from[1],near))) { spare = r; r = 0; }
    if (!r) {
        if (!spare || g_qr_us >= QR_BUDGET_US) return 0;
        r = spare;
        r->id = id; r->leg = leg; r->fast = (u32)fast;
        r->from[0] = from[0]; r->from[1] = from[1]; r->to[0] = to[0]; r->to[1] = to[1];
        r->n = in_ask(id,from,to,fast,r->p,QR_POINTS,&g_qr_us);
    }
    r->used = g_qr_refresh;
    if (r->n < 2) return 0;
    memcpy(path,r->p,r->n*sizeof path[0]);
    path[0][0] = from[0]; path[0][1] = from[1];
    path[r->n-1][0] = to[0]; path[r->n-1][1] = to[1];
    od_log_once(OD_DIAG_AHEAD,"dui: orders: a queued order's route planned ahead\n");
    return r->n;
}
