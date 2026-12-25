/* Rolling, consumed hit totals. Caller serializes access; no engine calls or pointers. */
#ifndef WGMOD_EVENT_POLICY_H
#define WGMOD_EVENT_POLICY_H
#define EP_UNITS 1024
#define EP_HITS 64
typedef struct { u32 time; float damage, suppression; } ep_hit;
typedef struct {
    u32 id, used, first, count, last;
    ep_hit hit[EP_HITS];
} ep_unit;
typedef struct { ep_unit unit[EP_UNITS]; } ep_policy;

static ep_unit *ep_slot(ep_policy *p, u32 id, u32 now, u32 window)
{
    u32 start = id*2654435761u & (EP_UNITS-1), oldest = start, free_at = EP_UNITS;
    for (u32 i = 0; i < EP_UNITS; i++) {
        u32 at = (start+i)&(EP_UNITS-1);
        ep_unit *u = &p->unit[at];
        if (u->used && u->id == id) return u;
        if (!u->used) { if (free_at == EP_UNITS) free_at = at; break; }
        if (now-u->last > window && free_at == EP_UNITS) free_at = at;
        if (now-u->last > now-p->unit[oldest].last) oldest = at;
    }
    ep_unit *u = &p->unit[free_at < EP_UNITS ? free_at : oldest];
    memset(u,0,sizeof *u); u->used = 1; u->id = id;
    return u;
}
/* Exact timestamps, inclusive window. Overflow drops oldest contributions conservatively.
 * Clearing on visible/unknown positions prevents banking hits while watching a unit. */
static u32 ep_add(ep_policy *p, u32 id, u32 now, u32 window, float damage, float suppression,
                  float damage_min, float suppression_min, int eligible)
{
    ep_unit *u = ep_slot(p,id,now,window);
    u->last = now;
    if (!eligible) { u->first = u->count = 0; return 0; }
    while (u->count && now-u->hit[u->first].time > window) {
        u->first = (u->first+1)%EP_HITS; u->count--;
    }
    if (!(damage > 0 && damage < 1e30f)) damage = 0;
    if (!(suppression > 0 && suppression < 1e30f)) suppression = 0;
    if (!damage && !suppression) return 0;
    u32 at = (u->first+u->count-1)%EP_HITS;
    if (!u->count || u->hit[at].time != now) {
        if (u->count == EP_HITS) { u->first = (u->first+1)%EP_HITS; u->count--; }
        at = (u->first+u->count++)%EP_HITS;
        u->hit[at].time = now; u->hit[at].damage = u->hit[at].suppression = 0;
    }
    u->hit[at].damage += damage; u->hit[at].suppression += suppression;
    float d = 0, s = 0;
    for (u32 i = 0; i < u->count; i++) {
        ep_hit *h = &u->hit[(u->first+i)%EP_HITS]; d += h->damage; s += h->suppression;
    }
    u32 result = (d > 0 && d >= damage_min ? 1u : 0u) | (s > 0 && s >= suppression_min ? 2u : 0u);
    for (u32 i = 0; result && i < u->count; i++) {
        ep_hit *h = &u->hit[(u->first+i)%EP_HITS];
        if (result&1) h->damage = 0;
        if (result&2) h->suppression = 0;
    }
    return result;
}
enum { EP_DRAW, EP_AHEAD, EP_BEHIND };
/* The game's result rule (0xC15750 with the ratio from 0xC17840): the leader's score over the other's, each at least 1,
 * minus one. Below the first victory step it is a draw. */
static int ep_score_state(int ours, int theirs, float margin)
{
    float a = ours > 1 ? (float)ours : 1.0f, b = theirs > 1 ? (float)theirs : 1.0f;
    if (a > b) return margin > a/b-1.0f ? EP_DRAW : EP_AHEAD;
    return margin > b/a-1.0f ? EP_DRAW : EP_BEHIND;
}
typedef struct { int reported, candidate; u32 since; } ep_score; /* zeroed: a draw, as at 0:0 */
/* Debounce: returns 1 once a state other than the reported one has lasted `hold` ms without interruption. */
static int ep_score_step(ep_score *s, int state, u32 now, u32 hold, int *previous)
{
    if (state != s->candidate) { s->candidate = state; s->since = now; }
    if (s->candidate == s->reported || now-s->since < hold) return 0;
    *previous = s->reported; s->reported = s->candidate;
    return 1;
}
/* Camera's world-to-clip matrix: row-vector layout, native [-1,1] frustum bounds. */
static int ep_on_screen(const float *m, const float *p)
{
    float c[4];
    for (u32 i = 0; i < 4; i++) c[i] = p[0]*m[i]+p[1]*m[4+i]+p[2]*m[8+i]+m[12+i];
    return c[3] > 0 && c[0] >= -c[3] && c[0] <= c[3] &&
        c[1] >= -c[3] && c[1] <= c[3] && c[2] >= -c[3] && c[2] <= c[3];
}
#endif
