/* ------------------------------------------------------------------------------------------------ */
/* Selected-unit panel: sim-thread snapshots of the weapon manager                                   */
/*
 * The panel draws on the UI thread, but real ammo, aim and fire status live in sim objects (the weapon manager M,
 * its turrets T, weapons W, stocks S, and the unit's movement and damage modules) that the sim thread changes and
 * frees. Reading them from the UI thread can race a free, and a pointer check can't close that window.
 *
 * So the sim thread copies the values instead. The weapon publish 0xDAF8F0 runs at the end of every weapon manager
 * Update (0xDB1B10, vtable slot +0x38) and on unit init (0xDB1F40, +0x34), on the thread that owns those objects;
 * its hook (panel_model.h) fills a pm_sim_unit there and stores it here. The UI thread only reads these copies,
 * never a sim pointer. Every unit is captured, not only the selected ones, so a unit selected while the game is
 * paused (no Updates) still has its last state.
 *
 * A snapshot is found by the UI weapon data the panel already has (the proxy module +0xF4): one of the bridge's
 * three buffers B+0x18 / +0x1C / +0x20 (UI copy, sim, swap). Those rotate, but the three objects stay the same, so
 * the snapshot keeps all three. A freed unit's snapshot stays until its slot is reused (a full probe run reuses its
 * least recently written slot); if its buffer is reused, the newer snapshot (higher gen) wins.
 *
 * Each slot is a seqlock: a writer takes it from even to odd with a compare-exchange (and skips the store if another
 * writer holds it), the reader retries until the count is even and unchanged around its copy.
 */

#define PM_SIM_T     8          /* turrets per unit */
#define PM_SIM_W     16         /* weapons per unit, all turrets */
#define PM_SIM_SLOTS 4096

typedef struct {
    float last;                 /* W+0x30 sim time of the last shot */
    float ready;                /* S+0x20 sim time the next shot is allowed */
    float base_shot, base_salvo;    /* ammunition A+0x5C / A+0xD0, 0 when unknown */
    int res, loaded, per, shots, cap;   /* S+0x00 / +0x08 / +0x10 / +0x14 / +0x18 */
    u8 stock;                   /* S was readable */
    u8 guid_wait;               /* S+0x28 == 3 and S+0x04 > 0: a guided shot is outstanding */
    u8 guiding;                 /* W+0x28 != 0 */
    u8 disabled;                /* W+0x69 (TCriticalEffect weapon disable) */
    u8 move_crit;               /* W+0x68 (can't fire on the move) */
    u8 unstabilised;            /* mount +0x1C == 0 */
    u8 align;                   /* its turret is turning to its assigned target (pm_fire_status) */
} pm_sim_wpn;

typedef struct {
    float end, start;           /* T+0x28 / T+0x2C aiming times */
    signed char state;          /* T+0x84 (0..6), -1 unknown */
    u8 ok;                      /* T was readable */
} pm_sim_tur;

typedef struct {
    u32 gen;                    /* store order, newest wins */
    const void *buf[3];         /* the bridge's weapon data buffers */
    signed char moving, block;  /* pm_moving / pm_unit_block, -1 unknown */
    u8 nt;
    u8 nw[PM_SIM_T], first[PM_SIM_T];
    pm_sim_tur t[PM_SIM_T];
    pm_sim_wpn w[PM_SIM_W];
} pm_sim_unit;

typedef struct { const void *volatile b; volatile u32 seq; pm_sim_unit d; } pm_sim_slot;
static pm_sim_slot g_psim[PM_SIM_SLOTS];
static volatile u32 g_psim_gen;

#define PM_SIM_BARRIER() __asm__ volatile("" ::: "memory")

/* Sim thread: the values of weapon W (on turret T, may be 0). */
static void pm_snap_weapon(pm_sim_wpn *s, const u8 *W, const u8 *T)
{
    memset(s, 0, sizeof *s);
    if (!readable(W, 0x70)) return;
    s->last = pm_f(W, 0x30);
    const u8 *S = *(const u8 *const *)(W + 0x6C);
    if (readable(S, 0x30)) {
        s->stock = 1;
        s->res = *(const int *)S;
        s->loaded = *(const int *)(S + 8);
        s->per = *(const int *)(S + 0x10);
        s->shots = *(const int *)(S + 0x14);
        s->cap = *(const int *)(S + 0x18);
        s->ready = pm_f(S, 0x20);
        s->guid_wait = *(const int *)(S + 0x28) == 3 && *(const int *)(S + 4) > 0;
    }
    const u8 *mount = *(const u8 *const *)(W + 0x14);
    const u8 *A = readable(mount, 0x10) ? *(const u8 *const *)(mount + 0xC) : 0;
    if (readable(A, 0xD4)) { s->base_shot = pm_f(A, 0x5C); s->base_salvo = pm_f(A, 0xD0); }
    s->unstabilised = readable(mount, 0x1D) && !mount[0x1C];
    s->guiding = *(const u32 *)(W + 0x28) != 0;
    s->disabled = W[0x69] != 0;
    s->move_crit = W[0x68] != 0;
    /* The two-axis and hull-mounted turret predicates test alignment; other turret kinds have different readiness
     * meanings, so their failed readiness flag is never called alignment. */
    if (readable(T, 0x124)) {
        u32 vt = *(const u32 *)T;
        s->align = (vt == 0x019BEF94 || vt == 0x019BF1E4) && *(const u8 *const *)(T + 0x80) == W && T[0x88] &&
                   !T[0xB5] && *(const u32 *)(T + 0x120) != 0xFFFFFFFFu;
    }
}

