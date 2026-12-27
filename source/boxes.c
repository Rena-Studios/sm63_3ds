// Breakable boxes ("Breakable Orange Box").
//
// A box is a solid platform ("OrangeBlockPL", 32x27) that breaks when Mario
// ground pounds it, spins next to it, runs or dives into it faster than 9,
// is knocked into it, or when an explosion is next to it. It then plays
// frames 3 to 24 of its timeline: the pieces fly off, smoke puffs fade out,
// and the coins inside come out the first time only. Once neither the camera
// nor Mario is within 600 pixels, it's back.

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "sfx.h"
#include "boxes.h"
#include "camera.h"
#include "objects.h"
#include "object_sprites.h"
#include "collision.h"
#include "ldlevel.h"
#include "coins.h"
#include "enemies.h"
#include "params.h"
#include "game.h"
#include "boxfx_sprites.h"
#include <citro2d.h>

#define MAX_BOXES 512
#define DEG (180 / (float)M_PI)
#define IDLE 2      // the frame the box stops on
#define BROKEN 24   // the frame it stops on once broken
#define PUFFS (sizeof(box_smoke_puffs) / sizeof(box_smoke_puffs[0]))

typedef struct {
	float x, y;          // original code's coordinates
	int frame;           // of the box's timeline, from 0
	int ticks;           // since it broke
	int solid;           // collision rectangle, -1 when broken
	bool emptied;        // _root["coindata"...][coinnum]: its coins are out
	int coinTotal, coinsPerTick, coinsMade;
	float xRange, yMin, yRange; // coin speeds: xspeed in +-xRange/2, yspeed from yMin
	signed char puffRot[PUFFS];
	int blocknum;        // 1 the wooden box, 2 the "Ice Cube" (glass), 3 the "Force Field Box", 4 stone, 5 grey brick, 6 blue brick
	bool reappear;       // false: once broken it stays broken (9-03-2, C-4-SC1)
	int kind;            // what's inside: an index of kinds[] (setContents), -1 for none
} Box;
static C2D_SpriteSheet fxSheet; // boxfx.t3x: the boxes other than the wooden one
static bool fxWanted;           // the room has some

static Box boxes[MAX_BOXES];
static int boxCount;
static unsigned spin; // the coins inside turning
static int originX, originY;

// what's inside: "Xcoins" makes X coins, so many per tick, thrown around
static void setContents(Box *b, const char *stuff)
{
	static const struct { const char *name; int total, perTick; float xRange, yMin, yRange; } kinds[] = {
		{ "1coin", 1, 1, 0, 0, 0 },
		{ "3coins", 3, 1, 0, 0, 0 },
		{ "5coins", 5, 2, 10, -7, 5 },
		{ "10coins", 10, 3, 12, -10, 6 },
		{ "20coins", 20, 5, 14, -15, 7 },
		{ "30coins", 30, 6, 16, -15, 10 },
		{ "100coins", 100, 10, 18, -18, 15 },
	};
	b->coinTotal = 0;
	b->kind = -1;
	for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
		if (stuff && !strcmp(stuff, kinds[i].name)) {
			b->kind = (int)i;
			b->coinTotal = kinds[i].total;
			b->coinsPerTick = kinds[i].perTick;
			b->xRange = kinds[i].xRange;
			b->yMin = kinds[i].yMin;
			b->yRange = kinds[i].yRange;
		}
	}
}

static void placeSolid(Box *b)
{
	if (ldOn()) { // one of its tiles
		ldSetBox(b->x, b->y, true);
		b->solid = -1;
		return;
	}
	// OrangeBlockPL: x -16 to 16, y -31 to -4
	b->solid = colAddRect(b->x - 16, b->y - 31, b->x + 16, b->y - 4);
}

bool boxesInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	boxCount = 0;
	for (int i = 0; i < room->entity_count && boxCount < MAX_BOXES; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_BOX)
			continue;
		Box *b = &boxes[boxCount++];
		memset(b, 0, sizeof(*b));
		b->x = e->x - originX;
		b->y = e->y - originY;
		b->frame = IDLE;
		// "3coins;blocknum=2": stuffinside, then the box's look
		char stuff[16] = "3coins";
		if (e->text) {
			size_t n = strcspn(e->text, ";");
			if (n < sizeof(stuff)) {
				memcpy(stuff, e->text, n);
				stuff[n] = 0;
			}
		}
		setContents(b, stuff);
		b->blocknum = (int)paramNum(e->text, "blocknum", 1);
		b->reappear = !paramIs(e->text, "reappear", "false", false);
		if (b->blocknum != 1 && !fxWanted) {
			fxWanted = true;
			fxSheet = C2D_SpriteSheetLoad("romfs:/gfx/boxfx.t3x");
		}
		placeSolid(b);
	}
	return true;
}

