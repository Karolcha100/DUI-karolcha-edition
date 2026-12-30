/* The warnings beside the rail: each stands for its own time, a new one under the ones already there; when one is over, the
 * lower ones move up. Pure; the caller serializes access and gives the time. Requires event_queue.h. */
#ifndef WGMOD_BANNERS_H
#define WGMOD_BANNERS_H

#define BN_MAX 5
enum { BN_AIRCRAFT, BN_ATTACK, BN_CONTACT, BN_KINDS };
typedef struct { char text[96]; u32 kind, subject, tick, revision; } bn_banner;   /* revision: its row in the log */
typedef struct { bn_banner b[BN_MAX]; u32 n; } bn_list;

static void bn_remove(bn_list *l, u32 i)
{
    for (l->n--; i < l->n; i++) l->b[i] = l->b[i+1];
}

/* Drops those whose time (ms by kind) is over. */
static void bn_expire(bn_list *l, const u32 *ms, u32 now)
{
    for (u32 i = 0; i < l->n;)
        if (now-l->b[i].tick >= ms[l->b[i].kind]) bn_remove(l,i); else i++;
}

/* Shows text. One that says the same of the same unit, or names a plane that was unidentified until now, takes the old
 * one's place and starts its time again. When all places are taken the oldest goes. */
static void bn_show(bn_list *l, u32 kind, const char *text, u32 subject, u32 revision, const u32 *ms, u32 now)
{
    bn_expire(l,ms,now);
    if (kind >= BN_KINDS || !ms[kind]) return;
    u32 at = 0;
    for (; at < l->n; at++)
        if (l->b[at].kind == kind && l->b[at].subject == subject && (kind == BN_AIRCRAFT || same_text(l->b[at].text,text))) break;
    if (at == l->n) {
        if (l->n == BN_MAX) { bn_remove(l,0); at--; }
        l->n++;
    }
    bn_banner *b = &l->b[at];
    eq_copy(b->text,text,sizeof b->text);
    b->kind = kind; b->subject = subject; b->revision = revision; b->tick = now;
}

/* The one shown last, or 0. */
static const bn_banner *bn_newest(const bn_list *l, u32 now)
{
    const bn_banner *best = 0;
    for (u32 i = 0; i < l->n; i++) if (!best || now-l->b[i].tick <= now-best->tick) best = &l->b[i];
    return best;
}
#endif
