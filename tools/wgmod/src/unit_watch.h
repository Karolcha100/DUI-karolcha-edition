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
/* known: 0 a free slot, 1 added, 2 heard of, 3 being freed. It only changes by compare and swap: both threads free slots. sim: the unit's id there when last looked for (contacts.h). stack: the first
 * unit of the stack it was switched on with. */
typedef struct { volatile u32 id; u32 hit, told, known, sim, stack; } uw_unit;
typedef struct {
    uw_unit unit[UW_MAX];
    volatile u32 count;      /* slots in use; nothing is looked up while 0 */
    volatile int ready;      /* the feature behind it works: its button is shown */
} uw_set;
static uw_set g_uw[UW_SETS];
static struct { u32 at, set; } g_uw_alert[UW_SETS];   /* uw_alert */

#define UW_LEAVING 3u
static int uw_used(const uw_unit *w) { u32 k = w->known; return k && k != UW_LEAVING; }
/* From added to heard of. Not when it has just been freed: that slot would be in use again, with nobody in it. */
static void uw_heard(uw_unit *w) { __sync_bool_compare_and_swap(&w->known,1u,2u); }

static uw_unit *uw_find(const u32 set, u32 id)
{
    uw_set *s = &g_uw[set];
    if (!s->count || id == UW_NONE) return 0;
    for (u32 i = 0; i < UW_MAX; i++) if (uw_used(&s->unit[i]) && s->unit[i].id == id) return &s->unit[i];
    return 0;
}

#ifndef UW_BETWEEN
#define UW_BETWEEN(set,id)     /* tests/selection.c: what the other thread does between finding a slot and freeing it */
#endif
/* Frees the slot if unit id still has it. The one thread that does counts it off. */
static void uw_free(u32 set, uw_unit *w, u32 id)
{
    u32 k = w->known;
    if (!k || k == UW_LEAVING || !__sync_bool_compare_and_swap(&w->known,k,UW_LEAVING)) return;
    if (w->id != id) { w->known = k; return; }      /* freed and given to another unit meanwhile */
    w->id = UW_NONE;
    __sync_synchronize();
    w->known = 0;
    __sync_fetch_and_sub(&g_uw[set].count,1);
}
static void uw_remove(u32 set, u32 id)
{
    uw_unit *w = uw_find(set,id);
    UW_BETWEEN(set,id);
    if (w) uw_free(set,w,id);
}

static int uw_add(u32 set, u32 id)
{
    if (id == UW_NONE || uw_find(set,id)) return 1;
    for (u32 i = 0; i < UW_MAX; i++) {
        uw_unit *w = &g_uw[set].unit[i];
        if (w->known) continue;
        w->hit = w->told = 0; w->sim = UW_NONE; w->stack = id; w->id = id;
        __sync_fetch_and_add(&g_uw[set].count,1);       /* first: whoever frees it takes it off again */
        w->known = 1;
        return 1;
    }
    return 0;
}

/* One kind's button is gone: nobody is watched with it. */
static void uw_clear_set(u32 set) { for (u32 i = 0; i < UW_MAX; i++) uw_free(set,&g_uw[set].unit[i],g_uw[set].unit[i].id); }

static void uw_clear(void)
{
    for (u32 s = 0; s < UW_SETS; s++) {
        uw_clear_set(s);
        g_uw_alert[s].set = 0;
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
    for (u32 i = 0; on && i < n; i++) { uw_unit *w = uw_find(set,id[i]); if (w) w->stack = id[0]; }
    return on;
}

/* Switches the whole stack of unit id off, as its button would. */
static void uw_remove_stack(u32 set, u32 id)
{
    uw_unit *w = uw_find(set,id);
    if (!w) return;
    u32 stack = w->stack;
    for (u32 i = 0; i < UW_MAX; i++) {
        uw_unit *o = &g_uw[set].unit[i];
        u32 its = o->id;
        if (uw_used(o) && o->stack == stack) uw_free(set,o,its);
    }
}

/* Whether an alert of this kind may sound at game time now: not within pause of the last one, whichever unit that was
 * about. The ones that do not still get their row in the log. */
static int uw_alert(u32 set, u32 now, u32 pause)
{
    if (g_uw_alert[set].set && now >= g_uw_alert[set].at && now-g_uw_alert[set].at < pause) return 0;
    g_uw_alert[set].at = now; g_uw_alert[set].set = 1;
    return 1;
}

/* The bell: a hit on unit id at game time now. 1 when it is to be announced. */
static int uw_hit(u32 id, u32 now)
{
    uw_unit *w = uw_find(UW_BELL,id);
    if (!w) return 0;
    int news = w->known == 1 || now-w->hit > UW_QUIET_MS || now-w->told >= UW_AGAIN_MS;
    w->hit = now;
    if (news) { w->told = now; uw_heard(w); }
    return news;
}
#endif
