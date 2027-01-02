/* Aircraft markers (src/aircraft.h) over a mock match: finding planes, the planned path and its arcs, the bomb marker
 * from the order to the last impact, allies, enemy planes coming into sight, and [orders] always. The prediction itself
 * is checked against the game's own code by check-aircraft.py, which asks this program ("solve"). */
static unsigned char *g_air_test_projectiles;
#define AR_PROJECTILES ((unsigned char *const *)&g_air_test_projectiles)
static const unsigned char *g_air_test_alliance;
#undef AR_ALLIANCE
#define AR_ALLIANCE ((unsigned char *const *)&g_air_test_alliance)
#define main orders_main
#include "orders.c"
#undef main
extern int scanf(const char *, ...);

enum { K_COMPANY = 1, K_WEAPONS = 2, K_AIR_HANDLER = 3, K_AIR_LINK = 4, K_AIR_QUEUE = 5, K_AIR_GROUP = 6, K_SCANNER = 7, K_OPTICS = 8, K_AIR_STATE = 9, K_ALL };
#define AT(p,o,type) (*(type *)((u8 *)(p)+(o)))
#define MINE  1u
#define ALLY  2u
#define FOE   3u
#define TANK  4u
#define CHOPPER 5u
#define SPOT  9u      /* a fire position: an object without a team */
static u8 a_keys[0x210], a_units[10][0x150], a_spatial[10][0x50], a_vis[10][0x200], a_handler[4][0x390], a_link[8][0x18];
static u8 a_company[8][0x18], a_manager[3][0x28], a_turret[3][0x200], a_weapon[3][0x70], a_mount[0x10], a_ammo[0x110], a_stock[3][0x30];
static u8 a_queue[3][0x30], a_group[3][0xF4], a_order[3][0x14], a_ally_team[0x60], a_foe_team[0x60], a_projectiles[0x48], a_records[8*0x68];
static u8 a_path[0x1C], a_items[3*0x44], a_nodes[4][0x28], a_clock[0xD4], a_alliance[0x2C], a_rows[20*24];
static u32 a_cells[24][24], a_turrets[3], a_group_id[3], a_map[8], a_span[K_ALL][16];
static void *a_keys_ptr = a_keys;
static struct { u32 vt, key; } a_collection[K_ALL];
static void THISCALL a_spans(void *self, module_span *first, module_span *second)
{ first->p = (u32)a_span[((u32 *)self)[1]]; first->n = 16; second->p = second->n = 0; }
static u32 a_vt[0x11];
static void THISCALL a_view(void *self, module_span *view, void *none)
{ (void)none; view->p = (u32)a_span[((u32 *)self)[1]]; view->n = 16; }

static u32 spotted, spotted_named, spotted_first, spotted_id;
static void on_spotted(const u8 *unit, int identified, int first)
{ spotted++; spotted_named += identified != 0; spotted_first += first != 0; spotted_id = AT(unit,0x20,u32); }

static void a_unit(u32 id, float x, float y, float z, u32 team_object)
{
    AT(a_units[id],0x20,u32) = id; AT(a_units[id],0xE4,u32) = (u32)a_spatial[id]; AT(a_units[id],0x140,u32) = (u32)a_vis[id];
    float at[3] = {x,y,z}; memcpy(a_spatial[id]+0x30,at,12);
    object_data[id] = (u32)a_units[id];
    if (!team_object) return;
    AT(a_link[id],0,u32) = OD_VT_LINK_TEAM; AT(a_link[id],8,u32) = id; AT(a_link[id],0x10,u32) = team_object;
    a_span[K_AIR_LINK][id] = (u32)a_link[id];
    AT(a_company[id],0,u32) = OD_VT_COMPANY_UNIT; AT(a_company[id],8,u32) = id; AT(a_company[id],0x10,u32) = id;
    a_span[K_COMPANY][id] = (u32)a_company[id];
}

/* A plane with one bomb rack, its stack ordered to bomb SPOT. */
static void a_plane(u32 id, float x, float y, float vx, float vy, u32 team_object)
{
    u32 i = id-1;
    a_unit(id,x,y,1000+39000,team_object);
    float v[3] = {vx,vy,0}; memcpy(a_spatial[id]+0x3C,v,12);
    AT(a_handler[i],0,u32) = AIR_VT_HANDLER; AT(a_handler[i],8,u32) = id; a_span[K_AIR_HANDLER][id] = (u32)a_handler[i];
    AT(a_manager[i],0,u32) = AR_VT_WEAPON_MANAGER; AT(a_manager[i],0x20,u32) = (u32)&a_turrets[i]; AT(a_manager[i],0x24,u32) = 1;
    a_span[K_WEAPONS][id] = (u32)a_manager[i];
    a_turrets[i] = (u32)a_turret[i];
    AT(a_turret[i],0,u32) = AIR_VT_RACK; AT(a_turret[i],0x20,u32) = (u32)a_weapon[i]; AT(a_turret[i],0x24,u32) = 1;
    AT(a_turret[i],0x120,u32) = 0xFFFFFFFFu;
    AT(a_weapon[i],0x14,u32) = (u32)a_mount; AT(a_weapon[i],0x6C,u32) = (u32)a_stock[i];
    AT(a_mount,0xC,u32) = (u32)a_ammo;
    AT(a_ammo,0xEC,u32) = AIR_BOMB_TYPE; a_ammo[0xF1] = 1; AT(a_ammo,0xD8,u32) = 1; AT(a_ammo,0xDC,u32) = 6;
    AT(a_ammo,0x5C,float) = .2f; AT(a_ammo,0xC0,float) = .2f; AT(a_ammo,0xA8,float) = 1500; AT(a_ammo,0xAC,float) = 10;
    AT(a_stock[i],0,int) = 0; AT(a_stock[i],8,int) = 6; AT(a_stock[i],0x10,int) = 1; AT(a_stock[i],0x14,int) = 6;
    AT(a_queue[i],0,u32) = OD_VT_GROUPABLE; AT(a_queue[i],8,u32) = id; AT(a_queue[i],0x1C,u32) = (u32)&a_group_id[i];
    AT(a_queue[i],0x20,u32) = 1; a_span[K_AIR_QUEUE][id] = (u32)a_queue[i];
    a_group_id[i] = 0x10000+id;
    AT(a_group[i],0,u32) = OD_VT_GROUP; AT(a_group[i],8,u32) = 0x10000+id; AT(a_group[i],0x90,u32) = (u32)a_order[i];
    a_span[K_AIR_GROUP][id] = (u32)a_group[i];
    AT(a_order[i],0,u32) = OD_VT_SHOOT; AT(a_order[i],4,u32) = SPOT;
}

static void a_setup(void)
{
    setup();
    static const struct { u32 at, key; } keys_at[] = {{0x148,K_COMPANY},{0x208,K_WEAPONS},{0xA8,K_AIR_HANDLER},
        {0x98,K_AIR_LINK},{0x80,K_AIR_QUEUE},{0x88,K_AIR_GROUP},{0xB8,K_SCANNER},{0xB4,K_OPTICS},{0xC8,K_AIR_STATE}};
    for (u32 i = 0; i < sizeof keys_at/sizeof *keys_at; i++) AT(a_keys,keys_at[i].at,u32) = keys_at[i].key;
    g_module_keys = &a_keys_ptr;
    a_vt[0x10] = (u32)a_spans; a_vt[0xF] = (u32)a_view;
    memset(tables,0,sizeof tables);
    for (u32 k = 1; k < K_ALL; k++) {
        a_collection[k].vt = (u32)a_vt; a_collection[k].key = k;
        tables[(k == K_AIR_GROUP ? 0x101 : 0)+k] = (u32)&a_collection[k];
    }
    memset(object_data,0,sizeof object_data);
    object_data[TEAM_ID] = (u32)player; object_data[OTHER_TEAM_ID] = (u32)a_ally_team; object_data[18] = (u32)a_foe_team;
    AT(a_ally_team,0x5C,u32) = 5; AT(a_foe_team,0x5C,u32) = 7;
    for (u32 a = 0; a < 24; a++) {
        if (a < 20) { AT(a_rows,a*20+0xC,u32) = (u32)a_cells[a]; AT(a_rows,a*20+0x10,u32) = 24; }
        for (u32 b = 0; b < 24; b++) a_cells[a][b] = a == b || ((a == 3 || a == 5) && (b == 3 || b == 5)) ? 1 : 2;
    }
    AT(a_alliance,0x24,u32) = (u32)a_rows; AT(a_alliance,0x28,u32) = 20;
    g_air_test_alliance = a_alliance;
    g_ar_test_clock = a_clock; AT(a_clock,0xD0,int) = 1000;
    set_selection(0,0,0);
    AT(a_projectiles,0x2C,u32) = (u32)a_records;
    a_unit(SPOT,0,0,terrain(0,0),0);
}

