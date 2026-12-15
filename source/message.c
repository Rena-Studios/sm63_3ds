// The message that stops the game when a Star Coin is collected
// ("Starcoin Save Message"), with its Save / Don't Save buttons.
//
// It's laid out on the original 450x300 screen and scaled to fit 240 lines.

#include <math.h>
#include <string.h>
#include <stdio.h>
#include "lang.h"
#include "message.h"
#include "objects.h"
#include "game.h"
#include "score.h"
#include "sfx.h"

#define SCALE 0.8f
// points to the system font's scale: a 16 point field is drawn at 0.6
#define PT (0.6f / 16)

static C2D_TextBuf textBuf;
static bool active;
static int frame, closing;
static char text[128];
static Choice choice;

static float sx(float x) { return 200 + (x - 225) * SCALE; }
static float sy(float y) { return 120 + (y - 150) * SCALE; }

void messageShowStarCoin(const char *msg)
{
	strncpy(text, msg, sizeof(text) - 1);
	text[sizeof(text) - 1] = 0;
	active = true;
	frame = closing = 0;
	game.paused = true;
	// Save slides in from frame 6, Don't Save from 7; both stop on frame 19
	choiceInit(&choice, 2, 6, 1, 5, 4);
}

bool messageActive(void)
{
	return active;
}

void messageUpdate(u32 down)
{
	if (!active)
		return;
	choice.frame = frame;
	int b = choiceUpdate(&choice, closing ? 0 : down, frame >= 19 && !closing);
	if (closing) {
		// _alpha -= 10 for 10 frames, then "ItemAppears" and the game goes on
		if (++closing > 10) {
			active = false;
			game.paused = false;
			sfxPlay(SFX_ITEM);
		}
		return;
	}
	if (frame < 19)
		frame++;
	if (b == 1)
		gameSave(); // SAVE: _root.SaveFile()
	if (b)
		closing = 1;
}

static void drawText(const char *s, u32 flags, float x, float y, float pt, u32 color, float wrap)
{
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	float k = pt * PT * SCALE;
	if (flags & C2D_WordWrap)
		C2D_DrawText(&t, flags | C2D_WithColor, x, y, 0.5f, k, k, color, wrap);
	else
		C2D_DrawText(&t, flags | C2D_WithColor, x, y, 0.5f, k, k, color);
}

static u32 rgba(u8 r, u8 g, u8 b, float a)
{
	return C2D_Color32(r, g, b, (u8)(fmaxf(0, fminf(1, a)) * 255));
}

void messageDraw(void)
{
	if (!active)
		return;
	if (!textBuf)
		textBuf = C2D_TextBufNew(256);
	C2D_TextBufClear(textBuf);

	float alpha = closing ? 1 - closing / 10.0f : 1;
	// the screen darkens over 4 frames, the text fades in over frames 2 to 4
	float dim = fminf(frame / 4.0f, 1) * 0.3f;
	float textAlpha = frame < 1 ? 0 : fminf(0.5f + (frame - 1) / 6.0f, 1);

	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, rgba(0, 0, 0, dim * alpha));
	if (frame < 1)
		return;
	float a = textAlpha * alpha;

	// "You got a Star Coin!", Arial bold 21, green
	drawText("You got a Star Coin!", C2D_AlignCenter, 200, sy(150 - 125 + 2), 21, rgba(0, 255, 0, a), 0);
	drawText(text, C2D_AlignCenter | C2D_WordWrap, 200, sy(150 - 97 + 2), 18, rgba(255, 255, 0, a), 400 * SCALE);

	// the number of Star Coins, like the HUD at 133%
	float ox = 225 + 12.7f, oy = 150 + 49.4f;
	objectsDrawIcon(ICON_STAR_COIN, sx(ox - 56.35f + 16), sy(oy - 15.05f + 16), SCALE, a);
	char n[8];
	snprintf(n, sizeof(n), "%d", game.starCoins);
	float k = 1.3333f;
	drawText("=", C2D_AlignCenter, sx(ox - 108.5f + (65.5f + 6.5f) * k + 2), sy(oy - 19.65f + 2 * k), 22 * k, rgba(0, 0, 0, a * 0.5f), 0);
	drawText("=", C2D_AlignCenter, sx(ox - 108.5f + (65.5f + 6.5f) * k), sy(oy - 19.65f), 22 * k, rgba(255, 255, 255, a), 0);
	drawText(n, 0, sx(ox + 1.55f + 2 * k), sy(oy - 15.85f + 2 * k), 16 * k, rgba(0, 0, 0, a * 0.5f), 0);
	drawText(n, 0, sx(ox + 1.55f), sy(oy - 15.85f), 16 * k, rgba(255, 255, 255, a), 0);

	choiceDraw(&choice, a, 0);
}
