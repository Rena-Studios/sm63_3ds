#ifndef LANG_H
#define LANG_H

// The language of the game's texts and pictures: English (the original's) or
// Spanish. Picked in the main menu's Options (menu.c), kept on the SD card with
// the other options.
//
// The texts stay written in English in the code; tr() gives their Spanish
// translation (lang_es.c) while Spanish is picked, the English text otherwise,
// or when there is none. The pictures with writing on them have a Spanish atlas
// (gfx/<name>_es.t3s, the same pictures in the same order): langSheetPath() is
// what sheetload.c and readahead.c load instead.

#include <stdbool.h>
#include <stddef.h>

enum { LANG_EN, LANG_ES, LANG_COUNT };

extern int gameLang;

// the text in the language picked (the same pointer when it isn't translated)
const char *tr(const char *en);
// printf() to the bottom screen's console: the format goes through tr(), and the
// Spanish letters are turned into the console font's (code page 437)
int cprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
// path ("romfs:/gfx/menu.t3x"): the atlas to load in the language picked
const char *langSheetPath(const char *path);

// n bytes of s typed so far: no further than the last whole letter (the
// Spanish letters take two bytes in UTF-8)
static inline int langCut(const char *s, int n)
{
	while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80)
		n--;
	return n;
}

typedef struct {
	const char *en, *es;
} LangPair;
extern const LangPair langEs[];
extern const int langEsCount;
// the atlases that have a Spanish one ("menu" for gfx/menu_es.t3s)
extern const char *const langEsSheets[];
extern const int langEsSheetCount;

#endif