static void sim(u32 ticks) { AT(a_clock,0xD0,int) += (int)ticks; tick += ticks*200; od_update(cursor); }
static const char *caption(const od_frame *f, const char *start)
{
    for (u32 i = f->h.ring_texts; i < f->h.texts; i++) {
        const char *a = f->text[i].s, *b = start;
        while (*b && *a == *b) { a++; b++; }
        if (!*b) return a;
    }
    return 0;
}
static int number(const char *s) { int n = 0; if (!s || *s < '0' || *s > '9') return -1; while (*s >= '0' && *s <= '9') n = n*10+*s++-'0'; return n; }
static u32 red_strips(const od_frame *f)
{
    u32 n = 0;
    for (u32 i = f->h.rings; i < f->h.strips; i++) n += f->strip[i].colour == 0xE6FF0000u;
    return n;
}
static const od_strip *dashes(const od_frame *f)
{
    for (u32 i = f->h.rings; i < f->h.strips; i++) if (f->strip[i].colour == (AIR_PATH_ALPHA << 24 | 0xFFFFFFu) && f->strip[i].pairs > 2) return &f->strip[i];
    return 0;
}

static void a_path_through(u32 plane, float (*node)[5], u32 nodes, float (*item)[3], u32 items)
{
    AT(a_handler[plane-1],0x1D0,u32) = (u32)a_path;
    AT(a_path,0,u32) = AIR_VT_PATH; AT(a_path,0x14,u32) = (u32)a_items; AT(a_path,0x18,u32) = items;
    for (u32 i = 0; i < items; i++) { memcpy(a_items+i*0x44+4,item[i],12); AT(a_items,i*0x44+0x28,u32) = 0xFFFFFFFFu; }
    /* The deque starts in the middle of its map and wraps. */
    AT(a_handler[plane-1],0x380,u32) = (u32)a_map; AT(a_handler[plane-1],0x384,u32) = 8;
    AT(a_handler[plane-1],0x388,u32) = 6; AT(a_handler[plane-1],0x38C,u32) = nodes;
    for (u32 i = 0; i < nodes; i++) {
        memcpy(a_nodes[i],node[i],20); AT(a_nodes[i],0x18,int) = i+1 == nodes ? 0 : -1;
        a_map[(6+i)&7] = (u32)a_nodes[i];
    }
}

/* ---- squares around what the selected units fire at ---- */
static view_lens squares_lens;      /* none: as large as on the ground */
static u32 squares(const od_frame *f, float *at, float *side, float *height)
{
    static los_overlay_point p[4][TG_SAMPLES*2];
    for (u32 i = 0; i < f->h.targets; i++) {
        float seen[3];
        tg_at(&f->target[i],tick,seen); tg_lay(&f->target[i],seen,&squares_lens,p);
        for (u32 s = 0; s < 4; s++) for (u32 k = 0; k < TG_SAMPLES*2; k++) CHECK(p[s][k].state == 1);
        if (!i) {    /* its first two sides lie across from each other */
            float c[2][3];
            for (u32 s = 0; s < 2; s++) for (u32 k = 0; k < 3; k++) c[s][k] = (p[s][6].position[k]+p[s][7].position[k])/2;
            for (u32 k = 0; k < 2; k++) at[k] = (c[0][k]+c[1][k])/2;
            *side = od_length(c[0][0]-c[1][0],c[0][1]-c[1][1]); *height = c[0][2];
        }
        for (u32 s = 0; s < 4; s++) for (u32 k = 0; k+1 < TG_SAMPLES; k++) {   /* every quad faces up, as an order's ribbon does */
            const float *l = p[s][k*2].position, *r = p[s][k*2+1].position, *m = p[s][k*2+2].position;
            CHECK((r[0]-l[0])*(m[1]-l[1])-(r[1]-l[1])*(m[0]-l[0]) > 0);
        }
    }
    return f->h.targets;
}
/* A camera `metres` away from the origin, looking at it 40 degrees down, on a 1920x1080 screen. */
static void look_from(float metres)
{
    const float s = .6428f, c = .7660f, up[3] = {0,-s,c}, on[3] = {0,-c,-s}, o[3] = {0,0,terrain(0,0)};
    float d = metres*g_od_units, eye[3] = {0,c*d,o[2]+s*d}, m[16] = {0};
    for (u32 i = 0; i < 3; i++) { m[i*4] = i ? 0 : 1.5f*1080/1920; m[i*4+1] = up[i]*1.5f; m[i*4+2] = on[i]*.99f; m[i*4+3] = on[i]; }
    for (u32 j = 0; j < 4; j++) m[12+j] = -(eye[0]*m[j]+eye[1]*m[4+j]+eye[2]*m[8+j]);
    view_set_screen(1920,1080); view_set_camera(m,tick);
}
/* Every caption's text: its height on screen, whether it is squeezed, and that none covers another. */
static void captions_readable(const od_frame *f, int far)
{
    CHECK(f->h.texts > 1);
    for (u32 i = 0; i < f->h.texts; i++) {
        const od_text *t = &f->text[i];
        float high = view_screen_distance(t->c[0].position,t->c[1].position,tick)/LOS_OVERLAY_LABEL_HEIGHT*14;
        float wide = view_screen_distance(t->c[0].position,t->c[2].position,tick)/los_overlay_label_width(t->s)*14;
        CHECK(wide > AR_TEXT_PX*.97f && high > AR_TEXT_PX*.85f && (!far || high < wide*1.25f));
        if (far) CHECK(wide < AR_TEXT_PX*1.35f);
        if (i) CHECK((t->c[0].position[1]-f->text[i-1].c[1].position[1])*(t->c[1].position[1]-t->c[0].position[1]) > -1);
    }
}
static void readable_test(void)     /* the bomb marker at the origin is up */
{
    static const float from[] = {300,1000,3000,6000,10000};
    float before = 0;
    for (u32 i = 0; i < sizeof from/sizeof from[0]; i++) {
        look_from(from[i]); tick += 40; od_update(cursor);
        const od_frame *f = published();
        CHECK(red_strips(f) == 2);
        captions_readable(f,i > 1);
        for (u32 k = f->h.rings; k < f->h.strips; k++) {
            if (f->strip[k].colour != 0xE6FF0000u) continue;
            const od_strip *q = &f->strip[k];
            float a[3],b[3]; for (u32 e = 0; e < 3; e++) { a[e] = centre(f,q,0,e); b[e] = centre(f,q,q->pairs-1,e); }
            float long_px = view_screen_distance(a,b,tick)/2;
            CHECK(long_px > AIR_X_LEAST_PX*.75f && (i < 2 || long_px < AIR_X_LEAST_PX*1.3f));
        }
        /* a salvo's ring: its radius stays what it is on the ground, its band and captions keep their size */
        static od_frame g; static ar_marker m; static ar_layout l;
        memset(&g.h,0,sizeof g.h); memset(&m,0,sizeof m); memset(&l,0,sizeof l);
        m.mine = 1; m.he = 12; m.aim[2] = terrain(0,0); l.total = 24; l.remaining = 9; l.pieces = 1; l.track[0][1] = 360;
        ar_emit(&g,&m,&l,120*g_od_units,0);
        CHECK(g.h.texts == 3); captions_readable(&g,i > 1);
        float in[3],out[3]; const od_strip *band = &g.strip[0];
        for (u32 e = 0; e < 3; e++) { in[e] = g.p[band->start].position[e]; out[e] = g.p[band->start+1].position[e]; }
        float width = od_length(out[0]-in[0],out[1]-in[1]);
        CHECK(width >= before && od_length(in[0],in[1]) < 200*g_od_units && od_length(in[0],in[1]) >= 120*g_od_units);
        before = width;
    }
    /* size and scaling: from 3 km, in pixels */
    static const u32 settings[][2] = {{100,0},{100,50},{100,100},{200,100},{50,100},{200,0}};
    float seen[6];
    for (u32 i = 0; i < 6; i++) {
        g_bomb_text_size = settings[i][0]; g_bomb_text_scaling = settings[i][1];
        look_from(3000); tick += 40; od_update(cursor);
        const od_text *t = &published()->text[0];
        seen[i] = view_screen_distance(t->c[0].position,t->c[2].position,tick)/los_overlay_label_width(t->s)*14;
    }
    CHECK(seen[0] < 6 && seen[1] > seen[0]*1.5f && seen[2] > seen[1]*1.5f && seen[2] > 17);
    CHECK(los_close(seen[3],seen[2]*2,seen[2]*.35f) && los_close(seen[4],seen[2]/2,seen[2]*.15f) && los_close(seen[5],seen[0]*2,.3f));
    g_bomb_text_size = g_bomb_text_scaling = 100;
    g_view_eye_set = 0; tick += 40; od_update(cursor);
}
/* Zooming a little each frame, with the producer's layout only now and then: the drawn text changes as little as the view does,
 * and starts at the marker's edge all the time. */
