/* Turns finished sweeps into quads on a thread of its own.
 *
 * That takes 5 to 15 ms with a 25 m grid, for every new sweep, and the render thread used to do it between two frames: ten
 * or twenty hitches a second. It only needs copies: the published sweep and the settings. So the render thread asks for a
 * recording, keeps drawing the last one, and switches when the next is ready. Two buffers: one is drawn while the other is
 * filled. Nothing here calls the game. Without the thread (tests, or it cannot be made) los_render_overlay does as before. */

typedef struct {
    los_record_key key;
    u32 count, wider;
    los_overlay_header header;
    los_overlay_point labels[LOS_OVERLAY_MAX_RINGS*4];
} los_built;
static los_built g_los_built[2];
static volatile u32 g_los_front;           /* the buffer to draw, +1; 0 none yet */
static volatile u32 g_los_reading;         /* the buffer being drawn, +1 */
static volatile u32 g_los_building;        /* asked for and not finished */
static volatile struct { u32 mode; int mesh, rings; } g_los_wanted;
static HANDLE g_los_builder_event;
static int g_los_builder_tried;

/* Builder thread. The render thread asks again next frame when this gives up. */
static void los_build(void)
{
    if (!__sync_bool_compare_and_swap(&g_los_overlay_exchange,0,1)) return;
    if (g_los_overlay_render.header.sequence != g_los_overlay_published.header.sequence)
        los_overlay_copy_frame(&g_los_overlay_render,&g_los_overlay_published);
    __sync_lock_release(&g_los_overlay_exchange);
    const los_overlay_frame *frame = &g_los_overlay_render;
    if (!frame->header.active) return;
    u32 back = g_los_front == 1 ? 1 : 0, spins = 0;
    while (g_los_reading == back+1) { if (++spins > 100000000) return; __asm__ volatile("pause"); }
    u32 made = g_los_record.tick;
    int valid = g_los_record.valid;
    los_built *b = &g_los_built[back];
    /* A recording goes into the buffer not shown; should none be due, the shown one stays. */
    los_recorded_quad *was = g_los_recorded;
    float (*boxes)[2][3] = g_los_record_box;
    g_los_recorded = g_los_recorded_store[back]; g_los_record_box = g_los_record_box_store[back];
    u32 before = g_los_record.count;
    g_los_record.count = 0xFFFFFFFFu;
    long long start = los_profile_begin();
    u32 mode = g_los_wanted.mode;
    int mesh = g_los_wanted.mesh && frame->header.mesh, rings = g_los_wanted.rings;
    los_record_update(frame,mode,mesh,rings);
    if (g_los_record.count == 0xFFFFFFFFu) {   /* nothing due */
        g_los_recorded = was; g_los_record_box = boxes; g_los_record.count = before; (void)made; (void)valid; return;
    }
    /* A grid too dense for the buffer (it holds what 25 m over the largest view needs) is drawn twice as wide. */
    b->wider = 1;
    while (g_los_record.overflow && g_los_grid_wider < 16) {
        g_los_grid_wider *= 2; g_los_record.valid = 0; b->wider = g_los_grid_wider;
        los_record_update(frame,mode,mesh,rings);
    }
    g_los_grid_wider = 1;
    los_profile_end(start,&g_los_profile_render.mesh_us,0);
    b->key = g_los_record.key; b->count = g_los_record.count; b->header = frame->header;
    memcpy(b->labels,frame->labels,sizeof b->labels);
    __sync_synchronize();
    g_los_front = back+1;
}

static u32 WINAPI los_builder_main(void *unused)
{
    (void)unused;
    for (;;) {
        WaitForSingleObject(g_los_builder_event,0xFFFFFFFFu);
        WG_GUARD(WF_LOS) { los_build(); }
        if (g_los_record.on == GetCurrentThreadId()) { g_los_record.on = 0; g_los_record.valid = 0; g_los_grid_joining = 0; g_los_grid_wider = 1; }
        __sync_lock_release(&g_los_building);
    }
    return 0;
}

