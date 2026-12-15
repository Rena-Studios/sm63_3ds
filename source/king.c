// King Bob-omb ("King Bomb-omb Code"), at the top of 1-4.
//
// He talks once Mario walks up to him, then the fight starts: he turns
// to face Mario, walks, jumps (the landing sends shockwaves along the
// ground), throws lit Bob-ombs and grabs Mario to throw him away. His body
// is solid ground and his crown hurts. An explosion next to him costs him one
// of his 3 HP; after the third he says his last words and blows up, and the
// Shine of star 1 appears.

#include <math.h>
#include <stdio.h>
#include <3ds.h>
#include <stdlib.h>
#include "sfx.h"
#include "king.h"
#include "lang.h"
#include "camera.h"
#include "king_sprites.h"
#include "shockwave.h"
#include "collision.h"
#include "enemies.h"
#include "game.h"
#include "music.h"
#include "platform_masks.h"
#include "signs.h"
#include "edges.h"

typedef enum { K_IDLE, K_WALK, K_THROW, K_GRAB, K_TURN, K_JUMP, K_HURT, K_NONE } Label;
typedef enum { WAITING, TALKING, FIGHTING, DYING, GONE } Phase;

#define MAX_WAVES 4

static struct {
	bool present;
	Phase phase;
	float x, y, xspeed, yspeed;
	float xscale;           // 1: faces left, like the art
	int hp;
	bool attack, air;
	Label frame, attackFrame, shown;
	int clipFrame;          // frame of the clip that shows
	bool clipStopped;
	int idlecount, throwcount;
	bool grabFail;
	int talk, talkCount;    // steps of the cutscenes
	int ground;             // KingBombombGround, the solid clip that follows him
} k;

static struct { float x, y, dir; int t; } waves[MAX_WAVES];
// "GroundShockwaveFGFX" / "BGFX": the visible ring, one per landing
#define MAX_SHOCKS 2
static struct { float x, y; int frame; } shocks[MAX_SHOCKS];

static C2D_SpriteSheet sheets[2]; // king0.t3x and king1.t3x
static int originX, originY;

static u32 loadFree; // linear memory free before loading the sheets, shown if they fail

bool kingInit(const Room *room)
{
	k.present = false;
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_KING_BOBOMB)
			continue;
		if (game.kingBombDefeated)
			break;
		k.present = true;
		k.phase = WAITING;
		k.x = e->x - room->origin_x;
		k.y = e->y - room->origin_y;
		k.xscale = e->m[0] < 0 ? -1 : 1;
		k.hp = 3;
		k.xspeed = k.yspeed = 0;
		k.attack = k.air = false;
		k.frame = k.shown = K_IDLE;
		k.clipFrame = 0;
		k.idlecount = k.throwcount = 0;
		k.talk = k.talkCount = 0;
		k.ground = colAddShape(&mask_king_ground, false);
		colPlaceShape(k.ground, k.x, k.y, 0, 1, 1);
		break;
	}
	for (int i = 0; i < MAX_WAVES; i++)
		waves[i].t = 0;
	for (int i = 0; i < MAX_SHOCKS; i++)
		shocks[i].frame = 0;
	originX = room->origin_x;
	originY = room->origin_y;
	if (k.present) {
		loadFree = linearSpaceFree();
		if (!sheets[0])
			sheets[0] = C2D_SpriteSheetLoad("romfs:/gfx/king0.t3x");
		if (!sheets[1])
			sheets[1] = C2D_SpriteSheetLoad("romfs:/gfx/king1.t3x");
	} else {
		kingExit();
	}
	return !k.present || (sheets[0] && sheets[1]);
}

void kingExit(void)
{
	for (int i = 0; i < 2; i++) {
		if (sheets[i])
			C2D_SpriteSheetFree(sheets[i]);
		sheets[i] = NULL;
	}
}

static bool anyAt(float x, float y)
{
	return colSolid(x, y) || colSemi(x, y);
}

static bool boxes(const float a[4], const float b[4])
{
	return a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];
}