void boxesExit(void)
{
	if (fxSheet)
		C2D_SpriteSheetFree(fxSheet);
	fxSheet = NULL;
	fxWanted = false;
	for (int i = 0; i < boxCount; i++)
		colRemoveRect(boxes[i].solid);
	boxCount = 0;
}

static bool overlap(const float a[4], float x0, float y0, float x1, float y1)
{
	return a[0] <= x1 && a[2] >= x0 && a[1] <= y1 && a[3] >= y0;
}

static void breakBox(Box *b)
{
	sfxPlay(b->blocknum == 2 || b->blocknum == 3 ? SFX_M_GLASSSHATTER : SFX_BOX); // GlassShatter
	b->frame = IDLE + 1;
	b->ticks = 0;
	if (ldOn())
		ldSetBox(b->x, b->y, false);
	colRemoveRect(b->solid);
	b->solid = -1;
	for (size_t i = 0; i < PUFFS; i++)
		b->puffRot[i] = rand() % 5 - 2; // the smoke's random(5)-2
}

// The invisible clips "box" to "box4" (a stretched 54x16 "Blank Movieclip"),
// and the points explosions are tested at
static bool shouldBreak(const Box *b, Mario *m)
{
	float x = b->x, y = b->y, r[4];

	// ground pound onto it (not under water, but with the metal cap): Mario bounces back up a little
	if (m->action == ACT_GROUND && m->yspeed > 3 && (!m->inWater || game.metal) && marioFeetBox(m, &r[0], &r[1], &r[2], &r[3]) &&
	    overlap(r, x - 21.39f, y - 39.52f, x + 21.39f, y - 19.48f)) {
		m->yspeed = m->yspeed * 0.75f - 3;
		return true;
	}
	bool body = marioBodyBox(m, &r[0], &r[1], &r[2], &r[3]);
	// knocked back into it
	if (body && m->action == ACT_HURT2 && fabsf(m->xspeed) < 2 && overlap(r, x - 24.45f, y - 22.52f, x + 24.45f, y - 2.48f))
		return true;
	// running or diving into it
	if (body && fabsf(m->xspeed) > 9 && overlap(r, x - 36.67f, y - 22.52f, x + 36.67f, y - 2.48f)) {
		marioHitWall(m);
		m->facing = m->x < x ? -1 : 1;
		return true;
	}
	// spinning next to it
	if (m->action == ACT_SPIN && marioSpinBox(m, &r[0], &r[1], &r[2], &r[3]) &&
	    overlap(r, x - 24.45f, y - 18.02f, x + 24.45f, y - 0.98f))
		return true;
	return enemiesHurtAt(x, y - 5) || enemiesHurtAt(x + 10, y - 5) || enemiesHurtAt(x - 10, y - 5) || enemiesHurtAt(x, y - 30);
}

static void makeCoins(Box *b, int n)
{
	for (int i = 0; i < n && b->coinsMade < b->coinTotal; i++, b->coinsMade++) {
		if (b->xRange == 0) {
			coinsDrop(b->x - 5, b->y - 12);
		} else {
			float xs = rand() / (float)RAND_MAX * b->xRange - b->xRange / 2;
			float ys = rand() / (float)RAND_MAX * b->yRange + b->yMin;
			coinsDropSpeed(b->x - 5, b->y - 12, xs, ys);
		}
	}
}

