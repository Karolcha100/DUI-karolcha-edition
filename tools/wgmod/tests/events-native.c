/* 32-bit engine-boundary regression: real thiscall wrappers against mapped native-address stubs.
 * No Windows game execution: check-events.py separately validates the shipped executable bytes. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <pthread.h>
typedef unsigned int u32;
typedef unsigned char u8;
#define THISCALL __attribute__((thiscall))
typedef void *(THISCALL *fn_ptr)(void *);
typedef void (THISCALL *fn_void)(void *);
#include "../src/event_queue.h"
static int readable(const void *p, u32 n) { (void)n; return (u32)p >= 0x10000; }
static int vt_ptr(const void *p) { return p != 0; }
static u32 slen(const char *s) { return (u32)strlen(s); }
static void log_s(const char *s) { (void)s; }
static u8 *g_tramp_mem;
static u32 g_tramp_used;
static void *VirtualAlloc(void *p, u32 n, u32 a, u32 b) { (void)p; (void)a; (void)b; return malloc(n); }
static int VirtualProtect(void *p, u32 n, u32 a, u32 *old) { (void)p; (void)n; (void)a; *old = 0x40; return 1; }
static void *GetCurrentProcess(void) { return 0; }
static int FlushInstructionCache(void *p, void *a, u32 n) { (void)p; (void)a; (void)n; return 1; }
static u32 wall_tick = 1000;
static u32 GetTickCount(void) { return wall_tick; }
typedef struct { u32 at, n, hash; } wg_fingerprint;
static int image_matches(const wg_fingerprint *guard) { (void)guard; return 0; }
static void patch_bytes(u32 at, const u8 *v, u32 n) { memcpy((void *)at,v,n); }
static void patch_u32(u32 at, u32 v) { *(u32 *)at = v; }
static void *hook(u32 at, const u8 *b, u32 n, void *to) { (void)at; (void)b; (void)n; return to; }
static int config_mode;
static u32 GetPrivateProfileIntA(const char *section, const char *key, int fallback, const char *path)
{
    (void)path;
    if (!strcmp(section,"event_sounds")) return !strcmp(key,"unit_destroyed");
    if (config_mode == 1) {
        if (!strcmp(key,"merge_ms")) return 25000;
        if (!strcmp(key,"damage_threshold")) return 3;
        if (!strcmp(key,"suppression_threshold")) return 125;
        if (!strcmp(key,"threshold_window_ms")) return 2000;
        if (!strcmp(key,"offscreen_only")) return 0;
    }
    if (config_mode == 2) {
        if (!strcmp(key,"damage_threshold") || !strcmp(key,"suppression_threshold")) return ~0u;
        if (!strcmp(key,"threshold_window_ms")) return 0;
    }
    if (config_mode == 3) {
        if (!strcmp(key,"merge_ms") || !strcmp(key,"damage_threshold") || !strcmp(key,"suppression_threshold")) return 0;
        if (!strcmp(key,"threshold_window_ms")) return 1;
    }
    if (!strcmp(key,"merge_ms")) return 999999; /* invalid setting falls back */
    return (u32)fallback;
}
#include "../src/events.h"

