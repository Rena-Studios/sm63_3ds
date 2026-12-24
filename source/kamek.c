// 9-08 "Kamek's Castle": see kamek.h. Places are those of the ActionScript code
// (the room's origin at 0, 0, where BackGFX and FrontGFX are).

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "kamek.h"
#include "anim.h"
#include "camera.h"
#include "cinema.h"
#include "coins.h"
#include "collision.h"
#include "enemies.h"
#include "game.h"
#include "lavaland.h"
#include "music.h"
#include "params.h"
#include "path_table.h"
#include "sfx.h"
#include "trap.h"
#include "world.h"
#include "kamek_sprites.h"
#include "kamekintro_anim.h"
#include "kamekair_anim.h"
#include "kameksummon_anim.h"
#include "kamektalk_anim.h"
#include "kamekground_anim.h"
#include "kamekpipe_anim.h"
#include "kamekgoomboss_anim.h"
#include "gbwalk_anim.h"
#include "gbsuper_anim.h"
#include "gbjump_anim.h"
#include "gbhurt_anim.h"
#include "gbdead_anim.h"
#include "edges.h"
#include "hints.h"

#define DEG ((float)M_PI / 180)
#define FRAMERATE 32

static bool on;
static bool garden; // 9-07 ("Peach's Garden") rather than 9-08
static bool clown;  // 8-12: only the triangles the Clown Car throws (clowncar.c)
static const Room *room;
static int originX, originY;
static C2D_SpriteSheet sheet, introSheet, airSheet, summonSheet;
// 9-07's: Kamek talking, on the ground, summoning a pipe, the Goomboss; the Goomboss's clips
enum { GS_TALK, GS_GROUND, GS_PIPE, GS_GOOMBOSS, GS_WALK, GS_SUPER, GS_JUMP, GS_HURT, GS_DEAD, GS_COUNT };
static C2D_SpriteSheet gSheets[GS_COUNT];
static const char *const gSheetNames[GS_COUNT] = {
	"romfs:/gfx/kamektalk.t3x", "romfs:/gfx/kamekground.t3x", "romfs:/gfx/kamekpipe.t3x", "romfs:/gfx/kamekgoomboss.t3x",
	"romfs:/gfx/gbwalk.t3x", "romfs:/gfx/gbsuper.t3x", "romfs:/gfx/gbjump.t3x", "romfs:/gfx/gbhurt.t3x", "romfs:/gfx/gbdead.t3x"};

static float frand(void)
{
	return rand() / (RAND_MAX + 1.0f);
}

static int rnd(int n) // random(n)
{
	return rand() % n;
}

static bool boxes(const float a[4], const float b[4])
{
	return a[0] <= b[2] && a[2] >= b[0] && a[1] <= b[3] && a[3] >= b[1];
}

// ---------- "8-1 Bobbing PL" / "8-1 Bobbing Pole" ----------
// The picture (BackGFX) and the ground (Platforms) are two instances with their
// own code: _rotation += rotspeed, and rotspeed changes sign once count >
// flip (the ground of 9-08's pole turns faster than its picture). Inside the
// clip a group bobs up and down (a tween of 180 or 200 frames that loops).
// The picture carries Mario: while hitTest(Char._x, Char._y + 3, true) on it,
// Char._x += diffx (how far a point of his distance from the pivot moves with
// the turn: sin(_rotation) * distance), xspeed -= diffx when he lands on it
// and += diffx when he leaves it.
#define MAX_BOBS 6
typedef struct {
	bool pole, ground;
	float x, y, sx, sy, rot, rotspeed;
	int count, flip, frame;
	int shape;          // the ground, or the picture's own shape for hitTest (off)
	bool landedon, first;
	float oldx;
} Bob;
static Bob bobs[MAX_BOBS];
static int bobCount;

static void bobPlace(Bob *b)
{
	const s8 *o = b->pole ? kamek_bob_pole[b->frame] : kamek_bob_pl[b->frame];
	float ox = o[0] / 4.0f * b->sx, oy = o[1] / 4.0f * b->sy, r = b->rot * DEG;
	colPlaceShape(b->shape, b->x + ox * cosf(r) - oy * sinf(r), b->y + ox * sinf(r) + oy * cosf(r), b->rot, b->sx, b->sy);
}

static void addBob(const RoomEntity *e)
{
	if (bobCount >= MAX_BOBS)
		return;
	Bob *b = &bobs[bobCount++];
	memset(b, 0, sizeof *b);
	b->pole = e->kind == ENT_BOBBING_POLE;
	b->ground = paramIs(e->text, "ground", "true", false);
	b->x = e->x - originX;
	b->y = e->y - originY;
	float a = e->m[0], bb = e->m[1], c = e->m[2], d = e->m[3];
	if (!a && !bb && !c && !d)
		a = d = 1;
	b->sx = hypotf(a, bb);
	b->sy = (a * d - bb * c) / b->sx;
	b->rot = atan2f(bb, a) / DEG;
	b->rotspeed = paramNum(e->text, "rotspeed", 0.03f);
	b->flip = (int)paramNum(e->text, "flip", 260);
	b->first = true;
	b->shape = colAddShape(b->pole ? &kamek_mask_pole : &kamek_mask_pl, false);
	if (!b->ground)
		colEnableShape(b->shape, false);
	bobPlace(b);
}

static void bobUpdate(Bob *b, Mario *m)
{
	b->rot += b->rotspeed;
	if (++b->count > b->flip) {
		b->rotspeed = -b->rotspeed;
		b->count = 0;
	}
	b->frame = (b->frame + 1) % (b->pole ? KAMEK_POLE_FRAMES : KAMEK_PL_FRAMES);
	bobPlace(b);
	if (b->ground)
		return;
	float dx = b->x - m->x, dy = b->y - m->y;
	float distance = sqrtf(dx * dx + dy * dy);
	float newx = sinf(b->rot * DEG) * distance;
	float diffx = b->first ? 0 : newx - b->oldx; // (undefined on its first frame)
	b->first = false;
	b->oldx = newx;
	// Char.diffY is undefined: only x moves
	if (colShapeHit(b->shape, m->x, m->y + 3)) {
		m->x += diffx;
		if (!b->landedon)
			m->xspeed -= diffx;
		b->landedon = true;
	} else {
		if (b->landedon)
			m->xspeed += diffx;
		b->landedon = false;
	}
}

// ---------- KamekTriangleAttack ----------
enum { T_FLY, T_SMALL, T_GROUND, T_GOOMBA, T_BOBOMB };
#define MAX_TRIS 24
typedef struct {
	bool on;
	int state, type;    // type: what it becomes (T_SMALL, T_GOOMBA, T_BOBOMB)
	float x, y, xspeed, yspeed, rot, rotspeed;
	int count, timer;
	bool explode;
} Tri;
static Tri tris[MAX_TRIS];
static float kamekMarioX, kamekMarioY; // Char._x, _y

static void addTri(float x, float y, float xspeed, float yspeed, int type)
{
	Tri *t = NULL;
	for (int i = 0; i < MAX_TRIS && !t; i++)
		if (!tris[i].on)
			t = &tris[i];
	if (!t)
		return;
	memset(t, 0, sizeof *t);
	t->on = true;
	t->type = type;
	t->x = x;
	t->y = y;
	t->rotspeed = rnd(2) == 1 ? frand() * 8 + 12 : frand() * -8 - 12;
	t->timer = FRAMERATE * 3;
	if (xspeed == 0 && yspeed == 0) {
		// aimed at Mario
		float speed = 4 + frand() * 3;
		float r = atan2f(kamekMarioY - y, kamekMarioX - x);
		xspeed = cosf(r) * speed;
		yspeed = sinf(r) * speed;
	}
	t->xspeed = xspeed;
	t->yspeed = yspeed;
}

// the body of the explosions' clips (bowser.c): a Lineless Movieclip (56.5 x
// 56.5, its bottom middle at 0, 0) scaled a x d at (tx, ty)
static const float smallBody[4] = {0.619f, 0.620f, 0, 18.4f};
static const float groundBody[10][4] = {
	{0.531f, 0.354f, -2, 10.15f}, {0}, {0.619f, 0.531f, -1, 10.15f}, {0}, {0.566f, 0.708f, -1, 8.15f}, {0},
	{0.566f, 0.796f, -1, 9.65f}, {0.566f, 0.796f, -1, 9.65f}, {0.566f, 0.796f, -1, 9.65f}, {0.566f, 0.796f, -1, 9.65f}};

static bool explosionHits(const Mario *m, const float *body, float x, float y)
{
	if (!body || body[0] == 0)
		return false;
	float box[4] = {x + body[2] - 28.25f * body[0], y + body[3] - 56.5f * body[1], x + body[2] + 28.25f * body[0], y + body[3]};
	float mb[4];
	return marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(box, mb);
}

