// Shine Sprites, silver stars, blue coins' cousins the hearts, and Mario
// getting a Shine.
//
// "Shine Sprite Clip": a hidden Shine ("invis") appears once its condition
// is met (8 red coins, 5 silver stars, King Bob-omb defeated) and stays for
// the rest of the course. Mario takes it with the point 20 pixels above his
// feet; he then plays the "Star" clip: he lands, holds it up while the jingle
// plays, and the screen goes black.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lang.h"
#include "sfx.h"
#include "stars.h"
#include "bowser.h"
#include "camera.h"
#include "game.h"
#include "lavaland.h"
#include "shine_appear.h"
#include "enemies.h"
#include "music.h"
#include "objects.h"
#include "object_sprites.h"
#include "params.h"
#include "rooms.h"

#define MAX_STARS 24

typedef enum { SHINE_APPEAR_NONE, SHINE_APPEAR_RED, SHINE_APPEAR_SILVER, SHINE_APPEAR_KING, SHINE_APPEAR_BULLY,
               SHINE_APPEAR_BOO, SHINE_APPEAR_VOLCANO, SHINE_APPEAR_GOOMBOSS } Appear;

#define DEG_PER_RAD 57.29578f

typedef struct {
	EntityKind kind;
	float x, y;          // the original code's coordinates
	int entity;
	// Shine
	bool invis, gone;
	int starnum, timecount, need;
	Appear appear;
	float rot1, rot2;
	float scale;
	// silver star: -1 waiting, then frames since it was taken
	int frame, number;
	// heart
	float hframe, speed, count;
	bool spinning, lastHit;
	// "Invisible Shine Sprite Animation": -1 not playing, 0 waiting for Mario, then its frame
	int appearF;
	bool late;           // only on a later frame of BackGFX ("bgframe"): not there before its condition
	// 5-2: turns with the Wheel (x0, y0: where it's placed)
	bool wheel;
	bool under;          // port: a heart under a BackGFX layer above it ("under"), not drawn
	float x0, y0, turn;
	int tint;            // port: its instance's filter ("tint", 9-08's red Shine)
	bool alternate;      // alternateoldframe: once got, frame 1 at _alpha 50, not the blue one
} Star;

// what that animation does to the game, from its frame 1 to 139
static struct {
	Star *star;
	float x, y, xspeed, yspeed; // Mario, held still (saveX, saveY)
	int alpha;                  // alphacount: the balls fade in, then out
} show;

// the "ChargeLight" balls it attaches, one a frame
#define MAX_BALLS 64
static struct {
	float rot, alpha;
	int f;
} balls[MAX_BALLS];
static const char *roomId;

// 1-2's "Bomb Layer": BombF() shows two more Bob-ombs (frames 4 and 5 of its
// BackGFX) once SilverStars >= 5 and the Shine has appeared ("shineappeared",
// set by the Shine after 12 frames)
static const struct { const char *room; int silver; float x, y, xspeed; } bomb_layer[] = {
	{ "1-2", 5, 1202.6f, -1040.85f, 1 },
	{ "1-2", 5, 1353.45f, -1144.85f, -1 },
};
static bool bombLayerDone;

static Star stars[MAX_STARS];
static int count, roomNum, tick;
static int originX, originY;
static C2D_TextBuf textBuf;

// Mario's "Star" clip
static struct {
	bool on, done;
	bool key; // "Mario got Key" (Mario Main, "Key") instead
	int phase, time, frame;
	float lightRot, lightSpeed, light2Rot;
} get;

