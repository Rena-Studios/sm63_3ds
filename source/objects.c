// Red coins and the Star Coin of a room.
//
// Like the gold coins, each one follows the timeline of its clip: a frame
// number, with the tweens worked out here.

#include <math.h>
#include <stdio.h>
#include "lang.h"
#include "sfx.h"
#include "objects.h"
#include "params.h"
#include "tint_table.h"
#include "camera.h"
#include "object_sprites.h"
#include "game.h"
#include "lavaland.h"
#include "message.h"
#include "rooms.h"

#define MAX_OBJECTS 32
#define DEG (180 / (float)M_PI)

typedef struct {
	EntityKind kind;
	float x, y;     // room coordinates
	int frame;      // timeline frame, from 0
	int count;
	float light;    // _rotation of the light behind it, which turns all the time
	int number;     // red coins: the number shown when it's collected
	int entity;     // index in the room
	bool wheel;     // 5-2: turns with the Wheel (x0, y0: where it's placed)
	float x0, y0, turn;
} Object;

static C2D_SpriteSheet sheet;
static C2D_TextBuf textBuf;
static Object objects[MAX_OBJECTS];
static int objectCount, tick;
static int originX, originY, roomNum;

static C2D_SpriteSheet tintSheets[TINT_COUNT];
static int tintNow;

int objectsTintOf(const char *params)
{
	int t = (int)paramNum(params, "tint", 0);
	return t > 0 && t < TINT_COUNT ? t : 0;
}

void objectsSetTint(int tint)
{
	tintNow = tint > 0 && tint < TINT_COUNT ? tint : 0;
}

C2D_Image objectsImage(int image)
{
	if (tintNow && tintSheets[tintNow] && image < TINT_IMAGES && tint_map[tintNow][image] >= 0)
		return C2D_SpriteSheetGetImage(tintSheets[tintNow], tint_map[tintNow][image]);
	return C2D_SpriteSheetGetImage(objectsSheet(), image);
}

// the tint atlases the room's entities ask for are loaded, the others freed
static void loadTints(const Room *room)
{
	bool need[TINT_COUNT] = {0};
	for (int i = 0; i < room->entity_count; i++)
		need[objectsTintOf(room->entities[i].text)] = true;
	for (int t = 1; t < TINT_COUNT; t++) {
		if (need[t] && !tintSheets[t]) {
			char path[32];
			snprintf(path, sizeof(path), "romfs:/gfx/tint%d.t3x", t);
			tintSheets[t] = C2D_SpriteSheetLoad(path);
		} else if (!need[t] && tintSheets[t]) {
			C2D_SpriteSheetFree(tintSheets[t]);
			tintSheets[t] = NULL;
		}
	}
	tintNow = 0;
}

bool objectsInit(const Room *room)
{
	objectsSheet();
	loadTints(room);
	if (!textBuf)
		textBuf = C2D_TextBufNew(64);
	originX = room->origin_x;
	originY = room->origin_y;
	roomNum = roomIndex(room);
	objectCount = tick = 0;
	for (int i = 0; i < room->entity_count && objectCount < MAX_OBJECTS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_RED_COIN && e->kind != ENT_STAR_COIN)
			continue;
		Object *o = &objects[objectCount++];
		*o = (Object){ e->kind, e->x, e->y, 0, 0, 0, 0, i };
		o->wheel = paramIs(e->text, "wheel", "true", false);
		o->x0 = e->x;
		o->y0 = e->y;
		if (o->wheel) {
			float x, y;
			o->turn = lavalandWheelTurn(e->x - originX, e->y - originY, &x, &y);
			o->x = x + originX;
			o->y = y + originY;
		}
		// collected before: a red coin is gone (gotoAndStop("end")),
		// a Star Coin shows its faded copy (gotoAndStop(2))
		if (e->kind == ENT_RED_COIN && gameTaken(roomNum, i))
			o->frame = 48;
		if (e->kind == ENT_STAR_COIN && gameStarCoinTaken(roomNum, i))
			o->frame = 1;
	}
	return sheet != NULL;
}

