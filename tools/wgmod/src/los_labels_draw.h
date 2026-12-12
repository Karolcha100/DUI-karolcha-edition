/* Ring captions use the existing mesh material and font coverage data. Four
 * producer-side terrain probes define each small ground-aligned label patch;
 * the renderer interpolates values only, with no simulation queries/resources. */
static int los_overlay_label_rect(void *batch, const los_overlay_point *corners,
                                  float width, float x0, float y0, float x1, float y1,
                                  u32 colour, float lift, u32 *quads)
{
    los_overlay_point points[4];
    for (u32 i = 0; i < 4; i++) {
        /* Glyph rows run toward world +v (corners 1/3); the engine's ground plane
         * is mirrored relative to text space, so top-of-text maps to v = 0. Taking
         * y1 for odd corners keeps the vertex winding the same as before. */
        float u = (i >= 2 ? x1 : x0)/width, v = (i & 1 ? y1 : y0)/LOS_OVERLAY_LABEL_HEIGHT;
        for (u32 axis = 0; axis < 3; axis++)
            points[i].position[axis] =
                (corners[0].position[axis]*(1-u)+corners[2].position[axis]*u)*(1-v)+
                (corners[1].position[axis]*(1-u)+corners[3].position[axis]*u)*v;
        points[i].position[2] += lift;
        points[i].state = 1;
    }
    return los_overlay_add_quad(batch,&points[0],&points[1],&points[2],&points[3],colour,quads);
}

/* One caption on its four ground corners: the dark plate, then the text in rgb. */
static int los_overlay_draw_label(void *batch, const los_overlay_point *corners, const char *text,
                                  u32 rgb, u32 *quads)
{
    const pf_size *font = &pf_sizes[14-PF_MIN_PX];
    for (u32 i = 0; i < 4; i++) if (!los_overlay_surface(&corners[i])) return 1;
    float width = los_overlay_label_width(text), pen = 3;
    if (!los_overlay_label_rect(batch,corners,width,0,0,width,LOS_OVERLAY_LABEL_HEIGHT,GP_ARGB(GP_BLOCK_4),0,quads)) return 0;
    rgb &= 0xFFFFFF;
    for (; *text; text++) {
        const pf_glyph *glyph = &font->g[(u8)*text-PF_FIRST];
        u32 stride = (glyph->w+1u)/2;
        for (u32 y = 0; y < glyph->h; y++) {
            const u8 *row = pf_data+glyph->off+y*stride;
            for (u32 x = 0; x < glyph->w;) {
                u32 coverage = (row[x/2] >> (x & 1 ? 0 : 4)) & 15;
                if (!coverage) { x++; continue; }
                u32 end = x+1;
                while (end < glyph->w && ((row[end/2] >> (end & 1 ? 0 : 4)) & 15) == coverage) end++;
                float left = pen+glyph->x, top = 3+font->ascent+glyph->y;
                if (!los_overlay_label_rect(batch,corners,width,left+x,top+y,left+end,top+y+1,
                        ((coverage*17) << 24) | rgb,26,quads)) return 0;
                x = end;
            }
        }
        pen += glyph->adv16/16.0f;
    }
    return 1;
}

static int los_overlay_draw_labels(void *batch, const los_overlay_frame *frame, u32 *quads)
{
    for (u32 ring = 0; ring < frame->header.detection.count; ring++)
        if (!los_overlay_draw_label(batch,&frame->labels[ring*4],
                los_detection_label(frame->header.detection.mode,ring),
                los_detection_colour(frame->header.detection.mode,ring),quads)) return 0;
    return 1;
}
