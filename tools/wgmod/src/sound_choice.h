/* The options page's SOUNDS tab: what each event can play, and which of it does. The game's own cues, then the .wav files in the
 * folder `sounds` beside dui.dll, then whatever else dui.ini had for that event (several files, or one from elsewhere).
 *
 * UI thread. The events' threads only look whether a sound has a cue; its path is read where it is played, on this thread.
 * Nothing of Windows here; settings.h reads the folder. Requires event_queue.h and event_sound.h. */
#ifndef WGMOD_SOUND_CHOICE_H
#define WGMOD_SOUND_CHOICE_H

#define SD_FOLDER "sounds"
#define SD_FILES  100
#define SD_NAME   100
/* Name, what dui.ini gets, the cue. The destroyed unit's cue is the alarm's file under another name, so it is not offered twice. */
static const struct { const char *name, *ini; u32 cue; } g_sd_built[] = {
    {"OFF","0",ES_SILENT}, {"ALARM","1",ES_ALARM}, {"ZONE SECURED","objective_secured",ES_OBJECTIVE_SECURED},
    {"ZONE LOST","objective_lost",ES_OBJECTIVE_LOST}, {"ZONE TAKEN BY ENEMY","objective_secured_by_enemy",ES_OBJECTIVE_ENEMY},
    {"SUPPLY LOST","supply_vehicle_lost",ES_SUPPLY_LOST}, {"BEACON","beacon_placed",ES_BEACON},
    {"AIR CORRIDOR LOST","air_corridor_lost",ES_AIR_LOST}, {"SEA CORRIDOR LOST","naval_corridor_lost",ES_NAVAL_LOST},
};
#define SD_BUILT 9
_Static_assert(sizeof g_sd_built/sizeof g_sd_built[0] == SD_BUILT,"the grid counts on nine");
#define SD_MOST (SD_BUILT+SD_FILES+1)        /* the longest list */

static char g_sd_file[SD_FILES][SD_NAME];
static u32 g_sd_files;
static u32 g_sd_default[EQ_KINDS];           /* the shipped sound's place, or ~0: its file is not there */
static u32 g_sd_choice[EQ_KINDS];            /* the rows' values: a place in the list above */
static es_sound g_sd_own[EQ_KINDS];          /* cue set: the last entry, from dui.ini */

static u32 sd_count(u32 kind) { return SD_BUILT+g_sd_files+(g_sd_own[kind].cue != 0); }

static int sd_order(const char *a, const char *b)
{
    while (*a && es_lower((u8)*a) == es_lower((u8)*b)) { a++; b++; }
    return es_lower((u8)*a)-es_lower((u8)*b);
}
/* A file of the folder; in alphabetical order. 0 when dui.ini could not hold it or there is no room. */
static int sd_add(const char *name)
{
    u32 n = slen(name), at = 0;
    if (n < 5 || n >= SD_NAME || !es_equal(name+n-4,".wav") || *name == ' ') return 0;
    for (u32 i = 0; i < n; i++) if ((u8)name[i] < 32 || name[i] == '?' || name[i] == '|' || name[i] == '"') return 0;    /* '?': not in this code page */
    if (slen(g_dir)+sizeof SD_FOLDER+n >= ES_PATH || g_sd_files == SD_FILES) return 0;
    while (at < g_sd_files && sd_order(g_sd_file[at],name) < 0) at++;
    if (at < g_sd_files && !sd_order(g_sd_file[at],name)) return 0;
    for (u32 i = g_sd_files++; i > at; i--) memcpy(g_sd_file[i],g_sd_file[i-1],SD_NAME);
    memcpy(g_sd_file[at],name,n+1);
    return 1;
}