bool starsInit(const Room *room)
{
	if (!textBuf)
		textBuf = C2D_TextBufNew(32);
	originX = room->origin_x;
	originY = room->origin_y;
	roomNum = roomIndex(room);
	roomId = room->id;
	count = tick = 0;
	bombLayerDone = false;
	show.star = NULL;
	for (int i = 0; i < MAX_BALLS; i++)
		balls[i].f = -1;
	for (int i = 0; i < room->entity_count && count < MAX_STARS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_SHINE && e->kind != ENT_SILVER_STAR && e->kind != ENT_HEART)
			continue;
		// 8-E1-2-2's Shine is on frame 3 of its BackGFX: nextFrame() once Star[39] is got
		if (e->kind == ENT_SHINE && paramIs(e->text, "ifcastlestar", "true", false) && !game.castleStar)
			continue;
		Star *s = &stars[count++];
		*s = (Star){ e->kind, e->x - originX, e->y - originY, i };
		s->frame = -1;
		s->scale = e->m[0] ? e->m[0] : 1;
		if (e->kind == ENT_SHINE) {
			const char *p = e->text;
			s->invis = paramIs(p, "invis", "true", false);
			s->starnum = (int)paramNum(p, "starnum", 0);
			if (s->starnum < 0 || s->starnum >= GAME_STARS)
				s->starnum = 0;
			s->appear = paramIs(p, "appear", "red", false) ? SHINE_APPEAR_RED :
			            paramIs(p, "appear", "silver", false) ? SHINE_APPEAR_SILVER :
			            paramIs(p, "appear", "king", false) ? SHINE_APPEAR_KING :
			            paramIs(p, "appear", "bully", false) ? SHINE_APPEAR_BULLY :
			            paramIs(p, "appear", "boo", false) ? SHINE_APPEAR_BOO :
			            paramIs(p, "appear", "volcano", false) ? SHINE_APPEAR_VOLCANO :
			            paramIs(p, "appear", "goomboss", false) ? SHINE_APPEAR_GOOMBOSS : SHINE_APPEAR_NONE;
			s->need = (int)paramNum(p, "need", 0);
			s->tint = objectsTintOf(p);
			s->alternate = paramFind(p, "alternateoldframe") != NULL;
			s->late = paramNum(p, "bgframe", 0) > 0;
			s->rot2 = -45;
			s->appearF = -1;
			// it appeared before in this course (coindata)
			if (gameTaken(roomNum, i))
				s->invis = false;
		} else if (e->kind == ENT_SILVER_STAR) {
			s->wheel = paramIs(e->text, "wheel", "true", false);
			s->x0 = s->x;
			s->y0 = s->y;
			if (s->wheel)
				s->turn = lavalandWheelTurn(s->x0, s->y0, &s->x, &s->y);
			if (gameTaken(roomNum, i))
				s->frame = 99; // gotoAndStop("end")
		} else {
			s->hframe = 1;
			s->speed = 1;
			s->under = paramIs(e->text, "under", "true", false);
		}
	}
	return true;
}

// _root.Star[n]; Star[39] is kept apart (game.castleStar)
static bool starGot(int n)
{
	return n == 39 ? game.castleStar : game.star[n];
}

static bool shineAppears(const Star *s)
{
	switch (s->appear) {
	case SHINE_APPEAR_RED:    return game.redCoins >= s->need;
	case SHINE_APPEAR_SILVER: return game.silverStars >= s->need;
	case SHINE_APPEAR_KING:   return game.kingBombDefeated;
	case SHINE_APPEAR_BULLY:  return game.bigBullyDefeated; // _parent.bully.deadcount > 32
	case SHINE_APPEAR_BOO:    return game.kingBooDefeated;  // _root.kingBoodefeated
	case SHINE_APPEAR_VOLCANO: return game.l5VolStar;      // _root.L5VolStar
	case SHINE_APPEAR_GOOMBOSS: return game.goombossDefeated; // 9-07's BackGFX on frame 6
	default:                  return false;
	}
}

static void addBall(int alpha)
{
	for (int i = 0; i < MAX_BALLS; i++)
		if (balls[i].f < 0) {
			balls[i].f = 0;
			balls[i].rot = rand() % 360;
			balls[i].alpha = alpha / 100.0f;
			return;
		}
}

