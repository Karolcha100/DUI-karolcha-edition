/* Where the unit whose sight or ranges are shown is seen: for the smooth line of sight's eye, for every ring around it and the
 * names on them (los_mark_shift), and for the double ring when several are selected ([los] mark_unit; the game has its own white
 * circle under every selected unit). Also where the enemies are seen that have a square around them (targets.h).
 *
 * The simulation moves a unit five times a second (log of 2027-01-01) and is ahead of the picture; the
 * game draws the model on the way between two such places, worked out in every frame for every moving model (0x982A30, a movement
 * interpolator: up to six places with their times from +40 on, 0x60 bytes each, count +280, the result at +290). We let that
 * function run, and read its result for the units we follow: the interpolator that has a unit's own last places among its own.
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
#define MK_FAR_M     120.0f       /* further from the unit than this and four of its steps it is another's by now: a plane's model */
#define MK_FAR_STEPS 4.0f         /* is two steps behind, 140 m (log of 2027-01-02), and its rings were laid out a little earlier */
#define MK_STEP_M    250.0f       /* a longer step is no movement */
#define MK_REST      1500         /* ms in one place: no interpolator is looked for */
#define MK_MOST      (1+TG_MAX)
#define MK_SEGMENTS  60
#define MK_MOVE      0x982A30
#define MK_RESULT    0x290

typedef u8 (THISCALL *fn_mk_move)(void *, float, void *, void *, void *);
static fn_mk_move orig_mk_move;
typedef struct { float at[3]; u32 tick; } mk_place;
typedef struct {
    volatile u32 turn;            /* odd: being written */
    u32 id, n, seen; mk_place place[MK_PLACES]; float ground; int grounded;     /* its places in the simulation, the newest first */
    struct { volatile u32 turn; u32 id, tick; float at[3]; } drawn;             /* where its model is */
    const void *of; u32 of_id; int flat;                                        /* 0x982A30's thread */
} mk_one;
static mk_one g_mks[MK_MOST];     /* the unit of the sight and the ranges, then the targets (tg_follow) */
static volatile u32 g_mk_used;    /* how many of them are to be looked through */

static int od_sight_marked(void)
{ return g_los_mark_unit && g_los_overlay && g_los_selected > 1 && g_los_authorized_id != 0xFFFFFFFFu && g_los_authorized_id != LOS_CURSOR_ID && los_tool_active(); }

/* The unit to follow: the sight's, or the one only ranges are shown of. 0xFFFFFFFF none. */
static u32 los_mark_unit(void)
{
    u32 id = g_los_authorized_id;
    if (!los_tool_active()) return 0xFFFFFFFFu;
    return id != 0xFFFFFFFFu && id != LOS_CURSOR_ID ? id : g_los_extras_authorized_id;
}

/* The game's thread: unit id is at `at` in the simulation. */
static void los_mark_note(mk_one *o, u32 id, const float *at, u32 tick)
{
    float ground = 0;
    u32 used = (u32)(o-g_mks)+1;
    if (g_mk_used < used) g_mk_used = used;
    int same = o->id == id && o->n, moved = !same || at[0] != o->place[0].at[0] || at[1] != o->place[0].at[1] || at[2] != o->place[0].at[2];
    if (!moved) { o->seen = tick; return; }
    int grounded = los_ground_height(at[0],at[1],&ground);
    o->turn++; __sync_synchronize();
    if (!same) o->n = 0;
    for (u32 i = MK_PLACES-1; i > 0; i--) o->place[i] = o->place[i-1];
    memcpy(o->place[0].at,at,12); o->place[0].tick = tick;
    if (o->n < MK_PLACES) o->n++;
    o->id = id; o->seen = tick; o->ground = ground; o->grounded = grounded;
    __sync_synchronize(); o->turn++;
}
static void los_mark_drop(mk_one *o)
{
    if (o->id == 0xFFFFFFFFu && !o->n) return;
    o->turn++; __sync_synchronize(); o->id = 0xFFFFFFFFu; o->n = 0; __sync_synchronize(); o->turn++;
}
/* Every callback while there is such a unit. */
static void los_mark_track(u32 id, u32 tick)
{
    float at[3];
    if (od_unit_position(od_object(id),id,at)) los_mark_note(&g_mks[0],id,at,tick); else los_mark_drop(&g_mks[0]);
}
/* How far from its place in the simulation a unit with these places may be seen. */
static float los_mark_far(const mk_place *place, u32 n)
{
    float units = los_units_per_metre(), longest = n < 2 ? units*MK_STEP_M/2 : 0;      /* just picked: its speed is not known yet */
    for (u32 i = 0; i+1 < n && i+1 < MK_PLACES; i++) {
        float l = od_length(place[i].at[0]-place[i+1].at[0],place[i].at[1]-place[i+1].at[1]);
        if (l > longest && l < units*MK_STEP_M) longest = l;
    }
    return units*MK_FAR_M+longest*MK_FAR_STEPS;
}