static void triBecome(Tri *t)
{
	// gotoAndStop(explodetype): "small" becomes "ground" against a wall
	int s = t->type;
	if (s == T_SMALL && t->explode)
		s = T_GROUND;
	t->state = s;
	t->count = 0;
	if (s == T_SMALL) {
		enemiesAddHurtBox(t->x, t->y, 0.35f, 0.35f, 10);
		sfxPlay(SFX_EXPLOSION);
	} else if (s == T_GROUND) {
		enemiesAddHurtBox(t->x, t->y - 20, 0.35f, 0.5f, 8);
		sfxPlay(SFX_EXPLOSION);
	} else {
		// "GoombaCode" / "BombombCode" attached to BackGFX, battleArena
		enemiesSpawnArena(s == T_GOOMBA ? ENT_GOOMBA : ENT_BOBOMB, t->x, t->y);
	}
}

static void triUpdate(Tri *t, Mario *m)
{
	if (t->state != T_FLY) {
		// the explosion hurts Mario while its clip's body touches him; gone after 20
		// frames (the smoke of a Goomba or Bob-omb after 37)
		float side = m->x > t->x ? 1 : -1;
		if (t->state == T_SMALL && t->count < 12 && explosionHits(m, smallBody, t->x, t->y))
			marioHit(m, 1, 90, -3, 5 * side, 7, HIT_VOICE, false);
		if (t->state == T_GROUND && t->count < 10) {
			float r = t->rot * DEG, ex = t->x + 8 * sinf(r), ey = t->y - 8 * cosf(r);
			if (explosionHits(m, groundBody[t->count], ex, ey))
				marioHit(m, 2, 90, -7, 5 * side, 10, SFX_SQUISH, true);
		}
		t->count++;
		if (t->count > ((t->state == T_GOOMBA || t->state == T_BOBOMB) ? 37 : 20))
			t->on = false;
		return;
	}
	t->rot += t->rotspeed;
	t->x += t->xspeed;
	t->y += t->yspeed;
	// its body: a Lineless Movieclip at 10.6 % (6 x 6), 3 pixels down
	float body[4] = {t->x - 3, t->y + 3.05f - 6, t->x + 3, t->y + 3.05f}, mb[4];
	if (marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(body, mb)) {
		t->rot = 0;
		triBecome(t);
		return;
	}
	for (int n = 0; n < 200 && colSolid(t->x, t->y + 5); n++) {
		t->y--;
		t->explode = true;
		t->rot = 0;
	}
	for (int n = 0; n < 200 && colSolid(t->x, t->y - 5); n++) {
		t->y++;
		t->explode = true;
		t->rot = 180;
	}
	for (int n = 0; n < 200 && colSolid(t->x + 5, t->y); n++) {
		t->x--;
		t->explode = true;
		t->rot = -90;
	}
	for (int n = 0; n < 200 && colSolid(t->x - 5, t->y); n++) {
		t->x++;
		t->explode = true;
		t->rot = 90;
	}
	if (++t->count > t->timer || t->explode)
		triBecome(t);
}

// ---------- the pipes of FrontGFX's frame 3 (9-08) / frames 2-3 (9-07) ----------
// "9-07 Warp Pipe Animation+Code" drops a Goomba (battleArena) now and then:
// frame 32 attaches it, 36 picks a wait of random(30) + 45, 39 counts it
// (while playpause is off) and goes back to 19. In 9-08 the two of them are
// not seen (alpha 0); 9-07's come out of the walls, and wait 90 + random(20)
// more while the Goomboss fights (BackGFX on frame 5), and stop once it's
// beaten (frame 6).
static const float pipeAt[2][2] = {{943.4f, -441.1f}, {673.4f, -441.1f}};
static const float gardenPipeAt[2][2] = {{993.45f, -39.6f}, {364.55f, -28.05f}}; // the second one flipped
static struct {
	bool on, stopped;
	int frame, count, wait;
} pipes[2];
static bool pipesOn;
static int onscreen; // _root.Course.BackGFX.onscreencount
static int gBack = 3, gFront = 1; // 9-07: BackGFX's and FrontGFX's frame (1-based)

static void pipeUpdate(int i)
{
	if (game.playpause || pipes[i].stopped)
		return; // stop()
	int f = ++pipes[i].frame;
	if (f == 32) {
		const float *at = garden ? gardenPipeAt[i] : pipeAt[i];
		enemiesSpawnArena(ENT_GOOMBA, at[0], at[1]);
		onscreen++;
	} else if (f == 36) {
		pipes[i].count = 0;
		pipes[i].wait = rnd(30) + 45;
		if (garden && gBack == 5)
			pipes[i].wait += 90 + rnd(20);
	} else if (f >= 39) {
		pipes[i].frame = 38; // prevFrame()
		if (garden && gBack >= 6) {
			pipes[i].frame = 39;
			pipes[i].stopped = true;
		} else if (++pipes[i].count > pipes[i].wait) {
			pipes[i].frame = 18; // gotoAndPlay("restart"): 19 next
		}
	}
}

// ---------- the room's layers ----------
static int backFrame, frontFrame;   // BackGFX's and FrontGFX's frame (gotoAndStop(n + 1))
static int ceilRect = -1, wallRect = -1; // Platforms' frame 2: the top closed
// "9-08 CamEdge Wall": two in CamEdge, one in Lava; each moves 0.5 a frame
// (while the game isn't paused) until it has gone 1400
#define WALL_W 228
#define WALL_TOP (-435.9f)
#define WALL_H 594
static bool walls;
static float wallMove;

static void setBack(int f)
{
	if (f <= backFrame)
		return;
	for (int n = backFrame + 1; n <= f; n++) {
		lavalandAddFrame(room, n);
		trapAddFrame(room, n);
	}
	backFrame = f;
}

static void setFront(int f)
{
	if (f == frontFrame)
		return;
	frontFrame = f;
	trapFrontFrame(room, f);
	pipesOn = f == 2;
	memset(pipes, 0, sizeof pipes);
	pipes[0].on = pipes[1].on = pipesOn;
}

static void startWalls(bool done)
{
	walls = true;
	wallMove = done ? 1400 : 0;
}

static float wallX(int i) // 0, 1: CamEdge, 2: Lava
{
	static const float x0[3] = {-1039.15f, -353.15f, -1099.15f};
	return x0[i] + fminf(wallMove, 1400);
}

// ---------- Mario flung in: "9-08 Flight Path" (at -600, 0) ----------
#define FLIGHT_X (-600.0f)
static int fp;             // its frame, -1: at its end
static bool fpHold;        // Controll = false
static bool fpWaiting;     // frame 66: until Mario lands
static float pathOldX, pathOldY, pathDiffX, pathDiffY;

// ---------- Kamek ("9-08 Kamek" at 803.3, -278.65 in BackGFX) ----------
static int kf;             // its frame
static bool kPlaying;
static float kx, ky;
static bool zLast;
static float counter;      // frame 47: Camspeed = 7 - counter
static int count;          // the fight: Kamek's count
static int nextMode;       // 0, 1 after NextMode(), 2 once it has summoned
// the air attack clip
static int air;            // its frame
static int airCount, airWait, randomnum, lastnum;
// "9-08 Kamek Summon Bully"
static int sf, sCount;
static bool sPlaying;
// the camera
static bool camOn;
static float camTX, camTY, camSpeed;
static bool shineShown;

static const struct { float x, y; } target1 = {807.8f, -233.5f}, target2 = {-497.65f, -3.45f},
	target3 = {667.5f, -91.05f}, target4 = {897.25f, 24.6f}, restart1 = {759.5f, 53.2f};

static void camAt(float x, float y, float speed)
{
	camOn = true;
	camTX = x;
	camTY = y;
	camSpeed = speed;
}

// the message box: CinemaMessageFrame and CinemaMessage, true once Z (L) went on
static bool say(int box, const char *text, bool z)
{
	cinemaSetBox(box);
	cinemaSay(text);
	bool go = z && !zLast && cinemaFinished();
	if (go)
		cinemaSay(NULL);
	return go;
}

static const char *kamekText(int f)
{
	switch (f) {
	case 39: return "Kamek: Well, we'll see about that...";
	case 41: return "Koopa: Who's that over there?";
	case 83: return "Kamek:  Gah!! Mario!  What are you doing here!!  You may be Bowser's Enemy and Bowser may now be my Enemy,";
	case 84: return "Kamek: but that does not make you my ally! You will still perish at the might of my Magic!!!";
	}
	return NULL;
}

static void waitAir(int label);

// the frame scripts of the air attack clip; the "box" clips are where Kamek
// throws from (RF())
static const struct { short frame; float x, y; } rfAt[] = {
	{5, -557.45f, -61.6f}, {11, -396.45f, -3.55f}, {17, -239.5f, 3.45f},
	{47, -521.45f, -61.55f}, {53, -337.3f, -41.1f}, {59, -155.45f, -42.45f},
	{83, -526.45f, -50.55f}, {91, -356.45f, -9.55f}, {99, -181.5f, 0.45f}, {104, -104.5f, -5.55f},
	{234, 45.5f, -38.55f}, {239, -59.5f, -15.55f}, {245, -180.45f, -5.55f},
	{284, -8.5f, -56.55f}, {291, -154.45f, -42.55f}, {297, -278.45f, -41.55f},
	{334, 9.5f, -52.55f}, {339, -77.5f, -39.55f}, {345, -184.45f, -35.55f}, {350, -271.45f, -36.55f}};
