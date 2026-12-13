#ifndef WG_VIEW_H
#define WG_VIEW_H
/* Which way the camera faces on the ground, for captions that must read upright on screen.
 * The UI thread writes the snapshot each frame (events.h, from the camera's world-to-clip matrix);
 * the producers on the IA thread lay their ground captions out in it. Values only, no pointers.
 *
 * Axes are {right x, right y, down x, down y}: unit ground directions that run toward screen right
 * and screen bottom. With no camera seen yet they are the world's own, +x right and +y down, the frame
 * every caption used before (los_labels_draw.h: text top at world -y). */
static volatile float g_view_right[2] = {1,0};

/* Row-vector world-to-clip matrix: clip x = wx*m[0]+wy*m[4]+wz*m[8]+m[12]. Its ground gradient (m[0],m[4]) is
 * the camera's right axis, which stays horizontal at every pitch (the camera never rolls). */
static void view_set_matrix(const float *m)
{
    float x = m[0], y = m[4], squared = x*x+y*y;
    if (!(squared > 1e-12f && squared < 1e30f)) return;
    float length;
    __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
    g_view_right[0] = x/length; g_view_right[1] = y/length;
}

static void view_axes(float *axes)
{
    float x = g_view_right[0], y = g_view_right[1], squared = x*x+y*y;
    /* The two words are written apart: renormalise a torn pair, fall back on a bad one. */
    if (!(squared > .25f && squared < 4)) { x = 1; y = 0; squared = 1; }
    float length;
    __asm__("sqrtss %1, %0" : "=x"(length) : "x"(squared));
    x /= length; y /= length;
    /* Screen down is right turned a quarter toward +y: at the world frame, (1,0) gives (0,1). A camera turn
     * is a rotation, so the same turn holds at every heading. */
    axes[0] = x; axes[1] = y; axes[2] = -y; axes[3] = x;
}

/* Turned by more than about half a degree: worth re-laying the captions. */
static int view_axes_moved(const float *a, const float *b)
{ return a[0]*b[0]+a[1]*b[1] < .99996f; }
#endif