/* Starts the thread when the overlay is first drawn. */
static int los_builder_ready(void)
{
    if (g_los_builder_tried) return g_los_builder;
    g_los_builder_tried = 1;
    g_los_builder_event = CreateEventA(0,0,0,0);
    HANDLE thread = g_los_builder_event ? CreateThread(0,0,los_builder_main,0,0,0) : 0;
    g_los_builder = thread != 0;
    if (thread) CloseHandle(thread);
    log_s(g_los_builder ? "dui: LOS mesh built on its own thread\n" : "dui: LOS mesh built while drawing (no thread)\n");
    return g_los_builder;
}

/* Render thread, with the render lock: draws the newest recording that is still wanted and asks for the next. */
static void los_render_built(void *batch)
{
    static los_overlay_header live;
    static los_overlay_point labels[LOS_OVERLAY_MAX_RINGS*4];
    static los_overlay_frame drawn;      /* its header, rings and labels alone are used */
    if (__sync_bool_compare_and_swap(&g_los_overlay_exchange,0,1)) {
        if (live.sequence != g_los_overlay_published.header.sequence || !drawn.header.active) {
            drawn.header = g_los_overlay_published.header;
            memcpy(drawn.ring,g_los_overlay_published.ring,los_overlay_ring_points(&g_los_overlay_published)*sizeof drawn.ring[0]);
        }
        live = g_los_overlay_published.header;
        memcpy(labels,g_los_overlay_published.labels,sizeof labels);
        __sync_lock_release(&g_los_overlay_exchange);
    }
    u32 mode = los_input_mode();
    if (mode && live.shooter_id == LOS_CURSOR_ID) mode = LOS_MODE_SPOTTING;
    if (!live.active || live.shooter_id != g_los_authorized_id || live.detection.mode != mode || GetTickCount()-live.tick > 2000) return;
    u32 controls = los_layers(), front;
    int smooth = (controls & LOS_CONTROL_MESH) && los_smooth_shown(live.shooter_id);
    if (smooth) {
        do { front = g_sm_front; g_sm_reading = front; __sync_synchronize(); } while (front != g_sm_front);
        const los_smooth_picture *p = front ? &g_sm_picture[front-1] : 0;
        if (p && p->id == live.shooter_id && p->mode == mode) los_record_replay(batch,p->quad,p->box,p->count);
        g_sm_reading = 0;
    }
    int mesh = (controls & LOS_CONTROL_MESH) && live.mesh, rings = (controls & (LOS_CONTROL_OPTICS | LOS_CONTROL_STEALTH)) != 0 || ((mesh || smooth) && los_detection_lone(&live.detection));
    los_log_once(LOS_DIAG_FRAME,"dui: LOS render received active frame\n");
    los_record_key key;
    los_record_key_of(&key,&live,mode,mesh,0);       /* the rings are drawn below */
    /* Claim the front buffer; a switch in between makes it claim again. */
    do { front = g_los_front; g_los_reading = front; __sync_synchronize(); } while (front != g_los_front);
    const los_built *b = front ? &g_los_built[front-1] : 0;
    if ((!b || memcmp(&b->key,&key,sizeof key)) && __sync_bool_compare_and_swap(&g_los_building,0,1)) {
        g_los_wanted.mode = mode; g_los_wanted.mesh = mesh; g_los_wanted.rings = 0;
        SetEvent(g_los_builder_event);
    }
    if (b && b->key.shooter == key.shooter && b->key.mode == mode && b->key.mesh == key.mesh && b->key.rings == key.rings) {
        los_record_replay(batch,g_los_recorded_store[front-1],g_los_record_box_store[front-1],b->count);
        if (!b->count && b->header.next >= los_overlay_ring_points(&drawn))
            los_log_once(LOS_DIAG_EMPTY,"dui: LOS waiting: sampled mesh contains no drawable surfaces\n");
        g_los_profile_render.chunks++;
        if (g_los_profile && GetTickCount()-g_los_profile_render_log_tick >= 1000) {
            los_profile_report("render",&g_los_profile_render,GetTickCount()-b->header.started_tick,&g_los_profile_render_log_tick);
            memset(&g_los_profile_render,0,sizeof g_los_profile_render);
        }
    }
    g_los_reading = 0;
    u32 quads = 0;
    memcpy(drawn.labels,labels,sizeof drawn.labels);
    int ok = !rings || los_overlay_draw_rings(batch,&drawn,&quads);
    if (ok) ok = los_overlay_draw_marker(batch,&drawn,&quads);
    if (ok && quads) los_overlay_flush(batch,quads);
}
