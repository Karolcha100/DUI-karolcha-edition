/* Runs after the original cursor feedback, on the existing IA/query thread.
 * Snapshots retained between chunks contain values only; live spatial/optics
 * pointers are reacquired on every callback and never cross into rendering. */
static float g_los_sweep_snapshot[13], g_los_motion_position[3];
static float g_los_sweep_forest, g_los_sweep_range;
static u32 g_los_motion_id = 0xFFFFFFFFu, g_los_motion_tick;
static int g_los_retain_detail;
static void los_update(void *cursor)
{
    g_los_authorized_id = 0xFFFFFFFFu;
    g_los_extras_authorized_id = 0xFFFFFFFFu;
    u8 *c = cursor;
    u8 *selected = (u8 *)*(u32 *)(c+0x3C);
    u32 mode = los_input_mode();
    if (!los_input_active()) {
        los_overlay_clear(); g_los_motion_id = 0xFFFFFFFFu; return;
    }
    los_log_once(LOS_DIAG_ALT,"wgmod: LOS Alt detected on query thread\n");
    if (!c[0x70]) {
        los_log_once(LOS_DIAG_INACTIVE,"wgmod: LOS waiting: cursor active flag is zero while Alt held\n");
        los_overlay_clear(); g_los_motion_id = 0xFFFFFFFFu; return;
    }
    if (!heap_ptr(selected) || *(u32 *)(selected+0x30) != 1 ||
        !heap_ptr((void *)*(u32 *)(selected+0x2C))) {
        los_log_once(LOS_DIAG_SELECTION,"wgmod: LOS waiting: cursor selection is not exactly one unit while Alt held\n");
        los_overlay_clear(); g_los_motion_id = 0xFFFFFFFFu; return;
    }
    void *shooter = (void *)*(u32 *)*(u32 *)(selected+0x2C);
    if (!heap_ptr(shooter)) { los_overlay_clear(); return; }
    if (!los_selection_identified(shooter)) {
        los_log_once(LOS_DIAG_IDENTIFICATION,"wgmod: LOS unavailable: selected unit is not identified by the viewing team\n");
        los_overlay_clear(); g_los_motion_id = 0xFFFFFFFFu; return;
    }
    g_los_authorized_id = *(u32 *)((u8 *)shooter+0x20);
    g_los_extras_authorized_id = g_los_authorized_id;
    los_log_once(LOS_DIAG_SELECTED,"wgmod: LOS single unit accepted\n");
    long long start = 0, end = 0;
    QueryPerformanceCounter(&start);
    u32 extra_slots = los_extras_update(shooter,start);
    if (!mode) { los_overlay_clear(); g_los_motion_id = 0xFFFFFFFFu; return; }
    los_ground_context ground;
    if (!(los_units_per_metre() > 0) || !los_ground_prepare(&ground,shooter,0,mode)) {
        los_overlay_reject("no ground/helicopter sight module"); return;
    }
    los_detection_profile detection;
    if (!los_detection_prepare(&detection,mode,shooter,&ground)) {
        los_overlay_reject("no valid ground optics/stealth values"); return;
    }
    los_log_once(LOS_DIAG_QUERY,"wgmod: LOS ground sight ready; sampling terrain\n");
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
    float radius = los_detection_radius(&detection);
    u32 cells = g_los_overlay_cells;
    if (moving) {
        /* A power-of-two moving grid always has a small initial lattice, even
         * when the configured dense grid has no useful power-of-two divisor. */
        cells = 16;
        while (cells*2 <= g_los_overlay_cells) cells *= 2;
    }
    los_overlay_frame *frame = &g_los_overlay_work;
    float tolerance = moving ? radius/4 : units;
    /* Finish the bounded moving preview before adopting small live optics or
     * altitude changes. Restarting every metre can starve a climbing helicopter. */
    int defer_changes = moving && frame->header.adaptive && !frame->header.complete;
    int restart = !frame->header.active || frame->header.shooter_id != unit.id ||
        frame->header.detection.mode != detection.mode ||
        (!defer_changes && !los_detection_equal(&frame->header.detection,&detection)) ||
        frame->header.cells != cells || frame->header.adaptive != (u32)moving ||
        frame->header.units_per_metre != units ||
        tick-g_los_overlay_last_query_tick > 2000 ||
        !los_close(g_los_sweep_range,ground.range,moving ? radius/4 : units) ||
        !los_close(frame->header.radius,radius,moving ? radius/4 : units);
    for (u32 i = 0; i < 3; i++)
        if (!los_close(frame->header.eye[i],ground.eye[i],tolerance)) restart = 1;
    int refresh = !restart && frame->header.complete && !moving &&
        tick-g_los_overlay_done_tick >= 2000;
    if (frame->header.complete && (moving || refresh)) restart = 1;
    if (restart) {
        /* Retain the last mesh of this unit during resampling. Never translate
         * terrain vertices: all published XYZ remain at actual terrain positions. */
        int retain = same_unit && frame->header.active &&
            frame->header.detection.mode == detection.mode &&
            (moving || los_detection_equal(&frame->header.detection,&detection)) &&
            frame->header.shooter_id == unit.id && tick-g_los_overlay_last_query_tick < 2000;
        /* Retain nearby finished stationary detail during resampling. Large
         * changes favor a fresh preview. Only the producer writes the header. */
        const los_overlay_header *published = &g_los_overlay_published.header;
        g_los_retain_detail = retain && published->complete && published->cells == cells &&
            published->units_per_metre == units && los_close(published->radius,radius,units*25);
        for (u32 i = 0; i < 3; i++)
            if (!los_close(published->eye[i],ground.eye[i],radius/16)) g_los_retain_detail = 0;
        /* While moving, keep the last finished sweep on screen until the next
         * one finishes, like WARNO's completed-result swap. Publishing every
         * coarse preview over it made the overlay alternate between two
         * resolutions each sweep. Only a first sweep (nothing finished to keep)
         * publishes its preview immediately. */
        if (moving) g_los_retain_detail = retain && published->active && published->complete &&
            published->shooter_id == unit.id && published->detection.mode == detection.mode &&
            published->units_per_metre == units;
        los_overlay_begin(&unit,ground.snapshot,radius,cells,tick,!retain,&detection);
        frame->header.adaptive = moving;
        if (moving) los_adaptive_begin(frame);
        memcpy(g_los_sweep_snapshot,ground.snapshot,sizeof g_los_sweep_snapshot);
        g_los_sweep_forest = ground.forest;
        g_los_sweep_range = ground.range;
    }
    g_los_overlay_last_query_tick = tick;
    if (frame->header.complete) { los_overlay_publish(tick,0); return; }
    /* Freeze the sight point for a coherent sweep, even across movement chunks.
     * These copied values contain no engine pointer. Live context pointers remain local. */
    memcpy(ground.snapshot,g_los_sweep_snapshot,sizeof ground.snapshot);
    ground.forest = g_los_sweep_forest;
    memcpy(ground.eye,frame->header.eye,sizeof ground.eye);
    /* Optics caps the sampled disk, not the engine's forest-cost budget. */
    ground.range = g_los_sweep_range;
    u32 count = los_overlay_point_count(frame);
    u32 ring_points = los_overlay_ring_points(frame);
    u32 decorations = los_overlay_decoration_points(frame);
    u32 total = count+decorations;
    u32 preview = cells/los_overlay_frame_stride(frame);
    u32 coarse_end = decorations+(preview+1)*(preview+1);
    int had_preview = frame->header.next >= coarse_end;
    for (u32 i = 0; i < 512-extra_slots && !frame->header.complete; i++) {
        /* Give transitions one fifth of the slots while the lattice grows;
         * after sampling, finish them within the same callback/time limits. */
        if (frame->header.edge_next < frame->header.edge_count && (frame->header.sampled || i%5 == 4))
            los_contour_sample(frame,&ground);
        else if (!frame->header.sampled) {
            u32 slot = frame->header.next++;
            if (moving && slot >= coarse_end)
                frame->header.sampled = los_adaptive_sample(frame,&ground);
            else {
                u32 index = slot < decorations ? count+slot :
                    los_overlay_grid_index_stride(cells,slot-decorations,los_overlay_frame_stride(frame));
                los_overlay_sample(frame,index,&ground);
                frame->header.sampled = moving ? frame->header.next == coarse_end &&
                    g_los_adaptive_head == g_los_adaptive_tail : frame->header.next == total;
            }
        }
        frame->header.complete = frame->header.sampled && frame->header.edge_next == frame->header.edge_count;
        QueryPerformanceCounter(&end);
        if (los_elapsed_us(start,end) >= g_los_overlay_budget) break;
    }
    tick = GetTickCount();
    if (g_los_profile) {
        QueryPerformanceCounter(&end);
        u32 elapsed = los_elapsed_us(start,end);
        g_los_profile_query.chunks++;
        if (elapsed > g_los_profile_query.max_chunk_us) g_los_profile_query.max_chunk_us = elapsed;
        if (!had_preview && frame->header.next >= coarse_end)
            g_los_profile_query.preview_ms = tick-frame->header.started_tick;
        g_los_profile_query.edges = frame->header.edge_count;
        g_los_profile_query.overflow = frame->header.edge_overflow;
    }
    /* Spend at most 100ms refining a moving snapshot once its preview exists.
     * Slow engine calls can delay that preview, but cannot cause endless
     * refinement of a sight point the helicopter has already left behind. */
    if (moving && frame->header.next >= coarse_end && tick-frame->header.started_tick >= 100)
        frame->header.complete = 1;
    if (frame->header.next >= ring_points && !(g_los_diagnostics & (1u << LOS_DIAG_RING))) {
        u32 surfaces = 0;
        for (u32 i = 0; i < ring_points; i++) surfaces += frame->ring[i].state == 1;
        los_log_once(LOS_DIAG_RING,surfaces ? "wgmod: LOS ring terrain samples found\n" :
            "wgmod: LOS waiting: all ring terrain rays missed or returned invalid coordinates\n");
    }
    if (frame->header.complete) g_los_overlay_done_tick = tick;
    /* Stationary refreshes retain finished detail. Moving sweeps replace it
     * with the first usable preview and force that publication immediately. */
    if (frame->header.complete || (!g_los_retain_detail && frame->header.next >= coarse_end))
        los_overlay_publish(tick,frame->header.complete || (moving && !had_preview));
    else los_overlay_keep_alive(tick);
    if (frame->header.next >= coarse_end)
        los_profile_report(frame->header.complete ? "query-complete" : "query-preview",&g_los_profile_query,
                           tick-frame->header.started_tick,&g_los_profile_query_log_tick);
}