static u8 local[0x60], ally[0x60], manager[0x50], unit[0x100], module[0x240];
static u8 spatial[0x40] __attribute__((aligned(4))), descriptor[0x70], world[0x100];
static u8 hud[0x80], history[0x50], cam_descriptor[0x40], zones[0x20], zone[0xF8];
static u8 controller[0x64], scene[0x74], view_camera[0x50];
static u8 name_node[0x24], zone_node[0x24], beacon_node[0x24];
static u8 *current_local = local;
static u32 unit_vt[2];
static int names, released, camera_calls, audio_calls, batch_calls, flare_calls;
static float camera_pos[3];
static u8 sound_manager[0x20], sound_desc[0x18], sound_node[0x24], asset[4], audio[4];
static u32 sound_pairs[2];
static void string_ref(u8 *node, const char *s)
{
    memset(node,0,0x24);
    u32 len = (u32)strlen(s);
    *(u32 *)(node+0x1C) = len;
    *(u32 *)(node+0x20) = len < 16 ? 15 : len;
    if (len < 16) memcpy(node+0xC,s,len+1); else *(const char **)(node+0xC) = s;
}
static void map_function(u32 address, void *target)
{
    *(u8 *)address = 0xE9;
    *(u32 *)(address+1) = (u32)target-address-5;
}
static void *THISCALL local_player(void *game) { (void)game; return current_local; }
static void *THISCALL deref(void *ref) { return *(void **)ref; }
static void *THISCALL module_unit(void *m) { return *(void **)((u8 *)m+8); }
static void *THISCALL unit_descriptor(void *u) { assert(u == unit+0x58); return descriptor; }
static void *THISCALL unit_name(void *d, u32 *out, int a, int b, u32 *empty)
{
    assert(d == descriptor && a == 0 && b == 0 && !*empty);
    *out = (u32)name_node; names++; return out;
}
static void THISCALL release(void *ref) { *(u32 *)ref = 0; released++; }
static void *THISCALL get_hud(void *ignored) { (void)ignored; return hud; }
static void *THISCALL camera(void *desc, u32 *out, const float *pos)
{
    assert(desc == cam_descriptor);
    memcpy(camera_pos,pos,12); camera_calls++; out[0] = 1; return out;
}
static void *THISCALL get_zones(void *w) { assert(w == world); return zones; }
static void *THISCALL get_zone(void *z, u32 id) { assert(z == zones && id == 42); return zone; }
static int hostile(int a, int b) { assert(a == 1); return b == 2; }
static void *THISCALL audio_instance(void *a, int mode) { assert(a == asset && mode == 0); return audio; }
static void THISCALL audio_play(void *a, int x, int y, int z)
{ assert(a == audio && x == -1 && y == 1 && z == -1); audio_calls++; }
static float next_damage;
static void THISCALL apply_batch(void *m, void *batch, void *effects)
{
    assert(m == module && !effects); batch_calls++;
    *(float *)((u8 *)m+0x190) += *(float *)batch;
    *(float *)((u8 *)m+0x19C) += next_damage; next_damage = 0;
}
/* Exercise the capture bridge with the native caller's unit at ebp+10. */
static void __attribute__((naked,noinline)) capture_call(void *mgr, float *pos, u32 *kind, u32 *ref, u8 *target)
{
    __asm__ volatile("pushl %ebp\n\tsubl $32, %esp\n\tmovl %esp, %ebp\n\t"
        "movl 56(%ebp), %eax\n\tmovl %eax, 16(%ebp)\n\t"
        "pushl 52(%ebp)\n\tpushl 48(%ebp)\n\tpushl 44(%ebp)\n\tmovl 40(%ebp), %ecx\n\t"
        "call events_capture\n\taddl $32, %esp\n\tpopl %ebp\n\tretl");
}
static void THISCALL place_flare(void *item, int notify)
{ (void)notify; *(u32 *)((u8 *)item+0x24) = 1; flare_calls++; }
static void fixture(void)
{
    void *p = mmap((void *)0x400000,0x1F00000,PROT_READ|PROT_WRITE|PROT_EXEC,
                   MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(p == (void *)0x400000);
    map_function(0x70AC20,local_player); map_function(0xB00700,deref); map_function(0xB00690,deref);
    map_function(0xC52DE0,module_unit); map_function(0xB9C370,unit_name); map_function(0x4F92A0,release);
    map_function(0xBB7F70,get_hud); map_function(0x9AABD0,camera); map_function(0xAB0120,get_zones);
    map_function(0xC173D0,get_zone); map_function(0xA635E0,hostile);
    map_function(0x6C15B0,audio_instance); map_function(0x6D3390,audio_play);
    *(void **)0x201D318 = world; *(void **)0x201D31C = world;
    *(int *)(local+0x5C) = 1;
    *(void **)(manager+8) = local; *(void **)(unit+0x24) = local; *(void **)(module+8) = unit;
    *(u32 *)(unit+0x20) = 41;
    *(float *)(module+0x194) = 100;
    *(void **)(unit+0xE4) = spatial;
    float pos[3] = {100,200,30}; memcpy(spatial+0x30,pos,12);
    unit_vt[1] = (u32)unit_descriptor; *(void **)(unit+0x58) = unit_vt;
    *(void **)(hud+0x44) = history; *(void **)(history+0xC) = cam_descriptor;
    *(u32 *)cam_descriptor = 0x19873E8;
    *(void **)(cam_descriptor+0x2C) = controller; *(void **)(controller+0x60) = scene;
    *(void **)(scene+0x70) = view_camera; *(u32 *)view_camera = 0x195A6F0;
    float matrix[16] = {.001f,0,0,0, 0,.001f,0,0, 0,0,.001f,0, 0,0,0,1};
    memcpy(view_camera+0x10,matrix,sizeof matrix);
    *(u32 *)zone = 0x19ABE54; *(u32 *)(zones+4) = 2;
    *(float *)(zone+0x1C) = 1200; *(float *)(zone+0x20) = 1400;
    *(u32 *)(zone+0x78) = *(u32 *)(zone+0xA0) = 1;
    string_ref(name_node,"Leopard 2"); string_ref(zone_node,"ALPHA"); string_ref(beacon_node,"Help here");
    *(u32 *)(zone+0xDC) = (u32)zone_node;
    string_ref(sound_node,"akcnow_damaged_unit");
    sound_pairs[0] = (u32)sound_node; sound_pairs[1] = (u32)sound_desc;
    *(void **)(sound_desc+0xC) = asset;
    *(u32 *)(sound_manager+0xC) = 1; *(void **)(sound_manager+0x10) = sound_pairs;
    *(void **)(hud+0x70) = sound_manager;
    events_batch_original = apply_batch; events_flare_original = place_flare;
    g_events_active = 1;
}
static u32 clock_time;
static void clear(void)
{
    events_reset();
    *(float *)(world+0x98) = ++clock_time;
    memset(g_events_sound,0,sizeof g_events_sound);
    g_events_merge_ms = 15000; g_events_sound_ms = 1500;
    g_events_damage_min = g_events_suppression_min = 0; g_events_hit_ms = 6000; g_events_offscreen = 0;
}
static void *producer(void *arg)
{
    u32 kind = (u32)arg;
    for (int i = 0; i < 1000; i++) events_message(kind,"Concurrent",0);
    return 0;
}
static void config_checks(void)
{
    config_mode = 1; events_config("mock.ini");
    assert(g_events_merge_ms == 25000 && g_events_damage_min == 3 && g_events_suppression_min == 125);
    assert(g_events_hit_ms == 2000 && !g_events_offscreen);
    config_mode = 2; events_config("mock.ini");
    assert(g_events_merge_ms == 15000 && g_events_damage_min == 2 && g_events_suppression_min == 200);
    assert(g_events_hit_ms == 6000 && g_events_offscreen);
    config_mode = 3; events_config("mock.ini");
    assert(!g_events_merge_ms && !g_events_damage_min && !g_events_suppression_min && g_events_hit_ms == 1);
    config_mode = 0;
}
static void filter_checks(void)
{
    clear(); g_events_damage_min = 2; g_events_suppression_min = 200; g_events_offscreen = 1;
    *(float *)(module+0x190) = *(float *)(module+0x19C) = 0;
    events_update_view(); assert(g_events_view_valid);
    float increase = 100;
    for (int i = 0; i < 3; i++) { next_damage = 1; events_batch(module,&increase,0); }
    assert(!g_events.count); /* watching the unit: no totals banked */
    *(float *)(spatial+0x30) = 2000;
    next_damage = 1; events_batch(module,&increase,0); assert(!g_events.count);
    *(float *)(world+0x98) += 6;
    next_damage = 1; events_batch(module,&increase,0);
    assert(g_events.count == 2 && g_events.row[0].kind == EQ_SUPPRESSED && g_events.row[1].kind == EQ_DAMAGED);
    assert(g_events.row[0].position[0] == 2000 && g_events.row[0].count == 1);
    u32 serial = g_events.serial;
    next_damage = 1; events_batch(module,&increase,0); assert(g_events.serial == serial); /* consumed */
    *(u32 *)(unit+0x20) = 42;
    next_damage = 1; events_batch(module,&increase,0); assert(g_events.serial == serial); /* independent unit */
    *(float *)(world+0x98) += 7;
    next_damage = 1; events_batch(module,&increase,0); assert(g_events.serial == serial); /* expired */
    increase = 0; next_damage = 1; events_batch(module,&increase,0);
    assert(g_events.row[0].kind == EQ_DAMAGED && g_events.serial != serial);
    serial = g_events.serial;
    *(void **)(scene+0x70) = 0; events_update_view(); assert(!g_events_view_valid);
    increase = 500; next_damage = 2; events_batch(module,&increase,0); assert(g_events.serial == serial);
    *(void **)(scene+0x70) = view_camera; events_update_view();
    increase = 100; next_damage = 1; events_batch(module,&increase,0); assert(g_events.serial == serial);
    wall_tick += 1001; increase = 500; next_damage = 2;
    events_batch(module,&increase,0); assert(g_events.serial == serial); /* stale camera */
    events_update_view();
    *(void **)(unit+0xE4) = 0; next_damage = 2;
    events_batch(module,&increase,0); assert(g_events.serial == serial); /* unknown location */
    g_events_offscreen = 0; next_damage = 2;
    events_batch(module,&increase,0); assert(g_events.serial != serial && !g_events.row[0].located);
    *(void **)(unit+0xE4) = spatial;
    serial = g_events.serial;
    *(float *)(module+0x19C) = 99; next_damage = 2;
    events_batch(module,&increase,0); assert(g_events.serial == serial); /* lethal: death only */
    *(float *)(module+0x19C) = 0;
    increase = 100; next_damage = 1; events_batch(module,&increase,0);
    events_reset(); events_update_view();
    next_damage = 1; events_batch(module,&increase,0); assert(!g_events.count); /* reset discards totals */
    *(float *)(world+0x98) -= .5f; events_update_view();
    next_damage = 1; events_batch(module,&increase,0); assert(!g_events.count); /* replay seek too */
    current_local = ally; events_update_view(); current_local = local; events_update_view();
    next_damage = 1; events_batch(module,&increase,0); assert(!g_events.count); /* viewer reset */
    *(float *)(spatial+0x30) = 100; *(u32 *)(unit+0x20) = 41;
}
int main(void)
{
    fixture();
    config_checks();
    events_config("mock.ini");
    assert(g_events_merge_ms == 15000 && g_events_enabled && g_events_sound[EQ_DESTROYED]);
    assert(g_events_damage_min == 2 && g_events_suppression_min == 200 && g_events_hit_ms == 6000 && g_events_offscreen);
    for (u32 i = 0; i < EQ_KINDS; i++) assert(g_events_sound[i] == (i == EQ_DESTROYED));
    clear();
    u8 target[12] = {0}, event[0x84] = {0}; u8 *fields[] = {target};
    *(u32 *)(target+4) = 0x2026CD9; *(void **)(target+8) = unit;
    *(void **)(event+0x7C) = fields; *(u32 *)(event+0x80) = 1;
    events_damage(manager,event);
    assert(!g_events.count);
    float increase = 0; next_damage = 2; events_batch(module,&increase,0);
    assert(g_events.count == 1 && g_events.row[0].kind == EQ_DAMAGED);
    assert(!strcmp(g_events.row[0].text,"Unit damaged: Leopard 2"));
    assert(g_events.row[0].located && g_events.row[0].position[1] == 200);
    assert(names == 1 && released == 1);
    current_local = ally; next_damage = 2; events_batch(module,&increase,0); assert(g_events.count == 1); current_local = local;
    *(void **)(unit+0x24) = ally; next_damage = 2; events_batch(module,&increase,0); assert(g_events.count == 1);
    *(void **)(unit+0x24) = local;
    current_local = 0; assert(!events_own_manager(manager)); current_local = local;
    events_death(manager,event); assert(g_events.row[0].kind == EQ_DESTROYED);
    increase = 40;
    events_batch(module,&increase,0);
    assert(batch_calls == 4 && g_events.row[0].kind == EQ_SUPPRESSED);
    assert(*(float *)(module+0x190) == 40); /* gameplay call retained exactly once */
    increase = -10; events_batch(module,&increase,0); assert(g_events.row[0].count == 1);
    *(float *)(module+0x19C) = 100; increase = 40;
    u32 serial = g_events.serial; events_batch(module,&increase,0); assert(g_events.serial == serial);
    *(float *)(module+0x19C) = 0;
    u32 death = g_events.row[1].revision;
    assert(events_navigate(death) && camera_pos[0] == 100 && camera_calls == 1);
    assert(g_events.count == 3); /* navigation does not erase history */
    events_death(manager,event); assert(!events_navigate(death)); /* stale revision after merge */
    events_space(history); assert(camera_calls == 2);

    clear(); u32 seen = 0;
    u32 ref = (u32)zone_node;
    for (u32 kind = 0; kind < 17; kind++) {
        if (kind == EQ_BEACON || kind == EQ_DESTROYED || eq_family(kind)) continue;
        events_popup(manager,&kind,&ref);
        assert(g_events.row[0].kind == kind); seen |= 1u<<kind;
    }
    u8 flare[0x28] = {0};
    *(u32 *)(flare+0x20) = (u32)beacon_node;
    memcpy(flare+0xC,spatial+0x30,12);
    events_flare(flare,1); assert(g_events.row[0].kind == EQ_BEACON && g_events.row[0].located);
    assert(strstr(g_events.row[0].text,"Help here")); seen |= 1u<<EQ_BEACON;
    serial = g_events.serial; events_flare(flare,1); assert(g_events.serial == serial);
    *(u32 *)(flare+0x24) = 0; events_flare(flare,0); assert(g_events.serial == serial);
    assert(flare_calls == 3);
    events_death(manager,event); seen |= 1u<<EQ_DESTROYED;
    next_damage = 2; increase = 0; events_batch(module,&increase,0); seen |= 1u<<EQ_DAMAGED;
    increase = 5; events_batch(module,&increase,0); seen |= 1u<<EQ_SUPPRESSED;
    /* State categories are tested through their complete producers below. */
    u32 kind = EQ_HALF; serial = g_events.serial;
    *(float *)(world+0x98) += 60; events_popup(manager,&kind,&ref); assert(g_events.serial == serial);
    kind = EQ_HALF; assert(!g_events.row[0].located || g_events.row[0].kind != kind);

    clear();
    float location[3] = {400,500,40};
    for (u32 i = 0; i < 6; i++) {
        static const u32 kinds[] = {EQ_FOB_CAPTURED,EQ_FOB_LOST,EQ_SUPPLY_CAPTURED,EQ_SUPPLY_LOST,EQ_BOAT_CAPTURED,EQ_BOAT_LOST};
        kind = kinds[i]; capture_call(manager,location,&kind,0,unit); seen |= 1u<<kind;
        assert(g_events.row[0].kind == kind && g_events.row[0].position[0] == 400);
    }
    clear();
    u8 zid[12] = {0}, team[12] = {0}, prev[12] = {0}; u8 *zone_fields[] = {zid,team,prev};
    *(u32 *)(zid+4) = 0x203C020; *(u32 *)(zid+8) = 42;
    *(u32 *)(team+4) = 0x203C021; *(int *)(team+8) = 1;
    *(u32 *)(prev+4) = 0x203C022; *(int *)(prev+8) = -1;
    *(void **)(event+0x7C) = zone_fields; *(u32 *)(event+0x80) = 3;
    events_objective(manager,event);
    assert(g_events.count == 3 && g_events.row[0].kind == EQ_NAVAL_SECURED);
    assert(g_events.row[2].kind == EQ_OBJECTIVE_SECURED && g_events.row[2].position[0] == 1200);
    assert(!strcmp(g_events.row[2].text,"Objective secured: ALPHA"));
    *(int *)(team+8) = -1; *(int *)(prev+8) = 1;
    events_objective(manager,event); assert(g_events.count == 3 && g_events.row[0].kind == EQ_NAVAL_LOST);
    *(int *)(team+8) = 2; events_objective(manager,event);
    assert(g_events.count == 3 && g_events.row[0].kind == EQ_OBJECTIVE_ENEMY);
    *(int *)(team+8) = -1; *(int *)(prev+8) = 2;
    events_objective(manager,event); assert(g_events.count == 3); /* another team's neutralization */

    seen |= (1u<<EQ_OBJECTIVE_SECURED)|(1u<<EQ_OBJECTIVE_LOST)|(1u<<EQ_OBJECTIVE_ENEMY)|
        (1u<<EQ_AIR_SECURED)|(1u<<EQ_AIR_LOST)|(1u<<EQ_NAVAL_SECURED)|(1u<<EQ_NAVAL_LOST);
    assert(seen == (1u<<EQ_KINDS)-1);

    clear();
    g_events_sound[EQ_DAMAGED] = g_events_sound[EQ_SUPPRESSED] = 1;
    events_message(EQ_DAMAGED,"one",location); events_message(EQ_SUPPRESSED,"one",location);
    events_audio(); assert(audio_calls == 1 && g_events.count == 2); /* one cue for same-frame burst */
    wall_tick += 2000; events_message(EQ_DAMAGED,"one",location); events_audio();
    assert(audio_calls == 1 && g_events.row[0].count == 2); /* merge has no duplicate cue */
    events_message(EQ_DAMAGED,"two",location); events_audio(); assert(audio_calls == 2);
    wall_tick += 10; events_message(EQ_DAMAGED,"three",location); events_audio(); assert(audio_calls == 2);
    wall_tick += 2000; events_audio(); assert(audio_calls == 2); /* no delayed backlog */
    eq_queue copy; events_snapshot(&copy); assert(copy.count == 4 && !g_events_pending);
    *(float *)(world+0x98) -= .5f; events_snapshot(&copy); assert(!copy.count); /* replay seek */
    events_message(EQ_DAMAGED,"viewer",location); current_local = ally;
    events_snapshot(&copy); assert(!copy.count); current_local = local;
    events_message(EQ_DAMAGED,"reset",location); serial = g_events.serial; events_reset();
    events_message(EQ_DAMAGED,"reset",location); assert(g_events.row[0].revision != serial);
    assert(!events_navigate(serial));

    filter_checks();
    clear();
    pthread_t threads[4];
    for (u32 i = 0; i < 4; i++) assert(!pthread_create(&threads[i],0,producer,(void *)(EQ_DAMAGED-i)));
    for (int i = 0; i < 4; i++) assert(!pthread_join(threads[i],0));
    assert(g_events.count == 4);
    for (u32 i = 0; i < g_events.count; i++) assert(g_events.row[i].count == 1000);
    puts("events native boundary: thresholds/config, screen filters, capture bridge, 19 types, camera/audio ABI and lifecycle pass");
    return 0;
}
