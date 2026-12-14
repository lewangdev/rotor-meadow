#include "scene.h"
#include "airframe.inc"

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

static void stamp(const Stack *sprite, const int8_t *p, int size,
                  const uint16_t *palette, Step spacing)
{
    const int8_t *end = p + size;
    Step dx = sprite->forward;
    int last = -128;
    Step layer = sprite->at;
    while (p < end) {
        int z = p[2];
        if (last != z) {
            // Keep the physical thickness of each deck as they slide apart.
            int deck = (z+15)/5 - 3;
            layer = move(move(sprite->at, sprite->up, z), spacing, deck);
            last = z;
        }
        Step a = move(move(layer, sprite->right, p[1]), dx, p[0]);
        const int8_t *stop = p + 4 + p[3];
        p += 4;
        do {
            plot(a.x>>10, a.y>>10, a.d>>10, palette[(int)*p++]);
            a.x += dx.x;
            a.y += dx.y;
            a.d += dx.d;
        } while (p != stop);
    }
}

#define STAMP(sprite, art, margin) stamp(&(sprite),(art),sizeof(art),palette,(margin))

void airframe(const Shot *s)
{
    const Step vertical = {0,-819,614};
    const Step zero = {0,0,0};
    Stack body = {
        .at = {s->x*1024+512,s->y*1024+512,512},
        .forward = {1024,0,0}, .right = {0,614,819}, .up = vertical
    };
    uint16_t palette[61];
    lighting(s,palette);
    rotate(&body.forward, &body.right, s->yaw);
    rotate(&body.right, &body.up, s->bank*1024/360);
    body.at = move(body.at, vertical, s->alt);
    int extra = (s->spread-256)*5;
    Step spacing = {body.up.x*extra>>8,body.up.y*extra>>8,body.up.d*extra>>8};
    unsigned heading = ((s->yaw+64)>>7)&7;
    if (extra > 0) {
        STAMP(body, shell_open, spacing);
    } else {
        stamp(&body,views[heading].p,views[heading].size,palette,spacing);
    }

    for (int side=-1; side<=1; side+=2) {
        Stack motor = body;
        motor.at = move(move(body.at, body.right, side*49), body.up, 15);
        motor.at = move(motor.at, spacing, 3);
        rotate(&motor.up, &motor.forward, s->tilt*1024/360);
        palette[39] = paint[(side>0?35:37) + ((s->time%1000)<150)];
        if (extra > 0) STAMP(motor, pod_open, spacing);
        else if (s->tilt==0) stamp(&motor,views[heading].motor,views[heading].motor_size,palette,spacing);
        else STAMP(motor, pod, spacing);
        for (int i=-1; i<=1; ++i) {
            Stack blade = motor;
            int angle = side * (s->blade+i*341*(256-s->fold)/256);
            rotate(&blade.forward,&blade.right,angle);
            blade.at = move(move(motor.at,motor.up,13),blade.right,i*s->fold*4/256);
            blade.at = move(blade.at,spacing,2);
            STAMP(blade, rotor, zero);
        }
        motor.at = move(motor.at,spacing,2);
        STAMP(motor, spinner, zero);
    }
}