static int los_mark_same(const float *p, const float *q, int flat)
{ return los_close(p[0],q[0],1) && los_close(p[flat ? 2 : 1],q[1],1); }

/* After the game has moved this model: is it ours, and where is it now? */
static int los_mark_hear_one(mk_one *o, const u8 *m, u32 tick)
{
    u32 turn = o->turn, id = o->id, n = o->n;
    mk_place place[MK_PLACES];
    if (turn & 1 || !n || n > MK_PLACES || id == 0xFFFFFFFFu || tick-o->seen > 500) return 0;
    /* Most calls end here. After a rest the unit may get another interpolator. */
    int ours = o->of_id == id && (o->of == m || tick-o->drawn.tick <= MK_FRESH);
    if (ours ? o->of != m : tick-o->place[0].tick > MK_REST) return 0;
    memcpy(place,(const void *)o->place,sizeof place);
    __sync_synchronize();
    if (turn != o->turn) return 0;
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
        if (!found) return 0;
        o->of = m; o->of_id = id; o->flat = flat;
        static u32 said;
        if (said < 8) {
            said++;
            float units = los_units_per_metre(); sbuf b = SBUF(200);
            sb_s(&b,"dui: LOS ring: follows the model of unit "); sb_u(&b,id); sb_s(&b,", places ahead "); sb_u(&b,count); sb_s(&b,", model behind the simulation by m ");
            float dx = now[0]-place[0].at[0], dy = now[flat ? 2 : 1]-place[0].at[1]; sb_f(&b,units > 0 ? wg_sqrt(dx*dx+dy*dy)/units : 0,1); if (flat) sb_s(&b," (y up)");
            sb_log(&b);
        }
    }
    float at[3] = {now[0],now[o->flat ? 2 : 1],now[o->flat ? 1 : 2]}, far = los_mark_far(place,n);
    if (!los_close(at[0],place[0].at[0],far) || !los_close(at[1],place[0].at[1],far) || !los_finite(at[2])) { o->of_id = 0xFFFFFFFFu; o->of = 0; return 0; }
    o->drawn.turn++; __sync_synchronize();
    memcpy(o->drawn.at,at,sizeof at); o->drawn.id = id; o->drawn.tick = tick;
    __sync_synchronize(); o->drawn.turn++;
    return 1;
}
static void los_mark_hear(const u8 *m)
{
    u32 tick = GetTickCount(), n = g_mk_used;
    for (u32 i = 0; i < n && i < MK_MOST; i++) if (los_mark_hear_one(&g_mks[i],m,tick)) return;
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
static int los_mark_place_of(const mk_one *m, mk_copy *o, u32 id, u32 now, float *at, float *ground, int *grounded)
{
    const mk_place *place = o->place; u32 n;
    u32 turn = m->turn;
    if (!(turn & 1)) {           /* else as in the last frame */
        mk_place copy[MK_PLACES]; u32 i = m->id, k = m->n; float g = m->ground; int gk = m->grounded;
        memcpy(copy,(const void *)m->place,sizeof copy);
        __sync_synchronize();
        if (turn == m->turn) { memcpy(o->place,copy,sizeof copy); o->id = i; o->n = k; o->under = g; o->known = gk; }
    }
    n = o->n;
    if (o->id != id || !n || n > MK_PLACES) return 0;
    *ground = o->under; *grounded = o->known;
    turn = m->drawn.turn;
    if (!(turn & 1) && m->drawn.id == o->id && now-m->drawn.tick <= MK_FRESH) {
        memcpy(at,(const void *)m->drawn.at,12);
        __sync_synchronize();
        if (turn == m->drawn.turn) return 1;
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

static int los_mark_place(mk_copy *o, u32 id, u32 now, float *at, float *ground, int *grounded)
{ return los_mark_place_of(&g_mks[0],o,id,now,at,ground,grounded); }

/* The game's thread: from where the simulation has this unit to where it is seen. */
static void los_mark_shift(u32 id, const float *sim, float *by)
{
    static mk_copy copy;
    float at[3], ground; int grounded;
    by[0] = by[1] = by[2] = 0;
    if (g_mks[0].id != id || !los_mark_place(&copy,id,GetTickCount(),at,&ground,&grounded)) return;
    float far = los_mark_far(copy.place,copy.n);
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
    float far = los_mark_far(copy.place,copy.n);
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

/* A ring's name as large as [los] name_size and name_scaling ask, by the rule of the salvos' texts (ar_caption_fit). It keeps
 * its outer edge beside the ring and grows toward the middle, over three quarters of the radius at most. c: its corners as
 * they were laid out, already moved with the unit; middle: the ring's. */
static void los_caption_grow(los_overlay_point *c, float width, const float *middle)
{
    if (g_los_name_size == 100 && !g_los_name_scaling) return;
    const float *o = c[0].position, *right = c[2].position, *under = c[1].position;
    float h = LOS_OVERLAY_LABEL_HEIGHT, ax = right[0]-o[0], ay = right[1]-o[1], bx = under[0]-o[0], by = under[1]-o[1], l = od_length(ax,ay), d = od_length(bx,by);
    if (!(l > 0) || !(d > 0) || !(width > 0)) return;
    float px = l/width, axes[4] = {ax/l,ay/l,bx/d,by/d}, at[3];
    for (u32 k = 0; k < 3; k++) at[k] = (c[1].position[k]+c[2].position[k])/2;
    ar_caption want = {{at[0],at[1],at[2]},{axes[0],axes[1],axes[2],axes[3]},px*(float)g_los_name_size/100,0,g_los_name_size,g_los_name_scaling};
    float tall = 1, size = want.base, fit = g_los_name_scaling ? ar_caption_fit(&want,GetTickCount(),&tall) : 0;
    if (fit > 0) { size = fit; tall = 1+(tall-1)*(float)g_los_name_scaling/100; } else tall = 1;
    float x = at[0]-middle[0], y = at[1]-middle[1], out = od_length(x,y), inset = (width+h)*px/2, radius = out+inset, most = radius*.75f;
    float need = (width+h*tall)*size/2;
    if (most < inset) most = inset;
    if (need > most) { size *= most/need; need = most; }
    if (!(out > 0)) return;
    float to[2] = {middle[0]+x/out*(radius-need),middle[1]+y/out*(radius-need)}, half[2] = {width*size/2,h*size*tall/2};
    /* the plane the corners were on, then the ground itself where the copy of the world knows it */
    float along = (right[2]-o[2])/l, down = (under[2]-o[2])/d;
    int shape = g_world.ready && g_world.battle == g_los_battle;
    for (u32 i = 0; i < 4; i++) {
        float u = i >= 2 ? half[0] : -half[0], v = i & 1 ? half[1] : -half[1], z;
        float *p = c[i].position, mx = to[0]-at[0], my = to[1]-at[1];
        p[0] = to[0]+axes[0]*u+axes[2]*v; p[1] = to[1]+axes[1]*u+axes[3]*v;
        p[2] = at[2]+(mx*axes[0]+my*axes[1]+u)*along+(mx*axes[2]+my*axes[3]+v)*down;
        if (shape && (z = los_world_height(p[0],p[1])) < LOS_WORLD_NONE) p[2] = z;
    }
    if (!shape) return;
    /* a large one lies over hills: as high as the highest under it */
    float lift = 0;
    for (u32 i = 0; i < 5; i++) for (u32 j = 0; j < 3; j++) {
        float u = (float)i/4, v = (float)j/2, p[3], z;
        for (u32 k = 0; k < 3; k++) p[k] = (c[0].position[k]*(1-u)+c[2].position[k]*u)*(1-v)+(c[1].position[k]*(1-u)+c[3].position[k]*u)*v;
        if ((z = los_world_height(p[0],p[1])) < LOS_WORLD_NONE && z-p[2] > lift) lift = z-p[2];
    }
    for (u32 i = 0; i < 4; i++) c[i].position[2] += lift;
}

/* Half the picture's size rule of the captions: from afar it grows by mark_scaling of what would keep it as large. */
static float los_mark_radius(float pixel, float units)
{
    float size = (float)g_los_mark_size/100, r = units*MK_RADIUS_M*size, need = pixel*MK_RADIUS_PX*size;
    return need > r ? r+(need-r)*(float)g_los_mark_scaling/100 : r;
}
#endif
