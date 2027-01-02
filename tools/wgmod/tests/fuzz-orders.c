/* Fault injection for the sim-reading code: the mock world of tests/orders.c, with random words of it overwritten by
 * junk (null, all ones, small numbers, wild addresses, pointers into the wrong object, huge counts, NaNs), then the
 * producers run on it: the orders producer (two rounds and a render) and the artillery correction chain.
 *
 * mapped_ptr / probe_copy here really test the memory (a pipe write answers EFAULT without a signal), so a fault is
 * a read that no check covered. In the game such a read is caught by the guard around the hook; this test lists
 * where they are. It fails on any of them, and on what a guard cannot make safe: a hang (a loop whose bound came
 * from junk) and a write to sim memory (the mod only reads it). A call through a junk code pointer is counted but
 * passes: fault_handler contains it (tests/crash-log.c).
 *
 * Built with -DFUZZ_AIRCRAFT the world is that of tests/aircraft.c, and the producer the aircraft one.
 *
 * Usage: fuzz-orders [iterations [first seed]]. A failing seed replays with: fuzz-orders 1 SEED. */
#define _GNU_SOURCE
#define link mock_link   /* <signal.h> declares link(); the mock world has an array of that name */
#include <setjmp.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <ucontext.h>
#undef link
typedef unsigned int u32;
typedef unsigned char u8;
extern long write(int, const void *, unsigned long);
extern long read(int, void *, unsigned long);
extern int pipe(int *);
#define WG_FUZZ_PROBE
static int mapped_ptr(const void *p, u32 n);
static int probe_copy(void *dst, const void *src, u32 n);
static u8 *alliance_ptr;
#define AR_ALLIANCE ((u8 *const *)&alliance_ptr)
#ifdef FUZZ_AIRCRAFT
#define AIRCRAFT_NO_MAIN
#include "aircraft.c"
#else
#define main orders_regression_main
#include "orders.c"
#undef main
#endif
extern long strtol(const char *, char **, int);

static int pipefd[2];
static int readable_bytes(const void *p, u32 n)
{
    const u8 *q = p;
    u8 sink[4096];
    while (n) {
        u32 c = n > sizeof sink ? (u32)sizeof sink : n;
        if (write(pipefd[1],q,c) != (long)c) return 0;
        for (u32 got = 0; got < c;) { long r = read(pipefd[0],sink,c-got); if (r <= 0) return 0; got += (u32)r; }
        q += c; n -= c;
    }
    return 1;
}
static int mapped_ptr(const void *p, u32 n) { return heap_ptr(p) && readable_bytes(p,n); }
static int probe_copy(void *dst, const void *src, u32 n)
{
    if (!heap_ptr(src) || !readable_bytes(src,n)) return 0;
    memcpy(dst,src,n);
    return 1;
}

/* The alliance table ar_relation reads: 20 teams, team 3 (ours) allied with itself, enemy of team 0. */
static u8 alliance[0x2C], alliance_rows[20*20];
static u32 alliance_cells[20][20];
static void put_alliance(void)
{
    alliance_ptr = alliance;
    *(u32 *)(alliance+0x24) = (u32)alliance_rows; *(u32 *)(alliance+0x28) = 20;
    for (u32 a = 0; a < 20; a++) {
        *(u32 *)(alliance_rows+a*20+0xC) = (u32)alliance_cells[a]; *(u32 *)(alliance_rows+a*20+0x10) = 20;
        for (u32 b = 0; b < 20; b++) alliance_cells[a][b] = a == b ? 1 : 2;
    }
}

/* Everything of the mock world a corruption may land in. */
#ifdef FUZZ_AIRCRAFT
static u8 z_pilot[0x1C0], z_way[0x28], z_queue[0x30], z_later[2][0xF4]; static float z_points[2][3]; static u32 z_list[2];
#endif
#ifndef FUZZ_AIRCRAFT
static u8 in_drive[0x2D0];
#endif
#define R(x) {#x,(u8 *)&(x),sizeof(x)}
static const struct region { const char *name; u8 *p; u32 n; } regions[] = {
#ifdef FUZZ_AIRCRAFT
    R(c_optics),R(c_scanner),R(c_seers),R(c_scanner),R(c_engine),R(c_bridge),R(c_data),
    R(z_pilot),R(z_way),R(z_points),R(z_way),R(z_queue),R(z_later),R(z_list),R(z_queue),
    R(a_keys),R(a_units),R(a_spatial),R(a_vis),R(a_handler),R(a_link),R(a_company),R(a_manager),R(a_turret),R(a_weapon),
    R(a_mount),R(a_ammo),R(a_stock),R(a_queue),R(a_group),R(a_order),R(a_ally_team),R(a_foe_team),R(a_projectiles),
    R(a_records),R(a_path),R(a_items),R(a_nodes),R(a_alliance),R(a_rows),R(a_turrets),R(a_group_id),R(a_map),R(a_span),
    R(a_path),R(a_nodes),R(a_map),R(a_records),R(a_queue),   /* again: what this producer reads the most of */
    R(tables),R(world),R(player),R(object_data),R(objects)};
