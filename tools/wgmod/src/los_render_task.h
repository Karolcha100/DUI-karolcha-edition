/* One independently owned task per tactical-feedback proxy. Registration/removal
 * happen in the same UI lifecycle as the game's original line task. The task owns
 * no IA object, resource, renderer or gfx pointer; +40 is its owning UI proxy. */
typedef void (THISCALL *fn_los_proxy_update)(void *);
typedef void *(THISCALL *fn_los_proxy_destroy)(void *, u32);
typedef void *(__attribute__((cdecl)) *fn_los_task_allocate)(u32);
typedef void *(THISCALL *fn_los_task_construct)(void *);
typedef void (THISCALL *fn_los_task_register)(void *, void *, int);
typedef void (THISCALL *fn_los_task_reschedule)(void *, u32);
typedef void *(THISCALL *fn_los_task_destroy)(void *, u32);
static fn_los_proxy_update orig_los_proxy_update;
static fn_los_proxy_destroy orig_los_proxy_destroy;
static fn_los_task_allocate g_los_task_allocate = (fn_los_task_allocate)0x1304F50;
static fn_los_task_construct g_los_task_construct = (fn_los_task_construct)0x588D00;
static fn_los_task_register g_los_task_register = (fn_los_task_register)0x58D630;
static fn_los_task_reschedule g_los_task_reschedule = (fn_los_task_reschedule)0x58E490;
static fn_los_task_destroy g_los_task_destroy = (fn_los_task_destroy)0x1305390;
static void **g_los_task_manager = (void **)0x2044658;
typedef struct { void *proxy, *task; } los_owned_task;
static los_owned_task g_los_owned_tasks[4];
static u32 g_los_task_vtable[3];

/* Whether task is the first this frame to draw into batch. Every tactical-feedback proxy has a task, in a match there are
 * two, and both reach the same batch. A frame starts when its first task comes round again. */
static struct { const void *first, *batch[4]; u32 n, tasks, skipped, tick; } g_los_frame;
static int los_first_task(const void *task, const void *batch)
{
    u32 now = GetTickCount();
    if (task == g_los_frame.first || !g_los_frame.first || now-g_los_frame.tick > 100) {
        static u32 said = ~0u;
        u32 seen = g_los_frame.tasks << 4 | g_los_frame.skipped;
        if (g_los_frame.first && now-g_los_frame.tick <= 100 && seen != said && g_los_frame.tasks) {
            static u32 lines;
            said = seen;
            if (lines++ < 6) {
                sbuf b = SBUF(120);
                sb_s(&b,"dui: LOS render: tasks a frame "); sb_u(&b,g_los_frame.tasks); sb_s(&b,", over a batch already drawn "); sb_u(&b,g_los_frame.skipped);
                sb_log(&b);
            }
        }
        g_los_drawn_twice = g_los_frame.skipped != 0;
        g_los_frame.first = task; g_los_frame.n = g_los_frame.tasks = g_los_frame.skipped = 0;
    }
    g_los_frame.tick = now; g_los_frame.tasks++;
    for (u32 i = 0; i < g_los_frame.n; i++) if (g_los_frame.batch[i] == batch) { g_los_frame.skipped++; return 0; }
    if (g_los_frame.n < 4) g_los_frame.batch[g_los_frame.n++] = batch;
    return 1;
}

/* What a frame's drawing takes, evened out over some seconds, for the options page; two lines of it in dui.log now and then. */
static float g_los_load_us;
static u32 g_los_load_sum, g_los_load_n;      /* the benchmark's (selftest.h) */
static void los_load_note(u32 us) { g_los_load_sum += us; g_los_load_n++; g_los_load_us = g_los_load_us > 0 ? g_los_load_us+((float)us-g_los_load_us)*.004f : (float)us+.1f; }

