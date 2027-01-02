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

/* One glyph with the pen and baseline in the caption's layout units, k of them to a pixel of its font. */
static int los_overlay_label_glyph(void *batch, const los_overlay_point *corners, float width,
                                   const pf_glyph *glyph, const u8 *data, float pen, float baseline, float k,
                                   u32 rgb, float lift, u32 *quads)
{
    float left = pen+glyph->x*k, top = baseline+glyph->y*k;
    for (u32 y = 0; y < glyph->h; y++) {
        const u8 *row = data+glyph->off+y*((glyph->w+1u)/2);
        u32 from, to = 0, coverage;
        while ((coverage = glyph_run(row,glyph->w,&from,&to)))
            if (!los_overlay_label_rect(batch,corners,width,left+from*k,top+y*k,left+to*k,top+(y+1)*k,
                    ((coverage*17) << 24) | rgb,lift,quads)) return 0;
    }
    return 1;
}

static void los_glide_point(float *p, int turns);      /* los_mark.h */
static void los_caption_grow(los_overlay_point *corners, float width, const float *middle);
/* One caption on its four ground corners, moved along with its unit: the dark plate, then the text in rgb. origin: the middle
 * of its ring, where the frame has it. */
static int los_overlay_draw_label(void *batch, const los_overlay_point *at, const char *text,
                                  u32 rgb, const float *origin, u32 *quads)
{
    los_overlay_point corners[4];
    for (u32 i = 0; i < 4; i++) { corners[i] = at[i]; if (los_overlay_surface(&at[i])) los_glide_point(corners[i].position,0); }
    const pf_size *font = &pf_sizes[14-PF_MIN_PX];
    for (u32 i = 0; i < 4; i++) if (!los_overlay_surface(&corners[i])) return 1;
    float width = los_overlay_label_width(text), pen = 3, middle[3] = {origin[0],origin[1],0};
    los_glide_point(middle,0); los_caption_grow(corners,width,middle);
    if (!los_overlay_label_rect(batch,corners,width,0,0,width,LOS_OVERLAY_LABEL_HEIGHT,GP_ARGB(GP_BLOCK_4),0,quads)) return 0;
    rgb &= 0xFFFFFF;
    for (; *text; text++) {
        const pf_glyph *glyph = &font->g[(u8)*text-PF_FIRST];
        if (!los_overlay_label_glyph(batch,corners,width,glyph,pf_data,pen,3+font->ascent,1,rgb,26,quads)) return 0;
        pen += glyph->adv16/16.0f;
    }
    return 1;
}

static int los_overlay_draw_labels(void *batch, const los_overlay_frame *frame, u32 *quads)
{
    for (u32 ring = 0; ring < frame->header.detection.count; ring++)
        if (!los_overlay_draw_label(batch,&frame->labels[ring*4],
                los_ring_label(&frame->header.detection,ring),
                los_ring_colour(&frame->header.detection,ring),frame->header.origin,quads)) return 0;
    return 1;
}
