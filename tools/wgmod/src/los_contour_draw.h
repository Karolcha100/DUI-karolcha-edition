/* Binary triangle clipping: fill vertices all have the same red alpha, so the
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

static int los_contour_stroke(void *batch, const los_overlay_frame *frame,
                              const los_overlay_point *a, const los_overlay_point *b, u32 *quads)
{
    float dx = b->position[0]-a->position[0], dy = b->position[1]-a->position[1];
    float squared = dx*dx+dy*dy, length;
    if (!(squared > .0001f)) return 1;
    __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
    float half_width = frame->header.units_per_metre*2;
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
        points[i].position[2] += 13; /* Above fill; no render-thread terrain calls. */
    }
    return los_overlay_add_quad(batch,&points[0],&points[1],&points[2],&points[3],0xFFFFFFFFu,quads);
}

static int los_contour_triangle(void *batch, const los_overlay_frame *frame,
                                u32 a, u32 b, u32 c, int stroke, u32 *quads)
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
    if (stroke) return crossings != 2 || los_contour_stroke(batch,frame,&cross[0],&cross[1],quads);
    if (count < 3) return 1;
    /* Map a cyclic 3/4-vertex polygon to the batch's 0,3,1 / 0,2,3 winding.
     * A triangle consumes one quad slot with one degenerate triangle. */
    return los_overlay_add_quad(batch,&polygon[0],&polygon[count-1],&polygon[1],&polygon[2],0,quads);
}

static int los_contour_draw_patch(void *batch, const los_overlay_frame *frame,
                                  const los_overlay_quad *q, int stroke, u32 *quads)
{
    if (frame->header.cells) {
        /* Guard-band vertices outside a cell can all project onto the same
         * circle arc, folding a face that was wholly outside the disk. Reject
         * patches whose original lattice rectangle never touched the disk. */
        u32 stride = frame->header.cells+1;
        int centre = (int)frame->header.cells/2, x = (int)(q->b%stride), y = (int)(q->b/stride);
        int step = (int)(q->d-q->b);
        int dx = x > centre ? x-centre : x+step < centre ? centre-x-step : 0;
        int dy = y > centre ? y-centre : y+step < centre ? centre-y-step : 0;
        if (dx*dx+dy*dy > centre*centre) return 1;
    }
    const los_overlay_point *a = &frame->points[q->a], *b = &frame->points[q->b];
    const los_overlay_point *c = &frame->points[q->c], *d = &frame->points[q->d];
    if (a->state == 2 && b->state == 2 && c->state == 2 && d->state == 2)
        return stroke || los_overlay_add_quad(batch,a,b,c,d,0,quads);
    return los_contour_triangle(batch,frame,q->a,q->d,q->b,stroke,quads) &&
           los_contour_triangle(batch,frame,q->a,q->c,q->d,stroke,quads);
}