enum { A_LS1 = 1, A_LS2 = 43, A_LS3 = 77, A_LA1 = 130, A_RS1 = 224, A_RS2 = 276, A_RS3 = 321, A_RA1 = 376,
       A_RWAIT = 476, A_LWAIT = 479 };

static void summon(float X, float Y, int type)
{
	float xs = 0, ys = 0;
	if (type != T_SMALL) {
		// GoombaSummon / BobombSummon: towards Mario in 48 frames, give or take
		xs = -(X - kamekMarioX) / 48 + (type == T_GOOMBA ? frand() * 3 - 1.5f : frand() * 4 - 2);
		ys = -(Y - kamekMarioY) / 48;
		onscreen++;
	}
	addTri(X, Y, xs, ys, type);
}

// 9-07's GoombaSummon / BobombSummon / BombSummon: the speeds they're given
// (none for a bomb: aimed at Mario)
static void gardenSummon(float X, float Y, float xs, float ys, int type)
{
	if (type != T_SMALL)
		onscreen++;
	addTri(X, Y, xs, ys, type);
}

static void airRF(float bx, float by)
{
	randomnum = rnd(5);
	float X = kx + bx, Y = ky + by;
	int type = randomnum <= 1 ? T_GOOMBA : randomnum <= 3 ? T_BOBOMB : T_SMALL;
	if (garden) {
		float xs = 0, ys = 0;
		if (type != T_SMALL) {
			xs = -2 - frand() * 5;
			ys = 3 + frand() * 7;
		}
		gardenSummon(X, Y, xs, ys, type);
		return;
	}
	summon(X, Y, type);
}

static void blueCoin(void) // 9-07's BlueCoinSummon()
{
	int x = 425 + rnd(500);
	coinsDropBlue(x, -300 - rnd(50));
}

static void airBombs(void)
{
	// "ExplodeBomb-ombCode" attached to BackGFX: lit Bob-ombs falling in
	for (int i = 0; i < rnd(2) + 2; i++)
		enemiesSpawnBomb(425 + rnd(500), -300 - rnd(50), frand() * 6 - 3, frand() * 4 - 2);
	for (int i = 0; i < 2; i++)
		enemiesSpawnBomb(kamekMarioX + frand() * 6 - 3, -300 - rnd(50), frand() * 6 - 3, frand() * 4 - 2);
}

static bool gardenCheck(void);
static void gardenNext(void);

static bool checkNextMode(void)
{
	if (garden)
		return gardenCheck();
	return count >= (nextMode == 0 ? 2400 : 3000);
}

static void doNextMode(void)
{
	if (garden) {
		gardenNext();
	} else if (nextMode == 0) {
		setFront(1);
		setBack(1);
		nextMode = 1;
	} else if (nextMode == 1) {
		// "Summon Giant Bully": nextFrame()
		nextMode = 2;
		kf = 143;
		kx = 803.3f + 70;
		ky = -278.6f + 140;
		setFront(0);
		sf = 0;
		sCount = 0;
		sPlaying = false;
	}
}

static void waitAir(int label)
{
	air = label;
	airCount = 0;
	airWait = 15 + rnd(9) + (onscreen - enemiesArenaDefeated()) * 2;
}

static void airScripts(int f)
{
	for (unsigned i = 0; i < sizeof rfAt / sizeof rfAt[0]; i++)
		if (rfAt[i].frame == f)
			airRF(rfAt[i].x, rfAt[i].y);
	if (f == 178 || f == 425)
		airBombs();
	if ((f == 204 || f == 453) && garden)
		blueCoin();
	else if (f == 204 || f == 453) // BlueCoinSummon()
		coinsDropBlue(kamekMarioX + rnd(500) - 250, -300 - rnd(50));
	if (f == 42 || f == 76 || f == 129 || f == 223)
		waitAir(A_RWAIT);
	else if (f == 275 || f == 320 || f == 375 || f == 475)
		waitAir(A_LWAIT);
}

static void airUpdate(void)
{
	if (air == A_RWAIT + 2 || air == A_LWAIT + 2) {
		// prevFrame(); count++ until the wait is over: the next attack
		if (++airCount > airWait) {
			bool right = air == A_RWAIT + 2;
			lastnum = randomnum;
			randomnum = rnd(4);
			if (lastnum == randomnum)
				randomnum = rnd(3);
			static const int r[4] = {A_RS1, A_RS2, A_RS3, A_RA1}, l[4] = {A_LS1, A_LS2, A_LS3, A_LA1};
			air = right ? r[randomnum] : l[randomnum];
			airScripts(air);
			if (checkNextMode())
				doNextMode();
		}
		return;
	}
	air++;
	if (air >= KAMEKAIR_FRAMES)
		air = KAMEKAIR_FRAMES - 1;
	airScripts(air);
}

// "9-08 Kamek Summon Bully"
static void summonUpdate(Mario *m, bool z)
{
	if (!sPlaying) {
		// frame 0: once Mario is on the ground for 3 seconds, out of any message
		if (!m->air && sCount++ > 32 * 3 && !game.playpause) {
			sPlaying = true;
			m->yspeed = m->xspeed = 0;
			m->action = ACT_CINEMA;
		} else {
			return;
		}
	} else if (sf == 40) {
		camAt(target3.x, target3.y, 1);
		game.playpause = true;
		if (!say(2, "Kamek: I've wasted enough time here. So I'll leave you trapped here with my Big Bully!", z))
			return;
		sf++;
	} else if (sf < KAMEKSUMMON_FRAMES - 1) {
		sf++;
	} else {
		return;
	}
	if (sf < 64)
		camAt(target3.x, target3.y, 1);
	else
		camAt(target4.x, target4.y, 1);
	game.playpause = true;
	if (sf == 1) {
		// the checkpoint: StartClip goes to restart1
		worldSetEntry(restart1.x, restart1.y);
		game.bossCheckpoint = true;
	} else if (sf == 38) {
		m->yspeed = m->xspeed = 0;
		m->action = ACT_CINEMA;
	} else if (sf == 245) {
		musicStop(); // StopBGsong(); StartBoss64Music()
		musicPlay(MUSIC_BOSS_INTRO, MUSIC_BOSS);
	} else if (sf == KAMEKSUMMON_FRAMES - 1) {
		m->action = ACT_NONE;
		game.playpause = false;
		camOn = false;
		setBack(2);
		setFront(2);
	}
}

// "9-08 Kamek", frames 1 to 141: the film
static void kamekFilm(Mario *m, bool z)
{
	const char *text = kamekText(kf);
	if (text) {
		camAt(target1.x, target1.y, 10);
		if (!say(kf == 41 ? 4 : 2, text, z))
			return;
	}
	kf++;
	if (kf == 24)
		kf = 37; // gotoAndPlay("skip")
	if (kf <= 46 || kf >= 83)
		camAt(target1.x, target1.y, 10);
	if (kf == 47)
		counter = 0;
	if (kf >= 47 && kf <= 78) {
		counter = fminf(counter + 0.3f, 5);
		camAt(target2.x, target2.y, 7 - counter);
	} else if (kf >= 79 && kf <= 82) {
		camAt(target1.x, target1.y, 1);
	}
	if (kf >= 89 && kf <= 111)
		game.playpause = true;
	if (kf == 112) {
		// Char.attack = false; playpause = false; the clip plays on its own
		m->action = ACT_NONE;
		game.playpause = false;
		camOn = false;
	}
	if (kf == 116)
		musicPlay("romfs:/music/supermariogalaxypurplecoin_intro.ogg", "romfs:/music/supermariogalaxypurplecoin_repeat.ogg");
	if (kf == 133) {
		// CamEdge, Lava and Platforms on their frame 2
		startWalls(false);
		ceilRect = colAddRect(-945, -535, 238, -470);
		wallRect = colAddRect(-945, -535, -888, -275);
	}
	if (kf == 142) {
		// stop(); _y += 200; _x = -600; the air attacks start ("Lwait")
		kPlaying = false;
		ky += 200;
		kx = -600;
		count = 0;
		air = 0;
		waitAir(A_LWAIT);
	}
}

// ---------- 9-07, "Peach's Garden" ----------
// "9-07 Kamek Graphics" (KG, at 912, -87 in BackGFX): frame 0 waits for Mario
// on the "box" in front of Kamek, frames 1-12 talk (CamEdge, Platforms and
// BackGFX close the garden), then the labels: m1 (attacks from the ground),
// m2 / m4 / m6 (the air attacks, as in 9-08), m3 / m5 (a pipe summoned on the
// right, then one on the left: FrontGFX.nextFrame()), m7 (the Goomboss
// summoned: the checkpoint). NextMode() goes on once _parent.defeatedcount
// (enemiesArenaDefeated()) is at least 8, then past 20, 30 and 45.
#define KG_X 912.0f
#define KG_Y (-87.0f)
enum { GK_M1 = 13, GK_M2, GK_M3, GK_M4, GK_M5, GK_M6, GK_M7 };
static int gk, gkCount, gStage;
static bool gkGo;
static bool sideR;               // _parent.side == "R"
static int gf, gfCount, gfWait;  // "9-07 Kamek Ground Attack Animations"
static int pf;                   // "9-07 Kamek Summon Warp Pipe"
static bool pPlaying;
static int sg, sgCount;          // "9-07 Kamek Summon Goomboss"
static bool sgPlaying;
static const struct { float x, y; } gTarget1 = {662.05f, -92.5f}, gTarget2 = {931.45f, -53.05f},
	gTarget3 = {387.35f, -73.05f}, gTarget4 = {750.45f, 20.95f}, gRestart1 = {599.95f, 4.1f};
