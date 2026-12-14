#include "scene.h"
#include <string.h>
typedef struct {
    const int8_t *p;
    int size;
    const int8_t *motor;
    int motor_size;
} View;

#include "airframe.inc"

// Only orientation, bank, altitude and deck spacing affect internal visibility.
// The folding blades and rotor caps always draw separately.
static unsigned pose_key(const Shot *s)
{
    unsigned mode = s->spread > 256 ? s->spread - 256 + 49 : s->tilt;
    return (((unsigned)s->yaw*17 + s->bank+8)*43 + s->alt)*512 + mode;
}

static unsigned sector(const Shot *s)
{
    unsigned mode = s->spread>256 ? 2 : s->tilt!=0;
    return mode*16 + (((s->yaw+64)&1023)>>6);
}

#ifndef AIRFRAME_CAPTURE
// Future edits to the flight path may introduce poses outside the table.
static const View *selection(const Shot *s)
{
    if ((unsigned)s->yaw>=1024 || (unsigned)(s->bank+8)>16 ||
        (unsigned)s->alt>42 || (unsigned)s->tilt>48 ||
        (unsigned)(s->spread-256)>294 || (s->spread>256 && s->tilt)) return 0;
    unsigned key=pose_key(s), first=0, end=sizeof(poses)/sizeof(*poses);
    while (first<end) {
        unsigned mid=(first+end)>>1;
        if (poses[mid]<key) first=mid+1;
        else if (poses[mid]>key) end=mid;
        else return &trimmed[sector(s)];
    }
    return 0;
}
#endif

// Screen-space basis in Q10. Each horizontal slice is a 2D sprite translated
// by z*up, with its rows advancing by right and columns by forward.
typedef struct { int x, y, d; } Step;
typedef struct { Step at, forward, right, up; } Stack;

static inline Step move(Step origin, Step step, int n)
{
    return (Step){origin.x + n * step.x, origin.y + n * step.y, origin.d + n * step.d};
}

static void rotate(Step *a, Step *b, int angle)
{
    int c = wave(angle+256), s = wave(angle);
    Step u = *a, v = *b;
    *a = (Step){(u.x*c+v.x*s)>>10,(u.y*c+v.y*s)>>10,(u.d*c+v.d*s)>>10};
    *b = (Step){(v.x*c-u.x*s)>>10,(v.y*c-u.y*s)>>10,(v.d*c-u.d*s)>>10};
}

// Moving sky reflection across the curved canopy. The glass bands change
// with the heading; the airframe and both navigation lights use one palette.
static void lighting(const Shot *s, uint16_t *palette)
{
    for (unsigned i=0; i<sizeof(paint)/sizeof(*paint); i++) palette[i]=paint[i];
    int pos = 10 + wave(s->yaw*2+50)/210 + wave(s->time*1024/LOOP_MS)/650;
    static const uint8_t shine[] = {30,31,32,31,30,31,33,34,9,33,32,31,31,30,29,30};
    for (int i=0; i<21; ++i) {
        int u = i-pos+8;
        palette[40+i] = paint[u<0?29:u>15?28:shine[u]];
    }
}

static inline __attribute__((always_inline)) void raster(
    const Stack *sprite, const int8_t *p, int size,
    const uint16_t *palette, Step spacing, int local)
{
#ifdef AIRFRAME_CAPTURE
    const int8_t *start = p;
#endif
    const int8_t *end = p + size;
    Step dx = sprite->forward;
    int last = -128;
    // Over the 26,000-ms loop, all projected samples fall inside the
    // aircraft depth window (x 22..179, y 8..155, biased depth 69..211).
    // Bake both origins and the positive depth bias into the row setup.
    Step origin = sprite->at;
    uint16_t *base = (uint16_t *)(void *)fb;
    if (local) {
        origin.x -= zx*1024;
        origin.y -= zy*1024;
        origin.d += 106*1024;
        base += zy*W + zx;
    }
    Step layer = origin;
    while (p < end) {
        int z = p[2];
        if (last != z) {
            // Keep the physical thickness of each deck as they slide apart.
            int deck = (z+15)/5 - 3;
            layer = move(move(origin, sprite->up, z), spacing, deck);
            last = z;
        }
        Step a = move(move(layer, sprite->right, p[1]), dx, p[0]);
        const int8_t *stop = p + 4 + p[3];
        p += 4;
        do {
            int x = a.x>>10, y = a.y>>10, d = a.d>>10;
#ifdef AIRFRAME_CAPTURE
            assert((unsigned)x<ZW && (unsigned)y<ZH && d>0 && d<256);
#endif
            if (!local) {
                plot(x,y,d,palette[(int)*p]);
            } else if ((local==1 || ((unsigned)x<ZW && (unsigned)y<ZH)) &&
                       zbuf[y][x] <= d) {
                zbuf[y][x] = d;
                base[y*W+x] = palette[(int)*p];
#ifdef AIRFRAME_CAPTURE
                capture(x,y,start,p-start);
#endif
            }
            ++p;
            a.x += dx.x;
            a.y += dx.y;
            a.d += dx.d;
        } while (p != stop);
    }
}