static void THISCALL los_overlay_task_render(void *task)
{
    /* Registration queues one execution. Match 1308B2E..1308B37: reschedule
     * for the next frame BEFORE any early return, including when Alt is up. */
    g_los_task_reschedule(task,1);
    los_log_once(LOS_DIAG_RENDER,"dui: LOS render callback reached\n");
    if (!g_los_overlay) return;
    u8 *proxy = (u8 *)*(u32 *)((u8 *)task+0x40);
    /* Like the original renderer, resources are borrowed only within the owner's
     * callback. The owner's deleting destructor removes this task before teardown. */
    u8 *resources = (u8 *)*(u32 *)(proxy+0x98);
    u8 *resource = resources ? (u8 *)*(u32 *)(resources+0x10) : 0;
    void *batch = resource ? (void *)*(u32 *)(resource+0x2C) : 0;
    if (batch && !los_first_task(task,batch)) return;
    /* Order lines show without Alt; they share the batch and the render lock. */
    long long start = 0, end = 0;
    QueryPerformanceCounter(&start);
    if (batch) od_render(batch);   /* guards its own steps */
    if (!los_tool_active()) { QueryPerformanceCounter(&end); los_load_note(los_elapsed_us(start,end)); return; }
    los_log_once(LOS_DIAG_RENDER_ALT,"dui: LOS Alt detected on render thread\n");
    /* Each draw takes the render-busy flag inside (a registered lock word: a fault releases it). */
    if (batch) {
        WG_GUARD(WF_LOS) { los_render_overlay(batch); }
        WG_GUARD(WF_LOS) { los_render_extras(batch); }
        QueryPerformanceCounter(&end); los_load_note(los_elapsed_us(start,end));
    }
    else los_log_once(LOS_DIAG_BATCH,"dui: LOS waiting: render resource has no mesh batch\n");
}

static void THISCALL hk_los_proxy_update(void *proxy)
{
    orig_los_proxy_update(proxy);
    if (!g_los_overlay) return;
    los_log_once(LOS_DIAG_PROXY,"dui: LOS tactical proxy update reached\n");
    if (!*g_los_task_manager) {
        los_log_once(LOS_DIAG_MANAGER,"dui: LOS waiting: task manager unavailable\n"); return;
    }
    u8 *resources = (u8 *)*(u32 *)((u8 *)proxy+0x98);   /* lint: ok the proxy being updated owns its line resource */
    if (!resources || !*(u32 *)(resources+0x10)) {
        los_log_once(LOS_DIAG_RESOURCE,"dui: LOS waiting: tactical proxy has no line resource\n"); return;
    }
    los_owned_task *slot = 0;
    for (u32 i = 0; i < 4; i++) {
        if (g_los_owned_tasks[i].proxy == proxy) return;
        if (!g_los_owned_tasks[i].proxy && !slot) slot = &g_los_owned_tasks[i];
    }
    if (!slot) {
        los_log_once(LOS_DIAG_TASK_FAILED,"dui: LOS waiting: no free render task slot\n"); return;
    }
    void *task = g_los_task_allocate(0x48);
    if (!task) {
        los_log_once(LOS_DIAG_TASK_FAILED,"dui: LOS waiting: render task allocation failed\n"); return;
    }
    g_los_task_construct(task);
    *(u32 *)task = (u32)g_los_task_vtable;
    *(u32 *)((u8 *)task+0x40) = (u32)proxy;
    slot->proxy = proxy; slot->task = task;
    g_los_task_register(task,*g_los_task_manager,1);
    los_log_once(LOS_DIAG_TASK,"dui: LOS render task registered\n");
}

static void *THISCALL hk_los_proxy_destroy(void *proxy, u32 flags)
{
    for (u32 i = 0; i < 4; i++) if (g_los_owned_tasks[i].proxy == proxy) {
        void *task = g_los_owned_tasks[i].task;
        g_los_owned_tasks[i].proxy = g_los_owned_tasks[i].task = 0;
        g_los_frame.first = 0;
        g_los_task_destroy(task,1); /* Original deleting dtor unregisters, then frees 48. */
    }
    return orig_los_proxy_destroy(proxy,flags);
}

static void install_los_render_task(void)
{
    if (!g_los_overlay) return;
    /* These two hooks preserve original ownership, even when Alt is never pressed. */
    static const u8 update[6] = {0x83,0xEC,0x08,0x56,0x8B,0xF1};
    static const u8 destroy[5] = {0x55,0x8B,0xEC,0x6A,0xFF};
    g_los_task_vtable[0] = 0x1305390;
    g_los_task_vtable[1] = 0x51BC20;
    g_los_task_vtable[2] = (u32)los_overlay_task_render;
    orig_los_proxy_destroy = (fn_los_proxy_destroy)hook(0x1305750,destroy,5,(void *)hk_los_proxy_destroy);
    if (!orig_los_proxy_destroy) { g_los_overlay = 0; return; }
    orig_los_proxy_update = (fn_los_proxy_update)hook(0x130AA30,update,6,(void *)hk_los_proxy_update);
    if (!orig_los_proxy_update) { g_los_overlay = 0; return; }
    log_s("dui: independent LOS rendering enabled\n");
}