/* The path without g_dir when it starts with that: how dui.ini has it. */
static const char *sd_relative(const char *path)
{
    u32 n = slen(g_dir);
    for (u32 i = 0; i < n; i++) if (es_lower((u8)path[i]) != es_lower((u8)g_dir[i])) return path;
    return path+n;
}
static int sd_is_file(const char *path, const char *name)
{
    const char *p = sd_relative(path), *f = SD_FOLDER;
    while (*f && es_lower((u8)*p) == *f) { p++; f++; }
    return !*f && (*p == '/' || *p == '\\') && es_equal(p+1,name);
}
/* A sound's place in the list, or ~0. */
static u32 sd_find(const es_sound *s)
{
    if (s->cue == ES_DESTROYED) return 1;
    if (s->cue != ES_WAV) { for (u32 i = 0; i < SD_BUILT; i++) if (g_sd_built[i].cue == s->cue) return i; }
    else if (s->files == 1) for (u32 i = 0; i < g_sd_files; i++) if (sd_is_file(s->path,g_sd_file[i])) return SD_BUILT+i;
    return ~0u;
}
/* After dui.ini or the folder was read: every event's place in the list as it is now. */
static void sd_refresh(void)
{
    for (u32 k = 0; k < EQ_KINDS; k++) {
        u32 at = sd_find(&g_events_sound[k]);
        if (at == ~0u) g_sd_own[k] = g_events_sound[k];
        else if (g_sd_own[k].cue && sd_find(&g_sd_own[k]) != ~0u) g_sd_own[k].cue = 0;
        g_sd_choice[k] = at == ~0u ? sd_count(k)-1 : at;
        es_sound shipped;
        u32 used = g_es_pool_used;
        g_sd_default[k] = es_parse(&shipped,k,eq_default_sounds[k],g_dir) ? sd_find(&shipped) : ~0u;
        g_es_pool_used = used;
    }
}

/* What dui.ini gets for an event's choice, in g_es_value. */
static const char *sd_ini(u32 kind)
{
    u32 c = g_sd_choice[kind], n = 0;
    if (c < SD_BUILT) return g_sd_built[c].ini;
    g_es_value[0] = 0;
    if (c < SD_BUILT+g_sd_files) {
        eq_copy(g_es_value,SD_FOLDER "/",sizeof g_es_value);
        eq_copy(g_es_value+sizeof SD_FOLDER,g_sd_file[c-SD_BUILT],SD_NAME);
        return g_es_value;
    }
    const char *path = g_sd_own[kind].path;
    for (u32 i = 0; i < g_sd_own[kind].files; i++, path += slen(path)+1) {
        const char *p = sd_relative(path);
        if (n+slen(p)+2 > sizeof g_es_value) break;
        if (i) g_es_value[n++] = '|';
        eq_copy(g_es_value+n,p,sizeof g_es_value-n); n += slen(p);
    }
    return g_es_value;
}

/* Puts an event's choice to work. */
static void sd_take(u32 kind)
{
    u32 c = g_sd_choice[kind];
    es_sound s;
    if (c >= SD_BUILT+g_sd_files) s = g_sd_own[kind];
    else {
        u32 used = g_es_pool_used;
        if (!es_parse(&s,kind,sd_ini(kind),g_dir)) s.cue = 0;
        /* paths stay where they are as long as the game runs (one may be playing), but each only once */
        else if (s.cue == ES_WAV) for (const char *p = g_es_pool; p < g_es_pool+used; p += slen(p)+1)
            if (es_equal(p,s.path)) { s.path = p; g_es_pool_used = used; break; }
    }
    es_sound *to = &g_events_sound[kind];
    to->cue = 0; to->files = s.files; to->path = s.path; to->cue = s.cue;      /* red, the PACT voice, stays */
    g_events_sound_warned &= ~EQ_BIT(kind);
}

/* Entry c of an event's list. */
static void sd_name(sbuf *b, u32 kind, u32 c)
{
    if (c < SD_BUILT) { sb_s(b,g_sd_built[c].name); return; }
    if (c >= SD_BUILT+g_sd_files) { sb_s(b,g_sd_own[kind].files > 1 ? "SEVERAL, FROM DUI.INI" : "FROM DUI.INI"); return; }
    char name[SD_NAME];
    const char *f = g_sd_file[c-SD_BUILT];
    u32 n = slen(f)-4;
    for (u32 i = 0; i < n; i++) name[i] = (u8)f[i] < 127 ? f[i] : '_';
    name[n] = 0;
    sb_s(b,name);
}

#endif
