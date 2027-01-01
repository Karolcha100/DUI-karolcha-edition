/* The enemies the selected units are firing at ([orders] targets): a red square around each. Part of the order display
 * (orders.h): same thread, same published frame, own selected units only.
 *
 * A unit's weapon manager (key +208, artillery.h) has its turrets; a turret is engaged when bit 7 of its +1C8 is set and it
 * has an active weapon (+1B8 not -1), which stays so while it reloads, and +120 is the id of what it is engaged with
 * (labels.h, "lock-on tile"). Only enemies the local team sees are marked: a turret may go on aiming at one that is
 * gone from sight, and the player must not learn from it where that is. */
#define TG_MAX       64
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

static void tg_square(od_frame *f, const float *at)
{
    float u = g_od_units, axes[4], ground = at[2], pixel = view_pixel(&g_od_lens,at[0],at[1],at[2]);
    int flying = od_height(at[0],at[1],&ground) == 1 && at[2]-ground > u*TG_FLYING_M;
    float half = u*TG_HALF_M, stroke = od_half(at[0],at[1],at[2],u*TG_STROKE_M,TG_STROKE_PX);
    if (pixel*TG_HALF_PX > half) half = pixel*TG_HALF_PX;
    if (half > u*TG_HALF_M*OD_MAX_ZOOM) half = u*TG_HALF_M*OD_MAX_ZOOM;
    view_axes(axes);
    for (u32 side = 0; side < 4; side++) {
        /* along: the side's direction; out: away from the target; upright on screen at any map rotation */
        float sign = side & 1 ? -1.0f : 1.0f;
        const float *a = side < 2 ? axes : axes+2, *o = side < 2 ? axes+2 : axes;
        if (!od_room(f,TG_SAMPLES)) return;
        od_strip *s = &f->strip[f->h.strips++]; s->kind = OD_AS_IS;
        s->start = f->h.next; s->pairs = TG_SAMPLES; s->colour = co_argb(TG_ALPHA,CO_TARGET);
        for (u32 i = 0; i < TG_SAMPLES; i++) {
            /* two sides reach over the corners, the other two stop at them: nothing is drawn twice */
            float reach = side < 2 ? half+stroke : half-stroke, t = reach*((float)i/(TG_SAMPLES-1)*2-1);
            float x = at[0]+o[0]*sign*half+a[0]*t, y = at[1]+o[1]*sign*half+a[1]*t, z = at[2];
            if (!flying && od_height(x,y,&z) != 1) z = at[2];
            /* left, then right of the direction walked, so that every side faces up as the ribbons do */
            float nx = -a[1]*stroke, ny = a[0]*stroke;
            od_point(&f->p[f->h.next++],x+nx,y+ny,z,1);
            od_point(&f->p[f->h.next++],x-nx,y-ny,z,1);
        }
    }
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
        tg_square(f,at);
        if (logged < 8) {
            logged++;
            sbuf b = SBUF(120);
            sb_s(&b,"dui: orders: selected unit "); sb_x(&b,g_tg[i].unit); sb_s(&b," fires at enemy "); sb_x(&b,id);
            sb_log(&b);
        }
    }
}
