/* Where the unit whose sight or ranges are shown is seen: for the smooth line of sight's eye, for every ring around it and the
 * names on them (los_glide), and for the double ring when several are selected ([los] mark_unit; the game has its own white
 * circle under every selected unit).
 *
 * The simulation moves a unit five times a second (log of 2027-01-01) and is ahead of the picture; the
 * game draws the model on the way between two such places, worked out in every frame for every moving model (0x982A30, a movement
 * interpolator: up to six places with their times from +40 on, 0x60 bytes each, count +280, the result at +290). We let that
 * function run, and read its result for the one unit: the interpolator that has the unit's own last places among its own.
 * A unit at rest has none of this going on, and stands where the simulation says. Should no interpolator match, the ring goes
 * between the simulation's places by itself, a step behind.
 * Three threads: the game's (los_mark_track, the eye), the one of 0x982A30 and the renderer. Values only between them.
 * Notes: tools/re/los-notes.md, "Where a unit is seen". Included by orders.h. */
#ifndef WGMOD_LOS_MARK_H
#define WGMOD_LOS_MARK_H
#define MK_RADIUS_M  19.0f
#define MK_GAP_M     3.5f         /* from one ring to the other */
#define MK_RADIUS_PX 26.0f        /* with all the scaling it is never smaller on screen */
#define MK_PLACES    8
#define MK_STEP_LEAST 60          /* ms: our own way is one step of the simulation behind, within these */
#define MK_STEP_MOST 260
#define MK_FRESH     100          /* ms: an interpolator not heard of for longer has come to rest */
#define MK_FAR_M     120.0f       /* further from the unit than this it is another's by now */
#define MK_SEGMENTS  60
#define MK_MOVE      0x982A30
#define MK_RESULT    0x290

typedef u8 (THISCALL *fn_mk_move)(void *, float, void *, void *, void *);
static fn_mk_move orig_mk_move;
typedef struct { float at[3]; u32 tick; } mk_place;
static struct {
    volatile u32 turn;            /* odd: being written */
    u32 id, n, seen; mk_place place[MK_PLACES]; float ground; int grounded;
} g_mk;                           /* the unit's places in the simulation, the newest first */
static struct { volatile u32 turn; u32 id, tick; float at[3]; } g_mk_drawn;       /* where its model is */
static const void *g_mk_of; static u32 g_mk_of_id = 0xFFFFFFFFu; static int g_mk_flat;  /* 0x982A30's thread */

static int od_sight_marked(void)
{ return g_los_mark_unit && g_los_overlay && g_los_selected > 1 && g_los_authorized_id != 0xFFFFFFFFu && g_los_authorized_id != LOS_CURSOR_ID && los_tool_active(); }

/* The unit to follow: the sight's, or the one only ranges are shown of. 0xFFFFFFFF none. */
static u32 los_mark_unit(void)
{
    u32 id = g_los_authorized_id;
    if (!los_tool_active()) return 0xFFFFFFFFu;
    return id != 0xFFFFFFFFu && id != LOS_CURSOR_ID ? id : g_los_extras_authorized_id;
}

/* The game's thread, every callback while there is such a unit. */
static void los_mark_track(u32 id, u32 tick)
{
    float at[3], ground = 0;
    if (!od_unit_position(od_object(id),id,at)) { g_mk.turn++; __sync_synchronize(); g_mk.id = 0xFFFFFFFFu; __sync_synchronize(); g_mk.turn++; return; }
    int same = g_mk.id == id, moved = !same || at[0] != g_mk.place[0].at[0] || at[1] != g_mk.place[0].at[1] || at[2] != g_mk.place[0].at[2];
    if (!moved) { g_mk.seen = tick; return; }
    int grounded = los_ground_height(at[0],at[1],&ground);
    g_mk.turn++; __sync_synchronize();
    if (!same) g_mk.n = 0;
    for (u32 i = MK_PLACES-1; i > 0; i--) g_mk.place[i] = g_mk.place[i-1];
    memcpy(g_mk.place[0].at,at,sizeof at); g_mk.place[0].tick = tick;
    if (g_mk.n < MK_PLACES) g_mk.n++;
    g_mk.id = id; g_mk.seen = tick; g_mk.ground = ground; g_mk.grounded = grounded;
    __sync_synchronize(); g_mk.turn++;
}

static int los_mark_same(const float *p, const float *q, int flat)
{ return los_close(p[0],q[0],1) && los_close(p[flat ? 2 : 1],q[1],1); }

