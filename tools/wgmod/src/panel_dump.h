/* ------------------------------------------------------------------------------------------------ */
/* Selected-unit panel redesign, step 2: data logger ([panel] dump=1)                                */
/*
 * Logs the data the custom panel will need, so its meaning can be checked against what the game shows. Nothing
 * is written to game memory; the two sim hooks only remember pointers.
 *
 * UI side (from the panel's own Update 0x11E0040): the selected stack is the TObjectId list at P+0xE8, count
 * P+0xEC (Update hides the panel when the count is 0). Each unit proxy (UnitMapFind) has UI-side modules reached
 * with ProxyModule(proxy, key), the key read from the table at [0x2026170]. Every module has a revision counter
 * at +0x8 that the panel compares to skip unchanged data. Keys the panel reads (table offset: what Update does):
 *   0x138  +0x18 copied to every weapon widget's unit id (W+0x100)
 *   0x0F0  0x131B3B0(module, ...) == 2 switches the name/command widget mode
 *   0x0E4  read just before the 0x0F0 one, panel+0x184 path
 *   0x03C  damage snapshot: +0x20 = morale state (packed by the morale-number feature)
 *   0x164  +0x18 and +0x1C summed over the stack (floats)
 *   0x188  +0x1C and +0x20 summed over the stack (floats)
 *   0x1A0  panel+0x178 path
 *   0x060  +0x18 / +0x1C passed to 0xC9BE20 (object at [0x2026C0C])
 *   0x080  read for the transport button
 *   0x0F4  weapons: TUnitLogicWeaponManagerModuleData (vtable 0x1A12270). +0x20 turret array, +0x24 count;
 *          turret 0x28 bytes: +0x0 state, +0x4 weapon index, +0x8 aim and +0xC reload progress (UI multiplies
 *          by 25), +0x10 hit chance (UI caps at 100), +0x14 flags (bit 7 = engaged), +0x20 weapon array, +0x24
 *          count; weapon 0x34 bytes: +0x0, four refcounted strings at +0x4..+0x10, +0x14 / +0x18 ammo shown
 *          max / current (floats), +0x1C salvo stock index (< 0: none), +0x20 bit index, +0x24 icon,
 *          +0x28 enabled, +0x29, +0x2C, +0x30. The weapon widget (0x11DEA30, 0x11DE1C0, 0x11DDF10) prints the
 *          stack's sum of +0x14 / +0x18 as "cur/max".
 * Generic modules are logged as 16 dwords from +0x0C whenever their revision changes; the weapon module is
 * logged turret by turret.
 *
 * Sim side: the displayed ammo is fake. 0xCD7B50 and 0xCE1780 (two sim weapon classes, same code) compute it as
 *   W+0x48 = W+0x4C = S[+0x18] / (S[+0x10] * NbTirParSalves) * AffichageMunitionParSalve
 * where W is the sim weapon object (0x70 bytes, array at turret+0x20), S = [W+0x6C] its ammo stock and
 * A = [[W+0x14]+0xC] the TAmmunition descriptor (NbTirParSalves A+0xDC, AffichageMunitionParSalve A+0xE0 (0 is
 * taken as 1), TempsEntreDeuxSalves A+0xD0 float, NbrProjectilesSimultanes A+0xD8). The first logger hooked both
 * to collect W and logged every W/S change, which gave the field meanings below.
 *
 * Selected unit -> sim: the sim weapon manager M (TWeaponManagerModule) has its UI bridge at M+0xC, whose
 * +0x1C / +0x20 / +0x18 are weapon data buffers (sim, swap, UI copy); M publishes into +0x1C in 0xDAF8F0 (called
 * at unit init from 0xDB1B10 and on changes). Hooking that maps bridge -> M; the panel's data is one of the
 * bridge's buffers (first in-game run: not +0x1C / +0x20, so expected +0x18). M+0x20 turret pointer array, M+0x24 count;
 * turret +0x20 weapons (0x70 each), +0x24 count; stocks are an array of 0x50-byte records at [M+0xC4].
 * Sim clock: 0xBB04D0 returns ticks [[0x201D318]+0xD0] * 0.2 s; S+0x20 and W+0x30 are in that time base.
 *
 * Confirmed in game (2026-11-12 log; one unit firing 3-round salvos with a 30 s salvo reload, an MG with
 * 10 shots / 100 shown per salvo, and a 1-shot weapon):
 *   S+0x00 reserve (not yet loaded) in ammo units      S+0x08 units left in the current salvo
 *   S+0x10 units per shot (421 / 150 / 10 seen)          S+0x14 shots per salvo
 *   S+0x18 full capacity in units                        S+0x1C units in a full salvo (S+0x10 * S+0x14)
 *   S+0x20 sim time the next shot is allowed (= last shot + reload after the salvo's last shot)
 *   S+0x28 state: 5 full / idle, 2 firing a salvo, 1 salvo empty, waiting for reload
 *   S+0x2C 1 normally, 2 while a weapon on the stock is engaging
 *   rounds left = (S+0x00 + S+0x08) / S+0x10, of S+0x18 / S+0x10; rounds left in the salvo = S+0x08 / S+0x10.
 *   The next salvo is moved from S+0x00 to S+0x08 when the reloaded weapon fires again.
 *   W+0x10 rounds left in this weapon's salvo, W+0x30 sim time of its last shot, W+0x68 0x10000 while engaging,
 *   W+0x48 / W+0x4C shown max / current (floats), W+0x64 / W+0x60 the same as ints. Weapons sharing a stock share S.
 *   UI weapon entry: +0x14 shown max, +0x18 shown current (floats), +0x2C / +0x30 the same as ints (current / max),
 *   +0x00 = the mounted weapon descriptor (W+0x14), the same for every unit of a type. The UI has no real counts.
 */