void boxesUpdate(Mario *m, float camX, float camY)
{
	spin++;
	// it didn't load with the room (no memory left just then): the boxes would
	// stay invisible until the next visit
	if (fxWanted && !fxSheet && spin % 32 == 0)
		fxSheet = C2D_SpriteSheetLoad("romfs:/gfx/boxfx.t3x");
	for (int i = 0; i < boxCount; i++) {
		Box *b = &boxes[i];
		if (b->frame == IDLE) {
			if (m->action != ACT_SIGN && m->action != ACT_TALK && fabsf(camX - b->x) < 600 && fabsf(camY - b->y) < 600 && shouldBreak(b, m))
				breakBox(b);
			continue;
		}
		b->ticks++;
		if (b->frame < BROKEN)
			b->frame++;
		// frame 4 lets the coins out, the first time only
		if (b->frame == 4 && !b->emptied) {
			b->emptied = true;
			b->coinsMade = 0;
			if (b->coinTotal == 1)
				makeCoins(b, 1);
		} else if (b->frame > 4 && b->coinsMade < b->coinTotal && b->ticks <= 30) {
			makeCoins(b, b->coinsPerTick);
		}
		if (b->frame == BROKEN && b->ticks > 30 && b->reappear &&
		    (fabsf(camX - b->x) > 600 || fabsf(camY - b->y) > 600) &&
		    (fabsf(m->x - b->x) > 600 || fabsf(m->y - b->y) > 600)) {
			b->frame = IDLE;
			placeSolid(b);
		}
	}
}

// a Flash matrix as a scale and a turn (the pieces and puffs aren't skewed)
static void drawMatrix(int idx, float x, float y, float a, float bb, float c, float d, float tx, float ty,
                       float scale, float turn, const C2D_ImageTint *tint)
{
	float sx = hypotf(a, bb);
	if (sx < 0.001f)
		return;
	float sy = (a * d - bb * c) / sx;
	float angle = atan2f(bb, a) * DEG + turn;
	objectsDrawSpriteEx(idx, x + tx, y + ty, sx * scale, sy * scale, angle, tint);
}

// "Breakable Box - Stuff Inside" at (0.5, -17.9) in the box: "Gold Coin Animation"s
// at 75 %, one frame per kind of setContents(); shown under a glass or force field
// box (stuff.gotoAndStop("none") for blocknum 1 and 4), until its coins are out
static const float stuffCoins[7][17][2] = {
	{ {0, 0} },
	{ {-7, 7.3f}, {-0.2f, -7.65f}, {7, 7.65f} },
	{ {8.3f, -1.4f}, {4.75f, 10.15f}, {0, -7.4f}, {-4.75f, 9.95f}, {-8.6f, -1.35f} },
	{ {6.3f, -0.15f}, {4.25f, 8.65f}, {0, -5.9f}, {-4, 8.95f}, {-6.6f, -0.6f}, {9.95f, 3.25f}, {-0.05f, 11.75f},
	  {7.1f, -7.55f}, {-9.5f, 6.35f}, {-7.85f, -7.2f} },
	{ {6.3f, -0.15f}, {4.25f, 8.65f}, {0, -5.9f}, {-4, 8.95f}, {-6.6f, -0.6f}, {9.95f, 3.25f}, {-0.05f, 11.75f},
	  {7.1f, -7.55f}, {-9.5f, 6.35f}, {-7.85f, -7.2f}, {-8.5f, -4.55f}, {-8.5f, 9.5f}, {8.5f, -4.85f}, {9, 10.25f},
	  {-0.55f, 2.5f}, {-1.5f, -5.9f} },
	{ {6.3f, -0.15f}, {4.25f, 8.65f}, {0, -5.9f}, {-4, 8.95f}, {-6.6f, -0.6f}, {9.95f, 3.25f}, {-2, 7.1f},
	  {7.1f, -7.55f}, {-9.5f, 6.35f}, {-7.85f, -7.2f}, {-8.5f, -4.55f}, {-8.5f, 9.5f}, {8.5f, -4.85f}, {9, 10.25f},
	  {0, 2.5f}, {-0.55f, -6.4f}, {3.9f, 11.25f} },
	{ {6.3f, -0.15f}, {4.25f, 8.65f}, {0, -5.9f}, {-4, 8.95f}, {-6.6f, -0.6f}, {9.95f, 3.25f}, {-2, 7.1f},
	  {7.1f, -7.55f}, {-9.5f, 6.35f}, {-7.85f, -7.2f}, {-8.5f, -4.55f}, {-8.5f, 9.5f}, {8.5f, -4.85f}, {9, 10.25f},
	  {0, 2.5f}, {-0.55f, -6.4f}, {3.9f, 11.25f} },
};
static const int stuffCount[7] = { 1, 3, 5, 10, 16, 17, 17 };