// a Lineless Movieclip in King Bomb-omb Code, turned with him
static void part(float a, float d, float tx, float ty, float box[4])
{
	float x0 = tx - 28.25f * a, x1 = tx + 28.25f * a;
	if (k.xscale < 0) {
		float t = x0;
		x0 = -x1;
		x1 = -t;
	}
	box[0] = k.x + x0;
	box[2] = k.x + x1;
	box[1] = k.y + ty - 56.5f * d;
	box[3] = k.y + ty;
}

static Label shownLabel(void)
{
	return k.attack ? k.attackFrame : k.frame;
}

static void startAttack(Label a)
{
	k.attack = true;
	k.attackFrame = a;
}

static void endAttack(void)
{
	k.attack = false;
}

static bool hurtAround(void)
{
	float tall = 50, wide = 35, x = k.x, y = k.y;
	return enemiesHurtAt(x - wide, y - tall / 2) || enemiesHurtAt(x + wide, y - tall / 2) || enemiesHurtAt(x, y) ||
	       enemiesHurtAt(x, y - tall / 1.5f) || enemiesHurtAt(x - wide / 2, y - tall) ||
	       enemiesHurtAt(x + wide / 2, y - tall) || enemiesHurtAt(x, y - tall);
}

static void groundSnap(void)
{
	for (int n = 0; n < 100 && anyAt(k.x, k.y + 3) && !(colSolid(k.x, k.y - 1) || colSemi(k.x, k.y - 3)); n++)
		k.y++;
	for (int n = 0; n < 100 && (colSolid(k.x, k.y - 1) || colSemi(k.x, k.y - 3)); n++)
		k.y--;
}

static void fight(Mario *m)
{
	groundSnap();
	if (k.attack)
		k.idlecount = 0;
	k.idlecount++;
	float idle = k.idlecount / 32.0f, dx = k.x - m->x;
	if (idle > 0.5f && !k.attack && !k.air) {
		if ((k.xscale > 0 && dx < -10) || (k.xscale < 0 && dx > 10))
			startAttack(K_TURN);
	}
	if (idle > 1) {
		int r = rand() % 3 + 1;
		if (r == 1)
			r = rand() % 2 == 1 ? 3 : 2;
		if (k.throwcount > rand() % 4 + 2)
			r = 1;
		if (!k.attack && !k.air && r == 1) {
			if ((k.xscale > 0 && dx > 15) || (k.xscale < 0 && dx < -15))
				startAttack(K_THROW);
			k.throwcount = 0;
		} else if (!k.attack && !k.air && r == 2) {
			if ((k.xscale > 0 && dx > 20) || (k.xscale < 0 && dx < -20))
				k.frame = K_WALK;
			k.idlecount = 0;
			idle = 0;
			k.throwcount++;
		} else if (!k.attack && !k.air && r == 3 && k.frame != K_WALK) {
			startAttack(K_JUMP);
			k.idlecount = 0;
			idle = 0;
			k.throwcount++;
		}
	}
	if (idle > 0.5f && k.xscale > 0 && dx < 30 && dx > 0) {
		startAttack(K_GRAB);
		k.frame = K_IDLE;
	} else if (idle > 1 && k.xscale < 0 && dx > -30 && dx < 0) {
		startAttack(K_GRAB);
		k.frame = K_IDLE;
	}
	if (k.frame == K_WALK && !k.attack)
		k.xspeed += k.xscale > 0 ? -0.7f : 0.7f;
	// (its test to stop walking can never be true but for an attack)
	if (k.frame == K_WALK && k.attack)
		k.frame = K_IDLE;

	// the crown pushes Mario off
	float crown[4], feet[4];
	part(0.3992f, 0.2748f, 0.45f, -34.3f, crown);
	if (marioFeetBox(m, &feet[0], &feet[1], &feet[2], &feet[3]) && boxes(crown, feet) && !m->air)
		marioHit(m, 1, 30, 5, m->x > k.x ? 7 : -7, 0, HIT_VOICE, false);

	if (hurtAround() && (!k.attack || k.attackFrame != K_HURT)) {
		startAttack(K_HURT);
		if (m->action == ACT_WARP)
			m->action = ACT_NONE; // let go of Mario
	}

	k.xspeed *= 0.7f;
	if (anyAt(k.x + k.xspeed - k.xscale * 100 / 15, k.y + 5))
		k.x += k.xspeed;
	else
		k.frame = K_IDLE;
	if (anyAt(k.x, k.y)) {
		k.yspeed = fminf(k.yspeed, 0);
		groundSnap();
	} else {
		k.yspeed += 0.5f;
	}
	k.y += k.yspeed;
	k.air = !anyAt(k.x, k.y + 1);
}

