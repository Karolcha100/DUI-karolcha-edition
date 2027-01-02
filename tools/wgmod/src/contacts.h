/* ------------------------------------------------------------------------------------------------ */
/* The binoculars: a watched unit sees an enemy                                                      */
/*
 * RE: tools/re/aircraft-notes.md, Who sees what. The game knows for each unit whether a team sees it, and only in part who does:
 * the target's scanner module (key +B8, TReverseScannerWithIdentification, vtable 19B7044) keeps the one unit that
 * identified it for each team (+20 + 4*team), and those that made it out without identifying it (data +18, count +1C).
 * It stops looking at the first that identifies it, so a watched unit that sees an enemy somebody else found is in
 * neither. For those the scan's own test is made here (0xB58A90): the observer's optics reach the target's visibility
 * times its distance, and the line of sight is clear (los_ground_query.h, as the LoS tool).
 *
 * Only enemies the local team sees already are looked at: a watched unit cannot know more than its team, and nothing of an
 * unseen unit is read. Against planes only the game's record is used (their optics are not mapped).
 *
 * Runs in od_update on the IA thread: one watched unit per CT_STEP_MS and at most CT_RAYS sight lines, so many watched
 * units are looked at less often, not at a higher cost. The LoS tool uses the same functions on the same thread.
 */
#include "unit_watch.h"

#define CT_VT_SCANNER  0x019B7044u
#define CT_KEY_SCANNER 0xB8
#define CT_ENEMIES     256
#define CT_KNOWN       48        /* enemies remembered per watched unit */
#define CT_STEP_MS     66
#define CT_LIST_MS     400       /* the list of enemies in sight is made this often */
#define CT_RAYS        16
#define CT_FRESH_MS    4000      /* an enemy seen this recently is not looked for again yet */
#define CT_FORGET_MS   30000     /* not seen by the unit this long: news again */
#define CT_QUIET_MS    10000     /* between two reports of one unit */
#define CT_SEEK_MS     500       /* a unit not found in the sim is looked for again this often, */
#define CT_GONE_MS     5000      /* and given up after this */

/* Tells the event log (events.h): `unit` sees `enemy`, and `more` others that are news as well. 1 when it alerted the
 * player, 0 when that was held back because another alert had just sounded. */
static int (*g_ct_contact)(const u8 *unit, const u8 *enemy, int identified, u32 more);

static struct { u32 id, state; } g_ct_enemy[CT_ENEMIES];
static u32 g_ct_enemies, g_ct_listed, g_ct_stepped, g_ct_turn;
/* Beside the watch list's slots. of: the unit this memory is about. first: it still has to look at every enemy once;
 * what it sees by then was there before the player asked. */
/* missing, sought: since when it was not found in the sim, and when it was last looked for; 0 while it is there. */
typedef struct { u32 of, first, next, told, reported, missing, sought; struct { u32 id, tick; } known[CT_KNOWN]; } ct_memory;
static ct_memory g_ct_memory[UW_MAX];
static volatile u32 g_ct_diagnostics;
enum { CT_DIAG_RECORD, CT_DIAG_SIGHT, CT_DIAG_MISSING, CT_DIAG_FOUND };

static void ct_list(u32 team)
{
    module_span spans[2];
    g_ct_enemies = 0;
    if (team >= 25 || !module_spans(module_collection(0,AR_KEY_COMPANY_UNIT),spans)) return;
    for (u32 s = 0; s < 2; s++) {
        if (spans[s].n > 65536 || !mapped_ptr((const void *)spans[s].p,spans[s].n*4)) continue;
        const u32 *list = (const u32 *)spans[s].p;
        for (u32 i = 0; i < spans[s].n && g_ct_enemies < CT_ENEMIES; i++) {
            const u8 *cm = (const u8 *)list[i];
            if (!mapped_ptr(cm,0x14) || *(const u32 *)cm != AR_VT_COMPANY_UNIT) continue;
            u32 id = *(const u32 *)(cm+8);
            const u8 *unit = od_object(id);
            if (!mapped_ptr(unit,0x144)) continue;
            const u8 *visibility = (const u8 *)(*(const u32 *)(unit+0x140) & ~3u);
            if (!mapped_ptr(visibility,0x28+25*16)) continue;
            u32 state = visibility[0x28+team*16];
            if (state != 1 && state != 2) continue;
            const u8 *owner = od_owner(id);
            if (!mapped_ptr(owner,0x60) || ar_relation(team,*(const u32 *)(owner+0x5C)) != 2) continue;
            g_ct_enemy[g_ct_enemies].id = id; g_ct_enemy[g_ct_enemies++].state = state;
        }
    }
}

