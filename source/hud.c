// FLUDD's water tank in the bottom right corner ("Water Level Main Clip").
// The water and the power bar are shape tweens in the original; they're drawn
// here from the shapes of their first and last keyframes, which is what the
// tweens move between.

#include <math.h>
#include <stdio.h>
#include "lang.h"
#include "hud.h"
#include "hud_sprites.h"
#include "coins.h"
#include "objects.h"
#include "game.h"
#include "object_sprites.h"
#include "waterhp_sprites.h"

// where the Stats Clip puts the tank on the original 450x300 screen
#define TANK_X (431.2f - 450)
#define TANK_Y (266.95f - 300)

static C2D_SpriteSheet sheet;
static C2D_TextBuf textBuf;
static float wgy; // the nozzle icon bobs up and down

// "Mario HP Moving Clip": the HP meter at the top, shown while HP isn't full,
// and for 5 seconds after it fills up; with the air meter ("WaterHP Clip")
// while Mario is short of air, side by side when both are low
static int hpFrame, hpCount, hpCurrent;
static float hpShown = MAX_HP + 1;    // "HP Clip" moves 0.3 frames per tick towards the HP
static float waterShown = MAX_HP + 1; // and "WaterHP Clip" towards WaterHP
static C2D_SpriteSheet waterSheet;

bool hudInit(void)
{
	sheet = C2D_SpriteSheetLoad("romfs:/gfx/hud.t3x");
	waterSheet = C2D_SpriteSheetLoad("romfs:/gfx/waterhp.t3x");
	textBuf = C2D_TextBufNew(256);
	hudReset();
	return sheet != NULL && waterSheet != NULL;
}

void hudExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	if (waterSheet)
		C2D_SpriteSheetFree(waterSheet);
	C2D_TextBufDelete(textBuf);
}

// which clip layer 1 shows: "HP Clip" before frame 35, "WaterHP Clip" from there;
// layer 2 has a second "HP Clip" from frame 55
static bool waterFrame(int f)
{
	return f >= 35;
}

static bool hpFrame2(int f)
{
	return f >= 55;
}

// gotoAndStop/gotoAndPlay: the frame's script runs, and the clips that weren't
// there before start from the current HP ("frame = _root.CharHP+1")
static void hpGoto(int f)
{
	for (;;) {
		if (f == 19 || f == 34 || f == 95)
			f = 0;          // gotoAndStop(1)
		else if (f == 54)
			f = 14;         // gotoAndStop(15)
		else if (f == 74)
			f = 64;         // gotoAndStop("both")
		else if (f == 84)
			f = 44;         // gotoAndStop(45)
		else
			break;
	}
	if (f == 0) {
		hpCount = 0;
		hpCurrent = game.hp;
		if (game.waterHP <= 7 && game.hp >= MAX_HP)
			f = 44;
		else if (game.waterHP <= 7 && game.hp <= 7)
			f = 64;
	}
	if (f == 14 || f == 44 || f == 64)
		hpCurrent = game.hp;
	if (waterFrame(f) && !waterFrame(hpFrame))
		waterShown = game.waterHP + 1;
	if ((waterFrame(f) != waterFrame(hpFrame) && !waterFrame(f)) || (hpFrame2(f) && !hpFrame2(hpFrame)))
		hpShown = game.hp + 1;
	hpFrame = f;
}

void hudReset(void)
{
	hpFrame = 0;
	hpCount = 0;
	hpCurrent = game.hp;
	hpShown = game.hp + 1;
	waterShown = game.waterHP + 1;
	hpGoto(0);
}

static void towards(float *shown, int value)
{
	if ((int)floorf(*shown + 0.5f) - 1 < value)
		*shown += 0.3f;
	if ((int)floorf(*shown + 0.5f) - 1 > value)
		*shown -= 0.3f;
}