#else
    R(keys),R(tables),R(world),R(player),R(other_player),R(tokens),R(object_data),R(objects),R(banks),R(units),
    R(spatial),R(visibility),R(state),R(groupable),R(group1),R(handler),R(link),R(move_params),R(attack_params),
    R(load_params),R(dest_params),R(waypoints),R(queue),R(cursor),R(selection),R(selected),R(span_data),R(ghost),R(production),R(purchase),R(company),R(ghost),R(production),
    R(in_movement),R(in_descriptor),R(in_parts),R(in_part),R(in_part_keys),R(in_graphs),R(in_finder),R(in_drive),
    R(collections),R(collection_vt),R(alliance),R(alliance_rows),R(alliance_cells),R(tokens_ptr),R(keys_ptr),R(world_ptr),R(multiplier)};
#endif
#define NREGIONS (sizeof regions/sizeof regions[0])
static u8 snapshot[sizeof(regions)/sizeof(regions[0])][0x600];

static unsigned long long rng_state;
static u32 rnd(void)
{
    rng_state ^= rng_state << 13; rng_state ^= rng_state >> 7; rng_state ^= rng_state << 17;
    return (u32)(rng_state >> 16);
}

static u32 junk(void)
{
    switch (rnd() % 10) {
    case 0: return 0;
    case 1: return 0xFFFFFFFFu;
    case 2: return rnd() % 256;
    case 3: return rnd() | 0x80000000u;                    /* kernel half */
    case 4: return rnd();                                  /* wild */
    case 5: case 6: { const struct region *r = &regions[rnd() % NREGIONS]; return (u32)(unsigned long)(r->p + rnd() % r->n); }
    case 7: return 0x10000000u | rnd();                    /* a huge count */
    case 8: return 0x7FC00000u;                            /* NaN as a float */
    default: return rnd() & 0xFFFF;
    }
}

/* What went wrong in one iteration. */
enum { OK, FAULT_READ, FAULT_WRITE, HANG };
static sigjmp_buf outcome_jump;
static volatile int outcome;
static volatile unsigned long fault_rip, fault_addr, fault_caller;
static void on_signal(int sig, siginfo_t *info, void *uc_)
{
    ucontext_t *uc = uc_;
    if (sig == SIGALRM) outcome = HANG;
    else {
        outcome = (uc->uc_mcontext.gregs[REG_ERR] & 2) ? FAULT_WRITE : FAULT_READ;
        fault_rip = (unsigned long)uc->uc_mcontext.gregs[REG_RIP];
        fault_addr = (unsigned long)info->si_addr;
        fault_caller = *(unsigned long *)uc->uc_mcontext.gregs[REG_RSP];   /* the return address, if it was a call */
    }
    siglongjmp(outcome_jump,1);
}