/* After the game has moved this model: is it ours, and where is it now? */
static void los_mark_hear(const u8 *m)
{
    u32 turn = g_mk.turn, id = g_mk.id, n = g_mk.n, tick = GetTickCount();
    mk_place place[MK_PLACES];
    if (turn & 1 || !n || n > MK_PLACES || id == 0xFFFFFFFFu || tick-g_mk.seen > 500) return;
    /* Most calls end here. After a rest the unit may get another interpolator. */
    int ours = g_mk_of_id == id && (g_mk_of == m || tick-g_mk_drawn.tick <= MK_FRESH);
    if (ours && g_mk_of != m) return;
    memcpy(place,(const void *)g_mk.place,sizeof place);
    __sync_synchronize();
    if (turn != g_mk.turn) return;
    const float *now = (const float *)(m+MK_RESULT);
    if (!ours) {
        u32 count = *(const u32 *)(m+0x280); int flat = 0, found = 0;
        for (flat = 0; flat < 2 && !found; flat++) {
            for (u32 i = 0; i < n && !found; i++) {
                found = los_mark_same(now,place[i].at,flat);
                for (u32 k = 0; k < count && k < 6 && !found; k++) found = los_mark_same((const float *)(m+0x40+k*0x60),place[i].at,flat);
            }
            if (found) break;
        }
        if (!found) return;
        g_mk_of = m; g_mk_of_id = id; g_mk_flat = flat;
        static u32 said;
        if (said < 8) {
            said++;
            float units = los_units_per_metre(); sbuf b = SBUF(200);
            sb_s(&b,"dui: LOS ring: follows the model of unit "); sb_u(&b,id); sb_s(&b,", places ahead "); sb_u(&b,count); sb_s(&b,", model behind the simulation by m ");
            float dx = now[0]-place[0].at[0], dy = now[flat ? 2 : 1]-place[0].at[1]; sb_f(&b,units > 0 ? wg_sqrt(dx*dx+dy*dy)/units : 0,1); if (flat) sb_s(&b," (y up)");
            sb_log(&b);
        }
    }
    float at[3] = {now[0],now[g_mk_flat ? 2 : 1],now[g_mk_flat ? 1 : 2]}, far = los_units_per_metre()*MK_FAR_M;
    if (!los_close(at[0],place[0].at[0],far) || !los_close(at[1],place[0].at[1],far) || !los_finite(at[2])) { g_mk_of_id = 0xFFFFFFFFu; return; }
    g_mk_drawn.turn++; __sync_synchronize();
    memcpy(g_mk_drawn.at,at,sizeof at); g_mk_drawn.id = id; g_mk_drawn.tick = tick;
    __sync_synchronize(); g_mk_drawn.turn++;
}
static volatile int g_mk_wanted;
static u8 THISCALL hk_mk_move(void *m, float time, void *a, void *b, void *c)
{
    u8 result = orig_mk_move(m,time,a,b,c);
    if (g_mk_wanted) { WG_GUARD(WF_RULER) { los_mark_hear(m); } }
    return result;
}

/* Where the ring is to be now. ground: the height under it at the unit's last place, when known. */
/* o: the caller's copy of the last places, for when they are being written just now. */
typedef struct { mk_place place[MK_PLACES]; u32 id, n; float under; int known; } mk_copy;
static int los_mark_place(mk_copy *o, u32 id, u32 now, float *at, float *ground, int *grounded)
{
    const mk_place *place = o->place; u32 n;
    u32 turn = g_mk.turn;
    if (!(turn & 1)) {           /* else as in the last frame */
        mk_place copy[MK_PLACES]; u32 i = g_mk.id, k = g_mk.n; float g = g_mk.ground; int gk = g_mk.grounded;
        memcpy(copy,(const void *)g_mk.place,sizeof copy);
        __sync_synchronize();
        if (turn == g_mk.turn) { memcpy(o->place,copy,sizeof copy); o->id = i; o->n = k; o->under = g; o->known = gk; }
    }
    n = o->n;
    if (o->id != id || !n || n > MK_PLACES) return 0;
    *ground = o->under; *grounded = o->known;
    turn = g_mk_drawn.turn;
    if (!(turn & 1) && g_mk_drawn.id == o->id && now-g_mk_drawn.tick <= MK_FRESH) {
        memcpy(at,(const void *)g_mk_drawn.at,12);
        __sync_synchronize();
        if (turn == g_mk_drawn.turn) return 1;
    }
    u32 step = n > 1 ? place[0].tick-place[1].tick : 0, when = now-(step < MK_STEP_LEAST ? MK_STEP_LEAST : step > MK_STEP_MOST ? MK_STEP_MOST : step)-5, k = 0;
    while (k+1 < n && (int)(place[k].tick-when) > 0) k++;
    memcpy(at,place[k].at,12);
    if (k && (int)(when-place[k].tick) > 0) {            /* between place k and the one after it */
        u32 whole = place[k-1].tick-place[k].tick;
        float share = whole > 2*MK_STEP_MOST ? 1 : (float)(when-place[k].tick)/(float)whole;       /* it stood in between */
        if (whole <= 2*MK_STEP_MOST) for (u32 i = 0; i < 3; i++) at[i] += (place[k-1].at[i]-at[i])*share;
    }
    return 1;
}