// The object atlas, shared by everything that draws objects, loaded once
C2D_SpriteSheet objectsSheet(void)
{
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/objects.t3x");
	return sheet;
}

void objectsExit(void)
{
	for (int t = 1; t < TINT_COUNT; t++) {
		if (tintSheets[t])
			C2D_SpriteSheetFree(tintSheets[t]);
		tintSheets[t] = NULL;
	}
	tintNow = 0;
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	sheet = NULL;
	textBuf = NULL;
}

// Flash's classic easing: -100 speeds up (t squared), 100 slows down
static float ease(float t, float e)
{
	return t + e * t * (1 - t);
}

static float lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

// "Red Coin Code": collected when its "box" (21x25 around the coin) touches
// Mario's body. Frames 4 to 48 then play: the coin rises and fades, the
// number of red coins floats up, sparkles fall.
static void updateRedCoin(Object *o, Mario *m, const float body[4])
{
	o->light += 2;
	if (o->frame >= 3) {
		if (o->frame < 48)
			o->frame++;
		return;
	}
	if (o->frame < 2) {
		o->frame++;
		return;
	}
	float x = o->x - originX, y = o->y - originY;
	if (body[0] <= x + 10.49f && body[2] >= x - 10.49f && body[1] <= y + 12.4f && body[3] >= y - 12.6f) {
		o->frame = 3;
		sfxPlay(SFX_COIN);
		gameTake(roomNum, o->entity);
		game.redCoins++;
		game.waterHP = game.waterHP + 2 < MAX_HP ? game.waterHP + 2 : MAX_HP;
		o->number = game.redCoins;
		m->fallCount = 0;
		game.hpCoinCount += 5;
		game.lifeCoins += 2;
		game.coins += 2;
	}
}

// "Star Coin Code": Mario's point 20 pixels above his feet has to be in its
// 32x32 box. The game stops for a message, then the coin grows, shrinks, flies
// off spinning, and a faded copy is left behind.
static void updateStarCoin(Object *o, Mario *m)
{
	o->light += 2;
	if (o->frame == 0) {
		if (++o->count <= 3)
			return;
		float x = o->x - originX, y = o->y - originY;
		float px = m->x, py = m->y - 20;
		if (px >= x - 16 && px <= x + 16 && py >= y - 16 && py <= y + 16 && game.hp >= 0) {
			game.starCoins++;
			gameTakeStarCoin(roomNum, o->entity);
			o->frame = 2;
			char text[96];
			if (game.starCoins == 1)
				snprintf(text, sizeof(text), "You have collected your First Star Coin!!");
			else
				snprintf(text, sizeof(text), tr("You have collected %d Star Coins."), game.starCoins);
			messageShowStarCoin(text);
		}
	} else if (o->frame >= 2 && o->frame < 46) {
		o->frame++;
	} else if (o->frame == 46) {
		o->frame = 1; // gotoAndStop(2): the faded copy
	}
}

void objectsUpdate(Mario *m)
{
	tick++;
	float body[4];
	marioBodyBox(m, &body[0], &body[1], &body[2], &body[3]);

	for (int i = 0; i < objectCount; i++) {
		Object *o = &objects[i];
		if (o->wheel) {
			float x, y;
			o->turn = lavalandWheelTurn(o->x0 - originX, o->y0 - originY, &x, &y);
			o->x = x + originX;
			o->y = y + originY;
		}
		switch (o->kind) {
		case ENT_RED_COIN:  updateRedCoin(o, m, body); break;
		case ENT_STAR_COIN: updateStarCoin(o, m); break;
		default: break;
		}
	}
}