// the Blank Movieclips the clips test Mario against (code coordinates)
static const float kgBox[4] = {649.5f, 60.5f, 1030.5f, 91.4f};      // KG's "box" (feet2)
static const float rBox[4] = {857.7f, -164.45f, 1051.3f, -15.95f};  // the ground clip's Rbox (body)
static const float lBox[4] = {375.8f, -137.4f, 553.2f, 11.1f};      // and Lbox

static void gardenGoto(int label);
static void goombossStart(void);

static void gardenBack(int f)
{
	if (f > gBack)
		gBack = f;
	if (gBack == 5)
		goombossStart();
	if (gBack >= 6)
		game.goombossDefeated = true; // the Shine (stars.c, appear=goomboss)
}

static void gardenFront(int f)
{
	gFront = f;
	pipesOn = true;
	for (int i = 0; i < 2; i++)
		if (f >= 2 + i && !pipes[i].on) {
			memset(&pipes[i], 0, sizeof pipes[i]);
			pipes[i].on = true;
		}
}

// CamEdge, Platforms and BackGFX on their frame 2, 2 and 4: the walls that close
// the garden (and the ceiling gone), the view kept inside it, warp1 gone
static void gardenClose(void)
{
	edgesSetFrame(2);
	if (!game.gardenClosed) {
		// the room's variant "c" (export_rooms.py): Platforms' frame 2 for a mask
		game.gardenClosed = true;
		worldSwapVariant();
		room = worldRoom();
	}
	gardenBack(4);
}

static bool gardenCheck(void)
{
	static const int need[4] = {8, 20, 30, 45};
	return gStage < 4 && enemiesArenaDefeated() >= need[gStage];
}

static void gardenNext(void)
{
	static const int need[4] = {8, 20, 30, 45}, to[4] = {GK_M2, GK_M3, GK_M5, GK_M7};
	if (gStage >= 4)
		return;
	int d = enemiesArenaDefeated();
	if (gStage == 0 ? d < need[0] : d <= need[gStage])
		return;
	gardenGoto(to[gStage]);
	blueCoin();
	gStage++;
}

static void gardenGoto(int label)
{
	gk = label;
	switch (label) {
	case GK_M1:
		gf = 0;
		break;
	case GK_M2: case GK_M4: case GK_M6:
		// the air clip's frame 0: gotoAndPlay("Rwait") or ("Lwait") by _parent.side
		air = 0;
		waitAir(sideR ? A_RWAIT : A_LWAIT);
		break;
	case GK_M3: case GK_M5:
		pf = 0;
		pPlaying = false;
		break;
	case GK_M7:
		sg = sgCount = 0;
		sgPlaying = false;
		break;
	}
}

// "Gah! "+_root.CurrentPlayer+" What are you doing here?!? ..."
#define kamekHello PLAYER_TEXT("Kamek: Gah! ", " What are you doing here?!? You might mess up my Master's plans, so I'll have to kill you now!")

// KG, frames 0-12
static void gardenTalk(Mario *m, bool z)
{
	if (!gkGo) {
		// stop(): onEnterFrame waits for Mario's feet on the box, on the ground, not attacking
		float f[4];
		if (!game.playpause && gkCount++ > 3 && marioFeet2Box(m, &f[0], &f[1], &f[2], &f[3]) && boxes(kgBox, f) &&
		    !m->air && m->yspeed > -3 && m->action == ACT_NONE) {
			gkGo = true;
			cinemaSetBox(2);
			cinemaSay(kamekHello);
			m->yspeed = m->xspeed = 0;
			m->action = ACT_CINEMA;
			game.playpause = true;
			camAt(KG_X, KG_Y, 6); // Camcenter = this
		}
		gkCount = gkCount < 5 ? gkCount : 5;
		return;
	}
	camAt(KG_X, KG_Y, 6);
	game.playpause = true;
	if (gk == 5) {
		// stop() until Z, once the message is all shown
		if (!say(2, kamekHello, z))
			return;
	}
	gk++;
	if (gk == 1)
		gardenClose();
	if (gk < 5) {
		cinemaSetBox(2);
		cinemaSay(kamekHello);
	}
	if (gk == 11) {
		// Mario free, the Purple Coin music, gotoAndStop("m1")
		m->action = ACT_NONE;
		game.playpause = false;
		camOn = false;
		musicPlay("romfs:/music/supermariogalaxypurplecoin_intro.ogg", "romfs:/music/supermariogalaxypurplecoin_repeat.ogg");
		gardenGoto(GK_M1);
	}
}

// the ground clip: RF() / LF() wait, by "Rwait" (237-240) or "Lwait" (241-244)
static void groundWait(bool right)
{
	gfCount = 0;
	gfWait = rnd(5) + 4 + (onscreen - enemiesArenaDefeated()) * 4;
	gf = right ? 237 : 241;
}

static void groundCheck(const Mario *m, bool right)
{
	// prevFrame(); count++: once the wait is over or Mario is close (the box),
	// another attack, or "Rend" / "Lend" once NextMode() can go on
	float mb[4];
	bool hit = marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(right ? rBox : lBox, mb);
	gfCount++;
	if (gfCount <= gfWait && !hit)
		return;
	if (gardenCheck()) {
		gf = right ? 165 : 199;
		return;
	}
	int num = rnd(6);
	if (hit)
		num = 5;
	static const int rl[4] = {1, 18, 36, 62}, ll[4] = {104, 122, 140, 83};
	int k = num <= 1 ? 0 : num <= 3 ? 1 : num == 4 ? 2 : 3;
	gf = right ? rl[k] : ll[k];
}

static void groundScript(Mario *m)
{
	float xs, ys;
	switch (gf) {
	case 13: case 30:
		xs = -4 - frand() * 5;
		ys = 3 + frand() * 7;
		gardenSummon(KG_X - 22, KG_Y - 15, xs, ys, gf == 13 ? T_GOOMBA : T_BOBOMB);
		break;
	case 56:
		gardenSummon(KG_X - 22, KG_Y - 15, 0, 0, T_SMALL);
		break;
	case 117: case 135:
		xs = 2 + frand() * 5;
		ys = 3 + frand() * 7;
		gardenSummon(KG_X - 395, KG_Y + 50, xs, ys, gf == 117 ? T_GOOMBA : T_BOBOMB);
		break;
	case 160:
		gardenSummon(KG_X - 395, KG_Y + 50, 0, 0, T_SMALL);
		break;
	case 17: case 35: case 61: case 103:
		groundWait(true);
		break;
	case 82: case 121: case 139: case 164:
		groundWait(false);
		break;
	case 198:
		sideR = true;
		gardenNext();
		break;
	case 236:
		sideR = false;
		gardenNext();
		break;
	case 240: case 244:
		groundCheck(m, gf == 240);
		break;
	}
}

static void groundUpdate(Mario *m)
{
	if (gf == 240 || gf == 244) {
		groundCheck(m, gf == 240);
		return;
	}
	if (gf < KAMEKGROUND_FRAMES - 1)
		gf++;
	groundScript(m);
}

// m3 / m5: a pipe summoned (FrontGFX.nextFrame() on frame 70), then nextFrame():
// the air attacks again (m4 / m6)
static void pipeSummonUpdate(Mario *m)
{
	bool right = gk == GK_M3;
	if (!pPlaying) {
		// stop() until Mario is on the ground, out of any message
		if (m->air || game.playpause)
			return;
		pPlaying = true;
		m->xspeed = m->yspeed = 0;
		m->action = ACT_CINEMA;
		game.playpause = true;
		camAt(gTarget1.x, gTarget1.y, 6);
		return;
	}
	pf++;
	if (pf < 95) {
		game.playpause = true;
		if (pf < 54)
			camAt(gTarget1.x, gTarget1.y, 6);
		else if (right)
			camAt(gTarget2.x, gTarget2.y, 6);
		else
			camAt(gTarget3.x, gTarget3.y, 6);
	}
	if (pf == 70)
		gardenFront(gFront + 1);
	if (pf == 95) {
		m->action = ACT_NONE;
		game.playpause = false;
		camOn = false;
	}
	if (pf >= KAMEKPIPE_FRAMES - 1)
		gardenGoto(right ? GK_M4 : GK_M6);
}

