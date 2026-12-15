// _root.TextHint: a line at the top left of the screen, set by invisible
// zones of the tutorial (and the castle grounds) while Mario's body touches
// them, cleared when he leaves. The zones are in hint_table.c.

#include <citro2d.h>
#include <string.h>
#include "lang.h"
#include "hints.h"
#include "game.h"
#include "world.h"

#define MAX_ROOM_HINTS 8

static const Hint *roomHints[MAX_ROOM_HINTS];
static int count;
static const char *textHint; // NULL for ""
static C2D_TextBuf textBuf;

void hintsInit(const Room *room)
{
	count = 0;
	textHint = NULL;
	for (int i = 0; i < hint_count && count < MAX_ROOM_HINTS; i++)
		if (!strcmp(hints[i].room, room->id))
			roomHints[count++] = &hints[i];
}

void hintsUpdate(const Mario *m)
{
	float b[4];
	bool body = marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]);
	for (int i = 0; i < count; i++) {
		const Hint *h = roomHints[i];
		if (h->cond == HINT_NO_STAR && (game.shines > 0 || game.castleStar))
			continue;
		bool touch = body && b[0] <= h->x1 && b[2] >= h->x0 && b[1] <= h->y1 && b[3] >= h->y0;
		if (touch && (h->cond != HINT_WALL || worldGateUp())) {
			if (!game.playpause)
				textHint = h->text;
		} else if (textHint == h->text) {
			textHint = NULL;
		}
	}
}

void hintsSet(const char *text)
{
	textHint = text;
}

const char *hintsGet(void)
{
	return textHint;
}

// the text without its HTML tags (<b>...</b>)
static void plainText(const char *in, char *out, size_t size)
{
	size_t n = 0;
	bool tag = false;
	for (; *in && n + 1 < size; in++) {
		if (*in == '<')
			tag = true;
		else if (*in == '>')
			tag = false;
		else if (!tag)
			out[n++] = *in;
	}
	out[n] = 0;
}

void hintsDraw(void)
{
	if (!textHint)
		return;
	if (!textBuf)
		textBuf = C2D_TextBufNew(256);
	char s[256];
	plainText(tr(textHint), s, sizeof(s));
	C2D_TextBufClear(textBuf);
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	// Arial 11, white with a black glow, at (6, 40.5) of the Stats Clip
	const float k = 11 * 0.6f / 16;
	u32 black = C2D_Color32(0, 0, 0, 255);
	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
			if (dx || dy)
				C2D_DrawText(&t, C2D_WithColor, 8 + dx, 42.5f + dy, 0.5f, k, k, black);
	C2D_DrawText(&t, C2D_WithColor, 8, 42.5f, 0.5f, k, k, C2D_Color32(255, 255, 255, 255));
}
