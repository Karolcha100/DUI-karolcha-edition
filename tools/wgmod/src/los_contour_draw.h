/* Binary triangle clipping: fill vertices all have the same wash alpha, so the
 * visibility edge is geometry, not a transparent-to-opaque gradient. Triangles
 * use the same diagonal as the existing terrain mesh and conservative reduction.
 * This preserves all classified interior islands, including saddle cells. */
static int los_contour_crossing(const los_overlay_frame *frame, u32 a, u32 b, los_overlay_point *out)
{
    if (a > b) { u32 swap = a; a = b; b = swap; }
    const los_overlay_point *pa = &frame->points[a], *pb = &frame->points[b];
    u32 record = frame->edge_hash[los_contour_slot(frame,a,b)];
    const los_contour_edge *edge = record ? &frame->edges[record-1] : 0;
    if (edge && edge->fraction < 0) return 0;
    float fraction = edge ? edge->fraction : .5f;
    for (u32 axis = 0; axis < 3; axis++)
        out->position[axis] = pa->position[axis]+(pb->position[axis]-pa->position[axis])*fraction;
    if (edge) out->position[2] = edge->height;
    out->state = 2;
    return 1;
}

/* A flat strip from a to b, lifted above the fill and clipped to the disk. */
static int los_contour_strip(void *batch, const los_overlay_frame *frame,
                             const los_overlay_point *a, const los_overlay_point *b,
                             float half_width, float lift, u32 colour, u32 *quads)
{
    float dx = b->position[0]-a->position[0], dy = b->position[1]-a->position[1];
    float squared = dx*dx+dy*dy, length;
    if (!(squared > .0001f)) return 1;
    __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
    float nx = -dy*half_width/length, ny = dx*half_width/length;
    los_overlay_point points[4];
    for (u32 i = 0; i < 4; i++) {
        points[i] = *(i >= 2 ? b : a);
        points[i].position[0] += (i & 1 ? -nx : nx);
        points[i].position[1] += (i & 1 ? -ny : ny);
        /* Keep stroke width inside the detection disk. All other generated
         * vertices are convex combinations of already in-disk samples. */
        float x = points[i].position[0]-frame->header.origin[0];
        float y = points[i].position[1]-frame->header.origin[1];
        float radius = frame->header.radius;
        squared = x*x+y*y;
        if (radius > 0 && squared > radius*radius) {
            __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
            points[i].position[0] = frame->header.origin[0]+x*(radius*.99999988f/length);
            points[i].position[1] = frame->header.origin[1]+y*(radius*.99999988f/length);
        }
        points[i].position[2] += lift; /* Above fill; no render-thread terrain calls. */
    }
    return los_overlay_add_quad(batch,&points[0],&points[1],&points[2],&points[3],colour,quads);
}

/* The visibility boundary: opaque white, four tactical metres wide. */
static int los_contour_stroke(void *batch, const los_overlay_frame *frame,
                              const los_overlay_point *a, const los_overlay_point *b, u32 *quads)
{
    return los_contour_strip(batch,frame,a,b,frame->header.units_per_metre*2,13,0xFFFFFFFFu,quads);
}

/* Hidden ground carries a world-aligned white grid, like WARNO's grid material.
 * Lines sit at fixed world coordinates, so the pattern stays put while the unit
 * and its lattice move. Each convex hidden polygon contributes the part of every
 * grid line crossing it; collinear pieces from neighbouring polygons abut. */
static u32 los_contour_grid_colour(void)
{ return ((g_los_overlay_opacity*160+50)/100) << 24 | 0x00FFFFFFu; }

