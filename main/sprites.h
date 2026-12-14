#pragma once
#include <stdbool.h>

// 0..2 flyers, 3..5 guardians. Scale is Q10. Bank is -1, 0 or 1.
void sprite_foe(int kind, int x, int y, int ms, bool flash, int scale, int bank);
