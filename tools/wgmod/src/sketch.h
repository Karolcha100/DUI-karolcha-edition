/* Drawing on the battlefield with the mouse: DRAW on the rail opens a toolbox with a pen, a highlighter, five colours, UNDO,
 * REDO and CLEAR (Ctrl+Z, Ctrl+Shift+Z). Only this player sees it: nothing goes to the game or over the network, and it is gone when the match ends.
 *
 * The UI thread (rail.h) takes the left button from the battlefield and says when it is down (sketch_state.h). The producer on
 * the IA thread takes the game's ground point under the mouse (cursor +0C, as the ruler) every time it runs, and lays a smooth
 * curve over the ground. The renderer works out the width anew in every frame: the pen's is the same on the screen from any
 * distance, the highlighter's stays on the ground as it looked when it was drawn.
 *
 * Points and strokes are only ever added at the end or taken from there, by the one thread. A renderer that reads meanwhile can at
 * worst show a stroke's newest end wrongly for a frame. Requires orders.h up to od_sight. */
#define SK_POINTS    32768
#define SK_STROKES   1024
#define SK_PEN_PX    2.0f          /* half the pen's width */
#define SK_MARKER_PX 9.0f          /* and the highlighter's */
#define SK_LEAST_PX  1.5f
#define SK_GAP_PX    3.0f          /* the mouse has to move this far for a new point */
#define SK_PIECES    256           /* of one movement of the mouse at most; OD_QUERIES allows more */
#define SK_JOIN      24

typedef struct { u32 start, count; float half; u8 tool, ink, alpha; } sk_stroke;      /* half: the highlighter's on the ground, the pen's in pixels */
static float g_sk_point[SK_POINTS][3];
static sk_stroke g_sk_stroke[SK_STROKES];
/* IA thread. Strokes from g_sk_strokes to top were taken back and can return; cleared: as many as CLEAR took, until the next one. solid: points of the stroke being drawn that stay; those after it lead to the mouse and are laid anew. */
static struct { u32 press, undo, redo, clear, wipe, top, cleared, next, drawing, solid; float at[3], last[3], tip[3], pixel; } g_sk;

static void sk_forget(void)
{
    if (g_sk.top) { sbuf b = SBUF(100); sb_s(&b,"dui: drawing: strokes forgotten with the match: "); sb_u(&b,g_sk.top); sb_log(&b); }
    g_sk_strokes = 0; g_sk.next = g_sk.drawing = g_sk.top = g_sk.cleared = 0; g_sk_full = g_sk_can_undo = g_sk_can_redo = 0;
}

static void sk_undo(void)
{
    /* with nothing left to take back it does nothing: what was undone can still return */
    if (!g_sk_strokes) { if (g_sk.cleared) { g_sk_strokes = g_sk.top = g_sk.cleared; g_sk.cleared = 0; } }
    else { g_sk_strokes--; g_sk.drawing = 0; }
}
static void sk_redo(void) { if (g_sk_strokes < g_sk.top) { g_sk_strokes++; g_sk.cleared = 0; } }

static float sk_between(float v, float lo, float hi) { return !(v > lo) ? lo : v > hi ? hi : v; }

/* The curve from g_sk.at to `to`, bent toward `by`, added as points n and on; the new count. */
static u32 sk_curve(const sk_stroke *s, u32 n, const float *by, const float *to)
{
    const float *from = g_sk.at;
    float l = od_length(by[0]-from[0],by[1]-from[1])+od_length(to[0]-by[0],to[1]-by[1]);
    float step = sk_between(g_sk.pixel*4,g_od_units*2,g_od_units*12);
    u32 k = l/step < SK_PIECES-1 ? (u32)(l/step)+1 : SK_PIECES;
    for (u32 i = 1; i <= k && s->start+n < SK_POINTS; i++) {
        float t = (float)i/(float)k, a = (1-t)*(1-t), b = 2*t*(1-t), c = t*t, *p = g_sk_point[s->start+n];
        int known;
        for (u32 j = 0; j < 3; j++) p[j] = from[j]*a+by[j]*b+to[j]*c;
        p[2] = ar_ground(p[0],p[1],p[2],&known);
        n++;
    }
    return n;
}

/* Leaves out points the line passes within `off` of anyway; how many remain. */
static u32 sk_thin(float (*p)[3], u32 n, float off)
{
    u32 kept = 1;
    for (u32 i = 0, j; i+1 < n; i = j) {
        float a[3] = {p[i][0],p[i][1],p[i][2]};
        for (j = i+1; j+1 < n && j-i < SK_JOIN; j++) {      /* may it go on to j+1? */
            float d[3] = {p[j+1][0]-a[0],p[j+1][1]-a[1],p[j+1][2]-a[2]}, l = d[0]*d[0]+d[1]*d[1];
            int fits = l > 0;
            for (u32 k = i+1; fits && k <= j; k++) {
                float t = ((p[k][0]-a[0])*d[0]+(p[k][1]-a[1])*d[1])/l, most = off*off;
                float x = p[k][0]-a[0]-d[0]*t, y = p[k][1]-a[1]-d[1]*t, z = p[k][2]-a[2]-d[2]*t;
                fits = t >= 0 && t <= 1 && x*x+y*y+z*z <= most;
            }
            if (!fits) break;
        }
        for (u32 k = 0; k < 3; k++) p[kept][k] = p[j][k];
        kept++;
    }
    return n ? kept : 0;
}