static void smooth_test(void)
{
    g_bomb_text_scaling = 50;
    for (u32 pass = 0; pass < 2; pass++, g_bomb_text_scaling = 100) {
        float last = 0;
        u32 frame = 0;
        for (float metres = 400; metres < 9000; metres *= 1.004f, frame++) {
            look_from(metres);
            if (frame%6 == 0) { tick += 40; look_from(metres); od_update(cursor); }
            const od_text *q = &published()->text[0];
            los_overlay_point c[4];
            ar_refit(q,c,tick);
            float wide = view_screen_distance(c[0].position,c[2].position,tick)/los_overlay_label_width(q->s);
            float gap = c[0].position[1]-q->fit.edge;
            if (last > 0) CHECK(wide > last*.975f && wide < last*1.025f);
            CHECK(gap > 0);
            last = wide;
        }
    }
    g_bomb_text_scaling = 100;
}

/* The ring's states must be told apart as they come out on the ground: in light, and for any colour picked. */
static void ring_shades_test(void)
{
    u32 keep = g_co[CO_SALVO_OWN];
    g_los_true_colours = 1;
    for (u32 i = 0; i < CO_CELLS+2; i++) {
        int mine = i != CO_CELLS;
        if (i < CO_CELLS) g_co[CO_SALVO_OWN] = g_co_cells[i]; else g_co[CO_SALVO_OWN] = keep;
        ar_shades s = ar_ring_shades(mine);
        float base = co_light(s.base)*.8f, aim = co_light(s.aim), air = co_light(s.light);
        CHECK(aim > base*4 && air > aim*1.25f && air-aim > .15f);
    }
    g_los_true_colours = 0; CHECK(ar_ring_shades(1).aim == GP_ARGB(GP_PLAYER_SELF) && ar_ring_shades(0).base == GP_ARGB(GP_PLAYER_ALLY_DARK));
}