void hudUpdate(void)
{
	wgy += 0.05f;
	towards(&hpShown, game.hp);
	towards(&waterShown, game.waterHP);

	// the onEnterFrame of the frame the clip stopped on, else it plays on
	switch (hpFrame) {
	case 0:
		if (hpCurrent == game.hp && game.hp == MAX_HP) {
			hpCount++;
		} else {
			hpCurrent = game.hp;
			hpCount = 0;
		}
		if (game.waterHP <= 7)
			hpGoto(55);     // "hurtwater"
		else if (hpCount > 160)
			hpGoto(1);
		break;
	case 14:
		if (hpCurrent != game.hp || game.hp < MAX_HP)
			hpGoto(game.hp < hpCurrent || game.hp < MAX_HP - 1 ? 15 : 20); // play() or "slower"
		if (game.waterHP != MAX_HP)
			hpGoto(35);     // "water"
		hpCurrent = game.hp;
		break;
	case 44:
		if (game.hp < 7)
			hpGoto(55);     // "hurtwater"
		else if (game.waterHP >= MAX_HP)
			hpGoto(45);
		hpCurrent = game.hp;
		break;
	case 64:
		if (game.hp >= MAX_HP)
			hpGoto(75);     // "hpaway"
		if (game.waterHP >= MAX_HP)
			hpGoto(85);     // "wateraway"
		hpCurrent = game.hp;
		break;
	default:
		hpGoto(hpFrame + 1);
		break;
	}
}

// a motion tween's position, with its easing (100: slowing down, -100: speeding up)
static float tween(int f, int f0, int f1, float a, float b, int ease)
{
	float t = (float)(f - f0) / (f1 - f0);
	t += ease / 100.0f * t * (1 - t);
	return a + (b - a) * t;
}

// where layer 1 (HP, then the air meter) and layer 2 (HP) are, from the clip's tweens
static void layer1(int f, float *x, float *y)
{
	*x = 0;
	if (f <= 14) {
		*y = tween(f, 0, 14, 0, -50, 100);
	} else if (f < 20) {
		*y = tween(f, 14, 19, -50, 0, -100);
	} else if (f < 35) {
		*y = tween(f, 20, 34, -50, 0, -100);
	} else if (f < 44) {
		*y = tween(f, 35, 44, -50, 0, -100);
	} else if (f < 55) {
		*y = tween(f, 44, 54, 0, -50, 100);
	} else if (f < 65) {
		*x = tween(f, 55, 64, 0, -30, -100);
		*y = tween(f, 55, 64, -50, 0, -100);
	} else if (f < 75) {
		*x = tween(f, 65, 74, 0, -30, -100);
		*y = -0.05f;
	} else if (f < 85) {
		*x = tween(f, 75, 84, -30, 0, 0);
		*y = tween(f, 75, 84, -0.05f, -0.05f, 0);
	} else {
		*x = tween(f, 85, 95, -30, 0, 100);
		*y = tween(f, 85, 95, -0.05f, -50, 100);
	}
}

static void layer2(int f, float *x, float *y)
{
	if (f < 65) {
		*x = tween(f, 55, 64, 0, 30, -100);
		*y = 0;
	} else if (f < 75) {
		*x = tween(f, 65, 74, 0, 30, -100);
		*y = tween(f, 65, 74, -50, 0, -100);
	} else if (f < 85) {
		*x = tween(f, 75, 84, 30, 0, 0);
		*y = tween(f, 75, 84, 0, -50, 0);
	} else {
		*x = tween(f, 85, 95, 30, 0, 100);
		*y = 0;
	}
}

static int shownValue(float shown)
{
	int v = (int)floorf(shown + 0.5f) - 1;
	return v < 0 ? 0 : v > MAX_HP ? MAX_HP : v;
}

static void drawHPClip(float x, float y)
{
	if (y < -30)
		return;
	objectsDrawSprite(obj_anim_hp[shownValue(hpShown)], x - 24.5f, y - 23); // bitmaps, from their corner
	int power = game.hp == MAX_HP ? 5 : game.hpCoinCount;
	objectsDrawSprite(obj_anim_power[power > 5 ? 5 : power], x + 0.5f, y - 16);
}

static void drawHP(float screenW)
{
	float cx = screenW / 2, cy = 25, x, y;
	layer1(hpFrame, &x, &y);
	if (!waterFrame(hpFrame)) {
		drawHPClip(cx + x, cy + y);
	} else if (cy + y >= -30 && waterSheet) {
		// "WaterHP Clip": the HP bitmaps without the POWER label
		const SpriteFrame *sf = &waterhp_frames[shownValue(waterShown)];
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(waterSheet, sf->image), cx + x + sf->x, cy + y + sf->y, 0.5f, NULL, 1, 1);
	}
	if (hpFrame2(hpFrame)) {
		layer2(hpFrame, &x, &y);
		drawHPClip(cx + x, cy + y);
	}
}

