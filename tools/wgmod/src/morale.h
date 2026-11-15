/* Suppression snapshot packing and morale label hooks. Requires config.h, game_api.h and patch.h. */
#ifndef WGMOD_MORALE_H
#define WGMOD_MORALE_H

/*
 * How it works (addresses are fixed: the exe has no ASLR):
 *   sim side   TModernWarfareDamageModule (IA)            UI side   selection panel
 *     +0x00C  bridge (IA->UI snapshot publisher)          0x11DE900 SetMoraleState(this, state)
 *     +0x190  suppression damage (float)                    this+0xB0 cockpit style guide
 *     +0x1B0  morale state 0..3                             this+0xC0 text widget
 *   0xC95E00  UpdateMoraleFromSuppression(module)
 *   0xCA04C0  PublishAll(module, ...)    -> snapshot+0x20 = state
 *   0xBFEA80  GetEffectiveMaxSuppression(module) -> float
 *
 * The UI only ever receives the 0..3 state, so after the game publishes we overwrite the snapshot's
 * state field with a packed value (marker | max | suppression | state). The UI hook unpacks it, lets the
 * original set colour + word, then replaces the text with the number. The panel is the only reader of
 * that field (checked: all users of the damage snapshot type id 0xB12880).
 */

#define DMG_BRIDGE      0x00C
#define DMG_SUPPRESSION 0x190
#define DMG_STATE       0x1B0
#define SNAP_STATE      0x020
#define PANEL_TEXT      0x0C0

#define GetEffectiveMaxSuppression ((fn_float)0x00BFEA80)
#define GameAlloc                  ((fn_alloc)0x00528A20)
#define FmtStringCtor              ((fn_ptr_ptr)0x004E6B00)  /* (this, const char *) */
#define TextFromParametric         ((fn_ptr_ptr)0x007310B0)  /* (text*, obj*) */
#define WidgetSetText              ((fn_ptr_ptr)0x010E6300)  /* (widget, text*) */
#define TextDtor                   ((fn_void)0x00732230)

#define VT_PARAMETRIC_TEXT_INT 0x019FBE74  /* TParametricLocalisedText<char[3], int, ...> */
#define VT_ARG_CHAR3           0x019FB104  /* TArgForLocalisedFormat<char[3]> */
#define VT_ARG_INT             0x019FBE5C  /* TArgForLocalisedFormat<int> */
#define VT_ARG_NONE            0x0197E9B4  /* TArgForLocalisedFormat<NotAParameter> */
#define STR_PERCENT1           0x019313C4  /* "%1" */

/* packed snapshot state: bit30 marker | bits17-29 max | bits2-16 value | bits0-1 state */
#define PACK_MARK 0x40000000u

static u32 pack(int state, float supp, float max)
{
    if (supp < 0) supp = 0;
    if (max < 1) max = 1;
    u32 s = (u32)supp; if ((float)s < supp) s++;          /* ceil: only 0 when fully recovered */
    u32 m = (u32)(max + 0.5f);
    if (s > 0x7FFF) s = 0x7FFF;
    if (m > 0x1FFF) m = 0x1FFF;
    return PACK_MARK | (m << 17) | (s << 2) | ((u32)state & 3);
}

/* Last packed value published per damage module, to avoid republishing every regen tick. */
#define CACHE_SIZE 4096
static struct { void *mod; u32 val; } g_cache[CACHE_SIZE];

static u32 *cache_slot(void *mod)
{
    u32 h = ((u32)mod >> 4) * 2654435761u;
    for (u32 i = 0; i < 16; i++) {
        u32 k = (h + i) & (CACHE_SIZE - 1);
        if (g_cache[k].mod == mod || g_cache[k].mod == 0) { g_cache[k].mod = mod; return &g_cache[k].val; }
    }
    /* A full run: take over the first slot, without the evicted module's value (0 is never a packed value). Calm
     * units of one type all pack to the same value, so keeping it made the next publish look redundant and left
     * this module's snapshot with whatever it last held. */
    u32 k = h & (CACHE_SIZE - 1);
    g_cache[k].mod = mod;
    g_cache[k].val = 0;
    return &g_cache[k].val;
}

static void publish_packed(u8 *mod, int force)
{
    void **bridge = *(void ***)(mod + DMG_BRIDGE);
    if (!bridge) return;
    int state = *(int *)(mod + DMG_STATE);
    if (state < 0 || state > 3) return;
    u32 v = pack(state, *(float *)(mod + DMG_SUPPRESSION), GetEffectiveMaxSuppression(mod));
    u32 *slot = cache_slot(mod);
    if (!force && *slot == v) return;
    *slot = v;
    fn_ptr get_writable = (fn_ptr)(*(void ***)bridge)[0x20 / 4];
    u8 *snap = get_writable(bridge);
    if (snap) *(u32 *)(snap + SNAP_STATE) = v;
}

/* sim side */
static fn_void orig_update_morale;
static void THISCALL hk_update_morale(void *mod)
{
    orig_update_morale(mod);
    publish_packed(mod, 0);
}

static fn_void_ptr orig_publish_all;  /* (module, arg) ret 4 */
static void THISCALL hk_publish_all(void *mod, void *arg)
{
    orig_publish_all(mod, arg);
    publish_packed(mod, 1);
}