static void sk_finish(void)
{
    sk_stroke *s = &g_sk_stroke[g_sk_strokes-1];
    g_sk.drawing = 0;
    if (s->count == 1 && s->start+2 <= SK_POINTS) {         /* a click: a dot */
        float *p = g_sk_point[s->start], r = g_sk.pixel*SK_PEN_PX;
        p[3] = p[0]+r; p[4] = p[1]; p[5] = p[2]; p[0] -= r;
        s->count = 2;
    } else s->count = sk_thin(&g_sk_point[s->start],s->count,sk_between(g_sk.pixel*.4f,g_od_units*.1f,g_od_units*1.5f));
    g_sk.next = s->start+s->count;
}

/* IA thread, whenever the LoS hooks run, which is more often than the other producers draw anew. */
static void sk_update(const u8 *cursor)
{
    u32 press = g_sk_press, undo = g_sk_undo, redo = g_sk_redo, clear = g_sk_clear, wipe = g_sk_wipe, down = g_sk_down;
    if (wipe != g_sk.wipe) { g_sk.wipe = wipe; g_sk.clear = clear; g_sk.undo = undo; g_sk.redo = redo; g_sk.press = press; sk_forget(); return; }
    if (g_sk.drawing && (!down || press != g_sk.press)) sk_finish();
    for (u32 n = 0; undo != g_sk.undo && n < SK_STROKES; n++) { g_sk.undo++; sk_undo(); }
    for (u32 n = 0; redo != g_sk.redo && n < SK_STROKES; n++) { g_sk.redo++; sk_redo(); }
    if (clear != g_sk.clear) {
        g_sk.clear = clear; g_sk.drawing = 0;
        if (g_sk_strokes) { g_sk.cleared = g_sk_strokes; g_sk_strokes = g_sk.top = 0; }
    }
    if (!g_sk.drawing) g_sk.next = g_sk_strokes ? g_sk_stroke[g_sk_strokes-1].start+g_sk_stroke[g_sk_strokes-1].count : 0;
    g_sk_can_undo = g_sk_strokes || g_sk.cleared; g_sk_can_redo = g_sk_strokes < g_sk.top;
    g_sk_full = g_sk_strokes == SK_STROKES || g_sk.next+SK_PIECES > SK_POINTS;
    float at[3];
    int there = g_od_world && g_od_world == (const void *)*g_los_terrain_manager && g_od_units > 0 && mapped_ptr(cursor,0x18);
    if (there) { memcpy(at,los_mouse(cursor),12); there = los_finite(at[0]) && los_finite(at[1]) && los_finite(at[2]); }
    if (!there) { if (!g_sk.drawing) g_sk.press = press; return; }       /* a press off the map starts nothing later on */
    if (press != g_sk.press) {
        g_sk.press = press;
        if (g_sk_full) return;
        sk_stroke *s = &g_sk_stroke[g_sk_strokes];
        float pixel = view_pixel(&g_od_lens,at[0],at[1],at[2]);
        g_sk.pixel = pixel > 0 ? pixel : g_od_units;
        s->start = g_sk.next; s->count = 1; s->tool = g_sk_tool == SK_MARKER; s->ink = (u8)(g_sk_ink < SK_INKS ? g_sk_ink : 0);
        s->half = (s->tool == SK_MARKER ? g_sk.pixel*SK_MARKER_PX : SK_PEN_PX)*(float)g_draw_width[s->tool]/100;
        s->alpha = (u8)(g_draw_opacity[s->tool]*255/100);
        memcpy(g_sk_point[s->start],at,12); memcpy(g_sk.at,at,12); memcpy(g_sk.last,at,12); memcpy(g_sk.tip,at,12);
        g_sk.solid = 1; g_sk.drawing = 1; g_sk.top = ++g_sk_strokes; g_sk.cleared = 0; g_sk_can_undo = 1; g_sk_can_redo = 0;
        if (!down) { sk_finish(); return; }          /* pressed and let go since the last time */
    }
    if (!g_sk.drawing || (at[0] == g_sk.tip[0] && at[1] == g_sk.tip[1])) return;
    memcpy(g_sk.tip,at,12);
    sk_stroke *s = &g_sk_stroke[g_sk_strokes-1];
    u32 spent = g_od_queries;      /* heights of its own, next to those of the other producers */
    g_od_queries = 0;
    if (od_length(at[0]-g_sk.last[0],at[1]-g_sk.last[1]) >= g_sk.pixel*SK_GAP_PX) {
        float middle[3];
        for (u32 k = 0; k < 3; k++) middle[k] = (g_sk.last[k]+at[k])*.5f;
        g_sk.solid = sk_curve(s,g_sk.solid,g_sk.last,middle);
        memcpy(g_sk.at,middle,12); memcpy(g_sk.last,at,12);
    }
    s->count = sk_curve(s,g_sk.solid,g_sk.last,at);
    g_od_queries = spent;
    if (s->start+s->count >= SK_POINTS) sk_finish();
}

