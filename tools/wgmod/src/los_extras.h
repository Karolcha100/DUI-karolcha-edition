/* Query-side supply radius, weapon envelopes and hull sector. Independent of optics/LOS sweeps.
 * Only copied values cross to the render thread; no retained module pointers. */
#define LOS_WEAPON_MAX_RINGS 96
#define LOS_EXTRA_SEGMENTS 60
#define LOS_ARMOR_POINTS 86 /* 25 arc pairs, two sides of nine pairs each */
#define LOS_ARMOR_LENGTH 337.5f /* tactical metres; display choice, not an armor rule */
#define LOS_EXTRA_MAX_POINTS (LOS_ARMOR_POINTS + LOS_WEAPON_MAX_RINGS*(LOS_EXTRA_SEGMENTS+1)*2)
typedef struct { float radius; u32 category, minimum; } los_weapon_ring;
typedef struct {
    u32 flags, id, tick, started, next, total, count, overflow, armor, supply;
    float origin[3], forward[2], threshold, units;
    los_weapon_ring rings[LOS_WEAPON_MAX_RINGS];
} los_extras_header;
typedef struct {
    los_extras_header header;
    los_overlay_point points[LOS_EXTRA_MAX_POINTS];
} los_extras_frame;
static los_extras_frame g_los_extras_work, g_los_extras_published;
static volatile u32 g_los_extras_exchange;
static volatile u32 g_los_extras_authorized_id = 0xFFFFFFFFu;
static const float *g_los_front_threshold = (const float *)0x1DA7C50;

/* A80670 registers WeaponManagerControllerName at +208. DA0225..25A
 * resolves that module table. The same +3C value view used for optics returns
 * the selected unit's manager, without depending on the custom panel's hook. */
static const u8 *los_extra_module(u32 id, u32 offset)
{
    if (!heap_ptr(*g_los_module_descriptor)) return 0;
    u32 key = *(const u32 *)((const u8 *)*g_los_module_descriptor+offset);
    if (key >= 256) return 0;
    void *table = (void *)g_los_module_tables[key];
    if (!heap_ptr(table)) return 0;
    u32 view[2] = {0,0};
    ((fn_los_table)((u32 *)*(u32 *)table)[0x3C/4])(table,view,0);
    u32 index = id & 0xFFFF;
    if (!heap_ptr((void *)view[0]) || index >= view[1]) return 0;
    const u8 *module = (const u8 *)((const u32 *)view[0])[index];
    return heap_ptr(module) ? module : 0;
}

/* A80408 registers ModernWarfareSupplyControllerName at +1B0. The instance
 * constructor CF33B0 resolves descriptor SupplyRange (+24), falling back to
 * SupplyDescriptor->DefaultSupplyRange, into instance+24 in world units.
 * Read that resolved radius so trucks, helicopters, ships and FOBs use their
 * own data. Module presence identifies a supplier even when its radius is bad. */
#define LOS_SUPPLY_MODULE_VT 0x19B9F60
static const u8 *los_supply_module(u32 id)
{
    const u8 *module = los_extra_module(id,0x1B0);
    return module && *(const u32 *)module == LOS_SUPPLY_MODULE_VT ? module : 0;
}

/* Front armor as the game shows it is BaseBlindage - 4: raw 4 is 0 (unarmored),
 * infantry is 2-3, M113A1 5 (1), T-80U 24 (20). The sim damage module's key is
 * [201E6A0]+38 (A7F9F6, DamageControllerName). TModernWarfareDamageModule
 * (vtable 19B5B08) keeps its descriptor at +4, and CA0990 walks the front armor
 * exactly like this: descriptor +18 CommonDamageDescriptor (C9D857), +6C
 * BlindageProperties (C9D7D8), +C ArmorDescriptorFront (C9D5D7), +18
 * BaseBlindage (A752A6). Returns -1 when anything is missing. */
#define LOS_DAMAGE_MODULE_VT 0x19B5B08
#define LOS_ARMOR_DISPLAY_OFFSET 4
static int los_front_armor(u32 id)
{
    const u8 *module = los_extra_module(id,0x38);
    if (!module || *(const u32 *)module != LOS_DAMAGE_MODULE_VT) return -1;
    const u8 *descriptor = (const u8 *)*(const u32 *)(module+4);
    if (!heap_ptr(descriptor)) return -1;
    const u8 *common = (const u8 *)*(const u32 *)(descriptor+0x18);
    if (!heap_ptr(common)) return -1;
    const u8 *blindage = (const u8 *)*(const u32 *)(common+0x6C);
    if (!heap_ptr(blindage)) return -1;
    const u8 *front = (const u8 *)*(const u32 *)(blindage+0xC);
    if (!heap_ptr(front)) return -1;
    u32 raw = *(const u32 *)(front+0x18);
    return raw > 1000 ? -1 : (int)raw-LOS_ARMOR_DISPLAY_OFFSET;
}

