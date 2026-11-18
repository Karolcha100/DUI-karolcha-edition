/* Native texture calls mocked; exercise production sizing, placement, tint and per-frame submission. */
#define main panel_render_main
#include "panel.c"
#undef main
#define CHECK(x) do { if (!(x)) { printf("FAIL panel textures line %d: %s\n", __LINE__, #x); fails++; } } while (0)

static u32 draws;
static float dimensions[2] = {64, 32};
static float *texture_size(void *texture, float *out)
{
    CHECK(texture != 0);
    memcpy(out, dimensions, sizeof dimensions);
    return out;
}
static void texture_draw(void *drawer, void *ctx, const float *r, void *texture, const u8 *color, int layer)
{
    CHECK(drawer == (void *)3 && ctx == (void *)2 && layer == -1);
    CHECK(draws < g_pi_n);
    const pi_icon *q = &g_pi[draws++];
    CHECK(texture == q->texture && !memcmp(r, q->r, sizeof q->r));
    u32 rgba = (u32)color[2] << 24 | (u32)color[1] << 16 | (u32)color[0] << 8 | color[3];
    CHECK(rgba == q->rgba);
}

int main(void)
{
    g_pi_size = texture_size; g_pi_draw = texture_draw;
    pm_model m = {0};
    m.n = 1; strcpy(m.name, "Tank");
    for (u32 c = 0; c < PM_COLS; c++) {
        strcpy(m.wname[c], "MACHINE GUN WITH A LONG NAME");
        m.wicon[c] = c + 1;
        m.u[0].w[c] = wpn(c != 1, 100, 100, 10, 10, -1);
    }
    /* Distinct resources, as in the game: rectangles at table+10, textures at +28.
     * Passing the rectangle drawer to the texture helper corrupts its material. */
    pdraw d = {(void *)1, (void *)2, 1, 0, (void *)3};
    g_panel_batch = 1;
    for (int pass = 0; pass < 3; pass++) {
        d.s = pass == 0 ? 1 : pass == 1 ? 1.5f : 2;
        float s = d.s * g_panel_scale / 100.0f;
        g_pb_n = 0;
        pd_panel(&d, 600, 300, &m);
        CHECK(g_pi_n == 3);
        for (u32 c = 0; c < PM_COLS; c++) {
            const pi_icon *q = &g_pi[c];
            const float *cell = g_pl_hits.col[c];
            CHECK(q->texture == (void *)(__SIZE_TYPE__)(c + 1));
            CHECK(q->rgba == (c == 1 ? PX_OFF_T : PX_TEXT));
            CHECK(q->r[0] == cell[0] + snap(8 * s));
            CHECK(q->r[2] - q->r[0] == snap(24 * s));
            CHECK(q->r[3] - q->r[1] == snap(12 * s));
            CHECK(q->r[1] >= cell[1] && q->r[3] <= cell[3]);
        }
        draws = 0; pi_flush(&d);
        CHECK(draws == 3 && !g_pi_n);
    }
    /* A tooltip covering a weapon card must be submitted after its icons. */
    g_panel_batch = 0;
    pd_panel(&d, 600, 300, &m);
    const float *tip = g_pl_hits.tip[0][PL_TIP_VET];
    CHECK(tip[2] > tip[0]);
    pl_ctx c = {0}; c.s = d.s; c.t = 1; c.small = pf_pick(10 * d.s);
    draws = 0;
    pl_tooltip(&d, &c, &m, (tip[0] + tip[2]) / 2, (tip[1] + tip[3]) / 2, 0, 1200);
    CHECK(draws == 3 && !g_pi_n);
    g_panel_batch = 1;
    /* A missing texture drawer drops this frame's icons; it cannot fall back to rectangles. */
    pd_panel(&d, 600, 300, &m);
    CHECK(g_pi_n == 3);
    d.texture_drawer = 0; draws = 0; pi_flush(&d);
    CHECK(!draws && !g_pi_n);
    d.texture_drawer = (void *)3;
    /* Portrait texture fits by height; missing/bad resources reserve no label space. */
    dimensions[0] = 16; dimensions[1] = 64;
    CHECK(pd_weapon_icon(1, 10, 0, 24, 24, 16, PX_TEXT) == 4);
    g_pi_n = 0;
    CHECK(pd_weapon_icon(0, 10, 0, 24, 24, 16, PX_TEXT) == 0);
    dimensions[1] = 0;
    CHECK(pd_weapon_icon(1, 10, 0, 24, 24, 16, PX_TEXT) == 0);
    g_pi_size = 0;
    CHECK(pd_weapon_icon(1, 10, 0, 24, 24, 16, PX_TEXT) == 0);
    CHECK(!g_pi_n);
    g_pi_size = texture_size; dimensions[1] = 32;
    m.u[0].w[0].blocked = PM_BLOCK_STUNNED;
    m.u[0].w[2].valid = 0;
    g_pb_n = 0; pd_panel(&d, 600, 300, &m);
    CHECK(g_pi_n == 1 && g_pi[0].texture == (void *)2);
    memset(&m, 0, sizeof m); m.n = 1;
    pd_panel(&d, 600, 300, &m);
    CHECK(!g_pi_n); /* no icons retained after changing selection */
    puts("panel: weapon texture sizing, placement, tint and submission checked");
    return fails ? 1 : 0;
}
