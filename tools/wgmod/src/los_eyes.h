/* The sight fan for a squad in a building, which sees from every firing position of its block at once (los_garrison.h).
 *
 * A fan has one eye, and one per position kept side by side would take some 2 MB each. So the grid is gone over position by
 * position with the same fan: what one sees stays seen, and only what is still hidden is asked of the next. The first
 * position gives a picture, the others add to it. The boundary is then searched with the eye that sees its visible end.
 *
 * Positions far apart come first (a block's corners before its middle), and at most LOS_EYES_MOST are used here; the engine
 * goes over the finished picture with all of them, as over any unit at rest. */
#define LOS_EYES_MOST  32
#define LOS_EYES_NONE  255

static struct { u32 count, now, index, phase; float eye[LOS_EYES_MOST][3], reach; los_garrison of; } g_eyes;
static u8 g_eyes_by[LOS_OVERLAY_MAX_POINTS];      /* which eye saw a point first */

/* Whether this observer's sweeps go position by position. */
static int los_eyes_used(const los_ground_context *g) { return g->garrison.count && los_fan_available(g); }

/* The fan left from the last sweep of the same garrison serves to watch for smoke. */
static int los_eyes_same(const los_ground_context *g) { return g_eyes.count && los_garrison_equal(&g_eyes.of,&g->garrison); }

/* The sweep's context as one eye has it. Taken anew in every callback: it holds live pointers. */
static los_ground_context g_eyes_one;
static void los_eyes_context(const los_ground_context *g)
{ g_eyes_one = *g; memcpy(g_eyes_one.eye,g_eyes.eye[g_eyes.now],sizeof g_eyes_one.eye); g_eyes_one.garrison.count = 0; }

static void los_eyes_look(const los_overlay_header *h, u32 eye)
{
    g_eyes.now = eye; g_eyes.index = 0;
    memcpy(g_eyes_one.eye,g_eyes.eye[eye],sizeof g_eyes_one.eye);
    los_fan_begin(&g_eyes_one,h->radius+g_eyes.reach,h->step,LOS_FAN_SIDE_MOVING);
}

/* The positions to use, those far apart first; *reach: how far the furthest of all lies from the centre. Game's thread only. */
static u32 los_eyes_pick(const los_garrison *of, const float *origin, float (*eye)[3], float *reach)
{
    static float apart[LOS_GARRISON_MAX_POINTS];
    u32 n = of->count, next = 0, count = 0;
    *reach = 0;
    for (u32 i = 0; i < n; i++) {
        float dx = of->eye[i][0]-origin[0], dy = of->eye[i][1]-origin[1], d = wg_sqrt(dx*dx+dy*dy);
        if (d > *reach) *reach = d;
        apart[i] = 1e30f;
    }
    while (count < LOS_EYES_MOST && count < n) {
        const float *e = of->eye[next];
        memcpy(eye[count++],e,sizeof eye[0]);
        float most = -1;
        for (u32 i = 0; i < n; i++) {
            float d = 0;
            for (u32 k = 0; k < 3; k++) d += (of->eye[i][k]-e[k])*(of->eye[i][k]-e[k]);
            if (i == next) d = -1;
            if (d < apart[i]) apart[i] = d;
        }
        for (u32 i = 0; i < n; i++) if (apart[i] > most) { most = apart[i]; next = i; }
        if (most < 0) break;
    }
    return count;
}

static void los_eyes_begin(const los_ground_context *g, const los_overlay_header *h)
{
    u32 n = g->garrison.count;
    g_eyes.phase = 0; g_eyes.of = g->garrison;
    g_eyes.count = los_eyes_pick(&g->garrison,h->origin,g_eyes.eye,&g_eyes.reach);
    memset(g_eyes_by,LOS_EYES_NONE,sizeof g_eyes_by);
    static int said;
    if (!said) {
        said = 1;
        sbuf b = SBUF(100);
        sb_s(&b,"dui: LOS fan: a garrison's firing positions "); sb_u(&b,n); sb_s(&b,", used "); sb_u(&b,g_eyes.count);
        sb_log(&b);
    }
    g_eyes.now = 0;
    los_eyes_context(g);
    los_eyes_look(h,0);
}

/* A few points' worth of work. 1 when the sweep is done. seen_once: the first eye has been over the whole grid. */
static int los_eyes_step(los_overlay_frame *frame, const los_ground_context *g, int *seen_once)
{
    los_overlay_header *h = &frame->header;
    u32 stride = h->cells+1, count = stride*stride;
    if (g_eyes.phase == 0) {
        for (u32 skipped = 0; g_eyes.index < count && skipped < 256; ) {
            u32 i = g_eyes.index++;
            los_overlay_point *p = &frame->points[i];
            if (p->state == 0) {       /* only for the first eye: where the point is */
                float x, y;
                los_overlay_lattice(frame,i%stride,i/stride,&x,&y);
                float guard = h->radius+h->step*1.414214f;
                p->state = 4;
                if (x*x+y*y > guard*guard) { skipped++; continue; }
                p->position[0] = h->origin[0]+x; p->position[1] = h->origin[1]+y;
                p->state = los_overlay_lattice_height(h,i%stride,i/stride,p->position) ? 2 : 3;
            }
            if (p->state != 2) { skipped++; continue; }
            los_overlay_classify_disk(h,p,&g_eyes_one,1);
            if (p->state == 1) g_eyes_by[i] = (u8)g_eyes.now;
            else p->state = 2;
            return 0;
        }
        if (g_eyes.index < count) return 0;
        *seen_once = 1;
        if (g_eyes.now+1 < g_eyes.count) { los_eyes_look(h,g_eyes.now+1); return 0; }
        g_eyes.phase = 1; g_eyes.index = 0;
        return 0;
    }
    if (g_eyes.phase == 1) {           /* the boundaries, and now and then a point is asked of the engine with all its eyes */
        for (u32 n = 0; g_eyes.index < count && n < 64; n++) {
            u32 i = g_eyes.index++;
            const los_overlay_point *p = &frame->points[i];
            if (p->state != 1 && p->state != 2) continue;
            los_contour_track(frame,i);
            los_fan_compare(g,p->position,g_los_ground_offset,p->state);
            if (!g_fan.on) return 1;    /* resting from just now */
        }
        if (g_eyes.index < count) return 0;
        g_eyes.phase = 2;
        los_eyes_look(h,0);
        return 0;
    }
    for (u32 n = 0; g_eyes.index < h->edge_count && n < 256; n++) {
        u32 i = g_eyes.index++;
        const los_contour_edge *e = &frame->edges[i];
        u32 end = frame->points[e->a].state == 1 ? e->a : e->b;
        if (g_eyes_by[end] != g_eyes.now) continue;
        h->edge_next = i;
        while (h->edge_next == i) los_contour_sample(frame,&g_eyes_one);
        return 0;
    }
    if (g_eyes.index < h->edge_count) return 0;
    if (g_eyes.now+1 < g_eyes.count) { los_eyes_look(h,g_eyes.now+1); return 0; }
    h->edge_next = h->edge_count;
    return 1;
}