// The Shine clip's "Invis" frame: once it's no longer hidden, its "star" clip
// plays when Mario isn't busy. The game holds still and the view goes to the
// Shine while the balls gather; the Shine shows up on frame 149.
static void appear(Star *s, Mario *m)
{
	int f = s->appearF;
	if (f == 0) {
		bool free = m->action == ACT_NONE || m->action == ACT_DIVE || m->action == ACT_RUN || m->action == ACT_HURT1 ||
		            m->action == ACT_HURT2 || m->action == ACT_HURT3 || m->action == ACT_SPIN ||
		            m->action == ACT_GROUND || m->action == ACT_LAND;
		if (!free || show.star)
			return;
		show.star = s;
		show.x = m->x;
		show.y = m->y;
		show.xspeed = m->xspeed;
		show.yspeed = m->yspeed;
		musicStop();
	}
	f = ++s->appearF;
	if (f < 139) {
		game.playpause = true;
		m->x = show.x;
		m->y = show.y;
		m->xspeed = m->yspeed = 0;
		m->stunTime = 2;
	}
	if (f == 29) {
		sfxPlay(SFX_STAR_APPEAR);
		show.alpha = 0;
	}
	if (f >= 29 && f < 88) {
		show.alpha = show.alpha + 3 > 100 ? 100 : show.alpha + 3;
		addBall(show.alpha);
	} else if (f >= 88 && f < 106) {
		show.alpha -= 5;
		addBall(show.alpha);
	}
	if (f == 126)
		musicPlayRoom(roomId);
	if (f == 139) {
		game.playpause = false;
		game.hitGrace = 48; // port: 1.5 s to step away from the enemies around
	}
	if (f == 140) {
		m->xspeed = show.xspeed;
		m->yspeed = show.yspeed;
		show.star = NULL;
	}
	// _parent.gotoAndStop(1), or on to the end for a Shine already got
	if ((f >= 149 && !starGot(s->starnum)) || f >= SHINE_APPEAR_FRAMES - 1)
		s->appearF = -1;
}

bool starsCamera(float *x, float *y)
{
	if (!show.star || show.star->appearF >= 139)
		return false;
	*x = show.star->x;
	*y = show.star->y;
	return true;
}

static void updateShine(Star *s, Mario *m)
{
	s->rot1 += starGot(s->starnum) ? 1.5f : 1;
	s->rot2 += 1;
	if (s->gone)
		return;
	if (s->invis && s->late && !shineAppears(s)) {
		s->timecount = 0; // its frame of BackGFX hasn't come yet
		return;
	}
	if (s->invis) {
		if (++s->timecount > 12 && shineAppears(s)) {
			gameTake(roomNum, s->entity);
			s->invis = false;
			s->appearF = 0;
		}
		return;
	}
	if (s->appearF >= 0) {
		appear(s, m);
		return;
	}
	// its "box": a Blank Movieclip at 51% by 200%
	float px = m->x, py = m->y - 20, w = 13.75f * s->scale, h = 16 * s->scale;
	if (m->action != ACT_STAR && !get.on && px >= s->x - w && px <= s->x + w && py >= s->y - h && py <= s->y + h) {
		game.lastStarOld = s->starnum > 0 && s->starnum < GAME_STARS && starGot(s->starnum);
		if (s->starnum > 0 && s->starnum < GAME_STARS && s->starnum != 39)
			game.star[s->starnum] = true;
		game.lastStar = s->starnum;
		game.lastLevel = game.level;
		game.shines = gameShineCount();
		marioStartStar(m, s->x, s->y + 20);
		s->gone = true;
		get = (typeof(get)){ .on = true, .lightSpeed = 5 };
		musicPlay(MUSIC_STAR_SWISH, NULL);
	}
}