/* The game's own record that unit `id` sees `enemy`. */
static int ct_recorded(u32 id, u32 enemy, u32 team)
{
    const u8 *m = sim_module(0,CT_KEY_SCANNER,enemy,CT_VT_SCANNER);
    if (!mapped_ptr(m,0x20+25*4)) return 0;
    if (*(const u32 *)(m+0x20+team*4) == id) return 1;
    const u32 *seer = (const u32 *)*(const u32 *)(m+0x18);
    u32 n = *(const u32 *)(m+0x1C);
    if (!n || n > 1024 || !mapped_ptr(seer,n*4)) return 0;
    for (u32 i = 0; i < n; i++) if (seer[i] == id) return 1;
    return 0;
}

/* The watched unit's side of the scan's test, made once per step. optics 0: it cannot look for itself. */
typedef struct { los_ground_context ground; float optics, optics_high; int ready; } ct_observer;
static void ct_observe(ct_observer *o, const u8 *unit, u32 id)
{
    o->ready = 1; o->optics = o->optics_high = 0;
    if (!los_ground_prepare(&o->ground,(void *)unit,0,LOS_MODE_SPOTTING)) return;
    const u8 *scanner = los_ground_optics(id);
    if (!mapped_ptr(scanner,0x38)) return;
    float high = *(const float *)(scanner+0x34);
    o->optics = o->ground.optical_strength;
    o->optics_high = los_finite(high) && high > 0 ? high : 0;
}

/* 1 when the observer can see the enemy; *ray: a sight line was needed to tell. */
static int ct_sees(const ct_observer *o, u32 enemy, int *ray)
{
    const u8 *unit = od_object(enemy);
    *ray = 0;
    float at[3];
    if (!(o->optics > 0) || !mapped_ptr(unit,0x144) || !od_unit_position(unit,enemy,at)) return 0;
    const u8 *spatial = (const u8 *)(*(const u32 *)(unit+0xE4) & ~3u);
    const u8 *visibility = (const u8 *)(*(const u32 *)(unit+0x140) & ~3u);
    if (!mapped_ptr(spatial,0xE8) || !mapped_ptr(visibility,0x28)) return 0;
    u32 kind = *(const u32 *)(spatial+0xE4);
    float optics = o->optics, seen = *(const float *)(visibility+0x24);
    if (kind > 4) return 0;
    if (kind == 4) {   /* a helicopter: between the two optics by its altitude, as 0xCAAAD0 */
        float high = g_los_altitude((void *)spatial,*(const float *)(spatial+0x7C));
        if (!(high >= 0 && high <= 1)) return 0;
        optics += (o->optics_high-optics)*high;
    }
    if (!los_finite(seen) || !(seen > 0) || !(optics > 0)) return 0;
    float distance = od_length(at[0]-o->ground.eye[0],at[1]-o->ground.eye[1]);
    if (distance > o->ground.range || distance*seen > optics*LOS_DETECTION_CALIBRATION) return 0;
    *ray = 1;
    static const float in_the_air[3] = {0,0,0};
    return los_ground_classify(&o->ground,at,kind == 4 ? in_the_air : g_los_ground_offset) == 1;
}

