// The language of the game (lang.h).

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lang.h"

int gameLang = LANG_EN;

static int cmpPair(const void *key, const void *elem)
{
	return strcmp((const char *)key, ((const LangPair *)elem)->en);
}

const char *tr(const char *en)
{
	if (gameLang != LANG_ES || !en || !en[0])
		return en;
	const LangPair *p = bsearch(en, langEs, langEsCount, sizeof(LangPair), cmpPair);
	return p ? p->es : en;
}

// one UTF-8 letter of the Spanish texts into code page 437 (the console's font)
static unsigned char cp437(unsigned int c)
{
	switch (c) {
	case 0xE1: return 0xA0; // á
	case 0xE9: return 0x82; // é
	case 0xED: return 0xA1; // í
	case 0xF3: return 0xA2; // ó
	case 0xFA: return 0xA3; // ú
	case 0xF1: return 0xA4; // ñ
	case 0xD1: return 0xA5; // Ñ
	case 0xFC: return 0x81; // ü
	case 0xDC: return 0x9A; // Ü
	case 0xC9: return 0x90; // É
	case 0xBF: return 0xA8; // ¿
	case 0xA1: return 0xAD; // ¡
	case 0xC1: return 'A';  // Á, Í, Ó, Ú: not in the font
	case 0xCD: return 'I';
	case 0xD3: return 'O';
	case 0xDA: return 'U';
	default:   return '?';
	}
}

int cprintf(const char *fmt, ...)
{
	char buf[1024], out[1024];
	va_list a;
	va_start(a, fmt);
	int n = vsnprintf(buf, sizeof(buf), tr(fmt), a);
	va_end(a);
	size_t j = 0;
	for (size_t i = 0; buf[i] && j < sizeof(out) - 1;) {
		unsigned char c = (unsigned char)buf[i];
		if (c < 0x80) {
			out[j++] = (char)c;
			i++;
		} else if ((c & 0xE0) == 0xC0 && buf[i + 1]) {
			out[j++] = (char)cp437(((c & 0x1F) << 6) | ((unsigned char)buf[i + 1] & 0x3F));
			i += 2;
		} else {
			// a longer sequence: not in the font
			out[j++] = '?';
			i++;
			while ((buf[i] & 0xC0) == 0x80)
				i++;
		}
	}
	out[j] = 0;
	fputs(out, stdout);
	return n;
}

#define GFX_DIR "romfs:/gfx/"

const char *langSheetPath(const char *path)
{
	// a few paths at once (sheetload.c and readahead.c copy them right away)
	static char paths[4][64];
	static int next;
	if (gameLang != LANG_ES || !path || strncmp(path, GFX_DIR, sizeof(GFX_DIR) - 1) != 0)
		return path;
	const char *name = path + sizeof(GFX_DIR) - 1;
	size_t len = strlen(name);
	if (len < 5 || strcmp(name + len - 4, ".t3x") != 0)
		return path;
	len -= 4;
	for (int i = 0; i < langEsSheetCount; i++) {
		const char *s = langEsSheets[i];
		if (strlen(s) == len && strncmp(s, name, len) == 0) {
			char *p = paths[next];
			next = (next + 1) % 4;
			snprintf(p, sizeof(paths[0]), GFX_DIR "%.*s_es.t3x", (int)len, name);
			return p;
		}
	}
	return path;
}
