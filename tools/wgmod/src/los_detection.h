/* Detection budgets are independent of geometric LOS. BA9DF0 publishes
 * visibility+24 = descriptor.UnitStealthBonus * live cover * GD scale / noise.
 * Scanner configuration+30 is live ground OpticalStrength. All distances here
 * are native engine units; tactical conversion is performed only for widths.
 * Reference opponents are on open ground, with stock 260000-unit ground sight. */
static const float *g_los_stealth_distance_scale = (const float *)0x2026264;
static const float g_los_reference_stealth[5] = {1,1.5f,2,2.5f,3};
static const float g_los_reference_optics[6] = {40,60,80,120,170,220};

/* Stock UI text palette: Poor/Bad red, Medium orange, Good/Very Good green,
 * Exceptional cyan-blue. Stored as the mesh's ARGB, not UI RGBA. */
static u32 los_detection_colour(u32 mode, u32 index)
{
    static const u32 stealth[5] = {0xFFFF5454u,0xFFFFA845u,0xFF7FFF75u,0xFF7FFF75u,0xFF75FFFFu};
    static const u32 optics[6] = {0xFFFF5454u,0xFFFF5454u,0xFFFFA845u,0xFF7FFF75u,0xFF7FFF75u,0xFF75FFFFu};
    return mode == LOS_MODE_EXPOSURE ? optics[index] : stealth[index];
}

static int los_detection_prepare(los_detection_profile *out, u32 mode, const u8 *unit,
                                  los_ground_context *ground)
{
    memset(out,0,sizeof *out);
    out->mode = mode;
    float scale = *g_los_stealth_distance_scale, visibility = 0;
    if (!los_finite(scale) || scale <= 0) return 0;
    if (mode == LOS_MODE_EXPOSURE) {
        /* Unit+140 is the visibility module, also used at BB0DCE. No write or
         * recomputation: read the simulation's current cover/noise result. */
        const u8 *module = (const u8 *)(*(u32 *)(unit+0x140) & ~3u);
        if (!heap_ptr(module)) return 0;
        visibility = *(const float *)(module+0x24);
        if (!los_finite(visibility) || visibility <= 0) return 0;
        ground->range = g_los_reference_ground_sight;
        out->count = 6;
    } else {
        if (!los_finite(ground->optical_strength) || ground->optical_strength < 0) return 0;
        if (ground->optical_strength == 0) {
            /* No ground optics (AS532 Cougar transports): it spots nothing itself,
             * so there are no rings, but the hidden-ground grid still shows its
             * line of sight out to the live sight limit. */
            out->sight = ground->range;
            return los_finite(out->sight) && out->sight > 0;
        }
        out->count = 5;
    }
    for (u32 i = 0; i < out->count; i++) {
        float range = mode == LOS_MODE_EXPOSURE ? g_los_reference_optics[i]/visibility :
            ground->optical_strength/(g_los_reference_stealth[i]*scale);
        if (!los_finite(range)) return 0;
        if (range > ground->range) range = ground->range;
        if (range < *g_los_overlay_minimum_range) range = *g_los_overlay_minimum_range;
        out->ranges[i] = range;
    }
    return 1;
}

static int los_detection_equal(const los_detection_profile *a, const los_detection_profile *b)
{
    if (a->mode != b->mode || a->count != b->count) return 0;
    if (!a->count) return los_close(a->sight,b->sight,los_units_per_metre());
    /* Refresh even when only an inner ring changes; the outer sight cap can
     * stay constant when optics or cover changes. */
    for (u32 i = 0; i < a->count; i++) if (!los_close(a->ranges[i],b->ranges[i],los_units_per_metre())) return 0;
    return 1;
}

static float los_detection_radius(const los_detection_profile *profile)
{
    float radius = profile->count ? 0 : profile->sight;
    for (u32 i = 0; i < profile->count; i++)
        if (profile->ranges[i] > radius) radius = profile->ranges[i];
    return radius;
}

static const char *los_detection_label(u32 mode, u32 index)
{
    static const char *const stealth[5] = {"Poor","Medium","Good","Very Good","Exceptional"};
    static const char *const optics[6] = {"Bad","Poor","Medium","Good","Very Good","Exceptional"};
    return mode == LOS_MODE_EXPOSURE ? optics[index] : stealth[index];
}