// m7: "9-07 Kamek Summon Goomboss"
static void goombossSummonUpdate(Mario *m, bool z)
{
	if (!sgPlaying) {
		// frame 0: once Mario is on the ground for 3 seconds, out of any message
		if (!m->air && sgCount++ > 32 * 3 && !game.playpause) {
			sgPlaying = true;
			m->yspeed = m->xspeed = 0;
			m->action = ACT_CINEMA;
			game.playpause = true;
			camAt(gTarget1.x, gTarget1.y, 6);
		}
		return;
	}
	if (sg >= KAMEKGOOMBOSS_FRAMES - 1)
		return;
	game.playpause = true;
	if (sg == 43) {
		camAt(KG_X, KG_Y, 6); // Camcenter = this
		if (!say(2, "Kamek: I've wasted enough time here. So I'll leave you trapped here with my goomba's!", z))
			return;
	}
	sg++;
	camAt(sg < 64 ? gTarget1.x : gTarget4.x, sg < 64 ? gTarget1.y : gTarget4.y, 6);
	if (sg == 1) {
		// the checkpoint: StartClip goes to restart1
		worldSetEntry(gRestart1.x, gRestart1.y);
		game.bossCheckpoint = true;
	} else if (sg == 38) {
		m->yspeed = m->xspeed = 0;
		m->action = ACT_CINEMA;
	} else if (sg == 234) {
		musicStop(); // StopBGsong(); StartBoss64Music()
		musicPlay(MUSIC_BOSS_INTRO, MUSIC_BOSS);
	} else if (sg == KAMEKGOOMBOSS_FRAMES - 1) {
		m->action = ACT_NONE;
		game.playpause = false;
		camOn = false;
		gardenBack(5);
	}
}

// ---------- the Goomboss ("Enemies/Bosses/Goomboss/Goomboss Code") ----------
// Walks at Mario, jumps round when he is behind it, now and then jumps high
// (invincible from then until it has landed and picked something else), falls
// on him; three ground pounds on its head beat it. Its clip's frames: 1 walk
// ("Goomboss Clip"), 2 super jump, 3 jump, 4 hurt, 5 defeated: each a clip
// with its own code, started again when the frame changes.
enum { GB_NONE, GB_RIGHT, GB_LEFT, GB_JUMP, GB_SUPER, GB_FALL, GB_FELL, GB_STOMPED };
#define GB_WIDE 55
#define GB_TALL 70
static struct {
	bool on, dead, air, inv;
	float x, y, xspeed, yspeed, sx, sy; // sx: _xscale / 100 (< 0: turned to the right)
	int hp, action, frame, shown, sub;   // frame: the one asked for; shown: the one on (its clip on sub)
	int num, braincount, superjumptimer, count, county;
	bool walking, go, sound, pulling;    // the clips' own states
	int hcount;
	float tintMul, tintRed, alpha;       // its colour transform; the defeated clip's _alpha
} gb;

static void goombossStart(void)
{
	if (gb.on)
		return;
	memset(&gb, 0, sizeof gb);
	gb.on = true;
	gb.x = 773.35f;
	gb.y = 74.3f;
	gb.xspeed = -5;
	gb.sx = gb.sy = 1;
	gb.frame = gb.shown = 1;
	gb.superjumptimer = 50;
	gb.inv = true;
	gb.hp = 1;
	gb.tintMul = 1;
	gb.alpha = 1;
}

// a Lineless Movieclip (56.5 x 56.5, its bottom middle at 0, 0) at (tx, ty), scaled a x d, in the Goomboss
static void gbBox(float a, float d, float tx, float ty, float out[4])
{
	float x0 = (tx - 28.25f * a) * gb.sx, x1 = (tx + 28.25f * a) * gb.sx;
	out[0] = gb.x + fminf(x0, x1);
	out[2] = gb.x + fmaxf(x0, x1);
	out[1] = gb.y + (ty - 56.5f * d) * gb.sy;
	out[3] = gb.y + ty * gb.sy;
}

static void gbShow(int f) // gotoAndStop(f): a new clip when the frame changes
{
	if (f == gb.shown)
		return;
	gb.shown = f;
	gb.sub = 0;
	gb.walking = gb.go = gb.sound = gb.pulling = false;
}

static void gbPull(Mario *m) // the hurt and defeated clips, frames 1-8: Mario drawn to its head
{
	m->yspeed = 0;
	float Y = gb.y - 48.5f; // count = 50, then -1.5
	m->y += (Y - m->y) / 5;
	m->x += (gb.x - m->x) / 5;
}

// the clip on: its playhead, the scripts of the frames it comes to, its onEnterFrame
static void gbClip(Mario *m)
{
	int f;
	switch (gb.shown) {
	case 1: // walk: plays while clip.play() was called, stops on 0 and 12
		if (gb.walking) {
			gb.sub = (gb.sub + 1) % GBWALK_FRAMES;
			if (gb.sub == 0 || gb.sub == 12)
				gb.walking = false;
		}
		break;
	case 2: // super jump
		if (gb.sub < 22) {
			f = ++gb.sub;
			if (f == 22) {
				gb.inv = true;
				gb.yspeed = -15;
			}
		} else if (gb.sub >= 23 && gb.sub < GBSUPER_FRAMES - 1 && (gb.sub > 23 || gb.go)) {
			gb.sub++;
		}
		if (gb.sub < 22) {
			gb.xspeed = 0;
		} else if (gb.sub == 22) {
			gb.yspeed *= 0.98f;
			if (gb.action == GB_FALL)
				gb.sub = 23; // nextFrame()
		} else if (gb.sub == 23 && !gb.air) {
			gb.go = true;
			if (!gb.sound) {
				sfxPlay(SFX_BOWSER_STEP);
				gb.sound = true;
			}
		}
		break;
	case 3: // jump: turns round at the end
		if (gb.sub < GBJUMP_FRAMES - 1) {
			f = ++gb.sub;
			if (f == 6)
				gb.yspeed = -8;
			if (f == GBJUMP_FRAMES - 1)
				gb.sx = -gb.sx;
		}
		if (gb.sub < 6)
			gb.xspeed *= 0.9f;
		break;
	case 4: // hurt
	case 5: { // defeated
		bool dead = gb.shown == 5;
		int last = dead ? GBDEAD_FRAMES - 1 : GBHURT_FRAMES - 1;
		bool held = game.playpause && gb.sub >= 9 && gb.sub < (dead ? 26 : 27);
		if (gb.sub < last && !held) {
			f = ++gb.sub;
			if (f == 1)
				gb.pulling = !game.playpause;
			else if (f == 8)
				sfxPlay(SFX_LARGE_GOOMBA_DIE);
			else if (f == 9) {
				gb.pulling = false;
				m->yspeed -= 10;
				m->xspeed += gb.sx * 2; // _parent._xscale / 50
			} else if (f == 21 && !dead) {
				blueCoin();
			} else if (f == (dead ? 26 : 27)) {
				gb.hcount = 0;
				if (dead)
					sfxPlay(SFX_EXPLODE9);
			} else if (f == 32 && !dead) {
				gb.hp++;
			} else if (f == last) {
				if (dead) {
					gardenBack(6); // BackGFX.gotoAndStop(6): the Shine
					gb.on = false;
				} else {
					gb.action = GB_NONE;
				}
			}
		}
		if (gb.pulling && gb.sub < 9)
			gbPull(m);
		if ((dead && gb.sub >= 26 && gb.sub < last) || (!dead && gb.sub >= 27 && gb.sub < 32)) {
			// the colour transform: ra = ga = ba = 100 - hp * 10 (- count * 5), rb = hp * 25 + count * 5;
			// it grows (+2 or +3 a frame), and the defeated clip fades
			gb.hcount++;
			gb.tintMul = (100 - gb.hp * 10 - (dead ? gb.hcount * 5 : 0)) / 100.0f;
			gb.tintRed = gb.hp * 25 + gb.hcount * 5;
			float g = dead ? 0.03f : 0.02f;
			gb.sx += gb.sx > 0 ? g : -g;
			gb.sy += g;
			if (dead)
				gb.alpha -= 0.025f;
		}
		break;
	}
	}
}

static void gbStomped(void) // SompedFunction()
{
	if (gb.inv)
		return;
	if (gb.hp < 3) {
		// port: stomped again as the hurt clip ends, it is still on that frame, so
		// gotoAndStop(4) doesn't start the clip again and it would stay there for good, as in
		// the original's code
		if (gb.shown == 4 && gb.sub == GBHURT_FRAMES - 1)
			gbShow(0);
		gb.action = GB_STOMPED;
		gb.frame = 4;
	} else {
		gb.dead = true;
	}
}

