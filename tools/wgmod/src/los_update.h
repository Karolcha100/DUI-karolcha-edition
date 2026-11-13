/* Runs after the original cursor feedback, on the existing IA/query thread.
 * Snapshots retained between chunks contain values only; live spatial/optics
 * pointers are reacquired on every callback and never cross into rendering. */
static float g_los_sweep_snapshot[13], g_los_motion_position[3];
static float g_los_sweep_forest;
static u32 g_los_motion_id = 0xFFFFFFFFu, g_los_motion_tick;
static void los_update(void *cursor)
{
    u8 *c = cursor;
    u8 *selected = (u8 *)*(u32 *)(c+0x3C);
    if (!c[0x70] || !(g_los_key_state(0x12)&0x8000) || !heap_ptr(selected) ||
        *(u32 *)(selected+0x30) != 1 || !heap_ptr((void *)*(u32 *)(selected+0x2C))) {
        los_overlay_clear(); g_los_motion_id = 0xFFFFFFFFu; return;
    }
    void *shooter = (void *)*(u32 *)*(u32 *)(selected+0x2C);
    if (!heap_ptr(shooter)) { los_overlay_clear(); return; }
    long long start = 0, end = 0;
    QueryPerformanceCounter(&start);
    los_ground_context ground;
    if (!(los_units_per_metre() > 0) || !los_ground_prepare(&ground,shooter,0)) {
        los_overlay_reject("no ground/helicopter sight module"); return;
    }
    los_unit unit;
    los_capture_unit(&unit,shooter,ground.snapshot);
    u32 tick = GetTickCount();
    float units = los_units_per_metre();
    int same_unit = g_los_motion_id == unit.id;
    int moved = 0;
    if (same_unit) for (u32 i = 0; i < 3; i++)
        if (!los_close(g_los_motion_position[i],ground.snapshot[i],units*0.1f)) moved = 1;
    if (moved) g_los_motion_tick = tick;
    if (!same_unit) g_los_motion_tick = tick-1000;
    if (moved || !same_unit) memcpy(g_los_motion_position,ground.snapshot,sizeof g_los_motion_position);
    g_los_motion_id = unit.id;
    int moving = tick-g_los_motion_tick < 400;
    u32 cells = moving && g_los_overlay_cells > 64 ? 64 : g_los_overlay_cells;
    los_overlay_frame *frame = &g_los_overlay_work;
    float tolerance = moving ? ground.range/16 : units;
    int restart = !frame->header.active || frame->header.shooter_id != unit.id ||
        frame->header.cells != cells || frame->header.units_per_metre != units ||
        tick-g_los_overlay_last_query_tick > 2000 ||
        !los_close(frame->header.radius,ground.range,moving ? units*25 : units);
    for (u32 i = 0; i < 3; i++)
        if (!los_close(frame->header.eye[i],ground.eye[i],tolerance)) restart = 1;
    if (frame->header.complete && (moving || tick-g_los_overlay_done_tick >= 2000)) restart = 1;
    if (restart) {
        /* Retain the last mesh of this unit during resampling. Never translate
         * terrain vertices: all published XYZ remain at actual terrain positions. */
        int retain = same_unit && frame->header.active &&
            frame->header.shooter_id == unit.id && tick-g_los_overlay_last_query_tick < 2000;
        los_overlay_begin(&unit,ground.snapshot,ground.range,cells,tick,!retain);
        memcpy(g_los_sweep_snapshot,ground.snapshot,sizeof g_los_sweep_snapshot);
        g_los_sweep_forest = ground.forest;
    }
    g_los_overlay_last_query_tick = tick;
    if (frame->header.complete) { los_overlay_publish(tick,0); return; }
    /* Freeze the sight point for a coherent sweep, even across movement chunks.
     * These copied values contain no engine pointer. Live context pointers remain local. */
    memcpy(ground.snapshot,g_los_sweep_snapshot,sizeof ground.snapshot);
    ground.forest = g_los_sweep_forest;
    memcpy(ground.eye,frame->header.eye,sizeof ground.eye);
    ground.range = frame->header.radius;
    u32 count = los_overlay_point_count(frame);
    u32 total = count+LOS_OVERLAY_RING*2;
    for (u32 i = 0; i < 512 && frame->header.next < total; i++) {
        u32 slot = frame->header.next++;
        u32 index = slot < LOS_OVERLAY_RING*2 ? count+slot :
            los_overlay_grid_index(frame->header.cells,slot-LOS_OVERLAY_RING*2);
        los_overlay_sample(frame,index,&ground);
        QueryPerformanceCounter(&end);
        if (los_elapsed_us(start,end) >= g_los_overlay_budget) break;
    }
    tick = GetTickCount();
    if (frame->header.next == total) {
        frame->header.complete = 1; g_los_overlay_done_tick = tick;
    }
    u32 preview = cells/los_overlay_coarse_stride(cells);
    /* Keep a previous sweep until a complete coarse disk is available. */
    if (frame->header.next >= LOS_OVERLAY_RING*2+(preview+1)*(preview+1))
        los_overlay_publish(tick,frame->header.complete);
}
