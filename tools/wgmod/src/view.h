#ifndef WG_VIEW_H
#define WG_VIEW_H
/* Which way ground captions read upright on screen: they turn by the native minimap's rotation, so with
 * RotateCameraSnap90 they move in the same quarter turns as the map, and with RotateWithCamera off they keep
 * the world frame. The UI thread writes the snapshot from the minimap widget (view_follow_minimap); the
 * producers on the IA thread lay their ground captions out in it. Values only, no pointers.
 *
 * Axes are {right x, right y, down x, down y}: unit ground directions that run toward screen right
 * and screen bottom. With no minimap seen yet they are the world's own, +x right and +y down, the frame
 * every caption used before (los_labels_draw.h: text top at world -y). */
static volatile float g_view_right[2] = {1,0};

/* Minimap widget +0xD0 is the applied map rotation in radians (snap transition included). Native Draw derives
 * it with 0x53D7E0 from (0,-1) to the camera's ground direction f (camera +0x194/+0x198): theta =
 * -sign(f.x)*acos(-f.y), so the direction facing screen top is (-sin theta, -cos theta). Screen right is that
 * turned a quarter back from +y (view_axes), (cos theta, -sin theta); theta 0 is the world frame. See
 * tools/re/minimap-notes.md. */
static void view_set_angle(float theta)
{
    if (!(theta > -100 && theta < 100)) return;
    float c, s;
    __asm__("fsincos" : "=t"(c), "=u"(s) : "0"(theta));
    g_view_right[0] = c; g_view_right[1] = -s;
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