// Draws an image of the atlas with its origin at (x, y), scaled and turned
// around that origin
static void drawImage(int idx, float x, float y, float sx, float sy, float angle, const C2D_ImageTint *tint)
{
	const ObjectFrame *of = &object_frames[idx];
	C2D_Image img = objectsImage(of->f.image);
	float w = of->w * fabsf(sx), h = of->h * fabsf(sy);
	float cx = -of->f.x * fabsf(sx), cy = -of->f.y * fabsf(sy);
	// negative widths mirror the texture, but the pivot is then measured from the other side
	if (sx < 0)
		cx = w - cx;
	if (sy < 0)
		cy = h - cy;
	C2D_DrawParams p = {
		{ x, y, sx < 0 ? -w : w, sy < 0 ? -h : h },
		{ cx, cy },
		0.5f,
		angle / DEG,
	};
	C2D_DrawImage(img, &p, tint);
}

void objectsDrawSpriteEx(int idx, float x, float y, float sx, float sy, float angle, const C2D_ImageTint *tint)
{
	drawImage(idx, x, y, sx, sy, angle, tint);
}

static void drawRedText(int n, float x, float y, float alpha)
{
	if (alpha <= 0)
		return;
	char s[8];
	C2D_Text text;
	snprintf(s, sizeof(s), "%d", n);
	C2D_TextParse(&text, textBuf, tr(s));
	C2D_TextOptimize(&text);
	const float scale = 0.6f;
	u32 black = C2D_Color32(0, 0, 0, (u8)(alpha * 255));
	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
			if (dx || dy)
				C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, x + dx, y + dy, 0.5f, scale, scale, black);
	C2D_DrawText(&text, C2D_WithColor | C2D_AlignCenter, x, y, 0.5f, scale, scale, C2D_Color32(255, 0, 0, (u8)(alpha * 255)));
}

static void drawRedCoin(const Object *o, float x, float y)
{
	int f = o->frame;
	C2D_ImageTint tint;

	// from the bottom layer up: sparkles, coin, light, number
	if (f >= 3 && f < 45)
		drawImage(obj_anim_red_sparkle[(f - 3) / 3], x, y, 1, 1, 0, NULL);

	// the coin, which rises and fades from frame 4 to 11 (easing -100)
	if (f < 10) {
		float t = f < 3 ? 0 : ease((f - 3) / 7.0f, -1);
		int img = obj_anim_red_spin[tick % 8];
		if (t > 0) {
			C2D_AlphaImageTint(&tint, 1 - t);
			drawImage(img, x, y - 10 * t, 1, 1, 0, &tint);
		} else {
			drawImage(img, x, y, 1, 1, 0, NULL);
		}
	}

	// the light: red at half alpha; from frame 4 it goes up 10 pixels and fades
	if (f < 10) {
		float t = f < 3 ? 0 : (f - 3) / 7.0f;
		C2D_PlainImageTint(&tint, C2D_Color32(255, 0, 0, (u8)(127 * (1 - t))), 1);
		drawImage(obj_anim_light_small[0], x - 1, y - 1 - 10 * t, 1, 1, o->light + 180 * t, &tint);
	}
	if (f < 3)
		return;

	// the number: blurred in, floats up, blurred out
	float ty, blur;
	if (f < 10) {
		float t = (f - 3) / 7.0f;
		ty = lerp(-0.8f, -14.25f, t);
		blur = 12 * (1 - t);
	} else if (f < 42) {
		ty = lerp(-14.25f, -75.8f, (f - 10) / 32.0f);
		blur = 0;
	} else if (f < 47) {
		float t = (f - 42) / 5.0f;
		ty = lerp(-75.8f, -77.3f, ease(t, -1));
		blur = 12 * t;
	} else if (f == 47) {
		ty = -77.3f;
		blur = 12;
	} else {
		return;
	}
	// a 16 point text field, 2 pixels of margin; a blur of 12 hardly leaves anything
	drawRedText(o->number, x, y + ty + 2 - 3, 1 - blur / 14);
}