IMPORT BOOL WINAPI IsBadReadPtr(const void *, u32);

#define DUMP_KEYS_TABLE   0x02026170
#define P_SEL_IDS         0xE8
#define P_SEL_COUNT       0xEC
#define MOD_REV           0x08
#define KEY_WEAPONS       0xF4

static const unsigned short g_dump_keys[] = {0x138, 0x0F0, 0x0E4, 0x03C, 0x164, 0x188, 0x1A0, 0x060, 0x080, 0x0F4};
#define DUMP_NKEYS (sizeof g_dump_keys / sizeof g_dump_keys[0])

/* ---- output helpers ---- */

static u32 g_dump_t0, g_dump_sec, g_dump_lines, g_dump_skipped;

static int dump_budget(void)   /* at most 40 lines a second, so a big fight can't flood the log */
{
    u32 now = GetTickCount();
    if (now - g_dump_sec >= 1000) {
        if (g_dump_skipped) {
            sbuf b = {{0}, 0};
            sb_s(&b, "wgmod: dump: "); sb_i(&b, (int)g_dump_skipped); sb_s(&b, " lines skipped (rate limit)\n");
            log_s(b.b);
        }
        g_dump_sec = now; g_dump_lines = 0; g_dump_skipped = 0;
    }
    if (g_dump_lines >= 40) { g_dump_skipped++; return 0; }
    g_dump_lines++;
    return 1;
}

/* A long line: the 160-byte sbuf is too small for a full dump. */
typedef struct { char b[1024]; u32 n; } lbuf;
static void lb_s(lbuf *l, const char *t) { while (*t && l->n < sizeof l->b - 2) l->b[l->n++] = *t++; l->b[l->n] = 0; }
static void lb_sb(lbuf *l, sbuf *s) { lb_s(l, s->b); s->n = 0; s->b[0] = 0; }
static void lb_end(lbuf *l) { lb_s(l, "\n"); log_s(l->b); }

static void sb_hex(sbuf *s, u32 v, int digits)
{
    const char *hex = "0123456789abcdef";
    char t[9]; int n = 0;
    for (int i = digits - 1; i >= 0; i--) t[n++] = hex[(v >> (i * 4)) & 15];
    t[n] = 0;
    sb_s(s, t);
}

