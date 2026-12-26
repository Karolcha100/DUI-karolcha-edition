/* Event cue configuration. Values are immutable after startup; playback stays on the UI thread. */
#ifndef WGMOD_EVENT_SOUND_H
#define WGMOD_EVENT_SOUND_H

enum {
    ES_SILENT, ES_ALARM, ES_DESTROYED, ES_OBJECTIVE_SECURED, ES_OBJECTIVE_LOST,
    ES_OBJECTIVE_ENEMY, ES_SUPPLY_LOST, ES_BEACON, ES_AIR_LOST, ES_NAVAL_LOST, ES_WAV
};
/* Keep the shipped descriptor spelling. Damage and destruction share Alerte.wav. */
static const char *const es_descriptors[] = {
    0, "akcnow_damaged_unit", "akcnow_destroyed_unit", "akcnow_zone_secured_by_player",
    "akcnow_zone_lost", "akcnow_zone_secured_by_enemy", "acknow_supply_captured_by_enemy",
    "fumigene", "acknow_aerialcorridor_lost", "acknow_maritimecorridor_lost"
};
#define ES_PATH 256 /* PlaySound's limit includes the terminating NUL. */
typedef struct es_sound es_sound;
struct es_sound {
    u32 cue;
    const es_sound *red; /* PACT players hear this instead; 0 = one cue for both sides. */
    char path[ES_PATH];
};
static es_sound g_events_sound[EQ_KINDS], g_events_sound_red[EQ_KINDS];

static u32 es_native(u32 kind)
{
    switch (kind) {
    case EQ_DESTROYED: return ES_DESTROYED;
    case EQ_OBJECTIVE_SECURED: return ES_OBJECTIVE_SECURED;
    case EQ_OBJECTIVE_LOST: case EQ_OBJECTIVE_CONTESTED: return ES_OBJECTIVE_LOST;
    case EQ_OBJECTIVE_ENEMY: return ES_OBJECTIVE_ENEMY;
    case EQ_FOB_LOST: case EQ_SUPPLY_LOST: case EQ_BOAT_LOST: return ES_SUPPLY_LOST;
    case EQ_BEACON: return ES_BEACON;
    case EQ_AIR_LOST: return ES_AIR_LOST;
    case EQ_NAVAL_LOST: return ES_NAVAL_LOST;
    default: return ES_ALARM; /* No original HUD cue: use the generic alarm, not HQ speech. */
    }
}
static int es_lower(int c) { return c >= 'A' && c <= 'Z' ? c+'a'-'A' : c; }
static int es_equal(const char *a, const char *b)
{
    while (*a && es_lower((u8)*a) == es_lower((u8)*b)) { a++; b++; }
    return es_lower((u8)*a) == es_lower((u8)*b);
}
/* Return false for invalid/truncated input; never silently select a different sound. */
static int es_parse(es_sound *out, u32 kind, const char *value, const char *dir)
{
    memset(out,0,sizeof *out);
    char text[ES_PATH];
    u32 n = slen(value);
    if (n >= sizeof text) return 0;
    eq_copy(text,value,sizeof text);
    while (n && (text[n-1] == ' ' || text[n-1] == '\t')) text[--n] = 0;
    char *s = text;
    while (*s == ' ' || *s == '\t') s++;
    n = slen(s);
    if (n >= 2 && ((s[0] == '"' && s[n-1] == '"') || (s[0] == '\'' && s[n-1] == '\''))) {
        s[n-1] = 0; s++; n -= 2;
    }
    if (!*s || es_equal(s,"0")) return 1;
    if (es_equal(s,"1") || es_equal(s,"alarm")) { out->cue = ES_ALARM; return 1; }
    if (es_equal(s,"native")) { out->cue = es_native(kind); return 1; }
    for (u32 i = 0; i < EQ_KINDS; i++) if (es_equal(s,eq_keys[i])) {
        out->cue = es_native(i); return 1;
    }
    /* A custom filename must end in .wav; relative paths are rooted beside version.dll. */
    if (n < 5 || !es_equal(s+n-4,".wav")) return 0;
    int absolute = n >= 3 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) &&
                   s[1] == ':' && (s[2] == '/' || s[2] == '\\');
    absolute |= n >= 2 && ((s[0] == '\\' && s[1] == '\\') || (s[0] == '/' && s[1] == '/'));
    /* Reject drive-relative and root-relative paths, whose meaning depends on process state. */
    if (!absolute && (s[0] == '/' || s[0] == '\\' || (n >= 2 && s[1] == ':'))) return 0;
    u32 prefix = absolute ? 0 : slen(dir);
    if (prefix+n >= sizeof out->path) return 0;
    if (prefix) memcpy(out->path,dir,prefix);
    eq_copy(out->path+prefix,s,sizeof out->path-prefix);
    out->cue = ES_WAV;
    return 1;
}
/* First pending kind wins: match, score, death, losses, hits, gains, players, beacon, timers.
 * A spawn point outranks its parent objective, so its own cue is the one heard when it has one. */
static u32 es_choose(eq_mask pending)
{
    static const u32 order[EQ_KINDS] = {
        EQ_MATCH_ENDED, EQ_MATCH_STARTED, EQ_ENEMY_WINNING, EQ_TEAM_WINNING_LOST, EQ_TEAM_WINNING,
        EQ_ENEMY_WINNING_LOST, EQ_DESTROYED, EQ_SPAWN_LOST, EQ_SPAWN_ENEMY, EQ_OBJECTIVE_LOST, EQ_OBJECTIVE_CONTESTED,
        EQ_OBJECTIVE_ENEMY, EQ_FOB_LOST, EQ_SUPPLY_LOST,
        EQ_BOAT_LOST, EQ_AIR_LOST, EQ_NAVAL_LOST, EQ_DAMAGED, EQ_SUPPRESSED,
        EQ_SPAWN_SECURED, EQ_OBJECTIVE_SECURED, EQ_FOB_CAPTURED, EQ_SUPPLY_CAPTURED, EQ_BOAT_CAPTURED,
        EQ_AIR_SECURED, EQ_NAVAL_SECURED, EQ_SPAWN_LOST_ENEMY, EQ_OBJECTIVE_LOST_ENEMY, EQ_PLAYER_LEFT, EQ_PLAYER_SURRENDERED, EQ_BEACON, EQ_HALF,
        EQ_QUARTER
    };
    for (u32 i = 0; i < EQ_KINDS; i++) if (pending & EQ_BIT(order[i])) return order[i];
    return EQ_KINDS;
}

/* Loaded lazily outside DllMain. Use the system directory, not a DLL beside the game. */
typedef int (WINAPI *es_play_wav_fn)(const char *, void *, u32);
static es_play_wav_fn g_events_play_wav;
static int g_events_wav_loaded;
static eq_mask g_events_sound_warned;
static int es_play_wav(const char *path)
{
    if (!g_events_wav_loaded) {
        g_events_wav_loaded = 1;
        char library[300];
        u32 n = GetSystemDirectoryA(library,sizeof library);
        if (n && n < sizeof library-sizeof "\\winmm.dll") {
            eq_copy(library+n,"\\winmm.dll",sizeof library-n);
            void *module = LoadLibraryA(library);
            if (module) g_events_play_wav = (es_play_wav_fn)GetProcAddress(module,"PlaySoundA");
        }
    }
    /* SND_FILENAME | SND_ASYNC | SND_NODEFAULT: one shot, no system beep on failure.
     * A new custom cue replaces an unfinished custom cue. Filename storage is static. */
    return g_events_play_wav && g_events_play_wav(path,0,0x00020003);
}

#endif