static void goombossUpdate(Mario *m)
{
	if (!gb.on)
		return;
	gbClip(m);
	if (!gb.on)
		return;
	if (gb.dead) {
		// the defeated clip, and onEnterFrame = gotoAndStop(5), its feet kept on the ground
		gbShow(5);
		if (colSolid(gb.x, gb.y)) {
			for (int n = 0; n < 300 && colSolid(gb.x, gb.y - 3); n++)
				gb.y--;
		} else {
			gb.y += 3;
		}
		return;
	}
	if (gb.hp == 1)
		hintsSet("Hint: Press Z in the air to ground pound!");
	float marioX = m->x - gb.x;
	float head[4], body[4], f[4], mb[4];
	gbBox(0.354f, 0.212f, 2.5f, -49.5f, head);
	gbBox(0.531f, 0.531f, 3.5f, -5.05f, body);
	bool onHead = marioFeetBox(m, &f[0], &f[1], &f[2], &f[3]) && boxes(head, f);
	if (onHead && m->action == ACT_GROUND && m->yspeed > 0) {
		gbStomped();
	} else if (onHead && m->action != ACT_GROUND) {
		m->yspeed /= 2;
		m->yspeed -= 9;
		m->xspeed -= gb.sx * 2;
	} else if (gb.action != GB_STOMPED && marioBodyBox(m, &mb[0], &mb[1], &mb[2], &mb[3]) && boxes(body, mb)) {
		marioHit(m, 1, 90, -3, marioX > 0 ? 5 : -5, 7, HIT_VOICE, false);
	}
	enemiesAddHurtBox(gb.x, gb.y - 35, 0.30f, 0.40f, 2);
	// the AI
	if (gb.action == GB_NONE && !gb.air) {
		gb.braincount = 0;
		gb.num += rnd(2) + 1;
		if (gb.num > 10)
			gb.num = rnd(3) + 1;
		gb.superjumptimer += rnd(2) + gb.hp;
		if (gb.superjumptimer > 64) {
			gb.superjumptimer = 0;
			gb.num = 10;
		}
		if (gb.num < 9) {
			if (marioX > 0) {
				gb.inv = false;
				if (gb.sx > 0)
					gb.num = 9;
				else
					gb.action = GB_RIGHT;
			}
			if (marioX < 0) {
				gb.inv = false;
				if (gb.sx < 0)
					gb.num = 9;
				else
					gb.action = GB_LEFT;
			}
		}
		if (gb.num == 9) {
			gb.frame = 3;
			gbShow(1); // gotoAndStop(1): the jump starts again
			gb.action = GB_JUMP;
			gb.air = true;
			gb.num++;
		} else if (gb.num == 10) {
			gbShow(1);
			gb.action = GB_SUPER;
			gb.air = true;
			gb.count = gb.county = 0;
			gb.num++;
		}
	}
	if (gb.action == GB_RIGHT || gb.action == GB_LEFT) {
		gb.frame = 1;
		float to = gb.action == GB_RIGHT ? 4 + gb.hp : -(4 + gb.hp);
		gb.xspeed += (to - gb.xspeed) / 7;
		gb.braincount++;
	}
	if (gb.braincount >= 30) {
		gb.braincount = 0;
		gb.action = GB_NONE;
	}
	if (gb.action == GB_SUPER) {
		gb.frame = 2;
		if (gb.y < -450 && gb.count <= 50) {
			gb.y = -450;
			gb.yspeed = 0;
		}
		gb.count++;
		if (gb.count > 85) {
			gb.action = GB_FALL;
			gb.yspeed = fmaxf(gb.yspeed, 10);
		} else if (gb.count > 45) {
			gb.xspeed = fminf(fmaxf(marioX / 5, -4), 4);
			if (marioX > 3)
				gb.xspeed += 1.5f;
			if (marioX < -3)
				gb.xspeed -= 1.5f;
		}
	} else if (gb.action == GB_FELL) {
		if (++gb.county > 20) {
			gb.county = 0;
			gb.action = GB_NONE;
		}
	}
	// the ground (Platforms.hitTest at its feet)
	if (colSolid(gb.x, gb.y)) {
		if (gb.air && gb.yspeed > 0 && gb.action != GB_FALL && gb.action != GB_STOMPED)
			gb.action = GB_NONE;
		else if (gb.action == GB_FALL)
			gb.action = GB_FELL;
		gb.yspeed = fminf(gb.yspeed, 0);
		gb.air = false;
	} else {
		gb.air = true;
	}
	if (gb.air && gb.action != GB_SUPER)
		gb.yspeed++;
	// walls
	if (gb.yspeed > -3)
		for (int n = 0; n < 300 && colSolid(gb.x, gb.y + 3) && !colSolid(gb.x, gb.y - 3); n++)
			gb.y++;
	for (int n = 0; n < 300 && colSolid(gb.x, gb.y - 3); n++)
		gb.y--;
	for (int n = 0; n < 300 && colSolid(gb.x - GB_WIDE / 2.0f, gb.y - GB_TALL / 2.0f); n++) {
		gb.x++;
		gb.xspeed = fmaxf(gb.xspeed, -gb.xspeed * 0.7f);
	}
	for (int n = 0; n < 300 && colSolid(gb.x + GB_WIDE / 2.0f, gb.y - GB_TALL / 2.0f); n++) {
		gb.x--;
		gb.xspeed = fminf(gb.xspeed, -gb.xspeed * 0.7f);
	}
	gb.yspeed = fminf(gb.yspeed, 15);
	gb.x += gb.xspeed;
	gb.y += gb.yspeed;
	gbShow(gb.dead ? 5 : gb.frame);
	if (gb.shown == 1 && fabsf(gb.xspeed) > 1)
		gb.walking = true; // clip.play()
	gb.xspeed *= 0.9f;
}

// once per tick in 9-07
static void gardenUpdate(Mario *m, bool z)
{
	if (gk <= 12)
		gardenTalk(m, z);
	else if (gk == GK_M1)
		groundUpdate(m);
	else if (gk == GK_M2 || gk == GK_M4 || gk == GK_M6)
		airUpdate();
	else if (gk == GK_M3 || gk == GK_M5)
		pipeSummonUpdate(m);
	else if (gk == GK_M7)
		goombossSummonUpdate(m, z);
	if (gk > 0 && gk < 11 && gkGo)
		m->action = ACT_CINEMA; // "bosscinema" while Kamek talks
	goombossUpdate(m);
}

static void gardenInit(void)
{
	kx = KG_X;
	ky = KG_Y;
	gk = gkCount = gStage = 0;
	gkGo = false;
	sideR = true;
	fp = -1;
	fpHold = fpWaiting = false;
	kf = 0;
	kPlaying = false;
	gf = gfCount = gfWait = 0;
	pf = 0;
	pPlaying = false;
	sg = sgCount = 0;
	sgPlaying = false;
	gBack = 3;
	gFront = 1;
	memset(&gb, 0, sizeof gb);
	game.goombossDefeated = false;
	edgesSetFrame(1);
	if (!game.bossCheckpoint && game.gardenClosed) {
		// restarted before the checkpoint: Platforms back on frame 1
		game.gardenClosed = false;
		worldSwapVariant();
		room = worldRoom();
	}
	if (game.bossCheckpoint) {
		// KG's frame 0: gotoAndStop("m7"); CamEdge and Platforms on frame 2,
		// BackGFX on 4, FrontGFX on 3 (both pipes)
		gardenClose();
		gardenFront(3);
		gStage = 4;
		gardenGoto(GK_M7);
	}
}

// ---------- the room ----------

bool kamekInit(const Room *r)
{
	garden = !strcmp(r->id, "9-07");
	clown = !strcmp(r->id, "8-12");
	on = garden || clown || !strcmp(r->id, "9-08");
	room = r;
	bobCount = 0;
	memset(tris, 0, sizeof tris);
	walls = false;
	colSetLavaRect(false, 0, 0, 0, 0);
	camOn = false;
	if (!on) {
		kamekExit();
		return true;
	}
	originX = r->origin_x;
	originY = r->origin_y;
	if (clown) {
		if (!sheet)
			sheet = C2D_SpriteSheetLoad("romfs:/gfx/kamek.t3x");
		return sheet != NULL;
	}
	if (garden) {
		pipesOn = false;
		memset(pipes, 0, sizeof pipes);
		onscreen = 0;
		zLast = false;
		gardenInit();
		if (!sheet)
			sheet = C2D_SpriteSheetLoad("romfs:/gfx/kamek.t3x");
		if (!airSheet)
			airSheet = C2D_SpriteSheetLoad("romfs:/gfx/kamekair.t3x");
		bool ok = sheet && airSheet;
		for (int i = 0; i < GS_COUNT; i++) {
			if (!gSheets[i])
				gSheets[i] = C2D_SpriteSheetLoad(gSheetNames[i]);
			ok &= gSheets[i] != NULL;
		}
		return cinemaLoad() && ok;
	}
	for (int i = 0; i < r->entity_count; i++) {
		const RoomEntity *e = &r->entities[i];
		if (e->kind == ENT_BOBBING_PL || e->kind == ENT_BOBBING_POLE)
			addBob(e);
	}
	backFrame = frontFrame = 0;
	pipesOn = false;
	onscreen = 0;
	ceilRect = wallRect = -1;
	zLast = false;
	shineShown = false;
	nextMode = 0;
	kx = 803.3f;
	ky = -278.65f;
	kf = 0;
	kPlaying = false;
	sPlaying = false;
	sf = sCount = 0;
	game.bigBullyDefeated = false;
	if (game.bossCheckpoint) {
		// Kamek's frame 0: gotoAndStop("boss"); BackGFX, Lava and CamEdge on frame 2;
		// the Flight Path goes to its end
		fp = -1;
		fpHold = fpWaiting = false;
		setBack(1);
		startWalls(true);
		nextMode = 2;
		kf = 143;
		kx = 803.3f + 70;
		ky = -278.6f + 140;
	} else {
		fp = 0;
		fpHold = fpWaiting = false;
		game.hp = MAX_HP; // CharHP = 8
	}
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/kamek.t3x");
	if (!introSheet)
		introSheet = C2D_SpriteSheetLoad("romfs:/gfx/kamekintro.t3x");
	if (!airSheet)
		airSheet = C2D_SpriteSheetLoad("romfs:/gfx/kamekair.t3x");
	if (!summonSheet)
		summonSheet = C2D_SpriteSheetLoad("romfs:/gfx/kameksummon.t3x");
	bool ok = cinemaLoad();
	return ok && sheet && introSheet && airSheet && summonSheet;
}