static void shockwaves(Mario *m)
{
	float feet[4];
	bool hasFeet = marioFeetBox(m, &feet[0], &feet[1], &feet[2], &feet[3]);
	for (int i = 0; i < MAX_WAVES; i++) {
		if (!waves[i].t)
			continue;
		waves[i].x += waves[i].dir * 5.3125f;
		if (++waves[i].t > 70)
			waves[i].t = 0;
		float body[4] = { waves[i].x - 10, waves[i].y - 12, waves[i].x + 10, waves[i].y + 2 };
		if (hasFeet && boxes(body, feet) && !m->air && marioHit(m, 1, 90, -4, waves[i].dir, 10, SFX_SQUISH, true))
			sfxPlay(SFX_SQUISH); // "Mario-Squish"
	}
}

static void addWave(float x, float y, float dir)
{
	for (int i = 0; i < MAX_WAVES; i++) {
		if (!waves[i].t) {
			waves[i].x = x;
			waves[i].y = y;
			waves[i].dir = dir;
			waves[i].t = 1;
			return;
		}
	}
}

static void addShock(float x, float y)
{
	for (int i = 0; i < MAX_SHOCKS; i++) {
		if (!shocks[i].frame) {
			shocks[i].x = x;
			shocks[i].y = y;
			shocks[i].frame = 1;
			return;
		}
	}
}

// the frame scripts of the clip that's showing
static void clip(Mario *m)
{
	Label l = shownLabel();
	if (k.phase == DYING)
		l = K_HURT;
	if (l != k.shown) {
		k.shown = l;
		k.clipFrame = 0;
		k.clipStopped = false;
		if (l == K_GRAB)
			k.grabFail = true;
		return;
	}
	if (k.clipStopped)
		return;
	int f = ++k.clipFrame;
	switch (l) {
	case K_WALK:
		k.clipFrame %= 36;
		break;
	case K_TURN:
		if (f == 8) {
			endAttack();
			k.xscale = -k.xscale;
			k.shown = K_NONE; // gotoAndStop(1)
		}
		break;
	case K_THROW:
		if (f == 25)
			enemiesSpawnBomb(k.x, k.y - 27, -k.xscale * 100 / 8, 1);
		if (f == 44) {
			endAttack();
			k.shown = K_NONE;
		}
		break;
	case K_JUMP:
		if (f == 3)
			k.yspeed = -6;
		if (f == 5 && !(k.yspeed > 2))
			k.clipFrame = 4; // stop() until he falls
		if (f == 6 && k.yspeed != 0)
			k.clipFrame = 5; // until he lands
		if (f == 8) {
			sfxPlay(SFX_BOWSER_STEP);
			addWave(k.x + 10, k.y, 1);
			addWave(k.x - 10, k.y, -1);
			addShock(k.x, k.y);
		}
		if (f == 13)
			endAttack();
		if (f >= 14)
			k.clipFrame = 13;
		break;
	case K_GRAB: {
		if (f >= 4 && f <= 8 && k.grabFail) {
			float box[4], body[4];
			part(0.312f, 0.4233f, -17.95f, -7.7f, box);
			if (marioBodyBox(m, &body[0], &body[1], &body[2], &body[3]) && boxes(box, body)) {
				marioStartWarp(m); // "grabbed", then "none": he's in the King's hands
				k.grabFail = false;
			}
		}
		if (f == 12 && k.grabFail)
			k.clipFrame = 85; // gotoAndPlay("end")
		if (f == 62) {
			marioThrown(m, -k.xscale * 100 / 8, -5, k.xscale > 0 ? 1 : -1);
			m->y -= 25;
		}
		if (f == 84 || f == 90) {
			endAttack();
			k.shown = K_NONE;
		}
		if (k.clipFrame > 90)
			k.clipFrame = 90;
		break;
	}
	case K_HURT:
		if (f == 6 && k.phase == FIGHTING)
			sfxPlay(SFX_THWOMP1);
		if (f == 8 && k.phase == FIGHTING) {
			if (--k.hp <= 0) {
				colEnableShape(k.ground, false);
				k.phase = DYING;
				k.clipFrame = 27; // gotoAndPlay("fall")
				k.talk = 0;
			}
		}
		if (f == 26 && k.phase == FIGHTING) {
			endAttack();
			k.shown = K_NONE;
		}
		if (f == 38 && k.phase == DYING) {
			k.clipStopped = true; // the last words
			sfxPlay(SFX_THWOMP2);
		}
		if (f >= 66) {
			k.clipFrame = 66;
			if (k.phase == DYING) {
				k.phase = GONE;
				game.playpause = false;
				game.kingBombDefeated = true;
				edgesSetFrame(1);
				musicPlay(NULL, "romfs:/music/bombomb_battlefield_repeat.ogg");
			}
		}
		break;
	default:
		break;
	}
}

