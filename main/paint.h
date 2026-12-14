#pragma once
#include "game.h"
void game_draw(const Game *g,int battery);

// The moving area excludes the buttons, meter, score and LCD corners.
enum { MENU_X=132, MENU_Y=30, MENU_W=188, MENU_H=176 };
void menu_update(const Game *g);
