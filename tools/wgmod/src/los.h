/* Alt-held ground visibility for WarGame3.exe build 131544.
 * Query work stays on the existing IA cursor thread; rendering receives values only. */
typedef short (WINAPI *fn_key_state)(int);
typedef void (THISCALL *fn_cursor_feedback)(void *, u32, void *, void *, int);
typedef struct {
    u32 id, spatial, spatial_kind;
    int has_position;
    float position[3], eye[3];
} los_unit;
static fn_cursor_feedback orig_cursor_feedback;
static fn_key_state g_los_key_state;
static long long g_los_frequency;

/* Cursor distances first divide by 26 (BDE937), then the tactical proxy applies
 * GD's MultiplicateurMetreRTSVersDistanceFeedbackTactique (BD7607). The live
 * setting is copied from descriptor+244 to 1DA3F48 at B91FC2; stock GD uses .35.
 * Reading it on the query thread also respects data mods. */
static const float *g_los_distance_multiplier = (const float *)0x1DA3F48;
static float los_units_per_metre(void)
{
    float multiplier = *g_los_distance_multiplier;
    return multiplier >= 0.001f && multiplier <= 1000 ? 26.0f / multiplier : 0;
}
static int los_finite(float v) { return v > -1000000000.0f && v < 1000000000.0f; }
static int los_close(float a, float b, float tolerance)
{ return los_finite(a) && los_finite(b) && a-b <= tolerance && b-a <= tolerance; }

static void los_capture_unit(los_unit *out, u8 *unit, const float *position_override)
{
    memset(out, 0, sizeof *out);
    if (!unit) return;
    out->id = *(u32 *)(unit + 0x20);
    u8 *spatial = (u8 *)(*(u32 *)(unit + 0xE4) & ~3u);
    out->spatial = (u32)spatial;
    if (!heap_ptr(spatial)) return;
    out->spatial_kind = *(u32 *)(spatial + 0xE4);
    memcpy(out->position, spatial + 0x30, sizeof out->position);
    memcpy(out->eye, position_override ? (const void *)position_override : spatial + 0x30,
           sizeof out->eye);
    u8 *descriptor = (u8 *)(*(u32 *)(spatial + 4));
    if (!heap_ptr(descriptor)) return;
    /* Exactly B54390/B50790: base position + descriptor's sight-point offset. */
    for (int i = 0; i < 3; i++) out->eye[i] += ((float *)(descriptor + 0x34))[i];
    out->has_position = 1;
}

typedef u8 (THISCALL *fn_los_terrain)(void *, const float *, const float *, float *, int);
static fn_los_terrain g_los_terrain = (fn_los_terrain)0xBAED80;
static void **g_los_terrain_manager = (void **)0x201D31C;

static int los_ground_height(float x, float y, float *height)
{
    /* BAED80 converts XYZ to XZY internally. Keep game coordinates here. */
    float from[3] = {x,y,1000000}, to[3] = {x,y,-1000000}, hit[3];
    if (!los_finite(x) || !los_finite(y) || !*g_los_terrain_manager ||
        !g_los_terrain(*g_los_terrain_manager,from,to,hit,0) ||
        !los_close(hit[0],x,2) || !los_close(hit[1],y,2) || !los_finite(hit[2])) return 0;
    *height = hit[2];
    return 1;
}

#include "los_overlay.h"
#include "los_update.h"
#include "los_mesh.h"

static void THISCALL hk_cursor_feedback(void *cursor, u32 event, void *order, void *position, int flag)
{
    /* Reentrant/competing calls forward normally and never touch the producer. */
    if (!g_los_overlay || !__sync_bool_compare_and_swap(&g_los_overlay_worker,0,1)) {
        orig_cursor_feedback(cursor,event,order,position,flag); return;
    }
    orig_cursor_feedback(cursor,event,order,position,flag);
    los_update(cursor);
    __sync_lock_release(&g_los_overlay_worker);
}

static u32 los_code_hash(u32 address, u32 length)
{
    u32 hash = 2166136261u;
    for (u32 i = 0; i < length; i++) hash = (hash ^ ((u8 *)address)[i]) * 16777619u;
    return hash;
}

static void install_los(void)
{
    if (!g_los_overlay) { log_s("wgmod: LOS off in wgmod.ini\n"); return; }
    /* Guard the recovered game layouts and every query/task entry before hooking. */
    static const struct { u32 address, length, hash; } guards[] = {
        {0xB3B860,0x743,0x7B5BE5AAu}, {0xBDE0D0,0x24D,0x70079FADu},
        {0xB91FC2,0x10,0xF02D4954u}, {0xBD7607,0x20,0x3286B4CAu},
        {0xBAF300,0x19A,0x76DE387Du}, {0xBAF220,0xCB,0x326B7FCFu},
        {0xB97A20,0x8F,0xBA5104CCu}, {0xBAED80,0xD1,0x399755F7u},
        {0xBAEE60,0xB1,0x59A30DFEu}, {0x1308E30,0x2D9,0xAF79F7A2u},
        {0xA72D10,0x35,0x7AE3EA01u}, {0xBB12B0,0x120,0x1E75EBF0u},
        {0xA7F590,0x40,0x8576C479u}, {0xAEDCB0,0x7C2,0x16C7E228u},
        {0xAB06F0,0x30,0xE00065C6u}, {0xAAC940,0x40,0xE8E45290u},
        {0xAB01E0,0x6A,0xEE2A4529u}, {0xAEAE70,0x40,0x91E63871u},
        {0xAEBC20,0x3F,0x4C4C3E69u}, {0x528B40,0x30,0x295C7185u},
        {0x52B2D0,0x20,0xB744D952u}, {0x52B230,0x30,0x78B8D4B4u},
        {0x130AA30,0x1AB,0x00B144DDu}, {0x1305750,0xFD,0x3714CD2Bu},
        {0x1308160,0x20E,0x2F8D8EC7u}, {0x588D00,0x40,0x2C7A2E40u},
        {0x58D630,0x40,0xDE56FAF9u}, {0x1305390,0x34,0x9A6AB12Au},
        {0x58E490,0x49,0x45A7C8F6u},
        {0x1304F50,0x24,0x0A4313E8u}, {0x1304F80,0x40,0xE893B81Au}
    };
    for (u32 i = 0; i < sizeof guards/sizeof guards[0]; i++)
        if (los_code_hash(guards[i].address,guards[i].length) != guards[i].hash) {
            log_s("wgmod: LOS disabled (query/task helper fingerprint mismatch)\n");
            g_los_overlay = 0; return;
        }

    g_los_key_state = (fn_key_state)GetProcAddress(GetModuleHandleA("user32.dll"),"GetAsyncKeyState");
    if (!g_los_key_state || !QueryPerformanceFrequency(&g_los_frequency) || g_los_frequency <= 0) {
        log_s("wgmod: LOS disabled (input or timer unavailable)\n");
        g_los_overlay = 0; return;
    }
    static const u8 prologue[5] = {0x55,0x8B,0xEC,0x6A,0xFF};
    orig_cursor_feedback = (fn_cursor_feedback)hook(0xBDE0D0,prologue,5,(void *)hk_cursor_feedback);
    if (!orig_cursor_feedback) { g_los_overlay = 0; return; }
    install_los_render_task();
    if (g_los_overlay) log_s("wgmod: LOS enabled; select one ground unit/helicopter and hold Alt\n");
}