#ifdef FUZZ_AIRCRAFT
#define DRAWN 14  /* a plane's and a helicopter's dashes and arrowheads, its queued leg's, one X of two arms and their edges, a target's square of four */
static void reset_world(void)
{
    for (u32 i = 0; i < NREGIONS; i++) memset(regions[i].p,0,regions[i].n);
    a_setup();
    g_artillery = 0; g_orders = g_orders_targets = g_tg_ok = 1; g_tg_n = g_od_tracked = 0; g_air_bombs = g_air_path = g_air_heli_path = g_air_alert = g_air_ok = 1; g_air_spotted = on_spotted;
    a_plane(MINE,-200000,0,40000,0,TEAM_ID); a_plane(ALLY,-200000,0,40000,0,TEAM_ID); a_plane(FOE,0,90000,40000,0,18);
    a_vis[FOE][0x28+3*16] = 2;
    AT(a_turret[0],0x120,u32) = FOE; a_turret[0][0x1C8] = 0x80; set_selection(1,(u32)a_units[MINE],0);
    float node[3][5] = {{-210000,0,40000,1,0},{-100000,0,40000,1,0},{0,0,40000,1,0}}, item[2][3] = {{0,0,40000},{90000,0,40000}};
    a_path_through(MINE,node,3,item,2);
    AT(a_projectiles,0x30,u32) = 6; g_air_test_projectiles = a_projectiles;
    for (u32 i = 0; i < 6; i++) {
        AT(a_records,i*0x68,u32) = (u32)a_ammo; AT(a_records,i*0x68+8,u32) = ALLY; AT(a_records,i*0x68+0x4C,int) = 1020;
    }
    a_unit(CHOPPER,1000,1000,terrain(1000,1000)+300,TEAM_ID);
    AT(z_pilot,0,u32) = AIR_VT_HELICOPTER; AT(z_pilot,8,u32) = CHOPPER; a_span[K_AIR_HANDLER][CHOPPER] = (u32)z_pilot;
    AT(z_pilot,0x1BC,u32) = (u32)z_way; AT(z_way,0,u32) = AIR_VT_HELICOPTER_PATH; AT(z_way,0x20,u32) = (u32)z_points; AT(z_way,0x24,u32) = 2;
    z_points[0][0] = 2000; z_points[0][1] = 1000; z_points[1][0] = 2000; z_points[1][1] = 3000;
    AT(z_queue,0,u32) = OD_VT_GROUPABLE; AT(z_queue,8,u32) = CHOPPER; AT(z_queue,0x1C,u32) = (u32)z_list; AT(z_queue,0x20,u32) = 2;
    a_span[K_AIR_QUEUE][CHOPPER] = (u32)z_queue;
    for (u32 i = 0; i < 2; i++) {
        z_list[i] = 0x1000C+i; a_span[K_AIR_GROUP][12+i] = (u32)z_later[i];
        AT(z_later[i],0,u32) = OD_VT_GROUP; AT(z_later[i],8,u32) = z_list[i]; AT(z_later[i],0x88,u32) = tokens[0x18/4];
        AT(z_later[i],0xBC,float) = 5000; AT(z_later[i],0xC0,float) = 3000;
    }
    g_los_snapshot = sight_snapshot; g_los_ground_range = sight_range; g_los_kind = sight_kind; g_los_altitude = sight_altitude;
    g_los_relief_enabled = &sight_relief; g_los_obstacles_enabled = &sight_blocked; g_los_overlay_minimum_range = &sight_minimum;
    static float scale = .000385f; g_los_stealth_distance_scale = &scale;
    AT(a_spatial[CHOPPER],4,u32) = (u32)c_descriptor; AT(c_optics,0x30,float) = 40; a_span[K_OPTICS][CHOPPER] = (u32)c_optics;
    AT(a_vis[FOE],0x24,float) = scale;
    AT(c_scanner[0],0,u32) = CT_VT_SCANNER; AT(c_scanner[0],8,u32) = FOE; a_span[K_SCANNER][FOE] = (u32)c_scanner[0];
    AT(c_scanner[0],0x18,u32) = (u32)c_seers; AT(c_scanner[0],0x1C,u32) = 2; c_seers[1] = CHOPPER;
    uw_clear(); memset(g_ct_memory,0,sizeof g_ct_memory); g_ct_ok = 1; g_ct_contact = on_contact; g_ct_enemies = g_ct_listed = 0;
    put_shown(CHOPPER); uw_add(UW_EYES,SHOWN(CHOPPER));
    air_forget();
    batch_vt[0] = (u32)mock_allocate; batch_vt[2] = (u32)mock_commit; batch[0] = (u32)batch_vt;
}
#else
#define DRAWN 12   /* the orders' 4, a purchase's arrow, the ruler */
static void reset_world(void)
{
    for (u32 i = 0; i < NREGIONS; i++) memset(regions[i].p,0,regions[i].n);
    multiplier = 26; banks = 2; keys_ptr = keys; world_ptr = world;   /* initialised statics of tests/orders.c */
    setup();
    put_alliance(); put_ghost(); 
    put_vehicle(1,0); *(u32 *)(company+0x10) = STACK; *(u32 *)(company+8) = ENEMY; *(u32 *)(units[1]+0x28) = (u32)in_descriptor;
    put_module(K_STACK,ENEMY,company,OD_VT_COMPANY_UNIT); put_module(K_HANDLER,ENEMY,in_drive,OD_VT_LAND_HANDLER); *(u32 *)(in_drive+4) = (u32)in_movement; in_forget();
    ((float *)(cursor+0x0C))[0] = 500; g_rule_on = 1; g_rule.on = 1; g_rule.points = 2; g_rule.b[0] = 300; g_rule.a[0] = 10; g_rule.a[1] = g_rule.b[1] = 20;
    g_rule.marks = g_rule_marks;
    *(u32 *)(units[0]+0x24) = TEAM_ID; *(u32 *)(units[1]+0x24) = OTHER_TEAM_ID;   /* owner object, read by ar_corrected */
    batch_vt[0] = (u32)mock_allocate; batch_vt[2] = (u32)mock_commit; batch[0] = (u32)batch_vt;
}
#endif