static void los_weapon_add_ring(los_extras_header *out, float radius, u32 category, u32 minimum)
{
    if (!los_finite(radius) || radius <= 0) return;
    for (u32 i = 0; i < out->count; i++)
        if (out->rings[i].radius == radius && out->rings[i].category == category &&
            out->rings[i].minimum == minimum) return;
    if (out->count == LOS_WEAPON_MAX_RINGS) { out->overflow = 1; return; }
    los_weapon_ring *ring = &out->rings[out->count++];
    ring->radius = radius; ring->category = category; ring->minimum = minimum;
}

/* Each sim weapon keeps its own weapon-panel entry at W+34 (D8A5FA copies
 * it into the UI turret in weapon order), so W+50 is the entry's +1C
 * interface group: CE179E copies it from mounted SalvoStockIndex_ForInterface
 * (+18, registered at CE4FA2). The panel (11E1110) hides groups below 0 and
 * shows the lowest three; only weapons of those columns get rings. */
#define LOS_WEAPON_COLUMNS 3
static u32 los_weapon_columns(const u32 *turrets, u32 count, int columns[LOS_WEAPON_COLUMNS])
{
    u32 n = 0;
    for (u32 t = 0; t < count; t++) {
        const u8 *turret = (const u8 *)turrets[t];
        if (!heap_ptr(turret)) continue;
        const u8 *weapons = (const u8 *)*(const u32 *)(turret+0x20);
        u32 nw = *(const u32 *)(turret+0x24);
        if (nw > 16 || (nw && !heap_ptr(weapons))) continue;
        for (u32 w = 0; w < nw; w++) {
            int group = *(const int *)(weapons+w*0x70+0x50);
            if (group < 0) continue;
            u32 c = 0;
            while (c < n && columns[c] < group) c++;
            if (c == LOS_WEAPON_COLUMNS || (c < n && columns[c] == group)) continue;
            if (n < LOS_WEAPON_COLUMNS) n++;
            for (u32 k = n-1; k > c; k--) columns[k] = columns[k-1];
            columns[c] = group;
        }
    }
    return n;
}

static void los_weapon_ranges(los_extras_header *out, const u8 *manager)
{
    if (!heap_ptr(manager) || *(const u32 *)manager != 0x19BF3A8) return;
    const u32 *turrets = (const u32 *)*(const u32 *)(manager+0x20);
    u32 count = *(const u32 *)(manager+0x24);
    if (count > 16 || (count && !heap_ptr(turrets))) return;
    int columns[LOS_WEAPON_COLUMNS];
    u32 shown = los_weapon_columns(turrets,count,columns);
    for (u32 t = 0; t < count; t++) {
        const u8 *turret = (const u8 *)turrets[t];
        if (!heap_ptr(turret)) continue;
        const u8 *weapons = (const u8 *)*(const u32 *)(turret+0x20);
        u32 n = *(const u32 *)(turret+0x24);
        if (n > 16 || (n && !heap_ptr(weapons))) continue;
        for (u32 w = 0; w < n; w++) {
            const u8 *weapon = weapons+w*0x70;
            /* Weapons the player switched off on the weapon panel draw no ring.
             * The toggle reaches turret 0xD8FB90 -> 0xCE1360, which sets W+0 to
             * 1 (2 while it still guides a missile) and back to 0; the panel's
             * enabled byte is W+0x5C = (W+0 == 0) (0xCE1753). */
            if (*(const u32 *)weapon) continue;
            int group = *(const int *)(weapon+0x50);
            u32 c = 0;
            while (c < shown && columns[c] != group) c++;
            if (c == shown) continue;
            const u8 *mounted = (const u8 *)*(const u32 *)(weapon+0x14);
            if (!heap_ptr(mounted)) continue;
            const u8 *ammo = (const u8 *)*(const u32 *)(mounted+0xC);
            if (!heap_ptr(ammo)) continue;
            /* C2F81D..896: PorteeMaximale/Minimale at +6C/+70,
             * TBA at +74/+78, HA at +7C/+80. Native distance, not metres.
             * Switched-on weapons show their envelopes even if crit-disabled
             * (W+0x69), empty or reloading. */
            for (u32 category = 0; category < 3; category++) {
                float max = *(const float *)(ammo+0x6C+category*8);
                float min = *(const float *)(ammo+0x70+category*8);
                if (!los_finite(max) || max <= 0 || !los_finite(min) || min < 0 || min > max) continue;
                los_weapon_add_ring(out,max,category,0);
                if (min > 0 && min < max) los_weapon_add_ring(out,min,category,1);
            }
        }
    }
}

