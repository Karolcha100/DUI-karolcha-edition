/* Fire Pos. replaces a garrison's centre with a district firing position before
 * B3B860 (B3A080..B3A358). Keep copied coordinates only, including across sweeps. */
typedef void (__attribute__((cdecl)) *fn_los_district_points)(u32, void *, void *, int);
static fn_los_district_points g_los_district_points = (fn_los_district_points)0xC824B0;
static fn_los_cleanup g_los_district_points_cleanup = (fn_los_cleanup)0xB388F0;

static int los_garrison_prepare(los_garrison *out, u32 id)
{
    memset(out,0,sizeof *out);
    out->district = 0xFFFFFFFFu;
    if (!mapped_ptr(*g_los_module_descriptor,0x1A8)) return 1;
    /* LinkToDistrict module key: B3A148; +10 == -1 means outside a district. */
    u32 key = *(u32 *)((u8 *)*g_los_module_descriptor+0x1A4);
    if (key >= 4096) return 1;
    void *table = (void *)g_los_module_tables[key];
    if (!heap_ptr(table)) return 1;
    u32 view[2] = {0,0};
    ((fn_los_table)((u32 *)*(u32 *)table)[0x3C/4])(table,view,0);
    u32 index = id & 0xFFFF;
    if (!view[0] || index >= view[1] || !mapped_ptr((const u32 *)view[0]+index,4)) return 1;
    const u8 *link = (const u8 *)((const u32 *)view[0])[index];
    if (!mapped_ptr(link,0x14) || *(const u32 *)(link+0x10) == 0xFFFFFFFFu) return 1;
    const u8 *descriptor = (const u8 *)*(const u32 *)(link+4);
    if (!mapped_ptr(descriptor,0x24)) return 0;
    out->district = *(const u32 *)(link+0x10);
    /* C824B0 filters unavailable/destroyed positions. Its vector has 20-byte
     * entries: XYZ, flags, gfxID. B3A2ED adds the link descriptor's +18 offset. */
    u32 points[4] = {0,0,0,0};
    g_los_district_points(out->district,points,0,0);
    int valid = points[3] && points[3] <= LOS_GARRISON_MAX_POINTS && heap_ptr((void *)points[2]);
    if (valid) {
        const float *data = (const float *)points[2];
        out->count = points[3];
        for (u32 i = 0; i < out->count; i++) for (u32 axis = 0; axis < 3; axis++) {
            float v = data[i*5+axis] + ((const float *)(descriptor+0x18))[axis];
            out->eye[i][axis] = v;
            if (!los_finite(v)) valid = 0;
        }
    }
    g_los_district_points_cleanup(points);
    return valid;
}

static const float *los_ground_eye(const los_ground_context *ground,
                                   const float *endpoint, const float *offset)
{
    const float *eye = ground->eye;
    float nearest = 0;
    /* Try the nearest horizontal position first to make clear samples cheap.
     * A blocked ray must still be checked from the other district positions. */
    for (u32 i = 0; i < ground->garrison.count; i++) {
        const float *candidate = ground->garrison.eye[i];
        float dx = endpoint[0]+offset[0]-candidate[0], dy = endpoint[1]+offset[1]-candidate[1];
        float squared = dx*dx+dy*dy;
        if (!i || squared < nearest) { nearest = squared; eye = candidate; }
    }
    return eye;
}

static int los_garrison_equal(const los_garrison *a, const los_garrison *b)
{
    if (a->district != b->district || a->count != b->count) return 0;
    for (u32 i = 0; i < a->count; i++) for (u32 axis = 0; axis < 3; axis++)
        if (a->eye[i][axis] != b->eye[i][axis]) return 0;
    return 1;
}
