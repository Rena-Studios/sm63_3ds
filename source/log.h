#ifndef LOG_H
#define LOG_H

// sdmc:/3ds/sm63_3ds/crashlog.txt: how the game ran, for bug reports. Not in
// the original. One line for each room (frames a second, memory), its slowest
// moments and what took the time in them, every file that didn't load and why,
// and the registers when the game crashes. tools/crashlog.py puts names on a
// crash's addresses.
//
// Nothing is written while a room is played, or the log itself would slow the
// game down: a room's line comes when Mario leaves it (or on the HOME Menu, or
// with a crash). Only failures are written at once.
//
// Main thread only.

#include <stdbool.h>
#include <stddef.h>

void logInit(void);
void logExit(void); // the game was closed, it didn't crash

// a line, written at once
void logLine(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
// a failure: the same line again is only counted, and a session has 60 at most
void logError(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// The main loop, once a frame: how long the last one was, in seconds, where the
// game is (a room's id, "menus"...) and Mario. A new place ends the last one's line.
void logFrame(float seconds, const char *place, float x, float y);
// a room is about to load, and has loaded
void logRoomLoading(const char *id);
void logRoomLoaded(const char *id, const int ms[4], int missingTiles);

// sheetload.c: a picture has been loaded, or not; ahead: it was ready
typedef enum { LOG_LOADED, LOG_NO_FILE, LOG_NO_HEAP, LOG_NO_TEXTURE } LogLoad;
void logPicture(const char *path, LogLoad result, float ms, bool ahead, size_t bytes);

#endif