/* A dword whose type is unknown: small ints as ints, plausible floats as floats, the rest as hex. */
static void sb_val(sbuf *s, u32 v)
{
    int iv = (int)v;
    u32 e = (v >> 23) & 0xFF;
    if (iv > -100000 && iv < 100000) { sb_i(s, iv); return; }
    if (e >= 127 - 14 && e <= 127 + 24) {
        float f; memcpy(&f, &v, 4);
        float a = f < 0 ? -f : f;
        if (a >= 1000) { sb_i(s, (int)f); sb_s(s, "f"); }
        else { sb_f2(s, f); sb_s(s, "f"); }
        return;
    }
    sb_s(s, "0x"); sb_hex(s, v, 8);
}

static int readable(const void *p, u32 n) { return obj_ptr(p) && !IsBadReadPtr(p, n); }

/* Printable text near a refcounted game string pointer, for recognising names. */
static void sb_gstr(sbuf *s, const u8 *p)
{
    sb_s(s, "'");
    if (readable(p, 48)) {
        u32 run = 0;
        for (u32 i = 4; i < 48; i++) {
            u8 c = p[i];
            if (c >= 32 && c < 127 && c != '\'') { char t[2] = {(char)c, 0}; sb_s(s, t); run++; }
            else if (run) { if (!c) break; sb_s(s, "."); run = 0; }
        }
    }
    sb_s(s, "'");
}

/* ---- UI side ---- */

static u32 g_real_sig[4];
static void dump_real(u32 slot, u32 id, const u8 *data);

static u32 g_dump_sel[4], g_dump_nsel;
static u32 g_dump_rev[4][DUMP_NKEYS];

static void dump_module(u32 id, u32 key, const u8 *m)
{
    if (!dump_budget()) return;
    lbuf l = {{0}, 0};
    sbuf b = {{0}, 0};
    sb_s(&b, "wgmod: ui unit "); sb_i(&b, (int)id); sb_s(&b, " key 0x"); sb_hex(&b, key, 3);
    sb_s(&b, " rev "); sb_i(&b, (int)*(const u32 *)(m + MOD_REV)); sb_s(&b, ":");
    lb_sb(&l, &b);
    for (u32 o = 0x0C; o < 0x4C; o += 4) {
        sb_s(&b, " "); sb_hex(&b, o, 2); sb_s(&b, "="); sb_val(&b, *(const u32 *)(m + o));
        lb_sb(&l, &b);
    }
    lb_end(&l);
}