static void updateSilver(Star *s, Mario *m)
{
	if (s->frame >= 99)
		return;
	if (s->frame >= 0) {
		if (++s->frame >= 45)
			s->frame = 99;
		return;
	}
	float b[4];
	if (!marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]))
		return;
	// the "box": a Blank Movieclip at 51% by 200%, 0.95 lower
	if (b[0] <= s->x + 13.75f && b[2] >= s->x - 13.75f && b[1] <= s->y + 16.95f && b[3] >= s->y - 15.05f) {
		gameTake(roomNum, s->entity);
		sfxPlay(SFX_ITEM);
		game.waterHP = game.waterHP + 3 < MAX_HP ? game.waterHP + 3 : MAX_HP;
		game.silverStars++;
		s->number = game.silverStars;
		s->frame = 0;
	}
}

// "Heart Clip1": run into it to spin it, every 24 frames it turns gives some HP back
static void updateHeart(Star *s, Mario *m)
{
	if (s->spinning) {
		s->count += s->speed;
		if (s->count > 24) {
			s->count = 0;
			game.hpCoinCount += 5;
		}
		s->speed -= 0.2f;
		if (s->speed <= 1) {
			game.hpCoinCount += 5;
			s->speed = 1;
			s->spinning = false;
		}
	}
	for (int i = 0; i < s->speed; i++) {
		s->hframe++;
		if (s->hframe > 90)
			s->hframe = 2; // frame 91 goes back to 2
	}
	float xs = fabsf(sinf((s->hframe - 1 + 22.5f) * 4 * (float)M_PI / 180));
	float body[4] = { s->x - 7.5f * xs, s->y - 20.07f, s->x + 7.5f * xs, s->y + 15 }, b[4];
	bool hit = marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]) && b[0] <= body[2] && b[2] >= body[0] && b[1] <= body[3] && b[3] >= body[1];
	if (hit && !s->lastHit && !m->air && fabsf(m->xspeed) > 2) {
		s->count = 0;
		s->speed = roundf((s->speed - 1) * 0.5f) + roundf(fabsf(m->xspeed * 2));
		s->spinning = true;
	}
	s->lastHit = hit;
}

// "Mario got Key": CameraZoom = 100 and GetKeyMusic(), then 1.3 seconds of it
// (or 92 frames), ZoomoutCam() until it's over (or 276 frames), Blackout()
void starsGetKey(Mario *m)
{
	game.lastKey = true;
	game.lastStar = 0;
	game.lastLevel = game.level;
	marioStartStar(m, m->x, m->y);
	get = (typeof(get)){ .on = true, .key = true, .phase = 1 };
	cameraSetZoom(100);
	musicPlay(MUSIC_GET_KEY, NULL);
}

static void updateKey(void)
{
	get.time++;
	if (get.phase == 1 && get.time > 41) {
		get.phase = 2;
		get.time = 0;
	} else if (get.phase == 2) {
		cameraZoomoutStar();
		// Luigi's clip has no "othertime": only the end of the jingle
		if (!musicPlaying() || (get.time > 276 - 42 && !game.luigi)) {
			get.phase = 3;
			get.time = 0;
		}
	} else if (get.phase == 3) {
		cameraZoomoutStar();
		if (get.time >= 12)
			get.done = true;
	}
}

// the "Star" clip of Mario: frame 1 waits for the ground, frame 2 for the
// start of the jingle, frame 3 for its end, then 12 frames of blackout
static void updateGet(Mario *m)
{
	if (!get.on)
		return;
	if (get.key) {
		updateKey();
		return;
	}
	get.lightSpeed *= 0.97f;
	get.lightRot += get.lightSpeed;
	get.light2Rot += 1;
	get.time++;
	switch (get.phase) {
	case 0:
		if (!m->air) {
			get.phase = 1;
			get.time = 0;
			musicPlay(MUSIC_GET_STAR, NULL);
		}
		break;
	case 1:
		if (get.time > 70) { // 2.2 seconds into the jingle
			get.phase = 2;
			get.time = 0;
			get.lightSpeed = 5;
		}
		break;
	case 2:
		cameraZoomoutStar();
		if (!musicPlaying() || get.time > 92 * 3) {
			get.phase = 3;
			get.time = 0;
		}
		break;
	case 3:
		cameraZoomoutStar();
		if (get.time >= 12)
			get.done = true;
		break;
	}
}