static void drawStuff(const Box *b, float x, float y)
{
	if (b->kind < 0 || b->emptied || b->blocknum == 1 || b->blocknum == 4)
		return;
	int f = obj_anim_coin_spin[spin % (sizeof(obj_anim_coin_spin) / sizeof(obj_anim_coin_spin[0]))];
	for (int k = 0; k < stuffCount[b->kind]; k++)
		objectsDrawSpriteEx(f, x + 0.5f + stuffCoins[b->kind][k][0], y - 17.9f + stuffCoins[b->kind][k][1], 0.75f, 0.75f, 0, NULL);
}

void boxesDraw(float camX, float camY)
{
	for (int i = 0; i < boxCount; i++) {
		const Box *b = &boxes[i];
		float x = b->x + originX - camX, y = b->y + originY - camY;
		if (viewOutside(x, y, 150, 150, 150, 150))
			continue;
		if (b->blocknum != 1) {
			// Breakable Box Explosions: _parent._currentframe + (blocknum - 1) * 25
			static const struct { const unsigned char *anim; int n; } kinds[] = {
				{ boxfx_ice, sizeof(boxfx_ice) }, { boxfx_force, sizeof(boxfx_force) },
				{ boxfx_stone, sizeof(boxfx_stone) }, { boxfx_grey, sizeof(boxfx_grey) },
				{ boxfx_blue, sizeof(boxfx_blue) },
			};
			int kind = b->blocknum < 2 || b->blocknum > 6 ? 1 : b->blocknum - 2;
			const unsigned char *anim = kinds[kind].anim;
			int n = kinds[kind].n;
			int k = b->frame - IDLE;
			if (b->frame == IDLE)
				drawStuff(b, x, y);
			if (!fxSheet || k >= n)
				continue;
			const short *fr = boxfx_frames[anim[k]];
			C2D_DrawImageAt(C2D_SpriteSheetGetImage(fxSheet, anim[k]), x + fr[0], y + fr[1], 0.5f, NULL, 1, 1);
			continue;
		}
		if (b->frame == IDLE) {
			objectsDrawSprite(obj_anim_box[0], x, y);
			continue;
		}
		// the pieces: the "Explode" clip plays from frame 3, faded to 85% by frame 19, then out by 24
		int f = b->ticks;
		float alpha = b->frame <= 19 ? 1 - 0.1484f * (b->frame - 3) / 16 : 0.8516f * (1 - (b->frame - 19) / 5.0f);
		if (f < BOX_EXPLODE_FRAMES && alpha > 0) {
			C2D_ImageTint tint;
			C2D_AlphaImageTint(&tint, alpha);
			for (int p = 0; p < (int)(sizeof(obj_anim_box_piece) / sizeof(obj_anim_box_piece[0])); p++) {
				const PieceMatrix *pm = &box_piece_at[f][p];
				if (pm->shown)
					drawMatrix(obj_anim_box_piece[p], x, y, pm->a, pm->b, pm->c, pm->d, pm->tx, pm->ty, 1, 0, &tint);
			}
		}
		// the smoke: a frame every 2 ticks, fading out over 10, shrinking and turning
		for (size_t p = 0; p < PUFFS; p++) {
			const SmokePuff *s = &box_smoke_puffs[p];
			int t = IDLE + 1 + b->ticks - s->start;
			if (t < 0 || t >= 10 || b->frame >= s->end)
				continue;
			const float *ct = s->ct;
			float m = (ct[0] + ct[1] + ct[2]) / 3;
			u8 r = 255, g = 255, bl = 255;
			if (m < 1) {
				r = (u8)fminf(255, ct[4] / (1 - m));
				g = (u8)fminf(255, ct[5] / (1 - m));
				bl = (u8)fminf(255, ct[6] / (1 - m));
			}
			C2D_ImageTint tint;
			C2D_PlainImageTint(&tint, C2D_Color32(r, g, bl, (u8)(ct[3] * (1 - t / 10.0f) * 255)), 1 - m);
			drawMatrix(obj_anim_box_smoke[t / 2], x, y, s->a, s->b, s->c, s->d, s->tx, s->ty,
			           powf(0.98f, t), b->puffRot[p] * t, &tint);
		}
	}
}