bool kamekOn(void)
{
	return on;
}

void kamekExit(void)
{
	C2D_SpriteSheet *s[4] = {&sheet, &introSheet, &airSheet, &summonSheet};
	for (int i = 0; i < 4; i++) {
		if (*s[i])
			C2D_SpriteSheetFree(*s[i]);
		*s[i] = NULL;
	}
	for (int i = 0; i < GS_COUNT; i++) {
		if (gSheets[i])
			C2D_SpriteSheetFree(gSheets[i]);
		gSheets[i] = NULL;
	}
	if (on && !clown)
		cinemaFree();
	on = clown = false;
	camOn = false;
	walls = false;
	colSetLavaRect(false, 0, 0, 0, 0);
}

static void flightUpdate(Mario *m)
{
	if (fp < 0)
		return;
	if (fp == 0) {
		m->x = -400;
		m->y = -500;
		m->facing = -1; // _xscale = -100
		fp = 1;
	}
	if (fp == 1) {
		// attackFrame "SlingStar", "fling"; Mario at (-1000, -500); StartClip at 0, 0
		m->x = m->prevX = -1000;
		m->y = m->prevY = -500;
		m->facing = -1;
		m->xspeed = m->yspeed = 0;
		marioStartSling(m);
		marioSlingGoto(m, 20);
		worldSetEntry(0, 0);
		camAt(FLIGHT_X, 0, 1);
		pathOldX = path_9_08_flight[1].x / PATH_UNIT;
		pathOldY = path_9_08_flight[1].y / PATH_UNIT;
		pathDiffX = pathDiffY = 0;
	} else if (fp == 2) {
		marioSlingGoto(m, 20);
		camOn = false;
	}
	if (fp <= 65) {
		// "Sling Star Path Code" on the guide: Mario a tenth of the way to it
		fpHold = true;
		const PathFrame *pf = &path_9_08_flight[fp];
		float px = pf->x / PATH_UNIT, py = pf->y / PATH_UNIT;
		m->followPath = true;
		m->rotation = pf->rot / 10.0f;
		m->yspeed = pathDiffY;
		m->xspeed = pathDiffX;
		m->x -= (m->x - (FLIGHT_X + px)) / 10;
		m->y -= (m->y - py) / 10;
		pathDiffX = px - pathOldX;
		pathDiffY = py - pathOldY;
		pathOldX = px;
		pathOldY = py;
		fp++;
		return;
	}
	if (fp == 66) {
		// stop(): once Mario is on the ground, he stands still ("bosscinema")
		fpWaiting = true;
		if (m->air)
			return;
		fpWaiting = false;
		m->xspeed = m->yspeed = 0;
		m->rotation = 0;
		m->action = ACT_CINEMA;
		game.playpause = true;
		fp = 67;
	}
	if (fp < 79) {
		camAt(FLIGHT_X, 0, 10);
		fp++;
		if (fp == 79) {
			// onEnterFrame = null; BackGFX.Kamek.play()
			camOn = false;
			fpHold = false;
			kPlaying = true;
			fp = -1;
		}
	}
}

void kamekUpdate(Mario *m, const MarioInput *in)
{
	if (!on || game.paused)
		return;
	bool z = in->pound;
	kamekMarioX = m->x;
	kamekMarioY = m->y;
	camOn = false;
	if (clown) {
		for (int i = 0; i < MAX_TRIS; i++)
			if (tris[i].on)
				triUpdate(&tris[i], m);
		return;
	}
	for (int i = 0; i < bobCount; i++)
		bobUpdate(&bobs[i], m);
	if (garden) {
		gardenUpdate(m, z);
	} else {
		flightUpdate(m);
		if (fp > 66 && fp < 79)
			game.playpause = true;
		if (fp == -1 && m->action != ACT_CINEMA && kf > 0 && kf < 112)
			m->action = ACT_CINEMA; // "bosscinema" until frame 112
		if (kPlaying && kf < 142) {
			kamekFilm(m, z);
		} else if (kf == 142) {
			// the fight: Kamek moves right, the air attack clip plays
			count++;
			kx = fminf(kx + 0.5f, 2340);
			airUpdate();
		} else if (kf == 143) {
			summonUpdate(m, z);
		}
	}
	if (walls) {
		wallMove += 0.5f;
		float lx = wallX(2);
		colSetLavaRect(true, lx, WALL_TOP, lx + WALL_W, WALL_TOP + WALL_H);
	}
	for (int i = 0; i < MAX_TRIS; i++)
		if (tris[i].on)
			triUpdate(&tris[i], m);
	if (pipesOn)
		for (int i = 0; i < 2; i++)
			if (pipes[i].on)
				pipeUpdate(i);
	// the Shine: FrontGFX.gotoAndStop(1) when it shows
	if (!garden && game.bigBullyDefeated && !shineShown) {
		shineShown = true;
		setFront(0);
	}
	zLast = z;
	cinemaUpdate(z);
}

bool kamekWarpsOff(void)
{
	return on && garden && gBack >= 4; // BackGFX's frame 4: onEnterFrame = null (no warp1)
}

void kamekSummon(float x, float y, float xspeed, float yspeed, bool bobomb)
{
	if (on)
		addTri(x, y, xspeed, yspeed, bobomb ? T_BOBOMB : T_GOOMBA);
}

bool kamekHoldMario(void)
{
	return on && (fpHold || fpWaiting);
}

bool kamekCamera(float *x, float *y)
{
	if (!on || !camOn)
		return false;
	*x = camTX;
	*y = camTY;
	return true;
}

bool kamekCameraSpeed(float *div)
{
	if (!on || !camOn)
		return false;
	*div = camSpeed;
	return true;
}

bool kamekViewBounds(float *left, float *right)
{
	if (!on || !walls)
		return false;
	*left = wallX(0) + WALL_W + originX;
	*right = wallX(1) + originX;
	return true;
}

// ---------- drawing ----------

static void drawPic(int idx, float x, float y, float rot, float sx, float sy, float ox, float oy, float camX, float camY,
                    const C2D_ImageTint *tint)
{
	const SpriteFrame *f = &kamek_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, f->image);
	float w = img.subtex->width * sx, h = img.subtex->height * sy;
	float r = fmaxf(fabsf((f->x + ox) * sx) + fabsf(w), fabsf((f->y + oy) * sy) + fabsf(h));
	float px = x + originX - camX, py = y + originY - camY;
	if (viewOutside(px, py, r, r, r, r))
		return;
	// citro2d draws a negative size as the same box with the texture flipped: for
	// a mirror around the anchor, the pivot is measured from the other side
	C2D_DrawParams p = {{px, py, w, h}, {-(f->x + ox) * sx - (w < 0 ? w : 0), -(f->y + oy) * sy - (h < 0 ? h : 0)}, 0.5f, rot * DEG};
	C2D_DrawImage(img, &p, tint);
}

// a clip of export_anim.py on frame f, its origin at (x, y), scaled ksx x ksy
// (a negative ksx: flipped, _xscale = -100); tinted to color by blend (Flash's
// colour transform with the same multiplier on red, green and blue), faded by alpha
static void drawAnimT(C2D_SpriteSheet sh, const AnimPart *parts, const unsigned short *frames, int count, int f, float x, float y,
                      float ksx, float ksy, u32 color, float blend, float alpha, float camX, float camY)
{
	if (!sh || f < 0 || f >= count || alpha <= 0)
		return;
	float ox = x + originX - camX, oy = y + originY - camY;
	for (int i = frames[f]; i < frames[f + 1]; i++) {
		const AnimPart *p = &parts[i];
		C2D_Image img = C2D_SpriteSheetGetImage(sh, p->piece);
		float a = p->a * ksx, b = p->b * ksy, c = p->c * ksx, d = p->d * ksy;
		float sx = hypotf(a, b), det = a * d - b * c;
		float sy = sx > 0 ? det / sx : 0;
		float w = img.subtex->width * sx, h = img.subtex->height * sy;
		float px = ox + p->tx * ksx, py = oy + p->ty * ksy, rr = fabsf(w) + fabsf(h);
		if (viewOutside(px, py, rr, rr, rr, rr))
			continue;
		C2D_DrawParams dp = {{px, py, w, h}, {animFlipCenter(w), animFlipCenter(h)}, 0.5f, atan2f(b, a)};
		float al = p->alpha * alpha;
		if (blend > 0) {
			C2D_ImageTint t;
			C2D_PlainImageTint(&t, (color & 0xFFFFFF) | (u32)(fminf(al, 1) * 255) << 24, blend);
			C2D_DrawImage(img, &dp, &t);
		} else if (al >= 0.999f) {
			C2D_DrawImage(img, &dp, NULL);
		} else {
			C2D_ImageTint t;
			C2D_AlphaImageTint(&t, al);
			C2D_DrawImage(img, &dp, &t);
		}
	}
}