void starsUpdate(Mario *m)
{
	tick++;
	for (int i = 0; i < MAX_BALLS; i++)
		if (balls[i].f >= 0 && ++balls[i].f >= CHARGE_LIGHT_FRAMES)
			balls[i].f = -1; // removeMovieClip on its frame 11
	for (int i = 0; i < count; i++) {
		Star *s = &stars[i];
		if (s->wheel)
			s->turn = lavalandWheelTurn(s->x0, s->y0, &s->x, &s->y);
		switch (s->kind) {
		case ENT_SHINE:       updateShine(s, m); break;
		case ENT_SILVER_STAR: updateSilver(s, m); break;
		case ENT_HEART:       updateHeart(s, m); break;
		default: break;
		}
	}
	if (!bombLayerDone && tick > 12) {
		for (size_t i = 0; i < sizeof(bomb_layer) / sizeof(bomb_layer[0]); i++)
			if (strcmp(bomb_layer[i].room, roomId) == 0 && game.silverStars >= bomb_layer[i].silver) {
				enemiesAddBomb(bomb_layer[i].x, bomb_layer[i].y, bomb_layer[i].xspeed);
				bombLayerDone = true;
			}
	}
	updateGet(m);
}

bool starsGetting(void)
{
	return get.on;
}

bool starsGetDone(void)
{
	return get.on && get.done;
}

void starsReset(void)
{
	get = (typeof(get)){ 0 };
}

float starsBlackout(void)
{
	return get.on && get.phase == 3 ? fminf(get.time / 8.0f, 1) : 0;
}

static void drawLight(float x, float y, float scale, float rot, u32 color, float blend)
{
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, color, blend);
	objectsDrawSpriteEx(obj_anim_light[0], x, y, scale, scale, rot, blend > 0 || (color >> 24) < 255 ? &tint : NULL);
}

static void drawAppear(const Star *s, float x, float y)
{
	float sc = s->scale;
	const ShineAppearFrame *fr = &shine_appear[s->appearF];
	for (int i = 0; i < fr->count; i++) {
		const ShineAppearPart *p = &fr->parts[i];
		if (p->alpha <= 0)
			continue;
		C2D_ImageTint tint;
		C2D_AlphaImageTint(&tint, p->alpha > 1 ? 1 : p->alpha);
		float px = x + p->x * sc, py = y + p->y * sc, sx = p->sx * sc, sy = p->sy * sc;
		switch (p->piece) {
		case SA_LIGHT:
			drawLight(px, py, sx, p->rot, C2D_Color32(255, 255, 255, (u8)(fminf(p->alpha, 1) * 255)), 0);
			break;
		case SA_INVIS:
			objectsDrawSpriteEx(obj_anim_shine_invis[0], px, py + sy, sx, sy, p->rot, &tint);
			break;
		case SA_SHINE:
			objectsDrawSpriteEx(obj_anim_shine[0], px, py, sx, sy, p->rot, &tint);
			break;
		case SA_BLUE:
			objectsDrawSpriteEx(obj_anim_shine_blue[0], px, py, sx, sy, p->rot, &tint);
			break;
		}
	}
	// the balls, attached to the clip
	if (s != show.star)
		return;
	for (int i = 0; i < MAX_BALLS; i++) {
		if (balls[i].f < 0 || balls[i].alpha <= 0)
			continue;
		const float *b = charge_light[balls[i].f];
		float a = balls[i].alpha * fminf(balls[i].f / 4.0f, 1); // the ball's fill fades in
		float r = balls[i].rot / DEG_PER_RAD, c = cosf(r), sn = sinf(r);
		float bx = x + (c * b[0] - sn * b[1]) * sc, by = y + (sn * b[0] + c * b[1]) * sc;
		C2D_DrawCircleSolid(bx, by, 0.5f, b[2] * sc, C2D_Color32(255, 255, 0, (u8)(a * 255)));
	}
}

