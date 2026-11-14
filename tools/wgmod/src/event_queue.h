/* Bounded copied-data history. No engine pointers, allocation or rendering.
 * Caller serializes access. Newest first; a merge is a new revision for click safety. */
#ifndef WGMOD_EVENT_QUEUE_H
#define WGMOD_EVENT_QUEUE_H
#define EQ_CAPACITY 20
#define EQ_TEXT 192
enum {
    EQ_BEACON, EQ_HALF, EQ_QUARTER, EQ_DESTROYED, EQ_OBJECTIVE_SECURED,
    EQ_OBJECTIVE_LOST, EQ_OBJECTIVE_ENEMY, EQ_FOB_CAPTURED, EQ_FOB_LOST,
    EQ_SUPPLY_CAPTURED, EQ_SUPPLY_LOST, EQ_AIR_SECURED, EQ_AIR_LOST,
    EQ_NAVAL_SECURED, EQ_NAVAL_LOST, EQ_BOAT_CAPTURED, EQ_BOAT_LOST,
    EQ_DAMAGED, EQ_SUPPRESSED, EQ_KINDS
};
static const char *const eq_keys[EQ_KINDS] = {
    "beacon_placed", "time_half_elapsed", "time_quarter_remaining", "unit_destroyed",
    "objective_secured", "objective_lost", "objective_secured_by_enemy", "fob_captured", "fob_lost",
    "supply_vehicle_captured", "supply_vehicle_lost", "air_corridor_secured", "air_corridor_lost",
    "naval_corridor_secured", "naval_corridor_lost", "supply_boat_captured", "supply_boat_lost",
    "unit_damaged", "unit_suppressed"
};
static const char *const eq_labels[EQ_KINDS] = {
    "Beacon placed", "Half of battle time elapsed", "Quarter of battle time remaining", "Unit destroyed",
    "Objective secured", "Objective lost", "Objective secured by enemy", "FOB captured", "FOB lost",
    "Supply vehicle captured", "Supply vehicle lost", "Air corridor secured", "Air corridor lost",
    "Naval corridor secured", "Naval corridor lost", "Supply boat captured", "Supply boat lost",
    "Unit damaged", "Unit suppressed"
};
typedef struct {
    u32 revision, time_ms, count, kind;
    int located;
    float position[3];
    char text[EQ_TEXT];
} eq_event;
typedef struct {
    eq_event row[EQ_CAPACITY];
    u32 count, serial;
} eq_queue;
static void eq_copy(char *to, const char *from, u32 cap)
{
    u32 i = 0;
    if (!cap) return;
    if (from) for (; i+1 < cap && from[i]; i++) to[i] = from[i];
    to[i] = 0;
}
static int eq_equal(const char *a, const char *b)
{
    for (u32 i = 0; i < EQ_TEXT; i++) {
        if (a[i] != b[i]) return 0;
        if (!a[i]) return 1;
    }
    return 1;
}
static int eq_position(const float *p)
{
    if (!p) return 0;
    for (int i = 0; i < 3; i++)
        if (!(p[i] >= -100000000.0f && p[i] <= 100000000.0f)) return 0;
    return 1; /* zero is a valid world coordinate; NaN/inf are not */
}
/* Returns 1 for a new row, 2 for a merge, 0 for an invalid event. */
static int eq_push(eq_queue *q, u32 kind, const char *text, const float *position, u32 now, u32 merge_ms)
{
    if (kind >= EQ_KINDS || !text || !*text) return 0;
    eq_event e;
    memset(&e,0,sizeof e);
    e.kind = kind; e.time_ms = now; e.count = 1;
    eq_copy(e.text,text,sizeof e.text);
    e.located = eq_position(position);
    if (e.located) memcpy(e.position,position,sizeof e.position);
    u32 at = q->count;
    if (merge_ms) for (u32 i = 0; i < q->count; i++) {
        if (q->row[i].kind == kind && now-q->row[i].time_ms <= merge_ms && eq_equal(q->row[i].text,e.text)) {
            at = i; e.count = q->row[i].count;
            if (e.count != ~0u) e.count++;
            break;
        }
    }
    int merged = at < q->count;
    if (!merged && q->count < EQ_CAPACITY) q->count++;
    if (at >= EQ_CAPACITY) at = EQ_CAPACITY-1;
    for (u32 i = at; i > 0; i--) q->row[i] = q->row[i-1];
    e.revision = ++q->serial;
    if (!e.revision) e.revision = ++q->serial;
    /* A non-spatial latest occurrence must not inherit an older occurrence's target. */
    q->row[0] = e;
    return merged ? 2 : 1;
}
static const eq_event *eq_find(const eq_queue *q, u32 revision)
{
    for (u32 i = 0; i < q->count; i++) if (q->row[i].revision == revision) return &q->row[i];
    return 0;
}
#endif