static int los_extras_prepare(los_extras_header *out, const u8 *shooter, u32 flags)
{
    memset(out,0,sizeof *out);
    los_unit unit;
    los_capture_unit(&unit,(u8 *)shooter,0);
    const u8 *supply = los_supply_module(unit.id);
    out->supply = supply != 0;
    out->flags = flags & (supply ? LOS_CONTROL_TOGGLES : (LOS_CONTROL_WEAPONS | LOS_CONTROL_ARMOR));
    if (!supply && !out->flags) return 0;
    out->units = los_units_per_metre();
    if (!unit.has_position || !(out->units > 0)) return 0;
    for (u32 i = 0; i < 3; i++) if (!los_finite(unit.position[i])) return 0;
    out->id = unit.id;
    memcpy(out->origin,unit.position,sizeof out->origin);
    /* Suppliers always get just their radius while Alt is held, independently
     * of the saved detection/weapon/armor toggles. Empty/disabled supply still
     * has the same geometric reach; this does not promise an active transfer. */
    if (supply) {
        los_weapon_add_ring(out,*(const float *)(supply+0x24),0,0);
        out->total = out->count*(LOS_EXTRA_SEGMENTS+1)*2;
        return 1;
    }
    if (out->flags & LOS_CONTROL_WEAPONS)
        los_weapon_ranges(out,los_extra_module(unit.id,0x208));
    /* Below 2 front armor (unarmored, infantry, light vehicles) the facing
     * hardly matters, so no cone; also none if the armor can't be read. */
    if ((out->flags & LOS_CONTROL_ARMOR) && unit.spatial_kind < 4 && los_front_armor(unit.id) >= 2) {
        const u8 *spatial = (const u8 *)unit.spatial;
        /* B51F70 stores 540AE0's world-to-hull rotation at +A0/+B0/+C0;
         * B54BE3 copies it into the armor query. The first ROW is the hull's
         * longitudinal world axis (+A0/+A4/+A8). Reading +B0 for Y instead
         * mirrors turns on flat ground and mixes axes on slopes. Incoming
         * -X is front (C84253), so the display points along positive hull X. */
        float x = *(const float *)(spatial+0xA0), y = *(const float *)(spatial+0xA4);
        float squared = x*x+y*y, threshold = *g_los_front_threshold;
        if (los_finite(squared) && squared > .0001f && squared < 4 &&
            los_finite(threshold) && threshold > 0 && threshold <= 1) {
            float length;
            __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
            out->forward[0] = x/length; out->forward[1] = y/length;
            out->threshold = threshold; out->armor = 1;
        }
    }
    out->total = (out->armor ? LOS_ARMOR_POINTS : 0) + out->count*(LOS_EXTRA_SEGMENTS+1)*2;
    return 1;
}

static int los_extras_equal(const los_extras_header *a, const los_extras_header *b)
{
    if (a->flags != b->flags || a->id != b->id || a->count != b->count ||
        a->armor != b->armor || a->supply != b->supply ||
        a->units != b->units || a->threshold != b->threshold) return 0;
    for (u32 i = 0; i < 3; i++) if (!los_close(a->origin[i],b->origin[i],a->units)) return 0;
    for (u32 i = 0; i < 2; i++) if (!los_close(a->forward[i],b->forward[i],.002f)) return 0;
    for (u32 i = 0; i < a->count; i++)
        if (a->rings[i].radius != b->rings[i].radius || a->rings[i].category != b->rings[i].category ||
            a->rings[i].minimum != b->rings[i].minimum) return 0;
    return 1;
}