static void dump_weapons(u32 id, const u8 *m)
{
    const u8 *tur = *(const u8 *const *)(m + 0x20);
    u32 nt = *(const u32 *)(m + 0x24);
    if (dump_budget()) {
        sbuf b = {{0}, 0};
        sb_s(&b, "wgmod: ui unit "); sb_i(&b, (int)id); sb_s(&b, " weapons rev ");
        sb_i(&b, (int)*(const u32 *)(m + MOD_REV)); sb_s(&b, ", "); sb_i(&b, (int)nt); sb_s(&b, " turrets\n");
        log_s(b.b);
    }
    if (nt > 16 || !readable(tur, nt * 0x28)) return;
    for (u32 t = 0; t < nt; t++, tur += 0x28) {
        const u8 *wp = *(const u8 *const *)(tur + 0x20);
        u32 nw = *(const u32 *)(tur + 0x24);
        if (dump_budget()) {
            lbuf l = {{0}, 0};
            sbuf b = {{0}, 0};
            sb_s(&b, "wgmod:   turret "); sb_i(&b, (int)t); sb_s(&b, ": state "); sb_val(&b, *(const u32 *)tur);
            sb_s(&b, " weapon "); sb_val(&b, *(const u32 *)(tur + 4)); sb_s(&b, " aim "); sb_val(&b, *(const u32 *)(tur + 8));
            sb_s(&b, " reload "); sb_val(&b, *(const u32 *)(tur + 0xC)); sb_s(&b, " hit "); sb_val(&b, *(const u32 *)(tur + 0x10));
            lb_sb(&l, &b);
            sb_s(&b, " flags 0x"); sb_hex(&b, tur[0x14], 2); sb_s(&b, " 18="); sb_val(&b, *(const u32 *)(tur + 0x18));
            sb_s(&b, " 1c="); sb_val(&b, *(const u32 *)(tur + 0x1C)); sb_s(&b, ", "); sb_i(&b, (int)nw); sb_s(&b, " weapons");
            lb_sb(&l, &b);
            lb_end(&l);
        }
        if (nw > 16 || !readable(wp, nw * 0x34)) continue;
        for (u32 w = 0; w < nw; w++, wp += 0x34) {
            if (!dump_budget()) continue;
            lbuf l = {{0}, 0};
            sbuf b = {{0}, 0};
            float cur, max;
            memcpy(&cur, wp + 0x14, 4); memcpy(&max, wp + 0x18, 4);
            sb_s(&b, "wgmod:     weapon "); sb_i(&b, (int)w); sb_s(&b, ": shown "); sb_f2(&b, cur); sb_s(&b, "/");
            sb_f2(&b, max); sb_s(&b, " stock "); sb_i(&b, *(const int *)(wp + 0x1C)); sb_s(&b, " on ");
            sb_i(&b, wp[0x28]); sb_s(&b, " 00="); sb_val(&b, *(const u32 *)wp);
            lb_sb(&l, &b);
            sb_s(&b, " 20="); sb_val(&b, *(const u32 *)(wp + 0x20)); sb_s(&b, " 24="); sb_val(&b, *(const u32 *)(wp + 0x24));
            sb_s(&b, " 29="); sb_i(&b, wp[0x29]); sb_s(&b, " 2c="); sb_val(&b, *(const u32 *)(wp + 0x2C));
            sb_s(&b, " 30="); sb_val(&b, *(const u32 *)(wp + 0x30));
            lb_sb(&l, &b);
            for (u32 k = 0; k < 4; k++) {
                sb_s(&b, " s"); sb_i(&b, (int)k); sb_s(&b, "=");
                sb_gstr(&b, *(const u8 *const *)(wp + 4 + 4 * k));
                lb_sb(&l, &b);
            }
            lb_end(&l);
        }
    }
}

static void dump_ui(const u8 *p)
{
    const u32 *ids = *(const u32 *const *)(p + P_SEL_IDS);
    u32 n = *(const u32 *)(p + P_SEL_COUNT);
    if (n > 4) n = 4;
    if (!n || !readable(ids, 4 * n)) { g_dump_nsel = 0; return; }

    int changed = n != g_dump_nsel;
    for (u32 i = 0; i < n && !changed; i++) changed = ids[i] != g_dump_sel[i];
    if (changed) {
        g_dump_nsel = n;
        sbuf b = {{0}, 0};
        sb_s(&b, "wgmod: dump: selection "); sb_i(&b, (int)(GetTickCount() - g_dump_t0)); sb_s(&b, " ms, ids");
        for (u32 i = 0; i < n; i++) { g_dump_sel[i] = ids[i]; sb_s(&b, " "); sb_i(&b, (int)ids[i]); }
        sb_s(&b, "\n");
        log_s(b.b);
        memset(g_dump_rev, 0xFF, sizeof g_dump_rev);
        memset(g_real_sig, 0, sizeof g_real_sig);
    }

    void *map = unit_map();
    const u8 *keys = *(const u8 *const *)DUMP_KEYS_TABLE;
    if (!map || !heap_ptr(keys)) return;
    for (u32 i = 0; i < n; i++) {
        void *unit = UnitMapFind(map, ids[i]);
        if (!heap_ptr(unit)) continue;
        for (u32 k = 0; k < DUMP_NKEYS; k++) {
            const u8 *m = ProxyModule(unit, *(const u32 *)(keys + g_dump_keys[k]));
            if (!readable(m, 0x4C)) continue;
            if (g_dump_keys[k] == KEY_WEAPONS) dump_real(i, ids[i], m);
            u32 rev = *(const u32 *)(m + MOD_REV);
            if (rev == g_dump_rev[i][k]) continue;
            /* UI modules once per selection (some change every tick); the "real unit" lines track the ammo. */
            if (g_dump_rev[i][k] != 0xFFFFFFFFu) continue;
            g_dump_rev[i][k] = rev;
            if (g_dump_keys[k] == KEY_WEAPONS) dump_weapons(ids[i], m);
            else dump_module(ids[i], g_dump_keys[k], m);
        }
    }
}