static void piece(int id, float x, float y, const C2D_ImageTint *tint)
{
	const SpriteFrame *sf = &hud_frames[id];
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, sf->image), x + sf->x, y + sf->y, 0.5f, tint, 1.0f, 1.0f);
}

// one side of the water, from its bottom edge up to the level
static void waterSide(float ox, float oy, float x0, float y0, float x1, float y1, float rise, u32 color)
{
	// "cl" holds the water at half size, at (1.1, 30.5) in the tank
	float ax = ox + x0 * 0.5f + 1.1f, ay = oy + y0 * 0.5f + 30.5f;
	float bx = ox + x1 * 0.5f + 1.1f, by = oy + y1 * 0.5f + 30.5f;
	float h = rise * 0.5f;
	C2D_DrawTriangle(ax, ay, color, bx, by, color, bx, by - h, color, 0.5f);
	C2D_DrawTriangle(ax, ay, color, bx, by - h, color, ax, ay - h, color, 0.5f);
}

// One of the counters along the top: an icon, a "=" (Matisse ITC 22, centered
// in a 13 pixel field 65.5 pixels right of its position) and the number (16
// point). Each text has a copy at 50% black 2 pixels down and right.
// Positions are the text fields' on the original 450x300 screen.
static void drawText(const char *s, u32 flags, float x, float y, float scale, u32 color)
{
	C2D_Text text;
	C2D_TextParse(&text, textBuf, tr(s));
	C2D_TextOptimize(&text);
	C2D_DrawText(&text, flags | C2D_WithColor, x, y, 0.5f, scale, scale, color);
}

static void counter(float eqX, float eqY, float numX, float numY, int value)
{
	const float scale = 0.6f, eqScale = scale * 22 / 16;
	char s[16];
	snprintf(s, sizeof(s), "%d", value);
	u32 shadow = C2D_Color32(0, 0, 0, 128), white = C2D_Color32(255, 255, 255, 255);
	float ex = eqX + 65.5f + 6.5f, ey = eqY - 3 * 22 / 16.0f;
	drawText("=", C2D_AlignCenter, ex + 2, ey + 2, eqScale, shadow);
	drawText("=", C2D_AlignCenter, ex, ey, eqScale, white);
	drawText(s, 0, numX + 2, numY - 3 + 2, scale, shadow);
	drawText(s, 0, numX, numY - 3, scale, white);
}

// The counters all sit on one line here (the original has the Shine Sprites
// and Star Coins a little lower than the coins). ROW_Y is the middle of the
// icons; the text is placed against it like the original coin counter.
#define ROW_Y 16.0f

static void rowCounter(float eqX, float numX, int value)
{
	counter(eqX, ROW_Y - 9.7f, numX, ROW_Y - 7.1f, value);
}

static void drawCounters(int coins, float screenW)
{
	float right = screenW - 450;

	// Shine Sprites and Star Coins, top left
	objectsDrawIcon(ICON_SHINE, 3.95f, ROW_Y - 16, 1, 1); // 32 pixels high, from its corner
	rowCounter(-36.05f, 45.3f, game.shines);
	objectsDrawIcon(ICON_STAR_COIN_HUD, 94.45f + 12, ROW_Y, 1, 1);
	rowCounter(55.3f, 136.65f, game.starCoins);

	// coins, top right
	coinsDrawIcon(right + 342.65f, ROW_Y + 0.35f);
	rowCounter(right + 282.8f, right + 364.15f, coins);

	// "Redcoins and Silver Stars appear HUD clip" (its y -12.05 is ROW_Y here):
	// frame 1 the red coins, then the Silver Stars a line lower; frame 2 the
	// Silver Stars alone, frame 3 the red coins alone, frame 4 nothing
	float x = right + 421.7f;
	if (game.redCoins > 0 && game.silverStars > 0) {
		objectsDrawIcon(ICON_RED_COIN, x - 13.55f, ROW_Y - 5, 1, 1);
		rowCounter(x - 73.4f, x + 7.95f, game.redCoins);
		objectsDrawSprite(obj_anim_silver_star[0], x - 36.5f, ROW_Y + 24.75f);
		counter(x - 89.4f, ROW_Y - 9.7f + 25, x - 8.05f, ROW_Y - 7.1f + 25, game.silverStars);
	} else if (game.silverStars > 0) {
		objectsDrawSprite(obj_anim_silver_star[0], x - 20.5f, ROW_Y - 0.25f);
		rowCounter(x - 73.4f, x + 7.95f, game.silverStars);
	} else if (game.redCoins > 0) {
		objectsDrawIcon(ICON_RED_COIN, x - 13.55f, ROW_Y, 1, 1);
		rowCounter(x - 73.4f, x + 7.95f, game.redCoins);
	}
}

