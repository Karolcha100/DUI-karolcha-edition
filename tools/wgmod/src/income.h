/* Purchase-button points and per-tick income, build 131544. Requires config.h, game_api.h and patch.h.
 * Only the three integer-format calls in ProdMenu::Update are redirected. The
 * original update retains its queued-spend calculation, mode-specific additions,
 * localisation, revision checks and no-income / team visibility rules.
 */
#ifndef WGMOD_INCOME_H
#define WGMOD_INCOME_H

#define GameAlloc          ((fn_alloc)0x00528A20)
#define FmtStringCtor      ((fn_ptr_ptr)0x004E6B00)
#define TextFromParametric ((fn_ptr_ptr)0x007310B0)
#define TextDtor           ((fn_void)0x00732230)
#define VT_ARG_NONE        0x0197E9B4  /* TArgForLocalisedFormat<NotAParameter> */

#define INCOME_VT_TEXT_STRING 0x019FC974u /* lstring format, char[] argument */
#define INCOME_VT_ARG_TEXT    0x0197EB2Cu
#define INCOME_VT_ARG_STRING  0x019FC95Cu
#define IncomeTextCopy ((fn_ptr_ptr)0x00730FE0)
typedef void *(__attribute__((cdecl)) *income_fn_format)(void *, void *, const int *);
#define IncomeFormatInt ((income_fn_format)0x01184CB0)

/* Full signed-int range, including INT_MIN, without float rounding or overflow.
 * The UI supplies whole points; the decimal digit is intentionally always zero.
 */
static void income_decimal(char out[14], int value)
{
    char reverse[10];
    u32 magnitude = value < 0 ? 0u - (u32)value : (u32)value;
    u32 n = 0, at = 0;
    do { reverse[n++] = (char)('0' + magnitude % 10); } while (magnitude /= 10);
    if (value < 0) out[at++] = '-';
    while (n) out[at++] = reverse[--n];
    out[at++] = '.'; out[at++] = '0'; out[at] = 0;
}

static void *__attribute__((cdecl)) income_format(void *out, void *format, const int *value)
{
    u32 *obj = GameAlloc(0x44);
    if (!obj) return IncomeFormatInt(out, format, value);
    char decimal[14];
    income_decimal(decimal, *value);
    /* Native owning parametric text: format at +8 (vtable + 16-byte lstring),
     * string argument at +1C, then eight unused arguments. Both constructors
     * retain/copy their input. No caller stack pointer survives this function.
     * Its native deleting destructor releases both retained values and the 0x44
     * allocation, including when the UI resolves the text on a later frame.
     */
    obj[0] = INCOME_VT_TEXT_STRING; obj[1] = 0;
    obj[2] = INCOME_VT_ARG_TEXT;
    IncomeTextCopy(&obj[3], format);
    obj[7] = INCOME_VT_ARG_STRING;
    FmtStringCtor(&obj[8], decimal);
    for (int i = 9; i < 17; i++) obj[i] = VT_ARG_NONE;
    return TextFromParametric(out, obj);
}

static const u32 g_income_calls[] = {0x011DFE58u, 0x011DFF7Fu, 0x011DFFD4u};

static const wg_fingerprint g_income_guards[] = {
    {0x11DFC50,0x3ED,0xECE280A0u}, /* purchase update: both modes, hidden income and three call sites */
    {0x1184CB0,0xD6,0xCE44060Au}, /* original integer format / allocation-failure fallback */
    {0x528A20,0x33,0xC269119Du}, /* game allocator */
    {0x730FE0,0x38,0xC9CAACEAu}, /* lstring copy / retained format */
    {0x4E6B00,0x3D,0x2CA96AD9u}, /* owning narrow string constructor */
    {0x7310B0,0x2C,0x7A1E8CD2u}, /* parametric lstring constructor */
    {0x19FC974,0x8,0xAB805141u}, /* owning text/string parametric vtable */
    {0x197EB2C,0x14,0xE47BE2C2u}, /* lstring argument vtable */
    {0x19FC95C,0x14,0x8B2F4B49u}, /* string argument vtable */
    {0x197E9B4,0x14,0x95F7E272u}, /* unused argument vtable */
    {0x1187910,0x8B,0x2170D962u}, /* native parametric destructor / 0x44 allocation */
    {0x1174410,0x17D,0x255DE560u}, /* native formatter / argument offsets */
    {0x1187720,0x2F,0x2029B0AAu}, /* native string argument destructor */
    {0xBC9BC0,0x75,0xABF6208Fu}, /* native string argument formatter */
    {0xBC9C40,0x86,0x8B51F457u}, /* native string argument expansion */
    {0x928F00,0x7B,0x70F1CF88u}, /* native lstring argument formatter */
    {0x732230,0x26,0xAA7374E0u}, /* lstring destructor */
};

static void install_income(void)
{
    if (!g_income_decimals) return;
    for (u32 i = 0; i < sizeof g_income_guards / sizeof g_income_guards[0]; i++)
        if (!image_matches(&g_income_guards[i])) {
            log_s("wgmod: decimal points/income disabled (build/layout fingerprint mismatch)\n");
            return;
        }
    for (u32 i = 0; i < sizeof g_income_calls / sizeof g_income_calls[0]; i++) {
        u32 at = g_income_calls[i];
        u8 call[5] = {0xE8};
        *(u32 *)(call + 1) = (u32)income_format - at - 5;
        patch_bytes(at, call, sizeof call);
    }
}

#endif