static void drawStarCoin(const Object *o, float x, float y)
{
	int f = o->frame;
	C2D_ImageTint tint;

	if (f == 0) {
		drawImage(obj_anim_star_coin[0], x + 0.5f, y - 0.05f, 1, 1, 0, NULL);
	} else if (f == 1) {
		drawImage(obj_anim_star_coin_ghost[0], x + 0.5f, y - 0.05f, 1, 1, 0, NULL);
	} else if (f <= 10) {
		// grows to 150% and brightens, then back
		float s, b;
		if (f < 5) {
			float t = (f - 2) / 3.0f;
			s = lerp(1, 1.5f, t);
			b = 0.8f * t;
		} else {
			float t = ease((f - 5) / 5.0f, -1);
			s = lerp(1.5f, 1, t);
			b = 0.8f * (1 - t);
		}
		C2D_PlainImageTint(&tint, C2D_Color32(255, 255, 255, 255), b);
		drawImage(obj_anim_star_coin[0], x + 0.5f, y - 0.05f, s, s, 0, &tint);
	} else if (f <= 40) {
		// shrinks to 75%, then spins away 28 pixels up
		float sx, sy, cx = 0, cy = 0;
		if (f < 22) {
			sx = sy = lerp(1, 0.75f, (f - 11) / 11.0f);
		} else {
			float t = (f - 22) / 18.0f;
			sx = lerp(0.75f, -0.0625f, t);
			sy = lerp(0.75f, 1, t);
			cx = 0.5f * t;
			cy = -28 * t;
		}
		drawImage(obj_anim_star_coin[0], x + 0.5f + cx, y - 0.05f + cy, sx, sy, 0, NULL);
	}

	// the faded copy fades in where the coin was (frames 35 to 47)
	if (f >= 34) {
		C2D_AlphaImageTint(&tint, (f - 34) / 12.0f);
		drawImage(obj_anim_star_coin_ghost[0], x + 0.5f, y - 0.05f, 1, 1, 0, &tint);
	}

	// the light, over the coin, turns all the time, then shrinks and fades as it flies off
	if (f == 0 || (f >= 2 && f < 40)) {
		float s = 1, ly = 0, a = 1, rot = o->light;
		if (f >= 2 && f < 29) {
			float t = ease((f - 2) / 27.0f, 1);
			s = lerp(1, 0.6616f, t);
			ly = lerp(0, -10.1f, t);
			rot += 3.31f * t;
		} else if (f >= 29) {
			float t = (f - 29) / 11.0f;
			s = lerp(0.6616f, 0.33f, t);
			ly = lerp(-10.1f, -20, t);
			rot += 3.31f * (1 - t);
			a = 1 - t;
		}
		if (a < 1)
			C2D_AlphaImageTint(&tint, a);
		drawImage(obj_anim_light[0], x, y + ly, s, s, rot, a < 1 ? &tint : NULL);
	}
}

void objectsDraw(float camX, float camY)
{
	if (!sheet)
		return;
	C2D_TextBufClear(textBuf);
	for (int i = 0; i < objectCount; i++) {
		const Object *o = &objects[i];
		float x = o->x - camX, y = o->y - camY;
		if (viewOutside(x, y, 100, 120, 100, 100))
			continue;
		switch (o->kind) {
		case ENT_RED_COIN:
			drawRedCoin(o, x, y);
			break;
		case ENT_STAR_COIN:
			if (o->wheel) {
				C3D_Mtx saved;
				objectsTurnView(&saved, x, y, o->turn);
				drawStarCoin(o, x, y);
				C2D_ViewRestore(&saved);
			} else {
				drawStarCoin(o, x, y);
			}
			break;
		default:
			break;
		}
	}
}