/* ---- render thread ---- */

static float sk_half(const sk_stroke *s, const float *p)
{
    float pixel = view_pixel(&g_od_sight.lens,p[0],p[1],p[2]);
    if (s->tool == SK_MARKER) return s->half > pixel*SK_LEAST_PX ? s->half : pixel*SK_LEAST_PX;
    return pixel > 0 ? pixel*s->half : g_od_units*3;
}

static int sk_draw(void *batch, const sk_stroke *s, u32 *quads)
{
    u32 n = s->count, ink = co_argb(s->alpha,CO_DRAW_1+s->ink);
    if (n < 2 || s->start >= SK_POINTS || n > SK_POINTS-s->start) return 1;
    const float (*p)[3] = (const float (*)[3])&g_sk_point[s->start];
    const u32 colour[4] = {ink,ink,ink,ink};
    los_overlay_point q[4];
    float way[2] = {0,0};
    for (u32 i = 0; i < n; i++) {
        float next[2] = {way[0],way[1]};
        if (i+1 < n) {
            float x = p[i+1][0]-p[i][0], y = p[i+1][1]-p[i][1], l = od_length(x,y);
            if (l > 0) { next[0] = x/l; next[1] = y/l; }
        }
        if (!i) { way[0] = next[0]; way[1] = next[1]; }
        /* square to the middle of the two directions, and wider by as much as the corner takes off */
        float x = way[0]+next[0], y = way[1]+next[1], l = od_length(x,y), half = sk_half(s,p[i]), wide = half;
        if (l > .2f) { x /= l; y /= l; wide = half/sk_between(x*next[0]+y*next[1],.6f,1); } else { x = next[0]; y = next[1]; }
        q[0] = q[2]; q[1] = q[3];
        od_point(&q[2],p[i][0]-y*wide,p[i][1]+x*wide,p[i][2],1);
        od_point(&q[3],p[i][0]+y*wide,p[i][1]-x*wide,p[i][2],1);
        way[0] = next[0]; way[1] = next[1];
        if (i && !od_out_of_sight(&g_od_sight,p[i-1],p[i]) && !od_add_quad(batch,q,colour,quads)) return 0;
    }
    return 1;
}

static int sk_shown(void) { return g_sk_ok && g_rail_draw && g_sk_strokes; }

/* What it costs, now and then. */
static void sk_cost(long long from, u32 drawn)
{
    static u32 frames, sum, most, quads, said;
    long long now = 0;
    QueryPerformanceCounter(&now);
    u32 us = los_elapsed_us(from,now);
    sum += us; if (us > most) most = us; if (drawn > quads) quads = drawn;
    if (++frames < 1500) return;
    if (said < 12 || g_log_level == LOG_FULL) {
        said++;
        sbuf b = SBUF(200);
        sb_s(&b,"dui: drawing over 1500 frames: avg "); sb_u(&b,sum/1500); sb_s(&b," us, max "); sb_u(&b,most);
        sb_s(&b," us; strokes "); sb_u(&b,g_sk_strokes); sb_s(&b,", points "); sb_u(&b,g_sk.next); sb_s(&b,", points drawn at most "); sb_u(&b,quads);
        sb_log(&b);
    }
    frames = sum = most = quads = 0;
}

/* Under the order lines and everything else of theirs. */
static void sk_render(void *batch)
{
    static u32 quads, drawn;
    u32 now = GetTickCount();
    long long started = 0;
    QueryPerformanceCounter(&started);
    drawn = 0;
    g_od_pull = view_eye(g_od_eye,now); od_sight_get(&g_od_sight,now);
    quads = 0;
    /* highlighters first, so that what is written on them stays clear */
    for (u32 tool = SK_MARKER+1; tool-- > SK_PEN;)
        for (u32 i = 0, n = g_sk_strokes; i < n && i < SK_STROKES; i++)
            if (g_sk_stroke[i].tool == tool) { drawn += g_sk_stroke[i].count; if (!sk_draw(batch,&g_sk_stroke[i],&quads)) return; }
    if (quads) los_overlay_flush(batch,quads);
    sk_cost(started,drawn);
}
