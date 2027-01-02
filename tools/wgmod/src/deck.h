/* The player's own deck, and which kinds of units of theirs are on the map: for the DEV tab and its full test. Only reads, only
 * the local player's. IA thread, once a second while the DEV tab is switched on.
 *
 * A team's TTeamDeckModule (bank 2 of the module tables, key +210, by the team's id at TTeam+20; 0xC08839) has the deck in
 * use at +10: a TCurrentWargameNationDeck with a hash map at +8 (count in the low 27 bits, entries at +C). Its entries lie one after the
 * other, 0x44 bytes each: +0 the unit's descriptor, +C and +10 the numbers still to be bought, one for each experience
 * level (0xBC1650 reads them). A descriptor has its Factory, the deck's category, at +A8 (registered at 0xB9F67D), and the unit itself has
 * its descriptor at +28. Requires orders.h, events.h, dev_state.h. */
#ifndef WGMOD_DECK_H
#define WGMOD_DECK_H

#define DK_VT_MODULE 0x019ADEACu
#define DK_VT_DECK   0x019ABDECu
#define DK_MOST      256

static int g_dk_ok = -1;        /* -1 not looked yet; 0: another build */
/* Written by the IA thread. cards: kinds of units of this category in the deck; left: units that can still be bought; map: on the map. */
static struct { volatile int known; u32 tick, cards[DK_KINDS], left[DK_KINDS], map[DK_KINDS]; const u8 *named[DK_KINDS]; char name[DK_KINDS][40]; } g_dk;

/* Whether a descriptor has the part whose key is at this place of the table at 0x2026170: its list of parts is at +2C, 8 bytes each, as
 * in_vehicle (incoming.h) reads it. */
static int dk_has(const u8 *descriptor, u32 key_offset)
{
    const u8 *keys = *g_in_part_keys;
    if (!mapped_ptr(descriptor,0x34) || !mapped_ptr(keys,key_offset+4)) return 0;
    u32 key = *(const u32 *)(keys+key_offset), n = *(const u32 *)(descriptor+0x30);
    const u8 *list = (const u8 *)*(const u32 *)(descriptor+0x2C);
    if (!n || n > 256 || !mapped_ptr(list,n*8)) return 0;
    for (u32 i = 0; i < n; i++) if (*(const u32 *)(list+i*8) == key) return 1;
    return 0;
}
#define DK_PART_MOVES  0x90     /* MouvementHandlerModuleName, 0xB192C0 */
#define DK_PART_SUPPLY 0x188    /* SupplyModuleName, 0xB19988 */

static int dk_kind(const u8 *descriptor)
{
    if (!mapped_ptr(descriptor,0xAC)) return -1;
    /* the supply category also has command units and depots: only what drives or flies and carries supply will do */
    if (*(const u32 *)(descriptor+0xA8) == 3 && !(dk_has(descriptor,DK_PART_MOVES) && dk_has(descriptor,DK_PART_SUPPLY))) return -1;
    u32 factory = *(const u32 *)(descriptor+0xA8);
    for (int k = 0; k < DK_KINDS; k++) if (g_dk_factory[k] == factory) return k;
    return -1;
}
static int dk_kind_of_unit(u32 sim)
{
    const u8 *unit = od_object(sim);
    return mapped_ptr(unit,0x2C) ? dk_kind((const u8 *)*(const u32 *)(unit+0x28)) : -1;
}

static const u8 *dk_deck(const u8 *team)
{
    const u8 *m = mapped_ptr(team,0x24) ? module_of(2,0x210,*(const u32 *)(team+0x20)) : 0;
    if (!mapped_ptr(m,0x18) || *(const u32 *)m != DK_VT_MODULE) return 0;
    const u8 *deck = (const u8 *)*(const u32 *)(m+0x10);
    return mapped_ptr(deck,0x34) && *(const u32 *)deck == DK_VT_DECK ? deck : 0;
}