/* Sim thread: the aiming state of turret T. */
static void pm_snap_turret(pm_sim_tur *s, const u8 *T)
{
    memset(s, 0, sizeof *s);
    s->state = -1;
    if (!readable(T, 0x88)) return;
    s->ok = 1;
    int st = *(const int *)(T + 0x84);
    s->state = st >= 0 && st <= 6 ? (signed char)st : -1;
    s->end = pm_f(T, 0x28);
    s->start = pm_f(T, 0x2C);
}

/* Weapon w of turret t in a snapshot, or 0. */
static const pm_sim_wpn *pm_sim_weapon(const pm_sim_unit *u, u32 t, u32 w)
{
    if (!u || t >= u->nt || !u->t[t].ok || w >= u->nw[t]) return 0;
    return &u->w[u->first[t] + w];
}

static const pm_sim_tur *pm_sim_turret(const pm_sim_unit *u, u32 t)
{
    return u && t < u->nt && u->t[t].ok ? &u->t[t] : 0;
}

static int pm_sim_has(const pm_sim_unit *u, const void *data)
{
    return data && (u->buf[0] == data || u->buf[1] == data || u->buf[2] == data);
}

/* Sim thread: store the snapshot of bridge b. */
static void pm_sim_store(const void *b, const pm_sim_unit *src)
{
    u32 h = (u32)(((__SIZE_TYPE__)b >> 4) * 2654435761u) & (PM_SIM_SLOTS - 1), k = ~0u, empty = ~0u;
    u32 oldest = h, gen = g_psim_gen;
    int age = 0;
    for (u32 i = 0; i < 16; i++) {
        u32 j = (h + i) & (PM_SIM_SLOTS - 1);
        if (g_psim[j].b == b) { k = j; break; }
        if (!g_psim[j].b) { if (empty == ~0u) empty = j; continue; }
        int a = (int)(gen - g_psim[j].d.gen);   /* stores since this slot was written; < 0: written just now */
        if (a > age) { age = a; oldest = j; }
    }
    /* A full run: take the slot written longest ago. Live units store every tick, so that is a dead unit's; always
     * taking the first slot let two live units of a full run evict each other on every tick, and the one that
     * stored first lost its real ammo for good. Slots are never emptied, so a long session does fill runs. */
    if (k == ~0u) k = empty != ~0u ? empty : oldest;
    pm_sim_slot *e = &g_psim[k];
    u32 q = e->seq;
    if ((q & 1) || __sync_val_compare_and_swap(&e->seq, q, q + 1) != q) return;
    PM_SIM_BARRIER();
    /* the buffers are read while the UI may be rotating them: keep the last complete set if this one isn't */
    const void *const *old = e->b == b ? e->d.buf : 0;
    int complete = src->buf[0] && src->buf[1] && src->buf[2] && src->buf[0] != src->buf[1] &&
                   src->buf[1] != src->buf[2] && src->buf[0] != src->buf[2];
    const void *keep[3] = {0, 0, 0};
    if (!complete && old) { keep[0] = old[0]; keep[1] = old[1]; keep[2] = old[2]; }
    e->b = b;
    e->d = *src;
    if (!complete && old) { e->d.buf[0] = keep[0]; e->d.buf[1] = keep[1]; e->d.buf[2] = keep[2]; }
    e->d.gen = __sync_add_and_fetch(&g_psim_gen, 1);
    PM_SIM_BARRIER();
    e->seq = q + 2;
}

/* UI thread: copy the newest snapshot for weapon data buffer `data` into out. 0 when there is none or it was
 * being written each time it was read; out is then garbage. */
static int pm_sim_find(const void *data, pm_sim_unit *out)
{
    if (!data) return 0;
    u32 best = ~0u, gen = 0;
    for (u32 k = 0; k < PM_SIM_SLOTS; k++) {
        const pm_sim_slot *e = &g_psim[k];
        if (!e->b || !pm_sim_has(&e->d, data)) continue;
        u32 g = e->d.gen;
        if (best == ~0u || (int)(g - gen) > 0) { best = k; gen = g; }
    }
    if (best == ~0u) return 0;
    const pm_sim_slot *e = &g_psim[best];
    for (u32 tries = 0; tries < 64; tries++) {
        u32 q = e->seq;
        if (q & 1) { __asm__ volatile("pause"); continue; }
        PM_SIM_BARRIER();
        memcpy(out, (const void *)&e->d, sizeof *out);
        PM_SIM_BARRIER();
        if (e->seq == q) return pm_sim_has(out, data);
    }
    return 0;
}
