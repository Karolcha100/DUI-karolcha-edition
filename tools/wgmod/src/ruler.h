/* The ruler: DIST on the rail, then two points on the battlefield, and the ground distance between them in metres, the
 * plane distance every range in the game goes by. A click sets the first point, the line then follows the mouse, the next
 * click fixes it, one more starts over; press, drag and release does it in one go. Off again with DIST.
 *
 * The UI thread (rail.h) only counts the clicks it took from the battlefield (g_rule_marks). The producer on the IA thread
 * takes the game's own ground point under the mouse (cursor +0C, as the LoS observer) when the count changes, and draws in
 * the order display's frame (orders.h). */
#define RULE_SAMPLES 64
#define RULE_COLOUR  co_argb(0xE0,CO_RULER)
#define RULE_EDGE    0xA0101010u
#define RULE_DRAG_PX 8.0f      /* a release this far from its press is the second point */

static int g_rule_ok = 1;           /* 0 after faults */
static volatile u32 g_rule_on;      /* UI: 0 off, else which turning on this is */
static volatile u32 g_rule_marks;   /* UI: points clicked so far */
static struct { u32 on, marks, points; float a[3], b[3]; } g_rule;   /* IA thread */

/* World units per screen pixel at p; a guess without a recent camera. */
static float rule_pixel(const float *p, const float *axes, u32 now)
{
    float reach = g_od_units*20, q[3] = {p[0]+axes[0]*reach,p[1]+axes[1]*reach,p[2]};
    float pixels = view_screen_distance(p,q,now);
    float w = pixels > 1e-3f ? reach/pixels : g_od_units;
    return w > g_od_units*60 ? g_od_units*60 : w;
}

static void rule_line(od_frame *f, const float *a, const float *b, float half, u32 colour, float lift)
{
    float dx = b[0]-a[0], dy = b[1]-a[1], l = od_length(dx,dy), step = g_od_units*OD_SAMPLE_M;
    if (!(l > half)) return;
    u32 n = (u32)(l/step)+2;
    if (n > RULE_SAMPLES) n = RULE_SAMPLES;
    if (!od_room(f,n)) return;
    od_strip *s = &f->strip[f->h.strips++]; s->kind = OD_AS_IS;
    s->start = f->h.next; s->pairs = n; s->colour = colour;
    float nx = -dy/l*half, ny = dx/l*half;
    for (u32 i = 0; i < n; i++) {
        float t = (float)i/(float)(n-1), x = a[0]+dx*t, y = a[1]+dy*t;
        int known;
        float z = ar_ground(x,y,a[2]+(b[2]-a[2])*t,&known)+lift;
        od_point(&f->p[f->h.next++],x+nx,y+ny,z,known);
        od_point(&f->p[f->h.next++],x-nx,y-ny,z,known);
    }
}

static void rule_update(od_frame *f, const u8 *cursor, u32 now)
{
    u32 on = g_rule_on, marks = g_rule_marks;
    if (on != g_rule.on) { g_rule.on = on; g_rule.points = 0; g_rule.marks = marks; }
    if (!on || !mapped_ptr(cursor,0x18)) return;
    float at[3];
    memcpy(at,cursor+0x0C,12);
    int there = los_finite(at[0]) && los_finite(at[1]) && los_finite(at[2]);
    if (marks != g_rule.marks && there) {
        g_rule.marks = marks;
        if (g_rule.points == 1) { memcpy(g_rule.b,at,12); g_rule.points = 2; }
        else { memcpy(g_rule.a,at,12); g_rule.points = 1; }
    }
    if (!g_rule.points || (g_rule.points == 1 && !there)) return;
    const float *a = g_rule.a, *b = g_rule.points == 1 ? at : g_rule.b;
    float axes[4], cross;
    view_axes(axes);
    for (u32 end = 0; end < 2; end++) {   /* a cross at each end, upright on screen; strips draw last first */
        const float *p = end ? b : a;
        cross = rule_pixel(p,axes,now);
        for (u32 arm = 0; arm < 2; arm++) {
            float x = axes[arm*2]*cross*9, y = axes[arm*2+1]*cross*9;
            float p0[3] = {p[0]-x,p[1]-y,p[2]}, p1[3] = {p[0]+x,p[1]+y,p[2]};
            rule_line(f,p0,p1,cross*1.5f,RULE_COLOUR,AR_LIFT*3);
        }
    }
    float wide = rule_pixel(a,axes,now);
    cross = rule_pixel(b,axes,now);
    if (cross < wide) wide = cross;   /* the nearer end: never thicker than two pixels or so there */
    rule_line(f,a,b,wide*1.5f,RULE_COLOUR,AR_LIFT*2);
    rule_line(f,a,b,wide*3,RULE_EDGE,AR_LIFT);
    char text[24];
    u8 colour[24] = {0};
    const u32 rgb[3] = {RULE_COLOUR & 0xFFFFFF,GP_TEXT_4 >> 8,GP_TEXT_4 >> 8};
    sbuf t = {text,0,sizeof text};
    sb_u(&t,(u32)(od_length(b[0]-a[0],b[1]-a[1])/g_od_units+.5f)); sb_s(&t," m");
    ar_ring_geo g;
    memset(&g,0,sizeof g);
    g.x = b[0]; g.y = b[1]; g.z = b[2];
    ar_text(f,&g,-cross*(14+LOS_OVERLAY_LABEL_HEIGHT*.9f),cross*1.6f,axes,text,colour,rgb,GP_ARGB(GP_BLOCK_4));
}
