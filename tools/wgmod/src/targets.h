/* The enemies the selected units are firing at ([orders] targets): a red square around each. Part of the order display
 * (orders.h): found on its thread and published in its frame, own selected units only. Where it is drawn is worked out in every
 * frame (tg_draw), as the rings of los_mark.h are.
 *
 * A unit's weapon manager (key +208, artillery.h) has its turrets; a turret is engaged when bit 7 of its +1C8 is set and it
 * has an active weapon (+1B8 not -1), which stays so while it reloads, and +120 is the id of what it is engaged with
 * (labels.h, "lock-on tile"). Only enemies the local team sees are marked: a turret may go on aiming at one that is
 * gone from sight, and the player must not learn from it where that is. */
#define TG_HOLD_MS   500        /* a turret between two bursts can let go of its target for a moment */
#define TG_HALF_M    16.0f
#define TG_HALF_PX   16.0f      /* half a side on screen, at least */
#define TG_STROKE_M  1.25f
#define TG_STROKE_PX 1.25f
#define TG_SAMPLES   7          /* per side */
#define TG_FLYING_M  15.0f      /* higher than this over the ground: the square is level around the target itself */
#define TG_ALPHA     0xF0u

static struct { u32 unit, target, seen; } g_tg[TG_MAX];
static u32 g_tg_n;
static int g_tg_ok;   /* the turret code is the one the layout comes from (install_orders) */

/* Notes the targets of unit id's engaged turrets. */
static void tg_unit(u32 id, u32 tick)
{
    const u8 *m = module_of(0,AR_KEY_WEAPON_MANAGER,id);
    if (!mapped_ptr(m,0x28) || *(const u32 *)m != AR_VT_WEAPON_MANAGER) return;
    const u32 *turrets = (const u32 *)*(const u32 *)(m+0x20);
    u32 count = *(const u32 *)(m+0x24);
    if (count > 16 || (count && !mapped_ptr(turrets,count*4))) return;
    for (u32 t = 0; t < count; t++) {
        const u8 *T = (const u8 *)turrets[t];
        if (!mapped_ptr(T,0x1CC) || *(const int *)(T+0x1B8) == -1 || !(T[0x1C8] & 0x80)) continue;
        u32 target = *(const u32 *)(T+0x120), k = 0;
        if (target == 0xFFFFFFFFu) continue;
        while (k < g_tg_n && !(g_tg[k].unit == id && g_tg[k].target == target)) k++;
        if (k == TG_MAX) continue;
        if (k == g_tg_n) { g_tg[k].unit = id; g_tg[k].target = target; g_tg_n++; }
        g_tg[k].seen = tick;
    }
}

/* The square as the camera stands now, around `at`, where the target is seen: four sides of TG_SAMPLES pairs. */
static void tg_lay(const tg_mark *m, const float *at, const view_lens *lens, los_overlay_point out[4][TG_SAMPLES*2])
{
    float u = los_units_per_metre(), axes[4], pixel = view_pixel(lens,at[0],at[1],at[2]), wide = (float)g_orders_target_width/100;
    int shape = g_world.ready && g_world.battle == g_los_battle;
    /* the ground: from the copy of the world, else the slope the producer found around the target */
    #define TG_GROUND(x,y) (shape ? los_world_height(x,y) : m->known ? m->ground+m->slope[0]*((x)-m->at[0])+m->slope[1]*((y)-m->at[1]) : LOS_WORLD_NONE)
    float ground = TG_GROUND(at[0],at[1]);
    int flying = ground < LOS_WORLD_NONE && at[2]-ground > u*TG_FLYING_M;
    float half = u*TG_HALF_M, stroke = u*TG_STROKE_M*wide;
    if (pixel*TG_STROKE_PX*wide > stroke) stroke = pixel*TG_STROKE_PX*wide;
    if (stroke > u*TG_STROKE_M*wide*OD_MAX_ZOOM) stroke = u*TG_STROKE_M*wide*OD_MAX_ZOOM;
    if (pixel*TG_HALF_PX > half) half = pixel*TG_HALF_PX;
    if (half > u*TG_HALF_M*OD_MAX_ZOOM) half = u*TG_HALF_M*OD_MAX_ZOOM;
    view_axes(axes);
    for (u32 side = 0; side < 4; side++) {
        /* along: the side's direction; out: away from the target; upright on screen at any map rotation */
        float sign = side & 1 ? -1.0f : 1.0f;
        const float *a = side < 2 ? axes : axes+2, *o = side < 2 ? axes+2 : axes;
        for (u32 i = 0; i < TG_SAMPLES; i++) {
            /* two sides reach over the corners, the other two stop at them: nothing is drawn twice */
            float reach = side < 2 ? half+stroke : half-stroke, t = reach*((float)i/(TG_SAMPLES-1)*2-1);
            float x = at[0]+o[0]*sign*half+a[0]*t, y = at[1]+o[1]*sign*half+a[1]*t, z = flying ? at[2] : TG_GROUND(x,y);
            if (!(z < LOS_WORLD_NONE)) z = at[2];
            /* left, then right of the direction walked, so that every side faces up as the ribbons do */
            float nx = -a[1]*stroke, ny = a[0]*stroke;
            od_point(&out[side][i*2],x+nx,y+ny,z,1);
            od_point(&out[side][i*2+1],x-nx,y-ny,z,1);
        }
    }
    #undef TG_GROUND
}