static void ct_look(uw_unit *w, ct_memory *m, const u8 *unit, u32 team, u32 ms)
{
    static ct_observer observer;
    u32 found = 0, more = 0, state = 0, rays = 0, i = 0;
    observer.ready = 0;
    if (m->next >= g_ct_enemies) m->next = 0;
    for (; i < g_ct_enemies && rays < CT_RAYS; i++) {
        u32 at = m->next, id = g_ct_enemy[at].id, slot = 0, oldest = 0;
        m->next = at+1 < g_ct_enemies ? at+1 : 0;
        for (; slot < CT_KNOWN && m->known[slot].id != id; slot++)
            if (!m->known[slot].id || (m->known[oldest].id && ms-m->known[slot].tick > ms-m->known[oldest].tick)) oldest = slot;
        int known = slot < CT_KNOWN;
        if (known && ms-m->known[slot].tick < CT_FRESH_MS) { if (m->first && !m->next) { m->first = 0; break; } continue; }
        int ray = 0, sees = ct_recorded(w->sim,id,team);
        if (sees) { if (first_time(&g_ct_diagnostics,CT_DIAG_RECORD)) log_s("dui: contacts: a watched unit's contact, from the game's record\n"); }
        else {
            if (!observer.ready) ct_observe(&observer,unit,w->sim);
            sees = ct_sees(&observer,id,&ray);
            if (sees && first_time(&g_ct_diagnostics,CT_DIAG_SIGHT)) log_s("dui: contacts: a watched unit's contact, by its own line of sight\n");
        }
        rays += (u32)ray;
        if (sees) {
            int news = !m->first && (!known || ms-m->known[slot].tick > CT_FORGET_MS);
            if (!known) slot = oldest;
            m->known[slot].id = id; m->known[slot].tick = ms;
            if (news && !found) { found = id; state = g_ct_enemy[at].state; }
            else if (news) more++;
        }
        if (m->first && !m->next) { m->first = 0; break; }   /* once round: from now on it is news */
    }
    if (!g_ct_enemies) m->first = 0;
    if (!found) return;
    const u8 *enemy = od_object(found);
    m->told = ms; m->reported = 1; uw_heard(w);
    if (mapped_ptr(enemy,0x144) && g_ct_contact && g_ct_contact(unit,enemy,state == 2,more) && g_eyes_once)
        uw_remove_stack(UW_EYES,w->id);
}

static void ct_update(const u8 *player, u32 team, u32 ms)
{
    uw_set *set = &g_uw[UW_EYES];
    if (!set->count || ms-g_ct_stepped < CT_STEP_MS) return;
    g_ct_stepped = ms;
    if (ms-g_ct_listed >= CT_LIST_MS) { g_ct_listed = ms; ct_list(team); }
    for (u32 i = 0; i < UW_MAX; i++) {   /* the next one in turn that has something to do */
        u32 slot = (g_ct_turn+i)%UW_MAX;
        uw_unit *w = &set->unit[slot];
        u32 id = w->id;
        if (!uw_used(w) || id == UW_NONE) { g_ct_memory[slot].of = UW_NONE; continue; }
        ct_memory *m = &g_ct_memory[slot];
        if (m->of != id || w->known == 1) {
            if (m->of != id || !m->first) { memset(m,0,sizeof *m); m->of = id; m->first = 1; }
            uw_heard(w);
        }
        if (m->reported && ms-m->told < CT_QUIET_MS) continue;
        g_ct_turn = slot+1;
        /* The set has the UI's id. A unit that is not there for CT_GONE_MS is dead; one that changed hands is not ours. */
        if (w->sim == UW_NONE && m->sought && stamp_age(m->sought,ms) < CT_SEEK_MS) continue;
        u32 sim = id_in_sim(id,w->sim);
        w->sim = sim;
        const u8 *unit = sim != UW_NONE ? od_object(sim) : 0;
        if (!mapped_ptr(unit,0x144) || *(const u32 *)(unit+0x20) != sim) {
            if (first_time(&g_ct_diagnostics,CT_DIAG_MISSING)) log_hex("dui: contacts: a watched unit was not found in the sim, UI id ",id);
            w->sim = UW_NONE;
            if (!m->missing) m->missing = stamp_ms(ms);
            m->sought = stamp_ms(ms);
            if (stamp_age(m->missing,ms) > CT_GONE_MS) uw_remove(UW_EYES,id);
            return;
        }
        m->missing = m->sought = 0;
        if (od_owner(sim) != player) { uw_remove(UW_EYES,id); return; }
        if (first_time(&g_ct_diagnostics,CT_DIAG_FOUND)) log_hex("dui: contacts: watching a unit, sim id ",sim);
        ct_look(w,m,unit,team,ms);
        return;
    }
}

/* The scan these layouts come from; a mismatch hides the button (install_orders). */
static const wg_fingerprint g_ct_guards[] = {
    /* Candidate record, the test itself and the optics it asks for; who saw it: +20 per team, the list at +10. */
    {0xCA4B10,0x71,0xF715A269u}, {0xB58A90,0xC0,0xE7617408u}, {0xBA54E0,0xA,0xC80A8659u},
    {0xCAA457,0x30,0x49C4067Cu}, {0xCAA494,0x33,0x8772A39Au}, {0xCAA576,0xF,0x19276322u},
    /* Module key +B8 and the class. */
    {0xA7FD40,0x11,0x283FEA66u}, {0x19B7044,0x20,0xAD27B4E8u},
};
