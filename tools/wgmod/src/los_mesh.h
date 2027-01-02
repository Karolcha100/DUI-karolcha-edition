/* Rendering, build 131544. Uses live render-owned resources inside their callbacks.
 * The owned task lifecycle is in los_render_task.h; no IA pointers/queries here. */
typedef struct {
    float position[3];
    u32 colour;
    float u, v, extrude[2], width, dash;
} los_mesh_vertex;
typedef struct {
    u32 vertices, indices, short_indices, base_vertex, handle;
} los_mesh_allocation;
typedef void (THISCALL *fn_los_mesh_allocate)(void *, los_mesh_allocation *, u32, u32, u32, u32);
typedef void (THISCALL *fn_los_mesh_commit)(void *, u32);
_Static_assert(sizeof(los_mesh_vertex) == 0x28, "Fire Pos. vertex stride");
_Static_assert(sizeof(los_mesh_allocation) == 0x14, "Fire Pos. allocation result");

/* The game gives each frame two tasks to draw from, over one batch, and until 2026-12-31 everything was drawn by both. Now
 * the second is skipped (los_render_task.h), and colours are as strong as two layers of them were. */
static int g_los_drawn_twice;
static u32 los_mesh_colour(u32 argb)
{
    u32 a = argb >> 24;
    return g_los_drawn_twice ? (2*a-(a*a+127)/255) << 24 | (argb & 0xFFFFFF) : argb;
}

/* The line shader (LoS.cg) adds a vertex's colour to the picture as light: the frame is linear until the end, when the post
 * processing raises it to 1/2.2, and nothing turns our colours into light first. So every channel came out far too bright,
 * and the darker ones the most: violet as lilac, blue as white. Its solid style also covers the ground by half at most.
 * Now the colour is turned into light here, and the vertex picks the shader's dashed style, held in the middle of a dash:
 * that one puts out colour and alpha as they are, blended as colour+ground*(1-alpha).
 * LOS_LIGHT: how much light full brightness is. The exposure follows the scene and only the GPU knows it, so this is a
 * middle value; the map's own tint stays. White is left as it was: the grid and the flight paths were tuned with it.
 * Notes, and the check against screenshots: tools/re/los-notes.md, Colours. */
#define LOS_LIGHT 0.3f
#define LOS_TEXT_LIGHT 0.6f  /* captions: thin strokes on a dark plate, white ones too (the solid style all but loses their soft edges) */
#define LOS_DASH_U 4387.5f   /* fract(2*U/13000-0.5) = 0.175, where a dash covers fully */
static int los_mesh_white(u32 argb) { return (argb >> 16 & 0xFF) >= 0xF0 && (argb >> 8 & 0xFF) >= 0xF0 && (argb & 0xFF) >= 0xF0; }
static int g_los_text;       /* render thread: what is drawn now is a caption's glyphs (ar_draw_text) */
static u32 los_mesh_light(u32 argb, float light)
{
    u32 a = argb >> 24, out = a << 24;
    for (u32 shift = 0; shift < 24; shift += 8) {
        float c = (float)(argb >> shift & 0xFF)/255;
        out |= (u32)(c*c*(.8f+.2f*c)*light*(float)a+.5f) << shift;      /* within 0.01 of c^2.2 */
    }
    return out;
}

/* A vertex of this colour, but for its place. */
static void los_mesh_style(los_mesh_vertex *vertex, u32 colour)
{
    memset(vertex, 0, sizeof *vertex);
    vertex->colour = los_mesh_colour(colour);
    /* The line shader masks V outside its middle stripe and fades solid lines by
     * saturate(U / 13000). V=0 and U=0 each suppress the entire primitive, even with
     * nonzero vertex alpha. Use the stripe center and the fully faded-in distance.
     * Keep extrusion zero to preserve positions and width/dash zero for solid style. */
    vertex->u = 13000.0f;
    vertex->v = 0.5f;
    if (g_los_true_colours && (g_los_text || !los_mesh_white(colour))) {
        vertex->colour = los_mesh_light(colour,g_los_text ? LOS_TEXT_LIGHT : LOS_LIGHT);
        vertex->u = LOS_DASH_U; vertex->width = 1;   /* the shader's style: 0 solid, 1 dashed */
    }
}
static void los_mesh_point(los_mesh_vertex *vertex, float x, float y, float z, u32 colour)
{
    los_mesh_style(vertex,colour);
    vertex->position[0] = x; vertex->position[1] = y; vertex->position[2] = z;
}

static void los_mesh_quad_indices(const los_mesh_allocation *allocation, u32 quad)
{
    static const u32 order[6] = {0, 3, 1, 0, 2, 3}; /* same winding as 1308F70 */
    for (u32 i = 0; i < 6; i++) {
        u32 index = allocation->base_vertex + quad * 4 + order[i];
        if (allocation->short_indices)
            ((unsigned short *)allocation->indices)[quad * 6 + i] = (unsigned short)index;
        else ((u32 *)allocation->indices)[quad * 6 + i] = index;
    }
}

/* Those of quads 0 to n-1. */
static void los_mesh_indices(const los_mesh_allocation *allocation, u32 n)
{
    if (!allocation->short_indices) { for (u32 i = 0; i < n; i++) los_mesh_quad_indices(allocation,i); return; }
    unsigned short *to = (unsigned short *)allocation->indices;
    for (u32 i = 0, at = allocation->base_vertex; i < n; i++, at += 4, to += 6) {
        to[0] = to[3] = (unsigned short)at; to[1] = to[5] = (unsigned short)(at+3);
        to[2] = (unsigned short)(at+1); to[4] = (unsigned short)(at+2);
    }
}

static int los_mesh_allocated(const los_mesh_allocation *allocation, u32 quads)
{
    return allocation->vertices && allocation->indices &&
        (!allocation->short_indices || allocation->base_vertex <= 65536u - quads * 4);
}

#include "los_overlay_draw.h"
#include "los_extras_draw.h"
#include "orders.h"

#include "los_render_task.h"