/* A ring's name from ever further away: with name_scaling 100 it stays readable, without jumps; with 0 it shrinks with the ground. */
static void ring_names_test(void)
{
    float u = los_units_per_metre(), axes[4] = {1,0,0,1}, middle[3] = {0,0,0}, width = los_overlay_label_width("Bushmaster"), before = 0, least = 1e9f;
    for (u32 scaling = 0; scaling <= 100; scaling += 100) {
        g_los_name_scaling = scaling; before = 0; least = 1e9f;
        for (float from = 1500; from < 8000; from *= 1.02f) {
            los_overlay_point c[4];
            look_from(from);
            for (u32 i = 0; i < 4; i++) { los_label_offset(u,3000*u,0,"Bushmaster",axes,i,c[i].position); c[i].position[2] = terrain(0,0); c[i].state = 1; }
            g_los_name_size = 110; los_caption_grow(c,width,middle);
            float l = c[2].position[0]-c[0].position[0], wide = view_screen_distance(c[0].position,c[2].position,tick)/width*14;
            CHECK(c[2].position[0] < 3000*u && c[0].position[0] > 0);
            if (before > 0) CHECK(scaling ? l >= before*.999f && l < before*1.06f : los_close(l,before,.01f*u));
            before = l; if (wide < least) least = wide;
        }
        CHECK(scaling ? least > AR_TEXT_PX*.9f : least < AR_TEXT_PX*.8f);
    }
    g_los_name_size = 100; g_los_name_scaling = 0;
}
static void targets_test(void)
{
    const od_frame *f = published();
    float at[2], side, height;
    u8 *T = a_turret[MINE-1], *seen = &a_vis[TANK][0x28+3*16];
    g_orders_always = 0; g_tg_ok = 1; g_orders_targets = 1;
    a_unit(TANK,1500,800,terrain(1500,800),18);
    set_selection(1,(u32)a_units[MINE],0);
    /* engaged: a weapon in use and the flag; seen by the local team (3) */
    *seen = 2; AT(T,0x1B8,int) = 0; AT(T,0x120,u32) = TANK; T[0x1C8] = 0x80;
    sim(1); CHECK(squares(f,at,&side,&height) == 1);
    CHECK(los_close(at[0],1500,.1f) && los_close(at[1],800,.1f) && los_close(side,2*TG_HALF_M,.1f) && los_close(height,terrain(1500,800),4));
    *seen = 1; sim(1); CHECK(squares(f,at,&side,&height) == 1);
    /* gone from sight: nothing, though the turret still aims at it */
    *seen = 0; sim(1); CHECK(!squares(f,at,&side,&height)); *seen = 2;
    /* a pause in the fire: held for a moment, then gone */
    T[0x1C8] = 0x7F; sim(1); CHECK(squares(f,at,&side,&height) == 1); sim(4); CHECK(!squares(f,at,&side,&height));
    T[0x1C8] = 0x80; AT(T,0x1B8,int) = -1; sim(1); CHECK(!squares(f,at,&side,&height)); AT(T,0x1B8,int) = 0;
    /* a place on the ground, a friend and nothing are no enemies */
    AT(T,0x120,u32) = SPOT; sim(4); CHECK(!squares(f,at,&side,&height));
    a_unit(CHOPPER,900,900,1100,OTHER_TEAM_ID); a_vis[CHOPPER][0x28+3*16] = 2;
    AT(T,0x120,u32) = CHOPPER; sim(1); CHECK(!squares(f,at,&side,&height));
    /* one in the air: the square is at its own height */
    a_unit(CHOPPER,900,900,1400,18); sim(1);
    CHECK(squares(f,at,&side,&height) == 1 && height == 1400);
    AT(T,0x120,u32) = 0xFFFFFFFFu; sim(4); CHECK(!squares(f,at,&side,&height));
    /* two selected units: a square per target, one when it is the same */
    a_plane(ALLY,500,500,0,0,TEAM_ID);
    u8 *T2 = a_turret[ALLY-1]; AT(T2,0x1B8,int) = 0; T2[0x1C8] = 0x80;
    set_selection(2,(u32)a_units[MINE],(u32)a_units[ALLY]);
    AT(T,0x120,u32) = AT(T2,0x120,u32) = TANK; sim(1); CHECK(squares(f,at,&side,&height) == 1);
    AT(T2,0x120,u32) = CHOPPER; sim(4); CHECK(squares(f,at,&side,&height) == 2);
    /* one that drives: in every frame a little further, a step behind the simulation, never a jump; then it stands where it is */
    AT(T,0x120,u32) = AT(T2,0x120,u32) = TANK; sim(4);
    {
        float last = 0, longest = 0, x = 1500;
        for (u32 ms = 0; ms < 3000; ms += 10) {
            tick += 10;
            if (!(ms%200) && ms < 2400) { x += 4; a_unit(TANK,x,800,terrain(x,800),18); }
            od_update(cursor);
            CHECK(squares(f,at,&side,&height) == 1 && los_close(at[1],800,.1f) && los_close(height,terrain(at[0],816),4));
            if (ms > 700) { CHECK(at[0] >= last-.01f && at[0] <= x+.01f); if (at[0]-last > longest) longest = at[0]-last; }
            last = at[0];
        }
        CHECK(longest < .5f && longest > .1f && los_close(last,x,.01f));
        /* its model is known: there, wherever the simulation has it */
        mk_one *m = 0; for (u32 i = 1; i < MK_MOST; i++) if (g_mks[i].n) { CHECK(!m); m = &g_mks[i]; }
        CHECK(m && m->id == TANK && g_mk_used == (u32)(m-g_mks)+1);
        static u8 model[0x310] __attribute__((aligned(16)));
        float *now = (float *)(model+MK_RESULT); *(u32 *)(model+0x280) = 1;
        x += 4; a_unit(TANK,x,800,terrain(x,800),18); tick += 40; od_update(cursor);
        ((float *)(model+0x40))[0] = x; ((float *)(model+0x40))[1] = 800; now[0] = x-7; now[1] = 801; now[2] = terrain(x,800);
        los_mark_hear(model); CHECK(squares(f,at,&side,&height) == 1 && los_close(at[0],x-7,.01f) && los_close(at[1],801,.01f));
        /* gone from sight: followed no longer, and back it does not glide over from where it was */
        *seen = 0; sim(1); CHECK(!squares(f,at,&side,&height) && !m->n && g_mk_used == 1);
        a_unit(TANK,1500,800,terrain(1500,800),18); *seen = 2; sim(1);
        CHECK(squares(f,at,&side,&height) == 1 && los_close(at[0],1500,.1f));
    }
    AT(T2,0x120,u32) = CHOPPER; sim(4); CHECK(squares(f,at,&side,&height) == 2);
    /* from afar it stays 32 pixels; a camera is needed for that, put in place by hand */
    squares_lens.ok = 1; squares_lens.k = 1; squares_lens.w[3] = 4;
    CHECK(squares(f,at,&side,&height) == 2 && los_close(side,2*TG_HALF_PX*4,.2f));
    squares_lens.ok = 0;
    /* its line as wide as asked for, the square as large as before */
    for (u32 wide = 50; wide <= 500; wide += 150) {
        static los_overlay_point p[4][TG_SAMPLES*2];
        g_orders_target_width = wide; tg_lay(&f->target[0],f->target[0].at,&squares_lens,p);
        CHECK(los_close(od_length(p[0][0].position[0]-p[0][1].position[0],p[0][0].position[1]-p[0][1].position[1]),2*TG_STROKE_M*(float)wide/100,.01f));
        CHECK(squares(f,at,&side,&height) == 2 && los_close(side,2*TG_HALF_M,.1f));
    }
    g_orders_target_width = 100;
    /* deselected, or switched off: nothing at once */
    set_selection(1,(u32)a_units[ALLY],0); sim(1); CHECK(squares(f,at,&side,&height) == 1 && los_close(at[0],900,.1f));
    g_orders_targets = 0; sim(1); CHECK(!squares(f,at,&side,&height)); g_orders_targets = 1;
    set_selection(0,0,0); sim(1); CHECK(!squares(f,at,&side,&height) && !g_tg_n);
    sim(20);
    a_span[K_COMPANY][ALLY] = a_span[K_AIR_HANDLER][ALLY] = a_span[K_WEAPONS][ALLY] = 0;
    a_span[K_COMPANY][CHOPPER] = a_span[K_COMPANY][TANK] = 0; T[0x1C8] = 0;
}