// "Boswer Shockwave" frame 2 (difficulty 2 and up): the same GroundShockwave
// clips at Bowser's feet
void kingAddShockwave(float x, float y)
{
	addWave(x + 10, y, 1);
	addWave(x - 10, y, -1);
	addShock(x, y);
}

void kingUpdate(Mario *m, const MarioInput *in)
{
	shockwaves(m);
	// both clips play until frame 81, which removes them
	for (int i = 0; i < MAX_SHOCKS; i++)
		if (shocks[i].frame && ++shocks[i].frame > SHOCK_FRAMES)
			shocks[i].frame = 0;
	if (!k.present)
		return;
	switch (k.phase) {
	case WAITING: {
		float box[4], feet[4];
		part(1.4299f, 0.2651f, 48.9f, 10.45f, box);
		if (marioFeetBox(m, &feet[0], &feet[1], &feet[2], &feet[3]) && boxes(box, feet) && m->action == ACT_NONE && !m->air) {
			k.phase = TALKING;
			k.talk = 0;
			m->facing = 1;
			game.playpause = true;
		}
		break;
	}
	case TALKING:
		m->stunTime = 2; // "bosscinema"
		m->xspeed = 0;
		if (k.talk == 0) {
			musicStop();
			signsPlayMessage("Mario... I remember you... You can't grab me and throw me this time, so I'll destroy you with my bombs!!");
			k.attack = true;
			k.attackFrame = K_TURN; // clip.gotoAndStop(5): he turns around while talking
			k.talk = 1;
			k.talkCount = 0;
		} else if (k.talk == 1) {
			if (in->pound && ++k.talkCount > 5) {
				signsStopMessage();
				k.talk = 2;
				k.talkCount = 0;
			} else if (!in->pound) {
				k.talkCount++;
			}
		} else if (++k.talkCount > 5) {
			game.playpause = false;
			musicPlay(MUSIC_BOSS_INTRO, MUSIC_BOSS);
			edgesSetFrame(2); // the arena: Edge and CamEdge go to frame 2
			k.phase = FIGHTING;
			k.attack = false;
			k.frame = K_IDLE;
		}
		break;
	case FIGHTING:
		fight(m);
		break;
	case DYING:
		if (k.clipStopped) {
			game.playpause = true;
			m->stunTime = 2;
			if (k.talk == 0) {
				musicStop();
				signsPlayMessage("Next...time...I'll...be...stronger...........");
				k.talk = 1;
				k.talkCount = 0;
			} else if (k.talk == 1) {
				if (in->pound && ++k.talkCount > 5) {
					signsStopMessage();
					k.talk = 2;
					k.talkCount = 0;
				} else if (!in->pound) {
					k.talkCount++;
				}
			} else if (++k.talkCount > 5) {
				k.clipStopped = false; // play(): he blows up
				sfxPlay(SFX_EXPLODE9);
			}
		}
		break;
	case GONE:
		break;
	}
	// placing the shape turns it back on: his body stops being ground once he falls
	if (k.phase != DYING && k.phase != GONE)
		colPlaceShape(k.ground, k.x, k.y, 0, 1, 1);
	clip(m);
}