/* The game's thread: from where the simulation has this unit to where it is seen. */
static void los_mark_shift(u32 id, const float *sim, float *by)
{
    static mk_copy copy;
    float at[3], ground; int grounded;
    by[0] = by[1] = by[2] = 0;
    if (g_mk.id != id || !los_mark_place(&copy,id,GetTickCount(),at,&ground,&grounded)) return;
    float far = los_units_per_metre()*MK_FAR_M;
    for (u32 i = 0; i < 3; i++) if (!los_close(at[i],sim[i],far)) return;
    for (u32 i = 0; i < 3; i++) by[i] = at[i]-sim[i];
}

/* Render thread: rings are laid out around the unit's place in the simulation (origin) and drawn moved to where it is seen. The
 * ground's shape under them comes from the copy of the world; without one they keep the height they had. forward: the
 * front armor cone turns with the hull, evenly instead of in steps. */
static struct { int on, shape; float from[2], by[2], turn[2]; } g_glide;
static void los_glide_begin(u32 id, const float *origin, const float *forward)
{
    static mk_copy copy; static float shown[2]; static u32 of = 0xFFFFFFFFu, last;
    float at[3], ground; int grounded; u32 now = GetTickCount();
    memset(&g_glide,0,sizeof g_glide); g_glide.turn[0] = 1;
    if (!los_mark_place(&copy,id,now,at,&ground,&grounded)) return;
    float far = los_units_per_metre()*MK_FAR_M;
    if (!los_close(at[0],origin[0],far) || !los_close(at[1],origin[1],far)) return;
    g_glide.on = 1; g_glide.shape = g_world.ready && g_world.battle == g_los_battle;
    for (u32 i = 0; i < 2; i++) { g_glide.from[i] = origin[i]; g_glide.by[i] = at[i]-origin[i]; }
    if (!forward) return;
    float passed = (float)(now-last), part = passed/(passed+70), cosine = shown[0]*forward[0]+shown[1]*forward[1];
    if (of != id || passed > 500 || cosine < .2f) { shown[0] = forward[0]; shown[1] = forward[1]; of = id; }
    for (u32 i = 0; i < 2; i++) shown[i] += (forward[i]-shown[i])*part;
    float l = wg_sqrt(shown[0]*shown[0]+shown[1]*shown[1]);
    if (!(l > .1f)) return;
    shown[0] /= l; shown[1] /= l; last = now;
    g_glide.turn[0] = shown[0]*forward[0]+shown[1]*forward[1]; g_glide.turn[1] = shown[1]*forward[0]-shown[0]*forward[1];
}
static void los_glide_end(void) { g_glide.on = 0; }
static void los_glide_point(float *p, int turns)
{
    if (!g_glide.on) return;
    float x = p[0]-g_glide.from[0], y = p[1]-g_glide.from[1], was = g_glide.shape ? los_world_height(p[0],p[1]) : LOS_WORLD_NONE, now;
    if (turns) { float u = x*g_glide.turn[0]-y*g_glide.turn[1]; y = x*g_glide.turn[1]+y*g_glide.turn[0]; x = u; }
    p[0] = g_glide.from[0]+x+g_glide.by[0]; p[1] = g_glide.from[1]+y+g_glide.by[1];
    if (was < LOS_WORLD_NONE && (now = los_world_height(p[0],p[1])) < LOS_WORLD_NONE) p[2] += now-was;
}

/* Half the picture's size rule of the captions: from afar it grows by mark_scaling of what would keep it as large. */
static float los_mark_radius(float pixel, float units)
{
    float size = (float)g_los_mark_size/100, r = units*MK_RADIUS_M*size, need = pixel*MK_RADIUS_PX*size;
    return need > r ? r+(need-r)*(float)g_los_mark_scaling/100 : r;
}
#endif
