/* The DEV tab's buttons and lines, and what the battle's screen shows for it: frame times and the sync code. The rows are in
 * settings_layout.h, the tests and the benchmark in selftest.h, the deck in deck.h, the computer's data in sysinfo.h. UI thread. */
#ifndef WGMOD_DEV_H
#define WGMOD_DEV_H

static int g_dv_copied;         /* 1: the deck is on the clipboard, -1: refused */
static int g_dv_written;        /* 1: dui-system.txt is there, -1: could not be written */

static void dv_put(int k, const char *say, int can, int lit) { eq_copy(g_dv_say[k],say,sizeof g_dv_say[k]); g_dv_can[k] = (u8)can; g_dv_lit[k] = (u8)lit; }

/* Before the page is drawn. */
static void dv_refresh(void)
{
    static const struct { u8 button, mode; } runs[3] = {{DV_SELFTEST,TS_QUICK},{DV_ALL,TS_FULL},{DV_BENCH,TS_BENCH}};
    for (u32 i = 0; i < 3; i++) {
        int mine = g_ts.mode == runs[i].mode, armed = mine && g_ts.state == TS_ARMED, waits = mine && g_ts.state == TS_NEED;
        dv_put(runs[i].button,!g_st_battle ? "ONLY DURING A BATTLE" : waits ? g_ts.force ? "CLOSE THE MENU TO START" : "START WITHOUT THE REST" : armed ? "CLOSE THE MENU TO START" : "START",g_st_battle,armed || waits);
    }
    dv_put(DV_DECK,g_dv_copied > 0 ? "COPIED" : g_dv_copied ? "NO CLIPBOARD: SEE DEV-README.TXT" : "COPY THE CODE",1,0);
    dv_put(DV_SYSTEM,g_dv_sure ? "COLLECT IT? CLICK AGAIN" : g_dv_written > 0 ? "WRITTEN. AGAIN?" : g_dv_written ? "COULD NOT BE WRITTEN" : "WRITE",1,g_dv_sure);
    for (u32 k = 0; k < DK_KINDS; k++) {
        sbuf b = {g_dk_say[k],0,sizeof g_dk_say[k]};
        sb_clear(&b);
        if (!g_st_battle) { sb_s(&b,"SHOWN DURING A BATTLE"); continue; }
        if (!g_dk.known) { sb_s(&b,g_dk_ok ? "LOOKING" : "CANNOT BE READ"); continue; }
        if (!g_dk.cards[k]) sb_s(&b,"NOT IN YOUR DECK");
        else { sb_s(&b,"IN YOUR DECK: "); sb_s(&b,g_dk.name[k][0] ? g_dk.name[k] : "YES"); if (g_dk.cards[k] > 1) { sb_s(&b," +"); sb_u(&b,g_dk.cards[k]-1); } }
        sb_s(&b,"; ON THE MAP: "); sb_u(&b,g_dk.map[k]);
    }
}

/* Text for other programs and the game's own fields. The one time the mod touches the clipboard, and only on that click. */
static int dv_copy(const char *text)
{
    typedef BOOL (WINAPI *open_fn)(HANDLE); typedef BOOL (WINAPI *plain_fn)(void); typedef HANDLE (WINAPI *set_fn)(u32, HANDLE);
    typedef HANDLE (WINAPI *window_fn)(void); typedef HANDLE (WINAPI *alloc_fn)(u32, u32); typedef void *(WINAPI *lock_fn)(HANDLE); typedef BOOL (WINAPI *unlock_fn)(HANDLE);
    open_fn open = (open_fn)si_proc("user32.dll","OpenClipboard");
    plain_fn empty = (plain_fn)si_proc("user32.dll","EmptyClipboard"), close = (plain_fn)si_proc("user32.dll","CloseClipboard");
    set_fn set = (set_fn)si_proc("user32.dll","SetClipboardData");
    window_fn window = (window_fn)si_proc("user32.dll","GetForegroundWindow");
    alloc_fn alloc = (alloc_fn)si_proc("kernel32.dll","GlobalAlloc");
    lock_fn lock = (lock_fn)si_proc("kernel32.dll","GlobalLock");
    unlock_fn unlock = (unlock_fn)si_proc("kernel32.dll","GlobalUnlock");
    if (!open || !empty || !close || !set || !window || !alloc || !lock || !unlock || !open(window())) return 0;
    u32 n = slen(text)+1;
    HANDLE block = alloc(2 /*GMEM_MOVEABLE*/,n);
    void *at = block ? lock(block) : 0;
    int done = 0;
    if (at) { memcpy(at,text,n); unlock(block); empty(); done = set(1 /*CF_TEXT*/,block) != 0; }     /* the system's from here on */
    close();
    return done;
}

static void dv_press(int button)
{
    if (button == DV_SELFTEST) ts_arm(TS_QUICK);
    else if (button == DV_ALL) ts_arm(TS_FULL);
    else if (button == DV_BENCH) ts_arm(TS_BENCH);
    else if (button == DV_DECK) g_dv_copied = dv_copy(DV_DECK_CODE) ? 1 : -1;
    else if (!g_dv_sure) g_dv_sure = 1;
    else { g_dv_sure = 0; g_dv_written = si_write() ? 1 : -1; }
}

/* ---- on the battle's screen ---- */