#define MAX_SITES 64
static struct { unsigned long rip; u32 hits, seed, offset, value; const char *region; unsigned long addr; } sites[MAX_SITES];
static u32 site_count;
static unsigned long call_sites[8]; static u32 call_hits[8], call_site_count;
static u32 drawn, bad_calls, hangs, writes, writes_example_seed, hang_seed, runs_ok, runs_faulted;

#ifdef FUZZ_AIRCRAFT
#define FUZZ_SPANS a_spans
#else
#define FUZZ_SPANS spans
#endif
/* Whether a collection's virtual slot now holds some other address inside the image range. A junk call usually faults
 * at its target; this test binary lies in that range too, so one can also land in the middle of real code and fault
 * there, which says nothing about the mod's own reads. */
static int junk_method(void)
{
    for (u32 i = 0; i < sizeof tables/sizeof *tables; i++) {
        u32 vt, fn;
        if (tables[i] && probe_copy(&vt,(const void *)(unsigned long)tables[i],4) && code_ptr(vt) &&
            probe_copy(&fn,(const u8 *)(unsigned long)vt+0x40,4) && code_ptr(fn) && fn != (u32)(unsigned long)spans && fn != (u32)(unsigned long)FUZZ_SPANS) return 1;
    }
    return 0;
}

static int fuzz_main(int argc, char **argv)
{
    u32 iterations = argc > 1 ? (u32)strtol(argv[1],0,10) : 4000, first = argc > 2 ? (u32)strtol(argv[2],0,10) : 1;
    if (pipe(pipefd)) return 2;
    struct sigaction sa;
    memset(&sa,0,sizeof sa);
    sa.sa_sigaction = on_signal; sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGSEGV,&sa,0); sigaction(SIGBUS,&sa,0); sigaction(SIGALRM,&sa,0);
    /* A junk call that lands in this binary's own code or padding can stop any way it likes (junk_method). */
    sigaction(SIGTRAP,&sa,0); sigaction(SIGILL,&sa,0); sigaction(SIGFPE,&sa,0);

    /* The baseline must really exercise the producers, or a clean run proves nothing. */
    reset_world();
    for (u32 i = 0; i < 8; i++) refresh();
    render();
#ifdef FUZZ_AIRCRAFT
    ar_correction base = {1,0,2,2};
    if (!spotted || !g_ct_memory[0].known[CT_KNOWN-1].id) base.relation = 0;   /* the binoculars looked, too (free places fill from the end) */
#else
    ar_correction base = ar_corrected(ENEMY,3);