static void los_extras_sample(los_extras_frame *frame, u32 index)
{
    const los_extras_header *h = &frame->header;
    los_overlay_point *p = &frame->points[index];
    float x, y, width = h->units*2;
    if (h->armor && index < LOS_ARMOR_POINTS) {
        /* Fixed LOS_ARMOR_LENGTH display extent; only the opening describes armor.
         * Interpolate sin(angle), derive cos: endpoints exactly obey the live
         * sector threshold without needing inverse trig or a runtime CRT. */
        float s, c, r = h->units*LOS_ARMOR_LENGTH;
        if (index < 50) {
            s = h->threshold*((float)(index/2)/12-1);
            r += index & 1 ? width : -width;
        } else {
            u32 side = (index-50)/18, pair = (index-50)%18;
            s = side ? h->threshold : -h->threshold;
            r *= (float)(pair/2)/8;
            float squared = 1-s*s;
            __asm__("sqrtss %1, %0" : "=x"(c) : "x"(squared));
            float offset = pair & 1 ? width : -width;
            x = c*r-s*offset; y = s*r+c*offset;
            goto rotate;
        }
        float squared = 1-s*s;
        __asm__("sqrtss %1, %0" : "=x"(c) : "x"(squared));
        x = c*r; y = s*r;
rotate:;
        float world_x = x*h->forward[0]-y*h->forward[1];
        y = x*h->forward[1]+y*h->forward[0]; x = world_x;
    } else {
        u32 slot = index-(h->armor ? LOS_ARMOR_POINTS : 0);
        const los_weapon_ring *ring = &h->rings[slot/((LOS_EXTRA_SEGMENTS+1)*2)];
        u32 pair = slot%((LOS_EXTRA_SEGMENTS+1)*2);
        los_overlay_ring_direction((pair/2%LOS_EXTRA_SEGMENTS)*(LOS_OVERLAY_RING/LOS_EXTRA_SEGMENTS),&x,&y);
        float r = ring->radius+(pair & 1 ? width : -width);
        if (r < 0) r = 0;
        x *= r; y *= r;
    }
    p->position[0] = h->origin[0]+x; p->position[1] = h->origin[1]+y;
    p->state = los_ground_height(p->position[0],p->position[1],&p->position[2]) ? 1 : 3;
}

static u32 los_extras_update_candidate(los_extras_header candidate, long long start)
{
    los_extras_frame *frame = &g_los_extras_work;
    u32 tick = GetTickCount();
    int changed = !los_extras_equal(&candidate,&frame->header);
    int identity = candidate.id != frame->header.id || candidate.flags != frame->header.flags ||
        candidate.supply != frame->header.supply;
    /* A finished frame of this unit and toggle set stays on screen while its
     * replacement fills, like the detection rings' completed-sweep swap.
     * Publishing each restart's zeroed points made moving rings blink out and
     * refill. Only the producer writes the published copy, so reading it here
     * needs no lock. */
    const los_extras_header *shown = &g_los_extras_published.header;
    int retained = !identity && shown->total && shown->next == shown->total &&
        shown->id == candidate.id && shown->flags == candidate.flags && shown->supply == candidate.supply &&
        tick-shown->tick <= 250;
    /* Without a retained frame, freeze short moving previews so repeated
     * movement cannot discard every unfinished point. With one, finish the
     * replacement first: restarting it would only delay the swap. Armor is
     * always first, independently of LOS progress. */
    if (identity || (changed && (frame->header.next == frame->header.total ||
        (!retained && tick-frame->header.started >= 100 && frame->header.next >= 4))) ||
        (!changed && tick-frame->header.started >= 2000 && frame->header.next == frame->header.total)) {
        frame->header = candidate; frame->header.started = tick;
        memset(frame->points,0,frame->header.total*sizeof frame->points[0]);
    }
    u32 budget = !candidate.supply && los_input_mode() ? g_los_overlay_budget/3 : g_los_overlay_budget;
    u32 before = frame->header.next;
    for (u32 i = 0; i < 128 && frame->header.next < frame->header.total; i++) {
        long long now;
        QueryPerformanceCounter(&now);
        if (los_elapsed_us(start,now) >= budget) break;
        los_extras_sample(frame,frame->header.next++);
    }
    frame->header.tick = GetTickCount();
    if (__sync_bool_compare_and_swap(&g_los_extras_exchange,0,1)) {
        if (retained && frame->header.next < frame->header.total) {
            g_los_extras_published.header.tick = frame->header.tick;
        } else {
            los_overlay_copy(&g_los_extras_published.header,&frame->header,sizeof frame->header);
            los_overlay_copy(g_los_extras_published.points,frame->points,
                frame->header.next*sizeof frame->points[0]);
        }
        __sync_lock_release(&g_los_extras_exchange);
    }
    return frame->header.next-before;
}

static u32 los_extras_update(const u8 *shooter, long long start)
{
    los_extras_header candidate;
    if (!los_extras_prepare(&candidate,shooter,los_controls_state())) {
        g_los_extras_authorized_id = 0xFFFFFFFFu; return 0;
    }
    return los_extras_update_candidate(candidate,start);
}