/* UI side */
static void set_widget_int(void *widget, int value)
{
    u32 *obj = GameAlloc(0x38);
    if (!obj) return;
    obj[0] = VT_PARAMETRIC_TEXT_INT;
    obj[1] = 0;
    obj[2] = VT_ARG_CHAR3;
    FmtStringCtor(&obj[3], (void *)STR_PERCENT1);
    obj[4] = VT_ARG_INT;
    obj[5] = (u32)value;
    for (int i = 6; i < 14; i++) obj[i] = VT_ARG_NONE;

    u32 text[8] = {0};
    TextFromParametric(text, obj);
    WidgetSetText(widget, text);
    TextDtor(text);
}

static fn_void_int orig_set_morale;
static void THISCALL hk_set_morale(void *panel, int packed)
{
    u32 p = (u32)packed;
    if ((p & 0xC0000000u) != PACK_MARK) { orig_set_morale(panel, packed); return; }

    int state = (int)(p & 3);
    int value = (int)((p >> 2) & 0x7FFF);
    int max = (int)((p >> 17) & 0x1FFF);
    orig_set_morale(panel, state);

    if (g_mode == MODE_PERCENT && max > 0) value = (value * 100 + max - 1) / max;
    void *widget = *(void **)((u8 *)panel + PANEL_TEXT);
    if (widget) set_widget_int(widget, value);
}

/* Build 131544: cover the layouts we read/write, every directly called helper,
 * and the fabricated parametric text object's vtables and consumers. Check all
 * of these BEFORE staging either sim publisher; generic hook prefixes alone
 * cannot establish that the packed snapshot can be consumed safely. */
static const wg_fingerprint g_morale_guards[] = {
    {0xC95E00,0xB6,0xACD068C1u}, /* morale update / suppression and state offsets */
    {0xCA04C0,0x37,0x928E86E3u}, /* damage publish / bridge and snapshot offsets */
    {0x11DE900,0x12C,0x075631B8u}, /* morale UI / text widget offset and dispatch table */
    {0xBFEA80,0xE9,0x1208AF4Du}, /* effective max suppression */
    {0x528A20,0x33,0xC269119Du}, /* game allocator */
    {0x4E6B00,0x3D,0x2CA96AD9u}, /* format string constructor */
    {0x7310B0,0x2C,0x7A1E8CD2u}, /* parametric text constructor */
    {0x10E6300,0x8C,0xACBEA371u}, /* widget text setter */
    {0x732230,0x26,0xAA7374E0u}, /* text destructor */
    {0xA64240,0x13,0x4EDBDCA6u}, /* writable bridge snapshot */
    {0x19B6054,0x28,0xD7FB9AA2u}, /* damage bridge vtable, including writable slot */
    {0x19FBE74,0x8,0x96501401u}, /* parametric integer text vtable */
    {0x19FB104,0x14,0x150BC826u}, /* format string argument vtable */
    {0x19FBE5C,0x14,0xF7DBD5FEu}, /* integer argument vtable */
    {0x197E9B4,0x14,0x95F7E272u}, /* unused argument vtable */
    {0x19313C4,0x3,0xB2E0B479u}, /* percent-one format string */
    {0x117BAA0,0x79,0x0F1F6AB4u}, /* parametric object size and argument offsets */
    {0x1174290,0x17D,0x18899C54u}, /* parametric formatter */
    {0x1171380,0x2F,0x36231A34u}, /* format argument destructor */
    {0x1184A10,0x59,0x1987AB78u}, /* integer argument formatter */
    {0x1184A70,0x63,0x4E204B59u}, /* integer argument expansion */
};

static void install_morale(void)
{
    static const u8 b_update[5] = {0x51, 0x56, 0x57, 0x8B, 0xF1};   /* push ecx; push esi; push edi; mov esi,ecx */
    static const u8 b_publish[5] = {0x56, 0xFF, 0x74, 0x24, 0x08};  /* push esi; push [esp+8] */
    static const u8 b_setmor[5] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};   /* push ebp; mov ebp,esp; push -1 */

    for (u32 i = 0; i < sizeof g_morale_guards/sizeof g_morale_guards[0]; i++)
        if (!image_matches(&g_morale_guards[i])) {
            log_s("wgmod: morale number disabled (build/layout fingerprint mismatch)\n");
            return;
        }

    /* The enclosing patch transaction installs all three or none. */
    if (!bytes_match(0xC95E00, b_update, 5) || !bytes_match(0xCA04C0, b_publish, 5) ||
        !bytes_match(0x11DE900, b_setmor, 5)) {
        log_s("wgmod: morale number disabled (expected WarGame3.exe build 131544)\n");
        return;
    }
    orig_set_morale = (fn_void_int)hook(0x11DE900, b_setmor, 5, (void *)hk_set_morale);
    orig_update_morale = (fn_void)hook(0xC95E00, b_update, 5, (void *)hk_update_morale);
    orig_publish_all = (fn_void_ptr)hook(0xCA04C0, b_publish, 5, (void *)hk_publish_all);
    log_s("wgmod: morale number enabled\n");
}

#endif