// Dispatch once per stack. The normal pixel loop has no clip tests, while
// a changed camera or an unfamiliar pose uses the shared clipped plotter.
static void FAST_CODE stamp(const Stack *sprite, const int8_t *p, int size,
                  const uint16_t *palette, Step spacing, int local)
{
    if (local==1) raster(sprite,p,size,palette,spacing,1);
    else if (local==2) raster(sprite,p,size,palette,spacing,2);
    else raster(sprite,p,size,palette,spacing,0);
}

static void project(const Shot *s,int scale,int pitch,bool flash)
{
    const Step vertical = {0,-819,614};

    Stack body = {
        .at = {s->x*1024+512,s->y*1024+512,512},
        .forward = {1024,0,0}, .right = {0,614,819}, .up = vertical
    };
    uint16_t palette[61];
    lighting(s,palette);
    rotate(&body.forward, &body.right, s->yaw);
    rotate(&body.right, &body.up, s->bank*1024/360);
    if (scale) {
        // Rotate before projection. The top, side and end faces exchange
        // visible pixels when turning; scale never stretches a finished image.
        rotate(&body.forward,&body.up,pitch*1024/360);
        Step *axes[]={&body.forward,&body.right,&body.up};
        for (int i=0;i<3;++i) {
            axes[i]->x=axes[i]->x*scale>>10;
            axes[i]->y=axes[i]->y*scale>>10;
        }
        // A moving reflection on the ceramic panels indicates banking even
        // at the top/bottom lane where the projected wing is foreshortened.
        int sun=clampi((s->bank+12)/10,0,3);
        for (int i=12;i<=17;++i) palette[i]=paint[clampi(i+sun,12,19)];
        if (flash) for (int i=1;i<61;++i)
            palette[i]=((palette[i]>>1)&0x7bef)+RGB(127,116,100);
    }
    body.at = move(body.at, vertical, s->alt);
    int extra = (s->spread-256)*5;
    Step spacing = {body.up.x*extra>>8,body.up.y*extra>>8,body.up.d*extra>>8};
#ifdef AIRFRAME_CAPTURE
    const int local = 1;
    View view = views[((s->yaw+64)>>7)&7];
    if (extra) view=(View){shell_open,sizeof(shell_open),pod_open,sizeof(pod_open)};
    else if (s->tilt) { view.motor=pod; view.motor_size=sizeof(pod); }
#else
    // The offline visibility table describes only the original camera.
    // A freely banked pose can expose either side of any deck.
    const View *selected = scale ? NULL : selection(s);
    int local = selected && zx==s->x-ZW/2 && zy==s->y-133 &&
                (unsigned)zx<=W-ZW && (unsigned)zy<=H-ZH;
    // Altitude is represented by a separate shadow in the chase camera.
    // Every visible pixel fits inside the moving depth window. Keep the
    // local bounds check for banks, extreme lanes and the exit to the right.
    if (scale) local=2;
    int yaw=((s->yaw+512)&1023)-512;
    View view = scale && scale<900 && yaw>=-100 && yaw<=62 ?
        (View){skin_body,sizeof(skin_body),skin_motor,sizeof(skin_motor)} :
        selected ? *selected :
        extra ? (View){shell_open,sizeof(shell_open),pod_open,sizeof(pod_open)} :
                (View){shell,sizeof(shell),pod,sizeof(pod)};
#endif
    stamp(&body,view.p,view.size,palette,spacing,local);

    for (int side=-1; side<=1; side+=2) {
        Stack motor = body;
        motor.at = move(move(body.at, body.right, side*49), body.up, 15);
        motor.at = move(motor.at, spacing, 3);
        rotate(&motor.up, &motor.forward, s->tilt*1024/360);
        palette[39] = paint[(side>0?35:37) + ((s->time%1000)<150)];
        stamp(&motor,view.motor,view.motor_size,palette,spacing,local);
#ifndef AIRFRAME_CAPTURE
        const Step zero = {0,0,0};
        for (int i=-1; i<=1; ++i) {
            Stack blade = motor;
            int angle = side * (s->blade+i*341*(256-s->fold)/256);
            rotate(&blade.forward,&blade.right,angle);
            blade.at = move(move(motor.at,motor.up,13),blade.right,i*s->fold*4/256);
            blade.at = move(blade.at,spacing,2);
            stamp(&blade,rotor,sizeof(rotor),palette,zero,local);
        }
        motor.at = move(motor.at,spacing,2);
        stamp(&motor,spinner,sizeof(spinner),palette,zero,local);
#endif
    }
}

void airframe(const Shot *s)
{
    project(s,0,0,false);
}

#ifndef AIRFRAME_CAPTURE
void combat_airframe(const Shot *s,int scale,int pitch,bool flash)
{
    zx=clampi(s->x-ZW/2,0,W-ZW);
    zy=clampi(s->y-ZH/2,0,H-ZH);
    memset(zbuf,0,sizeof zbuf);
    project(s,scale,pitch,flash);
}
#endif