static void drawAnim(C2D_SpriteSheet sh, const AnimPart *parts, const unsigned short *frames, int count, int f, float x, float y,
                     float camX, float camY)
{
	drawAnimT(sh, parts, frames, count, f, x, y, 1, 1, 0, 0, 1, camX, camY);
}

#define ANIM(n) n##_parts, n##_frames, sizeof n##_frames / sizeof n##_frames[0] - 1

// 9-07, BackGFX: Kamek's clips, the Goomboss
static void gardenDraw(float camX, float camY)
{
	if (gk <= 12)
		drawAnimT(gSheets[GS_TALK], ANIM(kamektalk), gk, KG_X, KG_Y, 1, 1, 0, 0, 1, camX, camY);
	else if (gk == GK_M1)
		drawAnimT(gSheets[GS_GROUND], ANIM(kamekground), gf, KG_X - 5, KG_Y - 13.15f, 1, 1, 0, 0, 1, camX, camY);
	else if (gk == GK_M2 || gk == GK_M4 || gk == GK_M6)
		drawAnim(airSheet, kamekair_parts, kamekair_frames, KAMEKAIR_FRAMES, air, KG_X, KG_Y, camX, camY);
	else if (gk == GK_M3)
		drawAnimT(gSheets[GS_PIPE], ANIM(kamekpipe), pf, KG_X, KG_Y - 30, 1, 1, 0, 0, 1, camX, camY);
	else if (gk == GK_M5)
		drawAnimT(gSheets[GS_PIPE], ANIM(kamekpipe), pf, KG_X - 480, KG_Y - 40, -1, 1, 0, 0, 1, camX, camY);
	else if (gk == GK_M7 && gBack < 5)
		drawAnimT(gSheets[GS_GOOMBOSS], ANIM(kamekgoomboss), sg, KG_X, KG_Y, 1, 1, 0, 0, 1, camX, camY);
	if (!gb.on)
		return;
	// its colour transform: ra = ga = ba = tintMul, rb = tintRed (a tint towards red)
	float blend = 1 - fmaxf(gb.tintMul, 0);
	u32 color = 0;
	if (blend > 0.001f) {
		float r = gb.tintRed / blend;
		color = C2D_Color32(r > 255 ? 255 : (u8)r, 0, 0, 255);
	} else {
		blend = 0;
	}
	float x = gb.x, y = gb.y, sx = gb.sx, sy = gb.sy;
	switch (gb.shown) {
	case 1: drawAnimT(gSheets[GS_WALK], ANIM(gbwalk), gb.sub, x, y - 37 * sy, sx, sy, color, blend, 1, camX, camY); break;
	case 2: drawAnimT(gSheets[GS_SUPER], ANIM(gbsuper), gb.sub, x, y - 37 * sy, sx, sy, color, blend, 1, camX, camY); break;
	case 3: drawAnimT(gSheets[GS_JUMP], ANIM(gbjump), gb.sub, x + 0.35f * sx, y - 36.65f * sy, sx, sy, color, blend, 1, camX, camY); break;
	case 4: drawAnimT(gSheets[GS_HURT], ANIM(gbhurt), gb.sub, x + 0.7f * sx, y - 36.5f * sy, sx, sy, color, blend, 1, camX, camY); break;
	case 5: drawAnimT(gSheets[GS_DEAD], ANIM(gbdead), gb.sub, x + 0.7f * sx, y - 36.5f * sy, sx, sy, color, blend, gb.alpha, camX, camY); break;
	}
}

// 9-07, FrontGFX: the pipes ("Green WarpPipe" turned -90 degrees, pushed out of
// the wall and squashed by their clip's tweens; the second one flipped). Until
// frame 19 the pipe comes out blurred and grey (BlurFilter 5, AdjustColorFilter
// contrast 25, saturation -100), clearing as it slows down (ease in)
static void gardenDrawPipes(float camX, float camY)
{
	// keys of "9-07 Warp Pipe Animation+Code": frame, tx, the c of its matrix, the
	// tween's acceleration
	static const float key[][4] = {{0, 60, 1, -100}, {19, 20, 1, 0}, {29, 23, 0.799f, -70}, {32, 18, 1.1f, 0}, {36, 20, 1, 0}, {39, 20, 1, 0}};
	for (int i = 0; i < 2; i++) {
		if (!pipes[i].on)
			continue;
		float f = pipes[i].frame, tx = 20, c = 1, grey = 0;
		for (int k = 0; k < 5; k++)
			if (f >= key[k][0] && f <= key[k + 1][0]) {
				float u = (f - key[k][0]) / (key[k + 1][0] - key[k][0]);
				u += key[k][3] / 100 * u * (1 - u); // Flash's classic ease
				tx = key[k][1] + (key[k + 1][1] - key[k][1]) * u;
				c = key[k][2] + (key[k + 1][2] - key[k][2]) * u;
				if (k == 0)
					grey = 1 - u;
				break;
			}
		float dir = i == 0 ? 1 : -1;
		float x = gardenPipeAt[i][0] + dir * tx, y = gardenPipeAt[i][1] + 3;
		if (grey <= 0.01f) {
			drawPic(kamek_anim_pipe[0], x, y, -90, 1, dir * c, 0, 0, camX, camY, NULL);
			continue;
		}
		// the blur: four copies around, faint, and the pipe itself, greyed
		C2D_ImageTint t;
		float b = 2.5f * grey;
		C2D_PlainImageTint(&t, C2D_Color32(150, 150, 150, 90), 0.75f * grey);
		for (int k = 0; k < 4; k++)
			drawPic(kamek_anim_pipe[0], x + (k & 1 ? b : -b), y + (k & 2 ? b : -b), -90, 1, dir * c, 0, 0, camX, camY, &t);
		C2D_PlainImageTint(&t, C2D_Color32(150, 150, 150, (u8)(255 * (1 - 0.5f * grey))), 0.75f * grey);
		drawPic(kamek_anim_pipe[0], x, y, -90, 1, dir * c, 0, 0, camX, camY, &t);
	}
}

void kamekDraw(float camX, float camY)
{
	if (!on || !sheet || clown)
		return;
	if (garden) {
		gardenDraw(camX, camY);
		return;
	}
	for (int i = 0; i < bobCount; i++) {
		const Bob *b = &bobs[i];
		if (b->ground)
			continue;
		const s8 *o = b->pole ? kamek_bob_pole[b->frame] : kamek_bob_pl[b->frame];
		drawPic(b->pole ? kamek_anim_pole[0] : kamek_anim_pl[0], b->x, b->y, b->rot, b->sx, b->sy, o[0] / 4.0f, o[1] / 4.0f, camX, camY, NULL);
	}
	// Kamek (and the Koopa)
	if (kf < 142)
		drawAnim(introSheet, kamekintro_parts, kamekintro_frames, KAMEKINTRO_FRAMES, kf, 803.3f, -278.65f, camX, camY);
	else if (kf == 142)
		drawAnim(airSheet, kamekair_parts, kamekair_frames, KAMEKAIR_FRAMES, air, kx, ky, camX, camY);
	else
		drawAnim(summonSheet, kameksummon_parts, kameksummon_frames, KAMEKSUMMON_FRAMES, sf, kx, ky, camX, camY);
}

void kamekDrawFront(float camX, float camY)
{
	if (!on || !sheet)
		return;
	if (garden)
		gardenDrawPipes(camX, camY);
	for (int i = 0; i < MAX_TRIS; i++) {
		const Tri *t = &tris[i];
		if (!t->on)
			continue;
		switch (t->state) {
		case T_FLY:
			drawPic(t->type == T_SMALL ? kamek_anim_tri_small[0] : kamek_anim_tri[0], t->x, t->y, t->rot, 1, 1, 0, 0, camX, camY, NULL);
			break;
		case T_SMALL:
			if (t->count < 15)
				drawPic(kamek_anim_expl_small[t->count], t->x, t->y, 0, 1, 1, 0, 0, camX, camY, NULL);
			break;
		case T_GROUND:
			if (t->count < 13)
				drawPic(kamek_anim_expl_ground[t->count], t->x, t->y, t->rot, 1, 1, 0, -8, camX, camY, NULL);
			break;
		default: {
			// four "Smoke Clip"s: a frame every 3 (speed), fading out by a tenth each frame
			int f = t->count / 3;
			if (f < 5) {
				C2D_ImageTint tint;
				C2D_AlphaImageTint(&tint, fmaxf(1 - t->count / 10.0f, 0));
				if (t->count < 10)
					drawPic(kamek_anim_smoke[f], t->x, t->y, 0, 1, 1, 0, 0, camX, camY, &tint);
			}
			break;
		}
		}
	}
}
