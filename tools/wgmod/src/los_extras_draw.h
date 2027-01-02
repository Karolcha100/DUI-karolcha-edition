/* Uses the same mesh submission and render lock as the LOS consumer. */
static los_extras_frame g_los_extras_render;

/* One shade of [colors] los_weapons per weapon, in panel column order: as light as the palette's white, Text[4],
 * Text[21] and Text[8]; a fifth weapon starts over. A minimum is the same shade,
 * dashed. Darker palette grays vanish on terrain. */
static u32 los_weapon_ring_colour(const los_weapon_ring *ring)
{
    static const u32 gray[4] = {GP_LINE_1 >> 8 & 255,GP_TEXT_4 >> 8 & 255,GP_TEXT_21 >> 8 & 255,GP_TEXT_8 >> 8 & 255};
    return 0xFF000000u | co_shade(co_argb(0,CO_WEAPONS),(int)gray[ring->weapon%4]-255);
}

static int los_extras_draw_strip(void *batch, const los_extras_frame *frame,
                                 u32 start, u32 pairs, u32 colour, int dashed, int turns, u32 *quads)
{
    for (u32 i = 0; i+1 < pairs && start+(i+2)*2 <= frame->header.next; i++) {
        if (dashed && (i & 1)) continue;
        const los_overlay_point *p = &frame->points[start+i*2];
        if (p[0].state != 1 || p[1].state != 1 || p[2].state != 1 || p[3].state != 1) continue;
        los_overlay_point to[4] = {p[0],p[1],p[2],p[3]};
        for (u32 k = 0; k < 4; k++) los_glide_point(to[k].position,turns);
        if (!los_overlay_add_quad(batch,&to[0],&to[1],&to[2],&to[3],colour,quads)) return 0;
    }
    return 1;
}

static void los_render_extras(void *batch)
{
    if (!los_tool_active()) return;
    if (!los_render_enter()) return;
    los_extras_frame *frame = &g_los_extras_render;
    /* A busy exchange keeps this thread's previous copy, as los_render_overlay; a stale one is rejected below. */
    if (__sync_bool_compare_and_swap(&g_los_extras_exchange,0,1)) {
        los_extras_copy_frame(frame,&g_los_extras_published);
        __sync_lock_release(&g_los_extras_exchange);
    }
    const los_extras_header *h = &frame->header;
    /* The frame's layers must all still be on; one just switched on joins with the next frame. Pinned layers stay up
     * while the mouse is on the HUD, where the cursor hooks that refresh them may not run. */
    u32 flags = los_layers() & (LOS_CONTROL_WEAPONS | LOS_CONTROL_ARMOR);
    if (!h->flags || (h->flags & ~flags) || h->id != g_los_extras_authorized_id ||
        GetTickCount()-h->tick > (los_input_active() ? 250u : 2000u)) goto done;
    u32 quads = 0;
    los_glide_begin(h->id,h->origin,h->armor ? h->forward : 0);
    if (h->armor) {
        if (!los_extras_draw_strip(batch,frame,0,25,co_argb(0xFF,CO_ARMOR),0,1,&quads) ||
            !los_extras_draw_strip(batch,frame,50,9,co_argb(0xFF,CO_ARMOR),0,1,&quads) ||
            !los_extras_draw_strip(batch,frame,68,9,co_argb(0xFF,CO_ARMOR),0,1,&quads)) goto done;
    }
    for (u32 i = 0; i < h->count; i++) {
        u32 start = los_extras_ring_base(h)+i*LOS_EXTRA_RING_POINTS;
        if (!los_extras_draw_strip(batch,frame,start,LOS_EXTRA_SEGMENTS+1,
                i < h->supply ? co_argb(0xFF,CO_RESUPPLY) : los_weapon_ring_colour(&h->rings[i]),
                h->rings[i].minimum,0,&quads)) goto done;
    }
    /* Each weapon ring's name, as the detection rings' captions. */
    for (u32 i = h->supply; i < h->count; i++) {
        u32 start = los_extras_label_base(h)+(i-h->supply)*4;
        const char *name = h->names[h->rings[i].weapon];
        if (!*name || start+4 > h->next) continue;
        if (!los_overlay_draw_label(batch,&frame->points[start],name,
                los_weapon_ring_colour(&h->rings[i]),h->origin,&quads)) goto done;
    }
    if (quads) los_overlay_flush(batch,quads);
done:
    los_glide_end();
    __sync_lock_release(&g_los_overlay_render_busy);
}