/* ---- sim side ---- */

/* The sim weapon manager M (TWeaponManagerModule, vtable 0x19BF3A8) publishes to the UI through its bridge
 * B = [M+0xC] (TCommonGameplayUnitModuleIATo3D, vtable 0x19BF87C) in 0xDAF8F0. B holds three
 * TUnitLogicWeaponManagerModuleData buffers: +0x1C written by the sim, copied to +0x20 (slot 0xDB3240), then to
 * the UI copy [B+0x18] (slot 0xDB3500), which is what ProxyModule returns. The hook remembers B -> M; the lookup
 * finds the bridge whose buffer is the panel's data. */
#define WMOD_MAX 4096
#define VT_SIM_WEAPONS 0x019BF3A8
#define VT_IATO3D_WPN  0x019BF87C
static struct { const u8 *volatile b; u8 *m; } g_wmod[WMOD_MAX];

static void wmod_put(const u8 *b, u8 *m)
{
    u32 h = (u32)(((__SIZE_TYPE__)b >> 4) * 2654435761u) & (WMOD_MAX - 1);
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (WMOD_MAX - 1);
        if (g_wmod[k].b == b) { g_wmod[k].m = m; return; }
        if (!g_wmod[k].b) { g_wmod[k].m = m; g_wmod[k].b = b; return; }
    }
    g_wmod[h].m = m;
    g_wmod[h].b = b;
}

static fn_void orig_wpn_publish;
static void THISCALL hk_wpn_publish(void *mod)   /* sim side, on every weapon change: no logging */
{
    u8 *m = mod;
    const u8 *b = *(const u8 *const *)(m + 0xC);
    if (b && *(const u32 *)b == VT_IATO3D_WPN) wmod_put(b, m);
    orig_wpn_publish(mod);
}

/* Which bridge buffer is data: 0x18 / 0x1C / 0x20, or 0. */
static u32 bridge_slot(const u8 *b, const u8 *data)
{
    if (!readable(b, 0x24) || *(const u32 *)b != VT_IATO3D_WPN) return 0;
    for (u32 o = 0x18; o <= 0x20; o += 4)
        if (*(const u8 *const *)(b + o) == data) return o;
    return 0;
}

static int sim_ok(const u8 *m, const u8 *b)
{
    return readable(m, 0xD0) && *(const u32 *)m == VT_SIM_WEAPONS && *(const u8 *const *)(m + 0xC) == b;
}

/* The sim weapon manager behind UI weapon data (checked against its bridge: the unit may have died).
 * Selection slots cache the last match, otherwise the table is scanned. */
static struct { const u8 *data, *b; u8 *m; } g_real_cache[4];

static u8 *sim_weapons(u32 slot, const u8 *data, u32 *which)
{
    *which = 0;
    if (g_real_cache[slot].data == data && sim_ok(g_real_cache[slot].m, g_real_cache[slot].b) &&
        (*which = bridge_slot(g_real_cache[slot].b, data)) != 0)
        return g_real_cache[slot].m;
    for (u32 k = 0; k < WMOD_MAX; k++) {
        const u8 *b = g_wmod[k].b;
        u8 *m = g_wmod[k].m;
        if (!b) continue;
        u32 o = bridge_slot(b, data);
        if (!o || !sim_ok(m, b)) continue;
        g_real_cache[slot].data = data; g_real_cache[slot].b = b; g_real_cache[slot].m = m;
        *which = o;
        return m;
    }
    return 0;
}

