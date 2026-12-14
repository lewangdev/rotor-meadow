#pragma once

// Camera data in screen pixels. Scale and course slope are Q10. Yaw uses
// the same 1024-angle turn as the airframe, wind is 0..256.
typedef struct {
    int x,y,scale,yaw,lift,track,slope,wind;
} ValleyView;
// Leaves the 24-pixel HUD strips for the opaque combat overlay.
void valley_flight(int stage, int ms, const ValleyView *view);
void valley_draw(int stage, int ms, int px, int py);
