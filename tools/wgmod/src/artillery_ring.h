/* ------------------------------------------------------------------------------------------------ */
/* Artillery salvo marker: the ring's layout, from per-gun state only (no game memory)              */
/*
 * The user's design, canvas "Artillery order marker", board "Marker (hairline arc)" (project/Marker.dc.html):
 *  - one ring per stack order, split into one arc per gun (up to four), 5 degrees between arcs;
 *  - a gun still aiming: its arc is cut into one unit per second of aim, filled in the owner's colour as it goes;
 *  - a gun firing: one unit per round. Owner colour = not fired, white = in the air (a white unit drains once a
 *    second over that round's own flight time), track only = landed, dark gray = will never be fired (the order
 *    was cancelled or the gun was lost; those rounds leave the total);
 *  - more than 20 rounds in the whole group: plain progress bands, the same colours, no per-round timers;
 *  - remaining/total covers the group; "AIM Ns" shows the longest aim left while any gun aims, then "DISP Nm" the
 *    ring's radius (the widest gun's effective dispersion) in displayed metres;
 *  - no "done" look: the marker goes when the last round lands.
 * Angles are degrees clockwise from the ring's top, as the design's SVG.
 */
#ifndef WGMOD_ARTILLERY_RING_H
#define WGMOD_ARTILLERY_RING_H

#define AR_MAX_PIECES   4
#define AR_MAX_ROUNDS   64          /* per gun; stock salvos are 1..40 */
#define AR_UNIT_LIMIT   20          /* group rounds up to which every round is its own unit */
#define AR_GAP_DEG      5.0f
#define AR_MAX_ARCS     (AR_MAX_PIECES*(AR_MAX_ROUNDS+2))
#define AR_MAX_NOTCHES  (AR_MAX_PIECES*(AR_MAX_ROUNDS+2))

enum { AR_ARC_COLOUR, AR_ARC_WHITE, AR_ARC_DARK };

/* One round a gun fired: whole seconds of its flight time, whole seconds left (0 = landed). */
typedef struct { unsigned char travel, left; } ar_round_view;

typedef struct {
    u32 total;          /* rounds the gun's salvo had when the order started (its ammo allowing) */
    u32 fired;          /* rounds seen leaving it, in firing order, at most total */
    u32 cut;            /* 1: it will fire no more (order cancelled, gun lost) */
    u32 aim_units;      /* whole seconds of its aim, at least 1 */
    u32 aim_done;       /* whole seconds of it gone */
    ar_round_view round[AR_MAX_ROUNDS];
} ar_piece;

typedef struct { float a0, a1; u32 kind; } ar_arc;
typedef struct { float angle; u32 major; } ar_notch;

typedef struct {
    u32 pieces;
    float track[AR_MAX_PIECES][2];      /* each gun's arc, the gray track under everything */
    u32 arcs, notches;
    ar_arc arc[AR_MAX_ARCS];
    ar_notch notch[AR_MAX_NOTCHES];
    u32 remaining, total;               /* group: rounds not landed of the rounds that will be fired */
    u32 aiming, aim_left;               /* any gun aiming; the longest whole seconds of aim left */
    u32 in_air;
    u32 done;                           /* nothing left to land: remove the marker */
} ar_layout;

static void ar_add_arc(ar_layout *l, float a0, float a1, u32 kind)
{
    if (a1-a0 < .01f || l->arcs >= AR_MAX_ARCS) return;
    ar_arc *a = &l->arc[l->arcs++];
    a->a0 = a0; a->a1 = a1; a->kind = kind;
}
static void ar_add_notch(ar_layout *l, float angle, u32 major)
{
    if (l->notches >= AR_MAX_NOTCHES) return;
    l->notch[l->notches].angle = angle; l->notch[l->notches].major = major; l->notches++;
}

static void ar_layout_ring(const ar_piece *piece, u32 k, ar_layout *l)
{
    l->pieces = k = k > AR_MAX_PIECES ? AR_MAX_PIECES : k;
    l->arcs = l->notches = l->remaining = l->total = l->aiming = l->aim_left = l->in_air = 0;
    l->done = 1;
    u32 group = 0;
    for (u32 i = 0; i < k; i++) group += piece[i].total;
    int unit_mode = group <= AR_UNIT_LIMIT;
    float gap = k > 1 ? AR_GAP_DEG : 0;
    u32 edge = k > 1;                    /* an arc with free ends gets a notch at both ends */
    for (u32 i = 0; i < k; i++) {
        const ar_piece *p = &piece[i];
        float a = (float)i*(360.0f/(float)k)+gap/2, b = (float)(i+1)*(360.0f/(float)k)-gap/2, span = b-a;
        l->track[i][0] = a; l->track[i][1] = b;
        u32 n = p->total > AR_MAX_ROUNDS ? AR_MAX_ROUNDS : p->total;
        u32 fired = p->fired > n ? n : p->fired;
        if (!n || (p->cut && !fired)) { ar_add_arc(l,a,b,AR_ARC_DARK); continue; }   /* nothing fired, nothing will be */
        if (!fired) {
            /* Aiming: one unit per second, filled as the seconds go. */
            u32 u = p->aim_units ? p->aim_units : 1, done = p->aim_done > u ? u : p->aim_done;
            float slice = span/(float)u;
            l->aiming = 1; l->done = 0;
            l->remaining += n; l->total += n;
            if (u-done > l->aim_left) l->aim_left = u-done;
            ar_add_arc(l,a,a+(float)done*slice,AR_ARC_COLOUR);
            for (u32 j = 0; j < u+edge; j++) {
                if (slice < 6 && j%5) continue;
                ar_add_notch(l,a+(float)j*slice,u <= 10 || j%5 == 0);
            }
            continue;
        }
        u32 planned = p->cut ? fired : n, landed = 0;
        for (u32 r = 0; r < fired; r++) if (!p->round[r].left) landed++;
        l->total += planned; l->remaining += planned-landed; l->in_air += fired-landed;
        if (landed < planned) l->done = 0;
        float slice = span/(float)n;
        if (fired < n) ar_add_arc(l,a+(float)fired*slice,b,p->cut ? AR_ARC_DARK : AR_ARC_COLOUR);
        if (unit_mode) {
            for (u32 r = 0; r < fired; r++) {
                u32 travel = p->round[r].travel ? p->round[r].travel : 1, left = p->round[r].left;
                if (!left) continue;
                if (left > travel) left = travel;
                ar_add_arc(l,a+((float)(r+1)-(float)left/(float)travel)*slice,a+(float)(r+1)*slice,AR_ARC_WHITE);
            }
            for (u32 j = 0; j < n+edge; j++) ar_add_notch(l,a+(float)j*slice,n <= 10 || j%5 == 0);
        } else {
            if (fired > landed) ar_add_arc(l,a+(float)landed*slice,a+(float)fired*slice,AR_ARC_WHITE);
            u32 step = n <= 10 ? 1 : 5;
            for (u32 j = 0; j < n+edge; j++) {
                if (j%step) continue;
                ar_add_notch(l,a+(float)j*slice,n <= 10 || j%10 == 0);
            }
        }
    }
}

#endif