/* ---- the binoculars ---- */
static u32 contacts, contact_by, contact_enemy, contact_more; static int contact_named;
static int contact_alerts = 1;
static int on_contact(const u8 *unit, const u8 *enemy, int identified, u32 more)
{ contacts++; contact_by = AT(unit,0x20,u32); contact_enemy = AT(enemy,0x20,u32); contact_named = identified; contact_more = more; return contact_alerts; }
static void *THISCALL sight_snapshot(void *out, void *spatial)
{ memset(out,0,52); memcpy(out,(u8 *)spatial+0x30,12); return out; }
static float __attribute__((cdecl)) sight_range(void *a, void *b, void *c) { (void)a; (void)b; (void)c; return 260000; }
static u32 THISCALL sight_kind(void *unit) { (void)unit; return 2; }
static float __attribute__((cdecl)) sight_altitude(void *spatial, float height) { (void)spatial; return height; }
static u8 sight_relief = 1, sight_blocked;
static float sight_minimum;
#define SCOUT 6u
#define TANK2 7u
static u8 c_units_spatial[2][0xF0], c_enemy_spatial[2][0xF0], c_optics[0x40], c_scanner[2][0xA4], c_descriptor[0x40];
static u32 c_seers[2];
/* The UI's id of a unit is another number than the sim's. */
#define SHOWN(id) (0xC0000020u+(id))
static u8 c_engine[16][0x1C], c_bridge[16][0x24], c_data[16][0x1C];
static void put_shown(u32 id)
{
    AT(c_engine[id],0,u32) = ID_VT_STATE_ENGINE; AT(c_engine[id],8,u32) = id; AT(c_engine[id],0xC,u32) = (u32)c_bridge[id];
    AT(c_bridge[id],0,u32) = ID_STATE_BRIDGE_VT; AT(c_bridge[id],0x1C,u32) = (u32)c_data[id];
    AT(c_data[id],0,u32) = ID_STATE_DATA_VT; AT(c_data[id],0x14,u32) = SHOWN(id);
    a_span[K_AIR_STATE][id] = (u32)c_engine[id];
}
static void look(u32 rounds) { for (u32 i = 0; i < rounds; i++) sim(1); }
static void contacts_test(void)
{
    g_los_snapshot = sight_snapshot; g_los_ground_range = sight_range; g_los_kind = sight_kind; g_los_altitude = sight_altitude;
    g_los_relief_enabled = &sight_relief; g_los_obstacles_enabled = &sight_blocked; g_los_overlay_minimum_range = &sight_minimum;
    static float scale = .000385f; g_los_stealth_distance_scale = &scale;
    g_ct_contact = on_contact; g_ct_ok = 1;
    a_unit(SCOUT,0,0,1000,TEAM_ID); a_unit(TANK,50000,0,1000,18); a_unit(TANK2,60000,0,1000,18);
    static const u32 ids[3] = {SCOUT,TANK,TANK2};
    u8 *spatial[3] = {c_units_spatial[0],c_enemy_spatial[0],c_enemy_spatial[1]};
    for (u32 i = 0; i < 3; i++) {   /* the LoS code reads further into these than the aircraft code */
        memcpy(spatial[i],a_spatial[ids[i]],0x50); AT(a_units[ids[i]],0xE4,u32) = (u32)spatial[i];
        AT(spatial[i],4,u32) = (u32)c_descriptor; AT(spatial[i],0xE4,u32) = 2;
        AT(a_vis[ids[i]],0x24,float) = scale;   /* poor stealth */
    }
    AT(c_optics,0x30,float) = 40; AT(c_optics,0x34,float) = 10; a_span[K_OPTICS][SCOUT] = (u32)c_optics;
    a_vis[TANK][0x28+3*16] = a_vis[TANK2][0x28+3*16] = 0;
    u32 scout = SHOWN(SCOUT);
    put_shown(SCOUT); put_shown(TANK);
    CHECK(id_shown(SCOUT) == scout && id_in_sim(scout,~0u) == SCOUT && id_in_sim(scout,TANK) == SCOUT && id_in_sim(SCOUT,~0u) == ~0u);
    look(10); CHECK(!contacts);                      /* nobody watched */
    uw_toggle(UW_EYES,&scout,1); look(20); CHECK(!contacts);   /* nothing in the team's sight */
    /* 40 / .000385 x 15/14 = 111 000: the tank at 50 000 is within the optics' reach. */
    a_vis[TANK][0x28+3*16] = 2; look(5);
    CHECK(contacts == 1 && contact_by == SCOUT && contact_enemy == TANK && contact_named && !contact_more);
    look(40); CHECK(contacts == 1);                  /* still there: no news */
    /* Another, too well hidden for these optics, then not. Only made out, so not named. */
    AT(a_vis[TANK2],0x24,float) = scale*3; a_vis[TANK2][0x28+3*16] = 1; look(60); CHECK(contacts == 1);
    AT(a_vis[TANK2],0x24,float) = scale; look(5); CHECK(contacts == 2 && contact_enemy == TANK2 && !contact_named);
    /* Behind a hill it is not seen, and coming back after half a minute it is news. */
    sight_blocked = 1; look(200); CHECK(contacts == 2);
    sight_blocked = 0; look(5); CHECK(contacts == 3 && contact_more <= 1);
    /* The game's own record counts whatever the optics say, for the team's identifier and the list of seers. */
    AT(c_optics,0x30,float) = 0; look(200); CHECK(contacts == 3);
    for (u32 i = 0; i < 2; i++) {
        AT(c_scanner[i],0,u32) = CT_VT_SCANNER; AT(c_scanner[i],8,u32) = i ? TANK2 : TANK;
        a_span[K_SCANNER][i ? TANK2 : TANK] = (u32)c_scanner[i];
    }
    AT(c_scanner[0],0x20+3*4,u32) = SCOUT; look(5); CHECK(contacts == 4 && contact_enemy == TANK);
    look(60); c_seers[0] = 99; c_seers[1] = SCOUT;
    AT(c_scanner[1],0x18,u32) = (u32)c_seers; AT(c_scanner[1],0x1C,u32) = 2; look(5); CHECK(contacts == 5 && contact_enemy == TANK2);
    /* What it sees as the player switches it on is not news; a new enemy is. */
    uw_toggle(UW_EYES,&scout,1); look(60); uw_toggle(UW_EYES,&scout,1); look(100); CHECK(contacts == 5);
    uw_toggle(UW_EYES,&scout,1); AT(c_scanner[1],0x1C,u32) = 0; uw_toggle(UW_EYES,&scout,1); look(20);
    AT(c_scanner[1],0x1C,u32) = 2; look(5); CHECK(contacts == 6 && contact_enemy == TANK2);
    /* Never an ally or a unit the team does not see; a watched unit that is gone, or not the player's, is dropped. */
    a_vis[TANK][0x28+3*16] = a_vis[TANK2][0x28+3*16] = 0; look(250); CHECK(contacts == 6);
    a_vis[TANK][0x28+3*16] = 2; AT(a_link[TANK],0x10,u32) = OTHER_TEAM_ID; look(60); CHECK(contacts == 6);
    /* A helicopter is judged by the optics for its altitude. */
    AT(a_link[TANK],0x10,u32) = 18; AT(c_scanner[0],0x20+3*4,u32) = 0; AT(c_optics,0x30,float) = 40;
    AT(spatial[1],0xE4,u32) = 4; AT(spatial[1],0x7C,float) = 1; look(60); CHECK(contacts == 6);
    AT(spatial[1],0x7C,float) = 0; look(5); CHECK(contacts == 7 && contact_enemy == TANK);
    /* The button stays on while the unit is out of the sim's list for a moment, and until it is surely gone. */
    a_span[K_AIR_STATE][SCOUT] = 0; look(15); CHECK(uw_all(UW_EYES,&scout,1));
    put_shown(SCOUT); look(60); CHECK(uw_all(UW_EYES,&scout,1));
    a_span[K_AIR_STATE][SCOUT] = 0; look(60); CHECK(!g_uw[UW_EYES].count);
    put_shown(SCOUT); uw_toggle(UW_EYES,&scout,1); look(20); CHECK(uw_all(UW_EYES,&scout,1));
    /* The same whether the clock stands at an even or an odd millisecond. */
    for (u32 odd = 0; odd < 2; odd++) {
        tick += (tick & 1) != odd;
        a_span[K_AIR_STATE][SCOUT] = 0; look(15); CHECK(uw_all(UW_EYES,&scout,1));
        put_shown(SCOUT); look(20); CHECK(uw_all(UW_EYES,&scout,1));
    }
    CHECK(stamp_ms(0) == 1 && !stamp_age(stamp_ms(0),0) && stamp_age(stamp_ms(0xFFFFFFF0u),16) == 32);
    /* binoculars_once: off after an alert, with the rest of the stack; not after a report that was held back. */
    uw_clear(); u32 stack[2] = {SHOWN(SCOUT),SHOWN(12)}, before = contacts;
    AT(a_vis[TANK],0x28+3*16,u8) = 0; uw_toggle(UW_EYES,stack,2); look(8);
    g_eyes_once = 1; contact_alerts = 0; AT(a_vis[TANK],0x28+3*16,u8) = 2; look(8);
    CHECK(contacts == before+1 && uw_find(UW_EYES,stack[0]));
    contact_alerts = 1; AT(a_vis[TANK],0x28+3*16,u8) = 0; look(200); AT(a_vis[TANK],0x28+3*16,u8) = 2; look(8);
    CHECK(contacts == before+2 && !g_uw[UW_EYES].count);
    g_eyes_once = 0; uw_toggle(UW_EYES,&scout,1); look(20);
    AT(a_link[SCOUT],0x10,u32) = OTHER_TEAM_ID; look(60); CHECK(!g_uw[UW_EYES].count);
}