static void drawFrame(int idx, float x, float y)
{
	const ObjectFrame *of = &king_frames[idx];
	C2D_SpriteSheet sheet = sheets[idx >= KING_SPLIT];
	if (!sheet)
		return;
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, of->f.image);
	bool mirror = k.xscale < 0;
	C2D_DrawParams p = {
		{ x, y, mirror ? -of->w : of->w, of->h },
		{ mirror ? of->w + of->f.x : -of->f.x, -of->f.y },
		0.5f,
		0,
	};
	C2D_DrawImage(img, &p, NULL);
}

void kingDraw(float camX, float camY)
{
	if (!k.present || (k.phase == GONE && k.clipFrame >= 66))
		return;
	float x = floorf(k.x + originX - camX), y = floorf(k.y + originY - camY);
	if (viewOutside(x, y, 100, 100, 100, 100))
		return;
	// "King Bomb-omb Clip" at (-9, -29.95), then each clip's place in it
	float cx = -9, cy = -29.95f;
	int f = k.clipFrame;
	const u16 *anim;
	switch (k.phase == DYING || k.phase == GONE ? K_HURT : k.shown) {
	case K_WALK:  anim = king_anim_walk;  cx += -10.55f; cy += 20.4f; f %= 36; break;
	case K_THROW: anim = king_anim_throw; cx += 7; cy += 27.95f; f = f > 44 ? 44 : f; break;
	case K_GRAB:  anim = king_anim_grab;  cx += 8; cy += 27; f = f > 90 ? 90 : f; break;
	case K_TURN:  anim = king_anim_turn;  cx += 9; f = f > 8 ? 8 : f; break;
	case K_JUMP:  anim = king_anim_jump;  cx += 8.5f; cy += 0.45f; f = f > 13 ? 13 : f; break;
	case K_HURT:  anim = king_anim_hurt;  cx += 8; cy += -1.05f; f = f > 66 ? 66 : f; break;
	default:      anim = king_anim_idle;  cx += 10; cy += -0.05f; f = 0; break;
	}
	drawFrame(anim[f], x + cx * k.xscale, y + cy);
}

bool kingFighting(void)
{
	return k.present && (k.phase == FIGHTING || k.phase == DYING);
}

const char *kingStatus(void)
{
	if (!k.present)
		return tr(game.kingBombDefeated ? "beaten" : "not in this room");
	if (!sheets[0] || !sheets[1])
	{
		static char buf[48];
		snprintf(buf, sizeof buf, tr("\x1b[31mno gfx %d%d, %.1f MB\x1b[0m"), sheets[0] != NULL, sheets[1] != NULL,
		         loadFree / 1048576.0f);
		return buf;
	}
	static const char *phases[] = { "waiting", "talking", "fighting", "dying", "gone" };
	return tr(phases[k.phase]);
}

bool kingPosition(float *x, float *y)
{
	*x = k.x;
	*y = k.y;
	return k.present;
}

// a quad between two columns of the ring, white at the frame's alpha
void kingDrawShockwaves(bool front, float camX, float camY)
{
	for (int i = 0; i < MAX_SHOCKS; i++) {
		if (!shocks[i].frame)
			continue;
		const ShockFrame *f = &shock_frames[front][shocks[i].frame - 1];
		if (!f->alpha || f->n < 2)
			continue;
		u32 col = C2D_Color32(255, 255, 255, f->alpha);
		float ox = floorf(shocks[i].x + originX - camX), oy = floorf(shocks[i].y + originY - camY);
		for (int c = 0; c + 1 < f->n; c++) {
			float x0 = ox + f->x0 + c * SHOCK_STEP, x1 = x0 + SHOCK_STEP;
			if (x1 < 0 || x0 > viewW)
				continue;
			const s8 *a = shock_spans[f->at + c], *b = shock_spans[f->at + c + 1];
			if (a[0] == a[1] && b[0] == b[1])
				continue;
			float a0 = oy + a[0] * 0.5f, a1 = oy + a[1] * 0.5f, b0 = oy + b[0] * 0.5f, b1 = oy + b[1] * 0.5f;
			C2D_DrawTriangle(x0, a0, col, x1, b0, col, x0, a1, col, 0.5f);
			C2D_DrawTriangle(x1, b0, col, x1, b1, col, x0, a1, col, 0.5f);
		}
	}
}
