#ifndef PAUSE_H
#define PAUSE_H

#include <3ds.h>
#include <stdbool.h>
#include "mario.h"

enum { PAUSE_OPEN, PAUSE_CLOSED, PAUSE_EXIT_LEVEL, PAUSE_QUIT, PAUSE_DEBUG_WARP };

// loads the pause pictures, once, at the start
bool pauseLoad(void);
// inCastle: no course to show
bool pauseOpen(const Mario *m, bool inCastle);
// frees the pictures (when the game quits)
void pauseClose(void);
// loads the pictures again (in the language just picked, lang.h), if they are
void pauseReload(void);
// once a frame: START or B close it; the pause menu can change the nozzle worn
int pauseUpdate(u32 keysDown, Mario *m);
void pauseDraw(const Mario *m);
// Not in the original (asked for): the debug menu, X+Y in the pause menu once
// debugEnabled is set (L+R+X+Y+Left held on the menus, menu.c): every room (A goes
// there, PAUSE_DEBUG_WARP), the power-ups and nozzles, and the cheats of the
// original's Cheat Menu (Unlock Everything, Shines and Star Coins got or not) with
// Bowser's keys and 1-ups. X turns the pages. The room picked:
const char *pauseDebugRoom(void);
extern bool debugEnabled;

#endif
