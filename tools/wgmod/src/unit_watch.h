/* The units the player wants to hear about, set with two buttons beside the unit panel (panel_layout.h draws them,
 * panel_buttons.h takes their clicks): the bell, a unit is attacked (events.h), and the binoculars, it sees an enemy
 * (contacts.h). Ids only, no game objects: the UI's ids, which are not the sim's (unit_ids.h). The UI
 * thread adds and removes; the sim thread looks up, and keeps each unit's own times. Requires u32 and memset. */
#ifndef WGMOD_UNIT_WATCH_H
#define WGMOD_UNIT_WATCH_H

#define UW_MAX      64
#define UW_NONE     0xFFFFFFFFu
#define UW_QUIET_MS 10000u   /* of game time without a hit: the next one is a new attack */
#define UW_AGAIN_MS 30000u   /* a lasting attack is announced again this often */

enum { UW_BELL, UW_EYES, UW_SETS };
/* known: 0 a free slot, 1 added, 2 heard of. sim: the unit's id there when last looked for (contacts.h). */
typedef struct { volatile u32 id; u32 hit, told, known, sim; } uw_unit;
typedef struct {
    uw_unit unit[UW_MAX];
    volatile u32 count;      /* slots in use; nothing is looked up while 0 */
    volatile int ready;      /* the feature behind it works: its button is shown */
} uw_set;
static uw_set g_uw[UW_SETS];

static uw_unit *uw_find(const u32 set, u32 id)
{
    uw_set *s = &g_uw[set];
    if (!s->count || id == UW_NONE) return 0;
    for (u32 i = 0; i < UW_MAX; i++) if (s->unit[i].known && s->unit[i].id == id) return &s->unit[i];
    return 0;
}

static void uw_remove(u32 set, u32 id)
{
    uw_unit *w = uw_find(set,id);
    if (!w) return;
    w->id = UW_NONE; w->known = 0;
    __sync_fetch_and_sub(&g_uw[set].count,1);
}

static int uw_add(u32 set, u32 id)
{
    if (id == UW_NONE || uw_find(set,id)) return 1;
    for (u32 i = 0; i < UW_MAX; i++) {
        uw_unit *w = &g_uw[set].unit[i];
        if (w->known) continue;
        w->hit = w->told = 0; w->sim = UW_NONE; w->id = id;
        __sync_synchronize();
        w->known = 1;
        __sync_fetch_and_add(&g_uw[set].count,1);
        return 1;
    }
    return 0;
}

static void uw_clear(void)
{
    for (u32 s = 0; s < UW_SETS; s++) {
        for (u32 i = 0; i < UW_MAX; i++) { g_uw[s].unit[i].known = 0; g_uw[s].unit[i].id = UW_NONE; }
        g_uw[s].count = 0;
    }
}

/* Whether all of a stack is watched; one click makes the whole stack so, or none of it. */
static int uw_all(u32 set, const u32 *id, u32 n)
{
    for (u32 i = 0; i < n; i++) if (!uw_find(set,id[i])) return 0;
    return n != 0;
}
static int uw_toggle(u32 set, const u32 *id, u32 n)
{
    int on = !uw_all(set,id,n);
    for (u32 i = 0; i < n; i++) if (on) on = uw_add(set,id[i]); else uw_remove(set,id[i]);
    return on;
}

/* The bell: a hit on unit id at game time now. 1 when it is to be announced. */
static int uw_hit(u32 id, u32 now)
{
    uw_unit *w = uw_find(UW_BELL,id);
    if (!w) return 0;
    int news = w->known == 1 || now-w->hit > UW_QUIET_MS || now-w->told >= UW_AGAIN_MS;
    w->hit = now;
    if (news) { w->told = now; w->known = 2; }
    return news;
}
#endif