void objectsTurnView(C3D_Mtx *saved, float x, float y, float angle)
{
	float c = cosf(angle / DEG), s = sinf(angle / DEG);
	C3D_Mtx mt, full;
	C2D_ViewSave(saved);
	Mtx_Identity(&mt);
	mt.r[0].x = c;
	mt.r[0].y = -s;
	mt.r[0].w = x - c * x + s * y;
	mt.r[1].x = s;
	mt.r[1].y = c;
	mt.r[1].w = y - s * x - c * y;
	Mtx_Multiply(&full, saved, &mt);
	C2D_ViewRestore(&full);
}

// only what's above `below` (in the image's own coordinates from its origin), as a mask would
void objectsDrawSpriteAbove(int idx, float x, float y, float sy, float below)
{
	if (!sheet)
		return;
	const ObjectFrame *of = &object_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, of->f.image);
	float top = of->f.y * sy, h = of->h * sy;
	float visible = fminf(fmaxf(below - top, 0), h);
	if (visible <= 0)
		return;
	Tex3DS_SubTexture sub = *img.subtex;
	float k = visible / h;
	sub.height = (u16)fmaxf(1, roundf(of->h * k));
	sub.bottom = sub.top + (sub.bottom - sub.top) * k;
	img.subtex = &sub;
	C2D_DrawImageAt(img, x + of->f.x, y + top, 0.5f, NULL, 1, sy * k * of->h / sub.height);
}

void objectsDrawSpritePart(int idx, float x, float y, float u0, float v0, float u1, float v1)
{
	objectsDrawSpritePartAlpha(idx, x, y, u0, v0, u1, v1, 1);
}

void objectsDrawSpritePartAlpha(int idx, float x, float y, float u0, float v0, float u1, float v1, float alpha)
{
	if (!sheet)
		return;
	const ObjectFrame *of = &object_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, of->f.image);
	Tex3DS_SubTexture sub = *img.subtex;
	const Tex3DS_SubTexture *o = img.subtex;
	sub.left = o->left + (o->right - o->left) * u0;
	sub.right = o->left + (o->right - o->left) * u1;
	sub.top = o->top + (o->bottom - o->top) * v0;
	sub.bottom = o->top + (o->bottom - o->top) * v1;
	float w = of->w * (u1 - u0), h = of->h * (v1 - v0);
	sub.width = (u16)fmaxf(1, roundf(w));
	sub.height = (u16)fmaxf(1, roundf(h));
	img.subtex = &sub;
	C2D_ImageTint tint;
	if (alpha < 1)
		C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImageAt(img, x, y, 0.5f, alpha < 1 ? &tint : NULL, w / sub.width, h / sub.height);
}

void objectsDrawSprite(int idx, float x, float y)
{
	if (sheet)
		drawImage(idx, x, y, 1, 1, 0, NULL);
}

void objectsDrawSpriteAlpha(int idx, float x, float y, float scale, float alpha)
{
	if (!sheet)
		return;
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	drawImage(idx, x, y, scale, scale, 0, alpha < 1 ? &tint : NULL);
}

void objectsDrawSpriteScaled(int idx, float x, float y, float scale)
{
	objectsDrawSpriteAlpha(idx, x, y, scale, 1);
}

void objectsDrawIcon(ObjectIcon icon, float x, float y, float scale, float alpha)
{
	if (!sheet)
		return;
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	const C2D_ImageTint *t = alpha < 1 ? &tint : NULL;
	switch (icon) {
	case ICON_RED_COIN:  drawImage(obj_anim_red_spin[tick % 8], x, y, scale, scale, 0, t); break;
	case ICON_STAR_COIN: drawImage(obj_anim_star_coin[0], x, y, scale, scale, 0, t); break;
	case ICON_STAR_COIN_HUD: drawImage(obj_anim_star_coin_small[0], x, y, scale, scale, 0, t); break;
	case ICON_SHINE:     drawImage(obj_anim_hud_shine[0], x, y, scale, scale, 0, t); break;
	}
}