static struct { long long last; double sum; u32 frames; float most, fps, ms, slow; } g_dv_time;
/* The same over a minute, or ten seconds with the full log, for dui.log: whether or not it is on the screen. */
static struct { double sum; u32 frames, bin[TS_BINS]; float most; } g_dv_log;
static void dv_log_frame(float ms)
{
    u32 k = (u32)(ms*4);
    g_dv_log.sum += ms; g_dv_log.frames++; g_dv_log.bin[k < TS_BINS ? k : TS_BINS-1]++; if (ms > g_dv_log.most) g_dv_log.most = ms;
    if (g_dv_log.sum < (g_log_level == LOG_FULL ? 10000 : 60000)) return;
    u32 over = 0, slow = TS_BINS;
    while (slow > 1 && over <= g_dv_log.frames/100) over += g_dv_log.bin[--slow];
    float mean = (float)(g_dv_log.sum/g_dv_log.frames);
    sbuf b = SBUF(200);
    sb_s(&b,"dui: frames over "); sb_u(&b,(u32)(g_dv_log.sum/1000+.5)); sb_s(&b," s: FPS "); sb_f(&b,1000/mean,1); sb_s(&b,", ms avg "); sb_f(&b,mean,2);
    sb_s(&b,", slowest 1% "); sb_f(&b,(float)(slow+1)/4,2); sb_s(&b,", longest "); sb_f(&b,g_dv_log.most,1);
    sb_s(&b,"; the mod's drawing on the ground "); sb_f(&b,g_los_load_us/1000,2);
    sb_log(&b);
    static const char *const part[COST_PARTS] = {"right HUD","selection panel","LoS on the game's thread","orders and markers on the game's thread"};
    b = (sbuf)SBUF(400);
    sb_s(&b,"dui: the mod's parts, us a frame and the longest call: ");
    for (u32 i = 0; i < COST_PARTS; i++) {
        float us = g_pd_freq ? 1e6f/(float)g_pd_freq : 0;
        sb_s(&b,i ? ", " : ""); sb_s(&b,part[i]); sb_s(&b," "); sb_u(&b,(u32)((float)g_cost[i].sum*us/(float)g_dv_log.frames+.5f)); sb_s(&b,"/"); sb_u(&b,(u32)((float)g_cost[i].most*us+.5f));
    }
    sb_log(&b);
    memset(g_cost,0,sizeof g_cost);
    memset(&g_dv_log,0,sizeof g_dv_log);
}
static void dv_count(void)
{
    long long t = 0;
    QueryPerformanceCounter(&t);
    float ms = g_pd_freq && g_dv_time.last ? (float)((double)(t-g_dv_time.last)*1000/(double)g_pd_freq) : 0;
    g_dv_time.last = t;
    if (!(ms > 0)) return;
    if (g_log_level != LOG_SMALL) dv_log_frame(ms);
    g_dv_time.sum += ms; g_dv_time.frames++; if (ms > g_dv_time.most) g_dv_time.most = ms;
    if (g_dv_time.sum < 1000) return;
    g_dv_time.ms = (float)(g_dv_time.sum/g_dv_time.frames); g_dv_time.fps = 1000/g_dv_time.ms; g_dv_time.slow = g_dv_time.most;
    g_dv_time.sum = 0; g_dv_time.frames = 0; g_dv_time.most = 0;
}

static void dv_sync_text(sbuf *b)
{
    if (!g_sync_ok) { sb_s(b,"SYNC: CANNOT BE READ"); return; }
    if (!g_sync_view.code) { sb_s(b,"SYNC: THE FIRST CODE COMES WITHIN 10 SECONDS OF GAME TIME"); return; }
    sb_s(b,"SYNC "); sb_clock(b,(u32)g_sync_view.at); sb_s(b,"  "); sb_hex(b,g_sync_view.code >> 8,6);
    if (g_sync_view.different) { sb_s(b,"  NOT AS IN THE LAST BATTLE SINCE "); sb_clock(b,g_sync_view.different); }
    else if (g_sync_view.same) { sb_s(b,"  AS IN THE LAST BATTLE: "); sb_u(b,g_sync_view.same); sb_s(b," CHECKS"); }
}

static void dv_draw(const u8 *root, void *ctx)
{
    if (!ctx || (!g_dev_frames && !g_dev_sync) || !g_ts.drawer || !(g_ts.scale > 0 && g_ts.scale <= 16)) return;
    pf_load_once();
    const float *screen = (const float *)(root+0x14);
    pdraw d = {g_ts.drawer,ctx,g_ts.scale,0,0};
    const pf_size *f = pf_num(pf_pick(11*d.s));
    for (int again = 0; again < 2; again++) {
        float y = snap(4*d.s), middle = (screen[0]+screen[2])/2;
        g_pb_n = 0;
        if (g_dev_frames) {
            sbuf b = SBUF(120);
            sb_s(&b,"FPS "); sb_u(&b,(u32)(g_dv_time.fps+.5f)); sb_s(&b,"  MS "); sb_f(&b,g_dv_time.ms,1); sb_s(&b,"  LONGEST "); sb_f(&b,g_dv_time.slow,1);
            sb_s(&b,"  MOD'S DRAWING "); sb_f(&b,g_los_load_us/1000,2);
            ts_line(&d,f,b.b,middle,&y,PL_TEXT);
        }
        if (g_dev_sync) { sbuf b = SBUF(120); dv_sync_text(&b); ts_line(&d,f,b.b,middle,&y,g_sync_view.different ? PL_BAD : PL_TEXT); }
        if (!pd_submit(&d,"dev")) return;
    }
}

/* After the battle HUD's draw (rail.h); root 0: the HUD is going away. */
static void dv_hud(void *root, void *ctx)
{
    ts_hud(root,ctx);
    if (!root) { g_dk.known = 0; g_dv_time.last = 0; g_events_phase = 0; return; }
    if (g_dev_frames || g_log_level != LOG_SMALL) { WG_GUARD(WF_SETTINGS) { dv_count(); } }
    WG_GUARD(WF_SETTINGS) { dv_draw(root,ctx); }
}
#endif
