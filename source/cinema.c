// _root.CinemaMessage during a course (Bowser talking): the "Cinema Message
// Clip (Press Z)" of the movies (see movie.c), on its frame 3. Its text is
// written two letters a frame once the box has faded in; Z (L here) shows all
// of it, and CinemaMessageFinished tells when it's all there. The text moves on
// even without the atlas (only the drawing needs it): Bowser, Kamek and the
// Clown Car wait for CinemaMessageFinished.
#include <string.h>
#include <citro2d.h>
#include "lang.h"
#include "cinema.h"
#include "anim.h"
#include "cinema_sprites.h"

static C2D_SpriteSheet sheet;
static C2D_TextBuf textBuf;
static const char *msg, *last; // CinemaMessage, NULL for ""
static int num, mzFrame;
static float alpha, bzAlpha;
static bool finished;
static int box = 3;  // CinemaMessageFrame

bool cinemaLoad(void)
{
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/cinema.t3x");
	if (!textBuf)
		textBuf = C2D_TextBufNew(512);
	cinemaReset();
	return sheet && textBuf;
}

void cinemaFree(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	textBuf = NULL;
	cinemaReset();
}

void cinemaReset(void)
{
	msg = last = NULL;
	num = mzFrame = 0;
	alpha = bzAlpha = 0;
	finished = false;
	box = 3;
}

void cinemaSetBox(int frame)
{
	box = frame >= 1 && frame <= 4 ? frame : 3;
}

void cinemaSay(const char *text)
{
	msg = tr(text);
}

bool cinemaReady(void)
{
	return sheet != NULL;
}

bool cinemaFinished(void)
{
	return finished;
}

void cinemaUpdate(bool z)
{
	finished = false;
	mzFrame = (mzFrame + 1) % CINEMA_MZ_FRAMES;
	alpha += ((msg ? 100 : 0) - alpha) / 4;
	if (alpha > 98) {
		int len = msg ? (int)strlen(msg) : 0;
		if (last != msg)
			num = 0;
		for (int i = 0; i < 2; i++) {
			if (num < len)
				num++;
			else
				finished = true;
		}
		if (z)
			num = len;
		last = msg;
		bzAlpha += ((num >= len ? 100 : 0) - bzAlpha) / 2;
	} else {
		bzAlpha += (0 - bzAlpha) / 2;
		if (alpha <= 2)
			num = 0;
	}
}

static void drawBox(int idx, float x, float y, float k, float a)
{
	const ObjectFrame *of = &cinema_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, of->f.image);
	C2D_DrawParams p = {{x + of->f.x * k, y + of->f.y * k, of->w * k, of->h * k}, {0, 0}, 0.5f, 0};
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, a);
	C2D_DrawImage(img, &p, a < 1 ? &tint : NULL);
}

#define PT (0.6f / 16)

void cinemaDraw(void)
{
	if (!sheet || alpha < 1)
		return;
	float a = alpha / 100 > 1 ? 1 : alpha / 100, k = MENU_K;
	// the bottom of the 450x300 stage doesn't fit the 400x240 screen: the box
	// sits on its bottom edge
	float x = MENU_X(-1), y = 240 - 41 * k;
	drawBox(cinema_box[box - 1], x, y, k, a);
	if (bzAlpha > 1)
		drawBox(cinema_mz[mzFrame], x + 143.45f * k, y + 1 * k, 1.5f * k, a * bzAlpha / 100);
	if (num <= 0 || !last)
		return;
	char str[404];
	int len = strlen(last), n = langCut(last, num < len ? num : len);
	if (n > (int)sizeof(str) - 1)
		n = sizeof(str) - 1;
	memcpy(str, last, n);
	str[n] = 0;
	C2D_TextBufClear(textBuf);
	C2D_Text text;
	C2D_TextParse(&text, textBuf, tr(str));
	C2D_TextOptimize(&text);
	// Arial bold 15, white, with a black glow
	float s = 15 * PT * k, wrap = 286.9f * k;
	float tx = x + (-143.45f + 2) * k, ty = y + (-28.9f + 2) * k;
	u8 al = (u8)(a * 255);
	u32 black = C2D_Color32(0, 0, 0, al);
	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
			if (dx || dy)
				C2D_DrawText(&text, C2D_WithColor | C2D_WordWrap, tx + dx, ty + dy, 0.5f, s, s, black, wrap);
	C2D_DrawText(&text, C2D_WithColor | C2D_WordWrap, tx, ty, 0.5f, s, s, C2D_Color32(255, 255, 255, al), wrap);
}