static int aircraft_test(void)
{
    a_setup();
    batch_vt[0] = (u32)mock_allocate; batch_vt[2] = (u32)mock_commit; batch[0] = (u32)batch_vt;
    g_orders = g_artillery = 0; g_air_bombs = g_air_path = g_air_heli_path = g_air_alert = 1; g_air_spotted = on_spotted;

    /* Off until the game's code has been checked. */
    a_plane(MINE,-200000,0,40000,0,TEAM_ID);
    sim(1); CHECK(!published()->h.strips && !g_air_planes);
    g_air_ok = 1;

    /* A run straight at the target: 200 000 out at 40 000/s. No path object yet, so no dashes. */
    float range, fall = air_fall(.2f,40000,0,terrain(0,0)-40000,&range), half = air_half_salvo(6,.2f);
    CHECK(los_close(half,.5f,.001f) && fall > 4 && fall < 8 && range < 40000*fall && range > 40000*fall*.4f);
    CHECK(air_half_salvo(1,.2f) == 0 && air_fall(.2f,40000,0,1000,&range) == 0);
    air_fall(.2f,40000,0,terrain(0,0)-40000,&range);
    float drop = (200000-range)/40000-half;
    sim(1);
    const od_frame *f = published();
    CHECK(g_air_planes == 1 && red_strips(f) == 2 && f->h.strips-f->h.rings == 4 && !dashes(f));
    CHECK(number(caption(f,"DROP ")) == (int)drop+1 && number(caption(f,"HIT ")) == (int)(drop+fall)+1);
    CHECK(caption(f,"6x 10 HE") && f->h.texts == 3);
    for (u32 i = f->h.rings; i < f->h.strips; i++) {   /* on the ground, over the aim point */
        const od_strip *s = &f->strip[i];
        CHECK(strip_known(f,s) && los_close(centre(f,s,s->pairs/2,0),0,.5f) && los_close(centre(f,s,s->pairs/2,1),0,.5f));
    }
    render(); CHECK(submitted_colour(0xE6FF0000u));
    readable_test(); smooth_test(); ring_shades_test(); g_view_eye_set = 0; sim(0);

    /* Closer: the countdown runs with the plane. Then the bombs leave, and it follows the queue's own impact ticks. */
    AT(a_spatial[MINE],0x30,float) = -(range+40000*(half+1.5f));
    sim(5); f = published();
    CHECK(number(caption(f,"DROP ")) == 2 && number(caption(f,"HIT ")) == (int)(1.5f+fall)+1);
    AT(a_projectiles,0x30,u32) = 6;
    int now = AT(a_clock,0xD0,int);
    for (u32 i = 0; i < 6; i++) {
        AT(a_records,i*0x68,u32) = (u32)a_ammo; AT(a_records,i*0x68+8,u32) = MINE; AT(a_records,i*0x68+0x4C,int) = now+21+(int)i;
    }
    AT(a_stock[0],8,int) = 0;
    g_air_test_projectiles = a_projectiles;
    sim(1); f = published();
    CHECK(red_strips(f) == 2 && !caption(f,"DROP ") && number(caption(f,"HIT ")) == 4);
    /* The order is over and the plane shot down: its bombs still land, and the X goes with the last. */
    AT(a_queue[0],0x20,u32) = 0; a_span[K_AIR_HANDLER][MINE] = 0;
    sim(10); CHECK(red_strips(published()) == 2 && number(caption(published(),"HIT ")) == 2);
    sim(11); CHECK(red_strips(published()) == 2 && caption(published(),"HIT NOW"));
    sim(10); CHECK(!red_strips(published()) && !published()->h.texts);
    AT(a_projectiles,0x30,u32) = 0; sim(20); CHECK(!g_air_planes);

    /* An allied plane's X carries its owner's name; two planes at one spot share an X. */
    a_plane(ALLY,-200000,0,40000,0,OTHER_TEAM_ID);
    ar_team_name_put(5,"Marlow");
    sim(2); f = published();
    CHECK(red_strips(f) == 2 && f->h.texts == 4 && caption(f,"MARL"));
    a_unit(MINE,-180000,0,40000,TEAM_ID); a_span[K_AIR_HANDLER][MINE] = (u32)a_handler[0];
    AT(a_queue[0],0x20,u32) = 1; AT(a_stock[0],8,int) = 6;
    sim(2); CHECK(red_strips(published()) == 4);   /* another owner, another X */
    AT(a_link[ALLY],0x10,u32) = TEAM_ID;
    sim(2); f = published();
    CHECK(red_strips(f) == 2 && caption(f,"12x 10 HE") && number(caption(f,"DROP ")) == (int)((180000-range)/40000-half)+1);
    a_span[K_COMPANY][ALLY] = 0; a_span[K_AIR_HANDLER][ALLY] = 0; sim(10); CHECK(g_air_planes == 1);

    /* No bombs, racks switched off, or flying away from the target: nothing promised. */
    AT(a_stock[0],8,int) = 0; sim(2); CHECK(!red_strips(published()));
    AT(a_stock[0],8,int) = 6; AT(a_weapon[0],0,u32) = 1; sim(2); CHECK(!red_strips(published()));
    AT(a_weapon[0],0,u32) = 0; AT(a_spatial[MINE],0x3C,float) = -40000;
    sim(2); f = published(); CHECK(red_strips(f) == 2 && caption(f,"DROP --") && caption(f,"HIT --"));
    AT(a_spatial[MINE],0x3C,float) = 40000;
    /* A target unit is marked only while the team sees it; another plane never is. */
    a_unit(TANK,30000,500,terrain(30000,500),18);
    AT(a_order[0],4,u32) = TANK; sim(2); CHECK(!red_strips(published()));
    a_vis[TANK][0x28+3*16] = 2; sim(2); CHECK(red_strips(published()) == 2);
    AT(a_order[0],4,u32) = SPOT;
    g_air_bombs = 0; sim(2); CHECK(!published()->h.strips && !published()->h.texts); g_air_bombs = 1;

    /* The path: a half circle of radius 20 000 to the left, then straight on. Dashes at the plane's height. */
    a_unit(MINE,0,-20000,40000,TEAM_ID);
    float v[3] = {40000,0,0}; memcpy(a_spatial[MINE]+0x3C,v,12);
    AT(a_queue[0],0x20,u32) = 0;
    float node[3][5] = {{-10000,-20000,40000,1,0},{0,20000,40000,-1,0},{-100000,20000,40000,-1,0}};
    float item[2][3] = {{-100000,20000,40000},{-100000,120000,40000}};
    a_path_through(MINE,node,3,item,2);
    /* On the arc already: the first node is behind, the next is reached along the circle from here. */
    sim(2); f = published();
    const od_strip *s = dashes(f);
    CHECK(s && f->h.strips == 2);   /* the arrowhead, then the dashes */
    if (s) {
        float length = 0; u32 gap = 0;
        for (u32 i = 0; i < s->pairs; i++) {
            float x = centre(f,s,i,0), y = centre(f,s,i,1);
            CHECK(los_close(centre(f,s,i,2),40000,.5f));
            if (x > 0 || y < 0) CHECK(los_close(od_length(x,y),20000,60));
            else CHECK(los_close(y,20000,30) || los_close(x,-100000,30));
            if (i) length += od_length(x-centre(f,s,i-1,0),y-centre(f,s,i-1,1));
            if (i) gap += f->back[s->start/2+i] > f->back[s->start/2+i-1];
        }
        CHECK(los_close(length,62832+100000+100000-AIR_HEAD_M,1500));
        CHECK(gap == s->pairs-1 && los_close(s->end,AIR_HEAD_M,.1f) && f->back[s->start/2] == s->end && s->kind == OD_LINE && ln_of(s->look)->style == LN_DASHED);
        /* The far end is where the waypoints end, and samples stay put while the plane moves on. */
        CHECK(los_close(centre(f,s,0,0),-100000,.5f) && los_close(centre(f,s,0,1),120000-AIR_HEAD_M,.5f));
        const od_strip *arrow = &f->strip[f->h.rings];
        CHECK(arrow->pairs == 2 && los_close(centre(f,arrow,1,0),-100000,.5f) && los_close(centre(f,arrow,1,1),120000,.5f));
        CHECK(los_close(f->p[arrow->start].position[0]-f->p[arrow->start+1].position[0],-2*AIR_HEAD_HALF_M,.1f));
    }
    /* Bombing at the end of a turn: the countdown follows the path, not the straight line to the target. */
    AT(a_queue[0],0x20,u32) = 1;
    a_unit(SPOT,-100000,20000,terrain(-100000,20000),0);
    air_fall(.2f,40000,0,terrain(-100000,20000)-40000,&range);
    sim(2);
    CHECK(los_close((float)number(caption(published(),"DROP ")),(62832+100000-range)/40000-half+.5f,.7f));
    /* A patrol shows one round; the paths are the player's own planes' only, and have their own switch. */
    AT(a_path,4,unsigned short) = 1; AT(a_nodes[2],0x18,int) = 1; sim(2); CHECK(dashes(published()));
    g_air_path = 0; sim(2); CHECK(!dashes(published()) && red_strips(published()) == 2); g_air_path = 1;
    AT(a_link[MINE],0x10,u32) = OTHER_TEAM_ID; sim(2); CHECK(!dashes(published()) && red_strips(published()) == 2);
    AT(a_link[MINE],0x10,u32) = TEAM_ID;
    /* A sortie begins as a take-off with the attack behind it: the X is there at once, its times by distance only, and none
     * while the plane is not in the air. */
    {
        static u8 takeoff[0xF4]; static u32 both[2];
        AT(takeoff,0,u32) = OD_VT_GROUP; AT(takeoff,8,u32) = 0x10007; a_span[K_AIR_GROUP][7] = (u32)takeoff;
        both[0] = 0x10007; both[1] = a_group_id[0];
        AT(a_queue[0],0x1C,u32) = (u32)both; AT(a_queue[0],0x20,u32) = 2;
        sim(2); CHECK(red_strips(published()) == 2 && caption(published(),"DROP --"));   /* too close to say */
        AT(a_spatial[MINE],0x30,float) = 200000;
        sim(2); f = published();
        CHECK(red_strips(f) == 2 && number(caption(f,"DROP ~")) > 0 && number(caption(f,"HIT ~")) > number(caption(f,"DROP ~")));
        AT(a_spatial[MINE],0x3C,float) = 0; sim(2); f = published();
        CHECK(red_strips(f) == 2 && caption(f,"DROP --") && !dashes(f));
        AT(a_spatial[MINE],0x3C,float) = 40000; AT(a_spatial[MINE],0x30,float) = 0;
        AT(a_queue[0],0x1C,u32) = (u32)&a_group_id[0]; AT(a_queue[0],0x20,u32) = 1;
    }
    /* Junk in the deque or the path is left alone. */
    AT(a_handler[0],0x384,u32) = 7; sim(2); CHECK(dashes(published()));
    AT(a_path,0x18,u32) = 1000; sim(2); CHECK(!dashes(published())); AT(a_path,0x18,u32) = 2;

    /* An enemy plane: silent while unseen, one report when it comes into sight, one when identified, none while it
     * stays, and again after half a minute away. Never followed or drawn. */
    a_plane(FOE,-50000,0,40000,0,18);
    u32 planes = g_air_planes;
    sim(5); CHECK(!spotted);
    a_vis[FOE][0x28+3*16] = 1; sim(5); CHECK(spotted == 1 && spotted_first == 1 && !spotted_named && spotted_id == FOE);
    a_vis[FOE][0x28+3*16] = 2; sim(5); CHECK(spotted == 2 && spotted_first == 1 && spotted_named == 1);
    sim(5); a_vis[FOE][0x28+3*16] = 1; sim(5); a_vis[FOE][0x28+3*16] = 2; sim(5); CHECK(spotted == 2);
    a_vis[FOE][0x28+3*16] = 0; sim(100); a_vis[FOE][0x28+3*16] = 2; sim(5); CHECK(spotted == 2);
    a_vis[FOE][0x28+3*16] = 0; for (u32 i = 0; i < 4; i++) sim(50);
    a_vis[FOE][0x28+3*16] = 2; sim(5); CHECK(spotted == 3 && spotted_first == 2 && spotted_named == 2);
    CHECK(g_air_planes == planes);
    g_air_alert = 0; a_vis[FOE][0x28+3*16] = 0; for (u32 i = 0; i < 4; i++) sim(50);
    a_vis[FOE][0x28+3*16] = 2; sim(5); CHECK(spotted == 3);
    /* An own helicopter: dashes and an arrowhead over the ground, as high as it flies and never lower than AIR_HOVER_M;
     * none when it hovers, is an ally's, or the switch is off. */
    {
        static u8 pilot[0x1C0], way[0x28]; static float points[2][3] = {{2000,1000,0},{2000,3000,0}};
        g_air_path = g_air_bombs = 0;
        a_unit(CHOPPER,1000,1000,terrain(1000,1000)+300,TEAM_ID);
        AT(pilot,0,u32) = AIR_VT_HELICOPTER; AT(pilot,8,u32) = CHOPPER; a_span[K_AIR_HANDLER][CHOPPER] = (u32)pilot;
        sim(2); CHECK(!published()->h.strips);
        AT(pilot,0x1BC,u32) = (u32)way; AT(way,0,u32) = AIR_VT_HELICOPTER_PATH; AT(way,0x20,u32) = (u32)points; AT(way,0x24,u32) = 2;
        for (u32 i = 0; i < 4; i++) sim(2);
        f = published(); s = dashes(f);
        CHECK(s && f->h.strips == 2);
        if (s) for (u32 i = 0; i < s->pairs; i++) {
            float x = centre(f,s,i,0), y = centre(f,s,i,1);
            CHECK(los_close(y,1000,.1f) || los_close(x,2000,.1f));
            CHECK(los_close(centre(f,s,i,2),terrain(x,y)+300,1));
        }
        AT(a_spatial[CHOPPER],0x38,float) = terrain(1000,1000)+2; sim(2); f = published(); s = dashes(f);
        CHECK(s && los_close(centre(f,s,3,2),terrain(centre(f,s,3,0),centre(f,s,3,1))+AIR_HOVER_M,1));
        /* landing: no dashes, neither while its own state says so nor while only its stack's order does */
        { static u8 engine[0x20], order[0xF4], waits[0x30]; static u32 first = 0x10008;
          AT(engine,0,u32) = OD_VT_STATE_ENGINE; AT(engine,8,u32) = CHOPPER; a_span[K_AIR_STATE][CHOPPER] = (u32)engine;
          AT(engine,0x10,u32) = tokens[0x18/4]; sim(2); CHECK(dashes(published()));
          AT(engine,0x10,u32) = tokens[0x40/4]; sim(2); CHECK(!published()->h.strips);
          AT(engine,0x10,u32) = tokens[0x14/4];
          AT(waits,0,u32) = OD_VT_GROUPABLE; AT(waits,8,u32) = CHOPPER; AT(waits,0x1C,u32) = (u32)&first; AT(waits,0x20,u32) = 1;
          AT(order,0,u32) = OD_VT_GROUP; AT(order,8,u32) = first; AT(order,0x88,u32) = tokens[0x40/4];
          a_span[K_AIR_QUEUE][CHOPPER] = (u32)waits; a_span[K_AIR_GROUP][8] = (u32)order; sim(2); CHECK(!published()->h.strips);
          AT(order,0x88,u32) = tokens[0x18/4]; sim(2); CHECK(dashes(published()));
          /* Shift orders: a fainter leg each, end to end at the same height; a landing adds none, an attack neither */
          static u8 later[5][0xF4], attack[0x18]; static u32 list[6] = {0x10008,0x10009,0x1000A,0x1000B,0x1000C,0x1000D};
          static const u32 token_at[5] = {0x18,0x40,0x24,0x4C,0x84}; static const float to[5][2] = {{5000,3000},{9000,9000},{9000,9000},{5000,6000},{9000,9000}};
          for (u32 i = 0; i < 5; i++) {
              AT(later[i],0,u32) = OD_VT_GROUP; AT(later[i],8,u32) = list[i+1]; AT(later[i],0x88,u32) = tokens[token_at[i]/4];
              memcpy(later[i]+0xBC,to[i],8); a_span[K_AIR_GROUP][9+i] = (u32)later[i];
          }
          AT(attack,0,u32) = OD_VT_ATTACK; AT(attack,4,u32) = SPOT; AT(later[2],0x90,u32) = (u32)attack;
          AT(waits,0x1C,u32) = (u32)list; AT(waits,0x20,u32) = 6;
          for (u32 i = 0; i < 20; i++) sim(2);
          f = published(); const od_strip *leg[4]; u32 legs = 0;
          for (u32 i = f->h.rings; i < f->h.strips; i++)
              if (f->strip[i].colour == (OD_ALPHA_QUEUED << 24 | 0xFFFFFFu) && f->strip[i].pairs > 2 && legs < 4) leg[legs++] = &f->strip[i];
          CHECK(dashes(f) && legs == 2);
          if (legs == 2) {   /* from the far end back to where the leg starts */
              for (u32 i = 0; i < leg[0]->pairs; i++) CHECK(los_close(centre(f,leg[0],i,1),3000,.1f) && centre(f,leg[0],i,0) > 1999 && centre(f,leg[0],i,0) < 5000);
              for (u32 i = 0; i < leg[1]->pairs; i++) {
                  float y = centre(f,leg[1],i,1);
                  CHECK(los_close(centre(f,leg[1],i,0),5000,.1f) && y > 2999 && y < 6000);
                  CHECK(los_close(centre(f,leg[1],i,2),terrain(5000,y)+AIR_HOVER_M,1));
              }
          }
          /* while it lands or hovers, the queued legs start at the helicopter */
          AT(order,0x88,u32) = tokens[0x40/4]; for (u32 i = 0; i < 20; i++) sim(2);
          f = published(); CHECK(!dashes(f)); legs = 0;
          for (u32 i = f->h.rings; i < f->h.strips; i++)
              if (f->strip[i].colour == (OD_ALPHA_QUEUED << 24 | 0xFFFFFFu) && f->strip[i].pairs > 2 && !legs++) {
                  const od_strip *q = &f->strip[i]; u32 k = q->pairs-1;
                  CHECK(od_length(centre(f,q,k,0)-1000,centre(f,q,k,1)-1000) < AIR_PATH_STEP_M*1.5f);
              }
          CHECK(legs == 2);
          AT(waits,0x20,u32) = 5000; sim(2); CHECK(dashes(published()));   /* a junk count: the current leg alone */
          for (u32 i = 0; i < 5; i++) a_span[K_AIR_GROUP][9+i] = 0;
          a_span[K_AIR_STATE][CHOPPER] = a_span[K_AIR_QUEUE][CHOPPER] = a_span[K_AIR_GROUP][8] = 0; }
        /* Many helicopters and a moving camera: no questions about the ground left for this refresh. The line is whole all the same,
         * after the last answer there was, and on the ground itself once there is a copy of the map. */
        {
            static air_path way2; static float copy[64*64];
            od_frame *w = &g_od_work; u32 was_n = g_world.w, was_h = g_world.h, was_ready = g_world.ready; float *was = g_world_height;
            way2.n = 2; way2.loops = 0; way2.p[0][0] = 40000; way2.p[0][1] = 40000; way2.p[0][2] = 500; way2.p[1][0] = 60000; way2.p[1][1] = 40000; way2.p[1][2] = 500;
            for (u32 k = 0; k < 2; k++) {
                u32 whole = 0, near = 0;
                if (k) { g_world.w = g_world.h = 64; g_world.low[0] = 30000; g_world.low[1] = 20000; g_world_height = copy; g_world_most = 64*64; g_world.battle = g_los_battle;
                         for (u32 i = 0; i < 64*64; i++) copy[i] = terrain(30000+(float)(i%64)*LOS_WORLD_STEP,20000+(float)(i/64)*LOS_WORLD_STEP); g_world.ready = 1; }
                w->h.strips = w->h.next = 0; g_od_queries = OD_QUERIES-!k; memset(g_od_heights,0,sizeof g_od_heights);
                air_emit_path(w,&way2,100,0xC0,CO_HELICOPTER);
                const od_strip *l = w->h.strips ? &w->strip[w->h.strips-1] : 0; CHECK(l && l->pairs > 20);
                for (u32 i = 0; l && i < l->pairs; i++) { const los_overlay_point *q = &w->p[l->start+i*2]; whole += (q->state & 0xFF) == 1; near += los_close(q->position[2],terrain(q->position[0],q->position[1])+100,40); }
                CHECK(l && whole == l->pairs && (!k || near == l->pairs) && g_od_queries == OD_QUERIES);
            }
            g_world.w = was_n; g_world.h = was_h; g_world.ready = was_ready; g_world_height = was; w->h.strips = w->h.next = 0;
        }
        AT(way,0x24,u32) = 5000; sim(2); CHECK(!published()->h.strips);
        AT(way,0x24,u32) = 1; points[0][0] = 1001; sim(2); CHECK(!published()->h.strips); points[0][0] = 2000;
        g_air_heli_path = 0; sim(2); CHECK(!published()->h.strips); g_air_heli_path = 1;
        AT(a_link[CHOPPER],0x10,u32) = OTHER_TEAM_ID; sim(2); CHECK(!published()->h.strips);
        a_span[K_COMPANY][CHOPPER] = a_span[K_AIR_HANDLER][CHOPPER] = 0; g_air_path = g_air_bombs = 1;
    }
    /* The next match forgets this one's planes. */
    AT(a_clock,0xD0,int) = 1; tick += 1000; od_update(cursor); CHECK(!g_air_seen_count || g_air_planes);

    /* [orders] always: every own unit is tracked without being selected, fainter; off, they are dropped. */
    g_air_bombs = g_air_path = g_air_heli_path = 0; g_orders = 1; g_orders_always = 1;
    sim(3); u32 own = 0;
    for (u32 i = 0; i < g_od_tracked; i++) own += g_od_track[i].id == MINE;
    CHECK(own == 1 && g_od_tracked == 1);
    for (u32 i = 0; i < 40; i++) sim(3);
    CHECK(g_od_tracked == 1);
    g_orders_always = 0; sim(3); CHECK(!g_od_tracked);
    ring_names_test(); targets_test(); g_orders = 0; contacts_test();
    if (!failed) puts("aircraft: bomb countdowns, impacts, allies, path arcs, spotting, always-on orders and the binoculars pass");
    else printf("aircraft tests FAILED at line %d\n",failed);
    return failed != 0;
}