/* Sim time in seconds: 0xBB04D0 = ticks [[0x201D318]+0xD0] * 0.2 (0xAAEDF0). -1 outside a match. */
#define SIM_CLOCK 0x0201D318
static float sim_now(void)
{
    const u8 *c = *(const u8 *const *)SIM_CLOCK;
    if (!readable(c, 0xD4)) return -1;
    return (float)*(const int *)(c + 0xD0) * 0.2f;
}

/* One line per selected unit with the real ammo of each weapon, logged when a count, state or reload time changes. */

static void dump_real(u32 slot, u32 id, const u8 *data)
{
    u32 which;
    u8 *m = sim_weapons(slot, data, &which);
    float now = sim_now();
    lbuf l = {{0}, 0};
    sbuf b = {{0}, 0};
    u32 sig = 2166136261u;
#define SIG(v) (sig = (sig ^ (u32)(v)) * 16777619u)
    sb_s(&b, "wgmod: real unit "); sb_i(&b, (int)id);
    if (!m) {
        u32 nb = 0;
        for (u32 k = 0; k < WMOD_MAX; k++) nb += g_wmod[k].b != 0;
        sb_s(&b, ": no sim module for data 0x"); sb_hex(&b, (u32)(__SIZE_TYPE__)data, 8);
        sb_s(&b, " ("); sb_i(&b, (int)nb); sb_s(&b, " bridges known)");
        SIG(data);
    } else {
        sb_s(&b, " M=0x"); sb_hex(&b, (u32)(__SIZE_TYPE__)m, 8); sb_s(&b, " via B+0x"); sb_hex(&b, which, 2);
        sb_s(&b, " t="); sb_f2(&b, now); sb_s(&b, "s");
        SIG(m);
    }
    lb_sb(&l, &b);
    const u8 *const *tur = m ? *(const u8 *const *const *)(m + 0x20) : 0;
    u32 nt = m ? *(const u32 *)(m + 0x24) : 0;
    if (nt > 16 || !readable(tur, 4 * nt)) nt = 0;
    for (u32 t = 0; t < nt; t++) {
        const u8 *T = tur[t];
        if (!readable(T, 0x28)) continue;
        const u8 *wp = *(const u8 *const *)(T + 0x20);
        u32 nw = *(const u32 *)(T + 0x24);
        if (nw > 16 || !readable(wp, nw * 0x70)) continue;
        for (u32 w = 0; w < nw; w++, wp += 0x70) {
            const u8 *s = *(const u8 *const *)(wp + 0x6C);
            sb_s(&b, " | T"); sb_i(&b, (int)t); sb_s(&b, "W"); sb_i(&b, (int)w);
            if (!readable(s, 0x30)) { sb_s(&b, " no stock"); lb_sb(&l, &b); continue; }
            int res = *(const int *)s, cur = *(const int *)(s + 8), per = *(const int *)(s + 0x10);
            int shots = *(const int *)(s + 0x14), cap = *(const int *)(s + 0x18), state = *(const int *)(s + 0x28);
            float ready; memcpy(&ready, s + 0x20, 4);
            SIG(res); SIG(cur); SIG(state); SIG(*(const u32 *)(s + 0x20));
            if (per <= 0) { sb_s(&b, " units/shot "); sb_i(&b, per); lb_sb(&l, &b); continue; }
            sb_s(&b, " S=0x"); sb_hex(&b, (u32)(__SIZE_TYPE__)s, 8);
            sb_s(&b, " rounds "); sb_i(&b, (res + cur) / per); sb_s(&b, "/"); sb_i(&b, cap / per);
            sb_s(&b, " salvo "); sb_i(&b, cur / per); sb_s(&b, "/"); sb_i(&b, shots);
            sb_s(&b, " state "); sb_i(&b, state);
            sb_s(&b, " ["); sb_i(&b, res); sb_s(&b, "+"); sb_i(&b, cur); sb_s(&b, "/"); sb_i(&b, per); sb_s(&b, "]");
            if (now >= 0 && ready > now) { sb_s(&b, " reload "); sb_f2(&b, ready - now); sb_s(&b, "s"); }
            lb_sb(&l, &b);
        }
    }
#undef SIG
    if (sig == g_real_sig[slot] || !dump_budget()) return;
    g_real_sig[slot] = sig;
    lb_end(&l);
}