static int los_contour_grid(void *batch, const los_overlay_frame *frame,
                            const los_overlay_point *polygon, u32 count, u32 *quads)
{
    float spacing = frame->header.units_per_metre*(float)g_los_overlay_grid_metres;
    if (!(spacing > 0) || count < 3) return 1;
    for (u32 axis = 0; axis < 2; axis++) {
        float low = polygon[0].position[axis], high = low;
        for (u32 i = 1; i < count; i++) {
            float value = polygon[i].position[axis];
            if (value < low) low = value;
            if (value > high) high = value;
        }
        int line = (int)(low/spacing);
        if ((float)line*spacing < low) line++;
        for (u32 lines = 0; lines < 64 && (float)line*spacing <= high; lines++, line++) {
            float c = (float)line*spacing;
            los_overlay_point ends[2];
            u32 found = 0;
            /* Half-open side test: a line through a vertex or along an edge
             * yields exactly zero or two crossings of a convex polygon. */
            for (u32 i = 0; i < count && found < 2; i++) {
                const los_overlay_point *p = &polygon[i], *q = &polygon[(i+1)%count];
                if ((p->position[axis] < c) == (q->position[axis] < c)) continue;
                float t = (c-p->position[axis])/(q->position[axis]-p->position[axis]);
                for (u32 k = 0; k < 3; k++)
                    ends[found].position[k] = p->position[k]+(q->position[k]-p->position[k])*t;
                ends[found].position[axis] = c;
                ends[found++].state = 2;
            }
            if (found == 2 && !los_contour_strip(batch,frame,&ends[0],&ends[1],
                    frame->header.units_per_metre,6,los_contour_grid_colour(),quads)) return 0;
        }
    }
    return 1;
}

enum { LOS_DRAW_FILL, LOS_DRAW_STROKE, LOS_DRAW_GRID };

static int los_contour_triangle(void *batch, const los_overlay_frame *frame,
                                u32 a, u32 b, u32 c, int pass, u32 *quads)
{
    u32 indices[3] = {a,b,c}, count = 0, crossings = 0;
    los_overlay_point polygon[4], cross[2];
    for (u32 i = 0; i < 3; i++) {
        u32 previous = indices[(i+2)%3], current = indices[i];
        const los_overlay_point *p = &frame->points[previous], *q = &frame->points[current];
        if (!los_overlay_surface(p) || !los_overlay_surface(q)) return 1;
        if (p->state != q->state) {
            if (!los_contour_crossing(frame,previous,current,&polygon[count])) return 1;
            cross[crossings++] = polygon[count++];
        }
        if (q->state == 2) polygon[count++] = *q;
    }
    if (pass == LOS_DRAW_STROKE) return crossings != 2 || los_contour_stroke(batch,frame,&cross[0],&cross[1],quads);
    if (count < 3) return 1;
    if (pass == LOS_DRAW_GRID) return los_contour_grid(batch,frame,polygon,count,quads);
    /* Map a cyclic 3/4-vertex polygon to the batch's 0,3,1 / 0,2,3 winding.
     * A triangle consumes one quad slot with one degenerate triangle. */
    return los_overlay_add_quad(batch,&polygon[0],&polygon[count-1],&polygon[1],&polygon[2],0,quads);
}

static int los_contour_draw_patch(void *batch, const los_overlay_frame *frame,
                                  const los_overlay_quad *q, int pass, u32 *quads)
{
    if (frame->header.cells) {
        /* Guard-band vertices outside a cell can all project onto the same
         * circle arc, folding a face that was wholly outside the disk. Reject
         * patches whose original lattice rectangle never touched the disk. */
        u32 stride = frame->header.cells+1;
        float x0, y0, x1, y1;
        los_overlay_lattice(frame,q->b%stride,q->b/stride,&x0,&y0);
        los_overlay_lattice(frame,q->c%stride,q->c/stride,&x1,&y1);
        float dx = x0 > 0 ? x0 : x1 < 0 ? -x1 : 0, dy = y0 > 0 ? y0 : y1 < 0 ? -y1 : 0;
        if (dx*dx+dy*dy > frame->header.radius*frame->header.radius) return 1;
    }
    const los_overlay_point *a = &frame->points[q->a], *b = &frame->points[q->b];
    const los_overlay_point *c = &frame->points[q->c], *d = &frame->points[q->d];
    if (a->state == 2 && b->state == 2 && c->state == 2 && d->state == 2) {
        if (pass == LOS_DRAW_STROKE) return 1;
        if (pass == LOS_DRAW_FILL) return los_overlay_add_quad(batch,a,b,c,d,0,quads);
        /* Follow the mesh's own a-d diagonal so lines stay on its two planes. */
        const los_overlay_point first[3] = {*a,*d,*b}, second[3] = {*a,*c,*d};
        return los_contour_grid(batch,frame,first,3,quads) && los_contour_grid(batch,frame,second,3,quads);
    }
    return los_contour_triangle(batch,frame,q->a,q->d,q->b,pass,quads) &&
           los_contour_triangle(batch,frame,q->a,q->c,q->d,pass,quads);
}