/* Questions from check-aircraft.py, one per line. */
static int solve(void)
{
    char what[8];
    while (scanf("%7s",what) == 1) {
        float a[7], range = 0;
        if (what[0] == 'f') {
            if (scanf("%f %f %f %f",a,a+1,a+2,a+3) != 4) return 1;
            float t = air_fall(a[0],a[1],a[2],a[3],&range);
            printf("%.6f %.3f\n",(double)t,(double)range);
        } else {
            if (scanf("%f %f %f %f %f %f %f",a,a+1,a+2,a+3,a+4,a+5,a+6) != 7) return 1;
            float fall = air_fall(a[6],a[3],0,-a[4],&range);
            float drop = air_release_in(a[5],range,a[3],air_half_salvo((u32)a[0]/(u32)a[1],a[2]));
            printf("%.6f %.6f\n",(double)drop,(double)(drop+fall));
        }
    }
    return 0;
}

#ifndef AIRCRAFT_NO_MAIN
static void on_aircraft_stack(void) { test_result = aircraft_test(); }
int main(int argc, char **argv)
{
    (void)argv;
    if (argc > 1) return solve();
    void *stack = mmap(0,1024*1024,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);
    if (stack == MAP_FAILED || (unsigned long)stack+1024*1024 > 0x100000000UL) return 2;
    getcontext(&test_context);
    test_context.uc_stack.ss_sp = stack; test_context.uc_stack.ss_size = 1024*1024;
    test_context.uc_link = &host_context;
    makecontext(&test_context,on_aircraft_stack,0);
    swapcontext(&host_context,&test_context);
    munmap(stack,1024*1024);
    return test_result;
}
#endif