static void drawShine(const Star *s, float x, float y)
{
	if (s->gone)
		return;
	if (s->appearF > 0) {
		objectsSetTint(s->tint);
		drawAppear(s, x, y);
		objectsSetTint(0);
		return;
	}
	float sc = s->scale;
	if (s->invis && s->late && !shineAppears(s))
		return;
	if (s->invis || s->appearF == 0) {
		C2D_ImageTint tint;
		C2D_AlphaImageTint(&tint, 0.1484375f);
		objectsSetTint(s->tint);
		objectsDrawSpriteEx(obj_anim_shine_invis[0], x, y + 1, sc, sc, 0, &tint);
		objectsSetTint(0);
		return;
	}
	// 9-07's and 9-08's (alternateoldframe): the same Shine, half see-through
	float a = starGot(s->starnum) && s->alternate ? 0.5f : 1;
	if (starGot(s->starnum) && !s->alternate) {
		// the blue one, with a faint blue light
		drawLight(x, y, sc, s->rot1, C2D_Color32(0, 35, 214, 77), 1);
		objectsDrawSpriteEx(obj_anim_shine_blue[0], x, y, sc, sc, 0, NULL);
		return;
	}
	if (s->tint) {
		// 9-08's red Shine: its filter (brightness -50, contrast -30, saturation 50,
		// hue -56) makes the white light grey and the yellow one red; 9-07's green
		// one (hue 56) leaves the white light and turns the yellow one green
		bool green = s->tint == 28;
		u8 la = (u8)(255 * a);
		drawLight(x, y, 1.6f * sc, s->rot1, green ? C2D_Color32(255, 255, 255, la) : C2D_Color32(70, 70, 70, la), 0);
		drawLight(x, y, sc, s->rot2, green ? C2D_Color32(51, 255, 89, la) : C2D_Color32(255, 0, 0, la), 1);
		C2D_ImageTint half;
		C2D_AlphaImageTint(&half, a);
		objectsSetTint(s->tint);
		objectsDrawSpriteEx(obj_anim_shine[0], x, y, sc, sc, 0, a < 1 ? &half : NULL);
		objectsSetTint(0);
		return;
	}
	drawLight(x, y, 1.6f * sc, s->rot1, C2D_Color32(255, 255, 255, 255), 0);
	drawLight(x, y, sc, s->rot2, C2D_Color32(255, 255, 0, 255), 1);
	objectsDrawSpriteEx(obj_anim_shine[0], x, y, sc, sc, 0, NULL);
}

static void drawSilver(const Star *s, float x, float y)
{
	if (s->frame >= 99)
		return;
	if (s->frame < 0) {
		objectsDrawSprite(obj_anim_silver_star[0], x, y);
		return;
	}
	int f = s->frame;
	// the light goes up 100 pixels (easing in) and fades on its last frame
	if (f < 39) {
		float t = f / 39.0f;
		t = t * t;
		drawLight(x - 0.1f, y - 100 * t, 1, tick, C2D_Color32(255, 255, 255, 255), 0);
	}
	objectsDrawSprite(obj_anim_silver_collect[f], x, y);
	// the number floats up with it
	float ty = f < 39 ? 4.2f + (-75.8f - 4.2f) * f / 39 : -75.8f - 10 * fminf((f - 39) / 5.0f, 1);
	char text[4];
	snprintf(text, sizeof(text), "%d", s->number);
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(text));
	C2D_TextOptimize(&t);
	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
			if (dx || dy)
				C2D_DrawText(&t, C2D_WithColor | C2D_AlignCenter, x + dx, y + ty + 8 + dy, 0.5f, 0.6f, 0.6f, C2D_Color32(0, 0, 0, 255));
	C2D_DrawText(&t, C2D_WithColor | C2D_AlignCenter, x, y + ty + 8, 0.5f, 0.6f, 0.6f, C2D_Color32(220, 220, 255, 255));
}