static void dk_read(const u8 *team, u32 *cards, u32 *left, const u8 **first)
{
    const u8 *deck = dk_deck(team);
    u32 n = deck ? *(const u32 *)(deck+8) & 0x7FFFFFF : 0;
    const u8 *entry = deck ? (const u8 *)*(const u32 *)(deck+0xC) : 0;
    if (!n || n > DK_MOST || !mapped_ptr(entry,n*0x44)) return;
    for (u32 i = 0; i < n; i++, entry += 0x44) {
        const u8 *descriptor = (const u8 *)*(const u32 *)entry;
        int k = dk_kind(descriptor);
        if (k < 0) continue;
        const u32 *number = (const u32 *)*(const u32 *)(entry+0xC);
        u32 levels = *(const u32 *)(entry+0x10), sum = 0;
        if (levels <= 16 && mapped_ptr(number,levels*4)) for (u32 v = 0; v < levels; v++) if (number[v] < 10000) sum += number[v];
        cards[k]++; left[k] += sum;
        if (!first[k]) first[k] = descriptor;
    }
}

/* As events_unit names a unit. */
static void dk_name(const u8 *descriptor, char *out, u32 cap)
{
    typedef void *(THISCALL *unit_name_fn)(const void *, u32 *, int, int, u32 *);
    u32 ref = 0, empty = 0;
    out[0] = 0;
    if (!mapped_ptr(descriptor,0x68)) return;
    ((unit_name_fn)0xB9C370)(descriptor,&ref,0,0,&empty);
    events_wstring(&ref,out,cap);
    ((fn_void)0x4F92A0)(&ref);
    pm_strip_tags(out);
}

static void dk_look(u32 now)
{
    static const wg_fingerprint guards[] = {
        /* The module's making, the lookup of a number, the map's find and copy, a team's module, the field Factory, the name. */
        {0xBF2B45,0x57,0xA0A35AA8u}, {0xBC1650,0x80,0x1899B444u}, {0xBBA980,0x5A,0x6F0C74DEu}, {0xBBEF1F,0x31,0x1AA0A0F9u},
        {0xC08839,0x58,0x6A97E23Cu}, {0xB9F67D,0x18,0xF57BAFCDu}, {0xBBE124,0x40,0x6B6ACED3u}, {0x19ADEAC,0x54,0x8A5C0331u}, {0xB9C370,0x40,0x985614EDu},
        {0xB192AE,0x18,0x1FC77407u}, {0xB19976,0x18,0xCB680BAAu},
    };
    if (g_dk_ok < 0) { g_dk_ok = images_match(guards,sizeof guards/sizeof guards[0]); if (!g_dk_ok) log_s("dui: dev: the deck cannot be read (fingerprint mismatch)\n"); }
    if (!g_dk_ok || (g_dk.known && now-g_dk.tick < 1000)) return;
    g_dk.tick = now;
    u32 cards[DK_KINDS] = {0}, left[DK_KINDS] = {0}, map[DK_KINDS] = {0};
    const u8 *first[DK_KINDS] = {0};
    dk_read(g_od_round.player,cards,left,first);
    module_span spans[2];
    if (module_spans(module_collection(0,0xC8),spans))
        for (u32 s = 0; s < 2; s++) for (u32 i = 0; i < spans[s].n && i < 65536; i++) {
            const u8 *se = module_slot(&spans[s],i);
            if (!mapped_ptr(se,0x1C) || *(const u32 *)se != OD_VT_STATE_ENGINE) continue;
            u32 sim = *(const u32 *)(se+8);
            int k = od_owner(sim) == g_od_round.player ? dk_kind_of_unit(sim) : -1;
            if (k >= 0) map[k]++;
        }
    for (u32 k = 0; k < DK_KINDS; k++) {
        if (first[k] != g_dk.named[k]) { g_dk.named[k] = first[k]; if (first[k]) dk_name(first[k],g_dk.name[k],sizeof g_dk.name[k]); else g_dk.name[k][0] = 0; }
        g_dk.cards[k] = cards[k]; g_dk.left[k] = left[k]; g_dk.map[k] = map[k];
    }
    __sync_synchronize();
    g_dk.known = 1;
}
#endif