/* Render thread, in every frame: the simulation moves a target five times a second, the square goes with its model. */
static void tg_at(const tg_mark *m, u32 now, float *at)
{
    static mk_copy copy[MK_MOST];
    float ground; int grounded;
    if (m->slot >= MK_MOST || !los_mark_place_of(&g_mks[m->slot],&copy[m->slot],m->id,now,at,&ground,&grounded)) memcpy(at,m->at,12);
}
static int tg_draw(void *batch, const od_frame *f, const view_lens *lens, u32 *quads)
{
    u32 now = GetTickCount(), ink = co_argb(TG_ALPHA,CO_TARGET), colour[4] = {ink,ink,ink,ink};
    for (u32 i = 0; i < f->h.targets; i++) {
        static los_overlay_point side[4][TG_SAMPLES*2];
        float at[3];
        tg_at(&f->target[i],now,at); tg_lay(&f->target[i],at,lens,side);
        for (u32 k = 0; k < 4; k++) for (u32 s = 0; s+1 < TG_SAMPLES; s++) if (!od_add_quad(batch,&side[k][s*2],colour,quads)) return 0;
    }
    return 1;
}

/* The follower of target id, a free one if it has none yet; 0 with none left. Those not asked for in a refresh are freed (tg_rest). */
static u32 g_tg_used[MK_MOST];
static u32 tg_slot(u32 id, u32 tick)
{
    u32 spare = 0;
    for (u32 i = 1; i < MK_MOST; i++) {
        if (g_mks[i].n && g_mks[i].id == id) { g_tg_used[i] = tick; return i; }
        if (!g_mks[i].n && !spare) spare = i;
    }
    if (spare) g_tg_used[spare] = tick;
    return spare;
}
static void tg_rest(u32 tick, int all)
{
    u32 used = 1;
    for (u32 i = 1; i < MK_MOST; i++) {
        if (g_mks[i].n && (all || g_tg_used[i] != tick)) los_mark_drop(&g_mks[i]);
        if (g_mks[i].n) used = i+1;
    }
    g_mk_used = used;
}
static void tg_forget(void) { if (g_tg_n || g_mk_used > 1) tg_rest(0,1); g_tg_n = 0; }

static void tg_follow(od_frame *f, u32 id, const float *at, u32 tick)
{
    if (f->h.targets == TG_MAX) return;
    tg_mark *m = &f->target[f->h.targets];
    m->id = id; memcpy(m->at,at,12); m->slope[0] = m->slope[1] = 0;
    m->known = od_height(at[0],at[1],&m->ground) == 1;
    if (m->known && !(g_world.ready && g_world.battle == g_los_battle)) for (u32 k = 0; k < 2; k++) {
        float by = g_od_units*TG_HALF_M, a, b;
        if (od_height(at[0]+(k ? 0 : by),at[1]+(k ? by : 0),&a) == 1 && od_height(at[0]-(k ? 0 : by),at[1]-(k ? by : 0),&b) == 1) m->slope[k] = (a-b)/(2*by);
    }
    m->slot = tg_slot(id,tick);
    if (m->slot) los_mark_note(&g_mks[m->slot],id,at,tick); else m->slot = MK_MOST;
    f->h.targets++;
}

/* The tracked units are up to date: those selected now have seen == tick. */
static void tg_update(od_frame *f, u32 team, u32 tick)
{
    static u32 logged;
    for (u32 i = 0; i < g_tg_n;) {
        u32 k = 0;
        while (k < g_od_tracked && !(g_od_track[k].id == g_tg[i].unit && g_od_track[k].seen == tick)) k++;
        if (k == g_od_tracked || tick-g_tg[i].seen > TG_HOLD_MS) g_tg[i] = g_tg[--g_tg_n]; else i++;
    }
    for (u32 i = 0; i < g_od_tracked; i++) if (g_od_track[i].seen == tick) tg_unit(g_od_track[i].id,tick);
    for (u32 i = 0; i < g_tg_n; i++) {
        u32 id = g_tg[i].target, k = 0;
        float at[3];
        while (k < i && g_tg[k].target != id) k++;
        if (k < i) continue;                       /* one square, however many fire at it */
        const u8 *owner = od_owner(id);
        if (!mapped_ptr(owner,0x60) || ar_relation(team,*(const u32 *)(owner+0x5C)) != 2 || !od_target_position(id,team,at)) continue;
        tg_follow(f,id,at,tick);
        if (logged < 8) {
            logged++;
            sbuf b = SBUF(120);
            sb_s(&b,"dui: orders: selected unit "); sb_x(&b,g_tg[i].unit); sb_s(&b," fires at enemy "); sb_x(&b,id);
            sb_log(&b);
        }
    }
    tg_rest(tick,0);
}