static void drawHeart(const Star *s, float x, float y)
{
	float xs = sinf((s->hframe - 1 + 22.5f) * 4 * (float)M_PI / 180);
	if (fabsf(xs) < 0.02f)
		return;
	objectsDrawSpriteEx(obj_anim_heart[0], x, y, xs, 1, 0, NULL);
}

void starsDraw(float camX, float camY)
{
	C2D_TextBufClear(textBuf);
	for (int i = 0; i < count; i++) {
		const Star *s = &stars[i];
		float x = s->x + originX - camX, y = s->y + originY - camY;
		if (viewOutside(x, y, 120, 160, 120, 120))
			continue;
		switch (s->kind) {
		case ENT_SHINE:       drawShine(s, x, y); break;
		case ENT_HEART:       if (!s->under) drawHeart(s, x, y); break;
		default: break; // the Silver Stars: starsDrawFront()
		}
	}
}

// port: the Silver Stars in front of everything (5-2's Lava Wheel and the
// FrontGFX hid some of them)
void starsDrawFront(float camX, float camY)
{
	for (int i = 0; i < count; i++) {
		const Star *s = &stars[i];
		if (s->kind != ENT_SILVER_STAR)
			continue;
		float x = s->x + originX - camX, y = s->y + originY - camY;
		if (viewOutside(x, y, 120, 160, 120, 120))
			continue;
		if (s->wheel) {
			C3D_Mtx saved;
			objectsTurnView(&saved, x, y, s->turn);
			drawSilver(s, x, y);
			C2D_ViewRestore(&saved);
		} else {
			drawSilver(s, x, y);
		}
	}
}

void starsDrawMario(const Mario *m, float camX, float camY)
{
	if (!get.on)
		return;
	// inside charClip (3 pixels up), turned with Char's _xscale
	float x = floorf(m->x + originX - camX), y = floorf(m->y + originY - camY) - 3;
	float d = m->facing > 0 ? 1 : -1;
	if (get.key) {
		// "Mario Star (none) - 1" with the key at half size on the first frame, then "- 2"
		bool first = get.phase == 1 && get.time == 0;
		if (game.luigi) {
			// "Luigi Got Key" at (2, -1) in Luigi Main, his charClip at 0 (not 3 pixels up):
			// the key at (1, -19.55) half size, then (-9, -29.05)
			marioDrawLuigiStar(first ? 3 : 4, x, y + 3, d);
			bowserDrawKey(x + d * (first ? 3 : -7), y + 3 - 1 + (first ? -19.55f : -29.05f), first ? 0.5f : 1);
			return;
		}
		objectsDrawSpriteEx(obj_anim_star_mario[first ? 0 : 1], x, y, d, 1, 0, NULL);
		bowserDrawKey(x + d * 6, y + (first ? -19.55f : -29.55f), first ? 0.5f : 1);
		return;
	}
	int f = get.phase == 0 ? 0 : get.phase == 1 ? 1 : 2;
	if (game.luigi) {
		// "Luigi (none) Star": his Shine is a plain "Shine Sprite", already in
		// his frames (luigi atlas), with one white "Shine Light Effect" at
		// (-8.65, -40.65), not scaled, above it (Mario's glow clip is not there)
		marioDrawLuigiStar(f, x, y + 3, d);
		if (f == 2)
			drawLight(x - d * 8.65f, y + 3 - 40.65f, 1, get.lightRot, C2D_Color32(255, 255, 255, 255), 0);
		return;
	}
	objectsDrawSpriteEx(obj_anim_star_mario[f], x, y, d, 1, 0, NULL);
	if (f == 2) {
		float lx = x + d * 4.35f, ly = y - 34.65f;
		drawLight(lx, ly, 1.6f, get.lightRot, C2D_Color32(255, 255, 255, 255), 0);
		drawLight(lx, ly, 1, get.light2Rot - 45, C2D_Color32(255, 255, 0, 255), 1);
		objectsDrawSpriteEx(obj_anim_shine[0], lx, ly, 1, 1, 0, NULL);
	}
}

void starsExit(void)
{
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	textBuf = NULL;
}