#endif
    if (published()->h.strips+4*published()->h.targets != DRAWN || !quads_submitted || base.relation != 2 || base.sight != 2 || base.corrected != 1) {
        printf("fuzz orders: the uncorrupted world does not exercise the code (strips %u, quads %u, relation %u, sight %u)\n",
               published()->h.strips,quads_submitted,base.relation,base.sight);
        return 1;
    }
    for (u32 it = 0; it < iterations; it++) {
        u32 seed = first+it;
        rng_state = 0x9E3779B97F4A7C15ull ^ ((unsigned long long)seed * 0xD1B54A32D192ED03ull);
        for (u32 i = 0; i < 4; i++) rnd();
        reset_world();
        u32 hit_region = 0, hit_offset = 0, hit_value = 0;
        u32 words = 1 + rnd() % 3;
        for (u32 w = 0; w < words; w++) {
            hit_region = rnd() % NREGIONS;
            const struct region *r = &regions[hit_region];
            hit_offset = rnd() % (r->n/4) * 4;
            hit_value = junk();
            if (r->n >= 4) *(u32 *)(r->p+hit_offset) = hit_value;
        }
        for (u32 i = 0; i < NREGIONS; i++) memcpy(snapshot[i],regions[i].p,regions[i].n < 0x600 ? regions[i].n : 0x600);
        outcome = OK;
        struct itimerval t = {{0,0},{1,0}};
        if (!sigsetjmp(outcome_jump,1)) {
            setitimer(ITIMER_REAL,&t,0);
            for (u32 i = 0; i < 8; i++) refresh();
            render();
            volatile u32 sink = 0;
            ar_correction c = ar_corrected(ENEMY,3); sink += c.relation;
            c = ar_corrected(OWN,3); sink += c.relation;
            c = ar_corrected(OWN,OTHER_TEAM_ID); sink += c.relation;
            (void)sink;
        }
        struct itimerval off = {{0,0},{0,0}};
        setitimer(ITIMER_REAL,&off,0);
        /* The mod only reads the sim: anything that changed in the world was written by it. */
        for (u32 i = 0; i < NREGIONS && outcome == OK; i++) {
            u32 n = regions[i].n < 0x600 ? regions[i].n : 0x600;
            for (u32 k = 0; k < n; k++)
                if (regions[i].p[k] != snapshot[i][k]) { outcome = FAULT_WRITE; fault_rip = 0; fault_addr = (unsigned long)(regions[i].p+k); break; }
        }
        if (outcome == OK) { runs_ok++; if (published()->h.strips+4*published()->h.targets == DRAWN) drawn++; continue; }
        runs_faulted++;
        if (outcome == HANG) { if (!hangs++) hang_seed = seed; continue; }
        if (outcome == FAULT_WRITE && fault_rip && junk_method()) { bad_calls++; continue; }
        if (outcome == FAULT_WRITE) { if (!writes++) writes_example_seed = seed; continue; }
        if (fault_addr != fault_rip && junk_method()) { bad_calls++; continue; }
        if (fault_addr == fault_rip) {
            bad_calls++;
            u32 c = 0;
            while (c < call_site_count && call_sites[c] != fault_caller) c++;
            if (c == call_site_count && c < 8) call_sites[call_site_count++] = fault_caller;
            if (c < 8) call_hits[c]++;
            continue;
        }   /* a call through a junk code pointer: fault_handler contains it */
        u32 s = 0;
        while (s < site_count && sites[s].rip != fault_rip) s++;
        if (s == site_count) {
            if (site_count == MAX_SITES) continue;
            sites[site_count++] = (typeof(sites[0])){fault_rip,0,seed,hit_offset,hit_value,regions[hit_region].name,fault_addr};
        }
        sites[s].hits++;
    }

    printf("fuzz orders: %u runs, %u clean (%u still drawing the orders), %u faulted\n"
           "  %u calls through a junk code pointer (contained by fault_handler), %u unchecked-read sites, %u hangs, %u writes to the sim\n",
           iterations,runs_ok,drawn,runs_faulted,bad_calls,site_count,hangs,writes);
    for (u32 s = 0; s < site_count; s++)
        printf("  unchecked read at %#lx x%u: first seed %u (%s+%#x := %#x, touched %#lx)\n",sites[s].rip,sites[s].hits,
               sites[s].seed,sites[s].region,sites[s].offset,sites[s].value,sites[s].addr);
    for (u32 c = 0; c < call_site_count; c++) printf("  junk call from %#lx x%u\n",call_sites[c],call_hits[c]);
    if (hangs) printf("  HANG: seed %u\n",hang_seed);
    if (writes) printf("  WRITE to sim memory: seed %u\n",writes_example_seed);
    return (hangs || writes || site_count) ? 1 : 0;
}

static int fuzz_argc; static char **fuzz_argv; static int fuzz_result;
static void on_fuzz_stack(void) { fuzz_result = fuzz_main(fuzz_argc,fuzz_argv); }
int main(int argc, char **argv)
{
    void *stack = mmap(0,1024*1024,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    if (stack == MAP_FAILED || (unsigned long)stack+1024*1024 > 0x100000000UL) return 2;
    fuzz_argc = argc; fuzz_argv = argv;
    getcontext(&test_context);
    test_context.uc_stack.ss_sp = stack; test_context.uc_stack.ss_size = 1024*1024;
    test_context.uc_link = &host_context;
    makecontext(&test_context,on_fuzz_stack,0);
    swapcontext(&host_context,&test_context);
    munmap(stack,1024*1024);
    return fuzz_result;
}
