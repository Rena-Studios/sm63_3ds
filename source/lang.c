// The language of the game (lang.h).

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "log.h"
#include "lang.h"

int gameLang = LANG_EN;
void (*cprintfHook)(const char *s, bool error);

static const char *const codes[LANG_COUNT] = { "en", "fr", "es", "it", "de" };

const char *langCode(int lang)
{
	return lang >= 0 && lang < LANG_COUNT ? codes[lang] : codes[0];
}

static int cmpText(const void *key, const void *elem)
{
	return strcmp((const char *)key, ((const LangText *)elem)->en);
}

const char *tr(const char *en)
{
	if (gameLang <= LANG_EN || gameLang >= LANG_COUNT || !en || !en[0])
		return en;
	const LangText *t = bsearch(en, langTexts, langTextCount, sizeof(LangText), cmpText);
	return t && t->tr[gameLang - 1] ? t->tr[gameLang - 1] : en;
}

// one letter (Unicode) into code page 437, the console's font; 0: not in it
static unsigned char cp437(unsigned int c)
{
	static const unsigned short map[][2] = {
		{0xC7, 0x80}, {0xFC, 0x81}, {0xE9, 0x82}, {0xE2, 0x83}, {0xE4, 0x84}, {0xE0, 0x85},
		{0xE5, 0x86}, {0xE7, 0x87}, {0xEA, 0x88}, {0xEB, 0x89}, {0xE8, 0x8A}, {0xEF, 0x8B},
		{0xEE, 0x8C}, {0xEC, 0x8D}, {0xC4, 0x8E}, {0xC5, 0x8F}, {0xC9, 0x90}, {0xF4, 0x93},
		{0xF6, 0x94}, {0xF2, 0x95}, {0xFB, 0x96}, {0xF9, 0x97}, {0xFF, 0x98}, {0xD6, 0x99},
		{0xDC, 0x9A}, {0xE1, 0xA0}, {0xED, 0xA1}, {0xF3, 0xA2}, {0xFA, 0xA3}, {0xF1, 0xA4},
		{0xD1, 0xA5}, {0xBF, 0xA8}, {0xA1, 0xAD}, {0xAB, 0xAE}, {0xBB, 0xAF}, {0xDF, 0xE1},
		{0xB0, 0xF8},
		// capitals the font doesn't have: the letter without its accent
		{0xC0, 'A'}, {0xC1, 'A'}, {0xC2, 'A'}, {0xC8, 'E'}, {0xCA, 'E'}, {0xCB, 'E'},
		{0xCC, 'I'}, {0xCD, 'I'}, {0xCE, 'I'}, {0xCF, 'I'}, {0xD2, 'O'}, {0xD3, 'O'},
		{0xD4, 'O'}, {0xD9, 'U'}, {0xDA, 'U'}, {0xDB, 'U'},
		{0x2019, '\''}, {0x2018, '\''}, {0x201C, '"'}, {0x201D, '"'}, {0x2026, '.'},
		{0xA0, ' '}, {0x2013, '-'}, {0x2014, '-'},
	};
	for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (map[i][0] == c)
			return (unsigned char)map[i][1];
	return 0;
}

int cprintf(const char *fmt, ...)
{
	char buf[1024], out[1024];
	va_list a;
	va_start(a, fmt);
	int n = vsnprintf(buf, sizeof(buf), tr(fmt), a);
	va_end(a);
	if (!strncmp(fmt, "\x1b[31m", 5)) { // an error, in English for the log
		char en[256];
		va_start(a, fmt);
		vsnprintf(en, sizeof(en), fmt + 5, a);
		va_end(a);
		en[strcspn(en, "\x1b\n")] = 0;
		logError("%s", en);
	}
	size_t j = 0;
	for (size_t i = 0; buf[i] && j < sizeof(out) - 2;) {
		unsigned char c = (unsigned char)buf[i];
		unsigned int u;
		int len;
		if (c < 0x80) {
			out[j++] = (char)c;
			i++;
			continue;
		} else if ((c & 0xE0) == 0xC0) {
			u = c & 0x1F;
			len = 2;
		} else if ((c & 0xF0) == 0xE0) {
			u = c & 0x0F;
			len = 3;
		} else {
			u = 0;
			len = 4;
		}
		int k = 1;
		for (; k < len && ((unsigned char)buf[i + k] & 0xC0) == 0x80; k++)
			u = u << 6 | ((unsigned char)buf[i + k] & 0x3F);
		i += k;
		if (u == 0x152 || u == 0x153) { // Œ œ: two letters
			out[j++] = u == 0x152 ? 'O' : 'o';
			out[j++] = u == 0x152 ? 'E' : 'e';
			continue;
		}
		unsigned char ch = cp437(u);
		out[j++] = ch ? (char)ch : '?';
	}
	out[j] = 0;
	if (cprintfHook)
		cprintfHook(out, !strncmp(fmt, "\x1b[31m", 5));
	else
		fputs(out, stdout);
	return n;
}

int langSheetLang(const char *name)
{
	if (gameLang <= LANG_EN || gameLang >= LANG_COUNT)
		return LANG_EN;
	for (int i = 0; i < langSheetCount; i++)
		if (!strcmp(langSheets[i].name, name))
			return langSheets[i].langs & (1u << gameLang) ? gameLang : LANG_EN;
	return LANG_EN;
}

#define GFX_DIR "romfs:/gfx/"

const char *langSheetPath(const char *path)
{
	// a few paths at once (sheetload.c and readahead.c copy them right away)
	static char paths[4][64];
	static int next;
	if (gameLang <= LANG_EN || gameLang >= LANG_COUNT || !path || strncmp(path, GFX_DIR, sizeof(GFX_DIR) - 1) != 0)
		return path;
	const char *name = path + sizeof(GFX_DIR) - 1;
	size_t len = strlen(name);
	if (len < 5 || strcmp(name + len - 4, ".t3x") != 0)
		return path;
	len -= 4;
	for (int i = 0; i < langSheetCount; i++) {
		const char *s = langSheets[i].name;
		if (strlen(s) == len && strncmp(s, name, len) == 0) {
			if (!(langSheets[i].langs & (1u << gameLang)))
				return path;
			char *p = paths[next];
			next = (next + 1) % 4;
			snprintf(p, sizeof(paths[0]), GFX_DIR "%.*s_%s.t3x", (int)len, name, codes[gameLang]);
			return p;
		}
	}
	return path;
}