// "HUD Lives Clip" at (306.35, 14.9) of the 450-wide stage, right of the POWER
// meter: Mario's head, "=" and _root.CharLives. Hidden before the first star.
// The screen is 50 pixels narrower than the stage: the POWER meter moves 25 to
// the left and the coins 50, so the lives go in between.
static void drawLives(float screenW)
{
	if (game.shines == 0)
		return;
	// on the same line as the other counters, like they are moved here
	float x = 306.35f + (screenW - 450) * 0.75f;
	piece(HUD_LIVES, x - 38.85f, ROW_Y - 8, NULL);
	rowCounter(x - 83.55f, x - 2.2f, game.lives);
}

static void outlinedText(const char *s, float x, float y)
{
	C2D_Text text;
	C2D_TextParse(&text, textBuf, tr(s));
	C2D_TextOptimize(&text);
	const float scale = 0.45f;
	u32 black = C2D_Color32(0, 0, 0, 255);
	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
			if (dx || dy)
				C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, x + dx, y + dy, 0.5f, scale, scale, black);
	C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, x, y, 0.5f, scale, scale, C2D_Color32(255, 255, 255, 255));
}

void hudDraw(const Mario *m, int coins, float screenW, float screenH)
{
	C2D_TextBufClear(textBuf);
	drawCounters(coins, screenW);
	drawHP(screenW);
	drawLives(screenW);

	// the tank goes to its empty frame when there's no nozzle
	if (!sheet || m->fludd == FLUDD_NONE)
		return;

	float ox = screenW + TANK_X, oy = screenH + TANK_Y;
	float waterPercent = m->water / TOTAL_WATER * 100;

	piece(HUD_BACK, ox, oy, NULL);

	// Water Level Fludd Clip: _alpha = 50, _y = ty + cos(wgy) * 5
	C2D_ImageTint half;
	C2D_AlphaImageTint(&half, 0.5f);
	piece(HUD_HOVER_ICON, ox, oy - 3.75f + cosf(wgy) * 5, &half);

	// cl.gotoAndStop(Math.round(_root.Waterpercent*5)), kept within 2..500
	int frame = (int)floorf(waterPercent * 5 + 0.5f);
	frame = frame < 2 ? 2 : frame > 500 ? 500 : frame;
	float t = (frame - 1) / 499.0f;
	float rise = 124 * t; // the masks' top edges move up 2480 twips
	u32 water = C2D_Color32(55, 203, 223, 106);
	waterSide(ox, oy, -29.725f, -14.975f, 0.25f, 0.525f, rise, water);
	waterSide(ox, oy, 0.45f, 0.05f, 25.45f, -14.95f, rise, water);
	piece(HUD_WATER_TOP, ox + 1.1f - 1.25f, oy + 30.5f + (-16.3f - 122.5f * t) * 0.5f, NULL);

	piece(HUD_GLASS, ox, oy, NULL);

	// Water Level Power Bar: frame Math.round(Power/TotalPower*100)+1; empty on frame 1,
	// then its top goes from 287 to -393.5 twips over frames 2 to 101
	int power = (int)floorf(m->power / TOTAL_POWER * 100 + 0.5f) + 1;
	if (power >= 2) {
		float top = 287 + (-393.5f - 287) * (power - 2) / 99.0f;
		float h = (288 - top) / 20;
		C2D_DrawRectSolid(ox - 17.35f - 1.3f, oy - 14.85f + 14.4f - h, 0.5f, 2.85f, h, C2D_Color32(255, 0, 0, 127));
	}

	piece(HUD_FRONT, ox, oy, NULL);

	char num[8];
	snprintf(num, sizeof(num), "%d", (int)floorf(waterPercent + 0.5f));
	outlinedText(num, ox, oy - 12.3f - 7);
}