/* Called from the panel draw hook while the panel is shown, every 6th frame. */
static u32 g_dump_frame;
static void dump_frame(const u8 *panel)
{
    if (!g_panel_dump || ++g_dump_frame % 6) return;
    if (!*(void **)SEL_HANDLER) return;
    dump_ui(panel);
}

static void install_panel_dump(void)
{
    if (!g_panel_dump) return;
    /* 0xDAF8F0 publish(M): sub esp,8; push ebp; mov ebp,ecx; mov [esp+8],ebp; then mov ecx,[ebp+0xc] (bridge) */
    static const u8 b_pub[10] = {0x83, 0xEC, 0x08, 0x55, 0x8B, 0xE9, 0x89, 0x6C, 0x24, 0x08};
    static const u8 c_pub[3] = {0x8B, 0x4D, 0x0C};
    static const u8 c_bwr[7] = {0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x1C, 0xFF};       /* 0xA64240 bridge: data at +0x1C */
    static const u8 c_clk[6] = {0x8B, 0x0D, 0x18, 0xD3, 0x01, 0x02};             /* 0xBB04D0: mov ecx,[0x201D318] */
    static const u8 c_tick[9] = {0x51, 0x66, 0x0F, 0x6E, 0x81, 0xD0, 0x00, 0x00, 0x00}; /* 0xAAEDF0: movd xmm0,[ecx+0xd0] */
    static const u8 c_ids[6] = {0x8B, 0x86, 0xE8, 0x00, 0x00, 0x00};    /* Update: mov eax,[esi+0xe8] */
    static const u8 c_cnt[7] = {0x83, 0xBE, 0xEC, 0x00, 0x00, 0x00, 0x00}; /* cmp dword [esi+0xec],0 */
    static const u8 c_wkey[6] = {0x8B, 0x88, 0xF4, 0x00, 0x00, 0x00};   /* 0xB1F740: weapon key at table+0xF4 */
    static const u8 c_tur[6] = {0x8B, 0x41, 0x24, 0x89, 0x85, 0x78};    /* Update: turret count [module+0x24] */
    static const u8 c_wpn[4] = {0x8B, 0x46, 0x24, 0x89};                /* weapon count [turret+0x24] */
    static const u8 c_cur[3] = {0xF3, 0x0F, 0x10};                      /* movss xmm0,[edx+0x14] */

    if (!bytes_match(0xDAF8F0, b_pub, 10) || !bytes_match(0xDAF8FA, c_pub, 3) ||
        !bytes_match(0xA64240, c_bwr, 7) || !bytes_match(0xBB04D0, c_clk, 6) || !bytes_match(0xAAEDF0, c_tick, 9) ||
        *(const u32 *)0x019BF3DC != 0xDB1F40 || *(const u32 *)(0x019BF87C + 0x20) != 0xA64240 ||
        !bytes_match(0x11E0121, c_ids, 6) || !bytes_match(0x11E0090, c_cnt, 7) ||
        !bytes_match(0xB1F745, c_wkey, 6) || !bytes_match(0x11E10CF, c_tur, 6) ||
        !bytes_match(0x11E10F2, c_wpn, 4) || !bytes_match(0x11DECBA, c_cur, 3)) {
        log_s("wgmod: panel dump disabled (expected WarGame3.exe build 131544)\n");
        g_panel_dump = 0;
        return;
    }
    orig_wpn_publish = (fn_void)hook(0xDAF8F0, b_pub, 10, (void *)hk_wpn_publish);
    g_dump_t0 = GetTickCount();
    log_s(orig_wpn_publish ? "wgmod: panel dump enabled\n" : "wgmod: panel dump: sim hook failed\n");
}
