// Rooms and the warps between them.
//
// A room's own script moves Mario on (the "warpN" zones in rooms.c):
//     if (this.warp1.hitTest(_root.Course.Char.charClip.feet)) {
//         attack = true; xspeed = yspeed = 0; attackFrame = "none"; warpnum = 1;
//     }
// attaches a transition ("righttransition"...) that covers the screen and sets
// _root.warpframe on its frame 15, then calls
//     _root.changecourse("righttransition2", "1-2", camX, camY, x, y)
// which removes the room and builds the next one, where the second half of
// the transition uncovers the screen.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "log.h"
#include "lang.h"
#include "world.h"
#include "params.h"
#include "c13bg.h"
#include "castle8.h"
#include "meteor8.h"
#include "clowncar.h"
#include "cinema.h"
#include "camera.h"
#include "powerups.h"
#include "sling.h"
#include "castlefx.h"
#include "ambient.h"
#include "minifx.h"
#include "hazy.h"
#include "mansion.h"
#include "lavaland.h"
#include "puffs.h"
#include "rainbow.h"
#include "conveyor.h"
#include "decor.h"
#include "steps.h"
#include "zones.h"
#include "toads.h"
#include "oneup.h"
#include "water.h"
#include "game.h"
#include "movie.h"
#include "music.h"
#include "sfx.h"
#include "collision.h"
#include "coins.h"
#include "objects.h"
#include "enemies.h"
#include "signs.h"
#include "hints.h"
#include "warppipe.h"
#include "platforms.h"
#include "koopas.h"
#include "trap.h"
#include "bowser.h"
#include "kamek.h"
#include "cheeps.h"
#include "orb.h"
#include "stars.h"
#include "king.h"
#include "cannon.h"
#include "boxes.h"
#include "items.h"
#include "hud.h"
#include "transitions.h"
#include "edges.h"
#include "doors.h"
#include "balls.h"
#include "areatext.h"
#include "castle.h"
#include "readahead.h"
#include "roomsheets.h"
#include "ldlevel.h"

static void castleColorStart(void);
static void castleColorTick(void);

#define MAX_TILES 320
// a background's tiles: the ones near the first view loaded with the room (the
// first 32 before v1.0.0), the others when they come near the view (M3-1's
// CloseBG has 48, 8-InsideCloseBG 64: 4 MB in all)
#define MAX_BG_TILES 64
#define BG_MARGIN 128
#define TILE_SIZE 256
// Only the tiles around the view are in memory (1-4 alone would take 22.5 MB):
// the ones on screen are loaded right away, the ones within PRELOAD of it a
// few per frame, and the ones farther than KEEP are freed.
#define PRELOAD_X 192
#define PRELOAD_Y 128
#define KEEP_X 352
#define KEEP_Y 288
#define LOADS_PER_FRAME 1
// v1.0.0: the threads of readahead.c read and inflate them ahead, from PREFETCH
// away; a tile within PRELOAD only becomes a texture once it's ready (a copy:
// TAKES_PER_FRAME of them a frame), the ones on screen right away
#define PREFETCH_X 448
#define PREFETCH_Y 320
#define TAKES_PER_FRAME 2
// and farther ahead the way the view moves: where it will be in that many
// frames (a cannon, a Sling Star, the Wing Cap)
#define PREFETCH_FRAMES 45

static C2D_SpriteSheet sheets[MAX_TILES];
static C2D_Image images[MAX_TILES];
// the backgrounds stay loaded while the next room uses the same ones
static const RoomBackground *bgLoaded[BG_COUNT];
static C2D_SpriteSheet bgSheets[BG_COUNT][MAX_BG_TILES];
static C2D_Image bgImages[BG_COUNT][MAX_BG_TILES];
static bool bgFailed[BG_COUNT][MAX_BG_TILES];
static bool bgWanted[BG_COUNT][MAX_BG_TILES]; // seen near the view by the last draw
static bool bgShown[BG_COUNT][MAX_BG_TILES];  // and on the screen
// how much each one follows the view: BGCourse.BG._x += Xamount/10, MidBackground /5,
// BGCloseCourse /2; the far one stays put
static const float bgDivide[BG_COUNT] = { 0, 10, 5, 2 };
static const float bgZoom[BG_COUNT] = { 0, 0.2f, 0.5f, 1 };
static const Room *room;
static bool sideWall(const RoomWarp *w);
static int missing;
// "8-E1-1 Warppipe Remove": the warp pipe Mario seems to come out of sinks into
// the ground when the room starts (in its Color Back GFX, at -1480.9, -47.15,
// holding "Green WarpPipe" at 17.5, 19.95)
#define PIPE_X (1900 - 1480.9f + 17.5f)  // room pixels
#define PIPE_Y (656 - 47.15f + 19.95f)
static C2D_SpriteSheet pipeSheet;
static int pipeFrame = -1;           // of the clip's timeline, -1 for none

static int gate = -1; // the wall of 8-E1-1's Platforms, frame 1 (colAddRect)
static float entryX, entryY;

typedef enum { IDLE, OUT, IN, DOOR_OUT, PIPE_OUT, IRIS_IN, DOOR_UNLOCK, BIGDOOR_OUT } WarpState;
static WarpState state;
// doors: Up (the Circle Pad) in front of one; the door opens, Mario walks in
// ("Mario (none) door"), "Blackout" closes on him from his frame 29 and the
// next room comes on 41, uncovered by "StarIn"
#define DOOR_PULL_TICKS 13      // "Main Door Clip" pulls Mario from its frame 4 to 17
#define DOOR_BLACKOUT_AT 28     // Mario's frame 29, counting from 1
#define DOOR_CHANGE_AT 40       // and 41
// warp pipes ("Invisible Door" with walk = "warppipe"): Down on top of one,
// "Mario WarpPipe Clip": he turns to the front and sinks (the pipe is in the
// FrontGFX, drawn over him); the sound on its frame 14, "Blackout" on 34, the
// next room on 46
#define PIPE_SOUND_AT 14
#define PIPE_BLACKOUT_AT 34
#define PIPE_CHANGE_AT 46
// Bowser's castle's doors ("8-Front Door Animation"): "Mario Big Door Animation"
// (Mario Main "BigDoor"): Blackout() on its frame 87, DoorTrasition on 99; the
// door pulls Mario to its middle (_x += (X - _x) / 10) from its frame 3 to 18
#define BIGDOOR_BLACKOUT_AT 87
#define BIGDOOR_CHANGE_AT 99
static bool upHeld, downHeld, sideHeld;
// _root.CheatCastleRestore: the castle in daylight, from a file with no
// Shine starting ("Intro Movie") to "Intro Movie 2" after the tutorial
static bool cheatCastleRestore;
// the tutorial's way out ("C-Opening") before the first Shine: "Intro Movie 2"
static bool intro2;
static bool kamekFilm; // C-11's way up: the "9-08 Cinema Clip" film, then 9-08
static bool bowser3Film; // 8-15's way up: "Bowser Battle 3 Cinema", then 8-16
static bool credits; // BC-3's warp1: gotoAndStop("Credits")
// -BackGFX._x, -BackGFX._y: the point of the room at the course's origin (the
// camera point of StartChar / changecourse), for the room being loaded and the next one
static float courseX, courseY, nextCourseX, nextCourseY;
static int doorTicks, marioFrame;
static int unlockItem = -1; // the door's unlockitem while Mario unlocks it (DOOR_UNLOCK)
static float doorX;
static const Iris *iris;
static void drawIrisFrame(const Iris *ir, int f, float dx, float w);
static int irisFrame;

void worldInput(bool up, bool down, bool side)
{
	upHeld = up;
	downHeld = down;
	sideHeld = side;
}

void worldSetCastleRestore(bool on)
{
	cheatCastleRestore = on;
}

bool worldTakeIntro2(void)
{
	bool r = intro2;
	intro2 = false;
	return r;
}

bool worldTakeBowser3Film(void)
{
	bool r = bowser3Film;
	bowser3Film = false;
	return r;
}

void worldCourseOffset(float *x, float *y)
{
	*x = courseX;
	*y = courseY;
}

bool worldTakeCredits(void)
{
	bool r = credits;
	credits = false;
	return r;
}

bool worldTakeKamekFilm(void)
{
	bool r = kamekFilm;
	kamekFilm = false;
	return r;
}
static const RoomWarp *warp;
// port: a way to a room that isn't in the port yet
static const char missingText[] = "This part of the game isn't in this version of the port yet.";
static const RoomWarp *missingZone; // the way out to it Mario is touching, if any
static const Transition *trans;
static int transFrame;
static float warpX, warpY;   // Mario when he touched the zone, for the relative positions

const Room *roomFind(const char *id)
{
	const Room *level = ldRoomFind(id);
	if (level)
		return level;
	for (int i = 0; i < star_room_count; i++)
		if ((!star_rooms[i].star || star_rooms[i].star == game.starnum)
		    && (gameRoomState() & star_rooms[i].mask) == star_rooms[i].want && !strcmp(star_rooms[i].room.id, id))
			return &star_rooms[i].room;
	for (int i = 0; i < room_count; i++)
		if (!strcmp(rooms[i].id, id))
			return &rooms[i];
	return NULL;
}

// whether a way leads somewhere: asked every tick, so nothing is built for it
static bool roomThere(const char *id)
{
	return ldRoomThere(id) || roomFind(id);
}

int roomIndex(const Room *r)
{
	for (int i = 0; r && i < room_count; i++)
		if (!strcmp(rooms[i].id, r->id))
			return i;
	return -1;
}

static const Iris *findIris(const char *id)
{
	for (unsigned i = 0; i < sizeof(irises) / sizeof(irises[0]); i++)
		if (!strcmp(irises[i].id, id))
			return &irises[i];
	return NULL;
}

void worldStartIris(void)
{
	iris = findIris("StarIn");
	irisFrame = 0;
	trans = NULL;
	state = iris ? IRIS_IN : IDLE;
}

int worldDoorFrame(void)
{
	return state == DOOR_OUT || state == PIPE_OUT || state == DOOR_UNLOCK || state == BIGDOOR_OUT ? marioFrame : -1;
}

int worldDoorAnim(void)
{
	return state == PIPE_OUT ? MARIO_ANIM_PIPE : state == DOOR_UNLOCK ? MARIO_ANIM_UNLOCK :
	       state == BIGDOOR_OUT ? MARIO_ANIM_BIGDOOR : MARIO_ANIM_DOOR;
}

static const Transition *findTransition(const char *id)
{
	if (!id)
		return NULL;
	for (unsigned i = 0; i < sizeof(transitions) / sizeof(transitions[0]); i++)
		if (!strcmp(transitions[i].id, id))
			return &transitions[i];
	return NULL;
}

// A picture used at several places of a room (tools/dedup_tiles.py) is loaded
// once: the places share its sheet, freed with the last of them
static void dropTile(int i)
{
	if (!sheets[i])
		return;
	bool shared = false;
	for (int j = 0; j < MAX_TILES && !shared; j++)
		shared = j != i && sheets[j] == sheets[i];
	if (!shared)
		C2D_SpriteSheetFree(sheets[i]);
	sheets[i] = NULL;
}

static void freeTiles(void)
{
	for (int i = 0; i < MAX_TILES; i++)
		dropTile(i);
}

static bool loadTile(const char *name, C2D_SpriteSheet *sheet, C2D_Image *image);
static bool loadBgTile(int k, int n);
static bool failed[MAX_TILES];

static bool near(const RoomTile *t, float x0, float y0, float x1, float y1)
{
	return t->x + TILE_SIZE > x0 && t->x < x1 && t->y + TILE_SIZE > y0 && t->y < y1;
}

// The credits' courses are seen zoomed out, the camera moving slowly: with the
// game's margins they kept up to 60 tiles (15 MB, M2-3) and left the linear heap
// nearly empty. Their margins are much smaller.
static bool tight;

void worldStreamTight(bool on)
{
	tight = on;
}

static void tilePath(const char *name, char *path, size_t len)
{
	snprintf(path, len, "romfs:/gfx/%s.t3x", name);
}

static void wantTile(const char *name, int prio)
{
	char path[96];
	tilePath(name, path, sizeof path);
	aheadWant(path, prio);
}

static bool tileReady(const char *name)
{
	char path[96];
	tilePath(name, path, sizeof path);
	return aheadReady(path);
}

// all: the room is starting (worldLoad): everything within PRELOAD that is
// ready, and the view whether or not it is
void worldStreamTiles(float camX, float camY, int screenW, int screenH, bool all)
{
	if (!room)
		return;
	int loads = 0;
	const bool ahead = aheadRunning();
	const int keepX = tight ? 64 : KEEP_X, keepY = tight ? 64 : KEEP_Y;
	const int preX = tight ? 32 : PRELOAD_X, preY = tight ? 32 : PRELOAD_Y;
	const int fetchX = tight ? 96 : PREFETCH_X, fetchY = tight ? 96 : PREFETCH_Y;
	// how fast the view moves (pixels a frame), from the last call
	static const Room *lastRoom;
	static float lastX, lastY;
	float vx = room == lastRoom && !all ? fmaxf(-40, fminf(40, camX - lastX)) : 0;
	float vy = room == lastRoom && !all ? fmaxf(-40, fminf(40, camY - lastY)) : 0;
	lastRoom = room;
	lastX = camX;
	lastY = camY;
	float fx0 = camX - fetchX + fminf(0, vx * PREFETCH_FRAMES), fx1 = camX + screenW + fetchX + fmaxf(0, vx * PREFETCH_FRAMES);
	float fy0 = camY - fetchY + fminf(0, vy * PREFETCH_FRAMES), fy1 = camY + screenH + fetchY + fmaxf(0, vy * PREFETCH_FRAMES);
	for (int i = 0; i < room->tile_count && i < MAX_TILES; i++) {
		const RoomTile *t = &room->tiles[i];
		if (sheets[i]) {
			if (!near(t, camX - keepX, camY - keepY, camX + screenW + keepX, camY + screenH + keepY))
				dropTile(i);
			continue;
		}
		if (failed[i])
			continue;
		bool onScreen = near(t, camX, camY, camX + screenW, camY + screenH);
		bool pre = onScreen || near(t, camX - preX, camY - preY, camX + screenW + preX, camY + screenH + preY);
		if (!pre) {
			if (ahead && near(t, fx0, fy0, fx1, fy1))
				wantTile(t->name, LOAD_LATER);
			continue;
		}
		int same = -1;
		for (int j = 0; j < room->tile_count && j < MAX_TILES && same < 0; j++)
			if (sheets[j] && !strcmp(room->tiles[j].name, t->name))
				same = j;
		if (same >= 0) {
			sheets[i] = sheets[same];
			images[i] = images[same];
			continue;
		}
		if (!onScreen) {
			if (ahead) {
				// once it's ready (a few a frame), or else later
				wantTile(t->name, LOAD_SOON);
				if (!tileReady(t->name) || (!all && loads >= TAKES_PER_FRAME))
					continue;
			} else if (!all && loads >= LOADS_PER_FRAME) {
				continue;
			}
		}
		if (loadTile(t->name, &sheets[i], &images[i])) {
			loads++;
		} else {
			failed[i] = true;
			missing++;
		}
	}
	// the backgrounds' tiles the last draw asked for: right away the ones on
	// screen, the others once read ahead
	for (int k = 0; k < BG_COUNT; k++) {
		const RoomBackground *bg = bgLoaded[k];
		for (int n = 0; bg && n < bg->tile_count && n < MAX_BG_TILES; n++) {
			if (!bgWanted[k][n] || bgSheets[k][n] || bgFailed[k][n])
				continue;
			if (ahead && !bgShown[k][n]) {
				wantTile(bg->tiles[n].name, LOAD_SOON);
				if (!tileReady(bg->tiles[n].name) || loads >= TAKES_PER_FRAME)
					continue;
				loads++;
			}
			if (!loadBgTile(k, n))
				bgFailed[k][n] = true;
		}
	}
}

int worldTilesLoaded(void)
{
	int n = 0;
	for (int i = 0; i < MAX_TILES; i++)
		n += sheets[i] != NULL;
	return n;
}

static bool isC13Far(const RoomBackground *bg)
{
	return bg && !strcmp(bg->id, "C-13FarBG");
}

// how many places of the backgrounds hold this sheet
static int bgUsers(C2D_SpriteSheet sheet)
{
	int n = 0;
	for (int k = 0; k < BG_COUNT; k++)
		for (int i = 0; i < MAX_BG_TILES; i++)
			n += bgSheets[k][i] == sheet;
	return n;
}

static void freeBackground(int k)
{
	if (isC13Far(bgLoaded[k]))
		c13bgPillars(false);
	for (int i = 0; i < MAX_BG_TILES; i++) {
		if (bgSheets[k][i] && bgUsers(bgSheets[k][i]) == 1)
			C2D_SpriteSheetFree(bgSheets[k][i]);
		bgSheets[k][i] = NULL;
		bgFailed[k][i] = bgWanted[k][i] = bgShown[k][i] = false;
	}
	bgLoaded[k] = NULL;
}

// a background's tile n: a picture used at several places (tools/dedup_tiles.py)
// is loaded once, its places share the sheet
static bool loadBgTile(int k, int n)
{
	const char *name = bgLoaded[k] ? bgLoaded[k]->tiles[n].name : NULL;
	for (int j = 0; j < BG_COUNT && name; j++)
		for (int i = 0; bgLoaded[j] && i < bgLoaded[j]->tile_count && i < MAX_BG_TILES; i++)
			if (bgSheets[j][i] && !strcmp(bgLoaded[j]->tiles[i].name, name)) {
				bgSheets[k][n] = bgSheets[j][i];
				bgImages[k][n] = bgImages[j][i];
				return true;
			}
	return name && loadTile(name, &bgSheets[k][n], &bgImages[k][n]);
}

static bool loadTile(const char *name, C2D_SpriteSheet *sheet, C2D_Image *image)
{
	char path[96];
	tilePath(name, path, sizeof path);
	*sheet = C2D_SpriteSheetLoad(path);
	if (!*sheet)
		return false;
	*image = C2D_SpriteSheetGetImage(*sheet, 0);
	C3D_TexSetFilter(image->tex, GPU_NEAREST, GPU_NEAREST);
	// citro2d gives its sheets a transparent border (GPU_CLAMP_TO_BORDER): the
	// GPU can take a texel of it at the very edge of a tile, a thin line between
	// two tiles. The tiles are whole textures (256 x 256): their own edge instead
	C3D_TexSetWrap(image->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	return true;
}

// the next room's backgrounds: the ones it doesn't share are freed before
// anything is loaded, so that only one room's worth is in memory
static void freeOtherBackgrounds(const Room *next)
{
	for (int k = 0; k < BG_COUNT; k++)
		if (bgLoaded[k] && (!next || bgLoaded[k] != next->backgrounds[k]))
			freeBackground(k);
}

// tile i of background k is within margin of the screen when the middle of the
// view is (midX, midY) of the room (as worldDrawBackgrounds() places it, unzoomed)
static bool bgNear(int k, const RoomBackground *bg, int i, float midX, float midY, int margin)
{
	float ox = 200, oy = 120;
	if (bgDivide[k] > 0) {
		ox -= midX / bgDivide[k];
		oy -= midY / bgDivide[k];
	}
	int x = (int)floorf(ox) - bg->origin_x + bg->tiles[i].x;
	int y = (int)floorf(oy + c13bgTilesY(k)) - bg->origin_y + bg->tiles[i].y;
	return x + TILE_SIZE > -margin && x < 400 + margin && y + TILE_SIZE > -margin && y < 240 + margin;
}

// near either view the room may start with: around Mario at (x, y), or on
// StartChar's point (cx, cy); a tile more for the ones the camera's zoom
// spreads (its zones aren't known yet)
static bool bgNearStart(int k, const RoomBackground *bg, int i, float x, float y, float cx, float cy)
{
	int margin = bgZoom[k] > 0 ? BG_MARGIN + TILE_SIZE : BG_MARGIN;
	float shiftX, shiftY;
	ldBackgroundShift(&shiftX, &shiftY);
	x -= shiftX;
	y -= shiftY;
	cx -= shiftX;
	cy -= shiftY;
	return bgNear(k, bg, i, x, y - 20, margin) || bgNear(k, bg, i, cx, cy, margin);
}

static void loadBackgrounds(const Room *r, float x, float y, float cx, float cy)
{
	for (int k = 0; k < BG_COUNT; k++) {
		const RoomBackground *bg = r->backgrounds[k];
		if (!bg || bgLoaded[k] == bg)
			continue;
		bgLoaded[k] = bg;
		for (int i = 0; i < bg->tile_count && i < MAX_BG_TILES; i++)
			if (bgNearStart(k, bg, i, x, y, cx, cy) && !loadBgTile(k, i))
				missing++;
		if (isC13Far(bg) && !c13bgPillars(true))
			missing++;
	}
}

void worldFree(void)
{
	freeOtherBackgrounds(NULL);
	if (!room)
		return;
	boxesExit(); // takes its solid rectangles off the collision
	colFree();
	freeTiles();
	edgesFree();
	doorsExit();
	ballsExit();
	powerupsExit();
	slingExit();
	toadsExit();
	oneupExit();
	castleFxExit();
	hazyExit();
	mansionExit();
	castle8Exit();
	meteor8Exit();
	lavalandExit();
	rainbowExit();
	conveyorExit();
	kamekExit();
	trapExit();
	bowserExit();
	clowncarExit();
	waterFree();
	if (pipeSheet)
		C2D_SpriteSheetFree(pipeSheet);
	pipeSheet = NULL;
	pipeFrame = -1;
	room = NULL;
}

// The last room's objects whose atlases the next room doesn't use, let go
// before anything of the next room is loaded: their own init would only free
// them after the atlases loaded before it (the ones a fight needs, say)
static void releaseUnused(const Room *next)
{
	static const struct { void (*exit)(void); const char *sheets[14]; } mods[] = {
		{ballsExit, {"bowling"}},
		{oneupExit, {"oneup"}},
		{hazyExit, {"hazy"}},
		{mansionExit, {"mansion", "mansionbook", "snapbook", "kingboo", "kingboo2"}},
		{castle8Exit, {"castle8", "bc3anim", "bcplat1", "bcplat2", "bcplat3"}},
		{meteor8Exit, {"meteor8anim"}},
		{lavalandExit, {"lavaland", "lavaland2", "arch51", "block810b", "cave903", "current", "grate903",
		                "m23arrow", "spin65", "spin911", "switchpl", "wheel52"}},
		{rainbowExit, {"rainbow"}},
		{conveyorExit, {"conveyor"}},
		{kamekExit, {"kamek", "kamekair", "kamekground", "kamekintro", "kamekpipe", "kameksummon", "kamektalk",
		             "kamekgoomboss", "gbdead", "gbhurt", "gbjump", "gbsuper", "gbwalk"}},
		{clowncarExit, {"clowncar", "clowncaranim"}},
		{trapRelease, {"trap", "bills", "ttint1", "ttint2", "ttint3", "ttint4", "ttint5", "ttint6", "ttint7", "ttint8", "ttint9"}},
	};
	for (int i = 0; i < (int)(sizeof(mods) / sizeof(mods[0])); i++) {
		bool used = false;
		for (int k = 0; k < 14 && mods[i].sheets[k] && !used; k++)
			used = roomSheetsUses(next->id, mods[i].sheets[k]);
		if (!used)
			mods[i].exit();
	}
}

void worldFreeAll(void)
{
	worldFree();
	trapRelease();
	bowserRelease();
	cinemaFree();
	c13bgStop();
	marioExit();
	aheadForget();
	ldClose();
}

static bool startObjects(void)
{
	boxesExit();
	colClearShapes();
	// every one of them starts, even when one fails
	cameraStart(room);
	bool ok = platformsInit(room);
	ok &= koopasInit(room);
	ok &= trapInit(room);
	ok &= bowserInit(room);
	ok &= clowncarInit(room); // before sling.c: its Sling Star waits for BackGFX's frame 2
	ok &= cheepsInit(room);
	orbInit(room);
	ok &= starsInit(room);
	ok &= kingInit(room);
	ok &= cannonsInit(room);
	ok &= coinsInit(room);
	ok &= objectsInit(room);
	ok &= enemiesInit(room);
	ok &= signsInit(room);
	ok &= boxesInit(room);
	ok &= itemsInit(room);
	ok &= ballsInit(room);
	ok &= powerupsInit(room);
	ok &= slingInit(room);
	ok &= toadsInit(room);
	ok &= oneupInit(room);
	ok &= castleFxInit(room);
	miniFxInit(room);
	puffsInit(room);
	ambientInit(room);
	ok &= hazyInit(room);
	ok &= mansionInit(room);
	ok &= castle8Init(room);
	ok &= meteor8Init(room);
	ok &= lavalandInit(room);
	ok &= rainbowInit(room);
	ok &= conveyorInit(room);
	ok &= kamekInit(room); // after lavaland.c and trap.c: it adds to them
	// cinema.c's atlas, which Bowser's, Kamek's and the Clown Car's rooms load
	// (and the castle's key, after startRoom()): freed in the other rooms
	if (!bowserOn() && !kamekOn() && !clowncarOn())
		cinemaFree();
	zonesInit(room);
	stepsInit(room);
	decorInit(room);
	hintsInit(room);
	waterLoad(room->id); // the room's clips are attached again
	doorsInit(room);
	return ok;
}

// how long the last room took to load, in ms: tiles, backgrounds, collision
// masks, objects (shown on the bottom screen)
static int loadMs[4];

const int *worldLoadTimes(void)
{
	return loadMs;
}

bool worldLoad(const Room *r, float x, float y)
{
	logRoomLoading(r->id);
	u64 t0 = osGetTime();
	courseX = nextCourseX;
	courseY = nextCourseY;
	nextCourseX = nextCourseY = 0;
	freeOtherBackgrounds(r);
	if (room) {
		boxesExit();
		colFree();
		freeTiles();
		releaseUnused(r);
	}
	room = r;
	bool levelOk = ldEnter(r);
	castleColorStart();
	// before the tiles and backgrounds: on an Old 3DS, 8-E5-4's background left
	// no room for them once the last room's objects were let go
	bool early = bowserPreload(r);
	entryX = x;
	entryY = y;
	missing = 0;
	memset(failed, 0, sizeof(failed));
	edgesLoad(r->id, r->width, r->height);
	// what the view will show around Mario, before the first frame (the credits'
	// courses: their own view, streamed right after)
	if (!tight)
		worldStreamTiles(x + r->origin_x - 200, y + r->origin_y - 140, 400, 240, true);
	u64 t1 = osGetTime();
	// StartChar's point: changecourse's (cx, cy), else around Mario
	loadBackgrounds(r, x, y, courseX || courseY ? courseX : x, courseX || courseY ? courseY : y - 20);
	if (r->tile_count > MAX_TILES)
		missing += r->tile_count - MAX_TILES;
	u64 t2 = osGetTime();
	bool ok = colLoad(r);
	u64 t3 = osGetTime();
	gate = -1;
	// "8-E1-1 Ground", frame 1: the wall past the controls sign stays while
	// TotalStars == 0, Mario isn't respawning and he is left of _x + 5;
	// otherwise nextFrame(). The sign's completefunction takes it away.
	if (strcmp(r->id, "8-E1-1") == 0 && game.shines == 0 && x < 5)
		gate = colAddRect(315.85f, -388, 368.85f, 112);
	for (int i = 0; i < r->warp_count; i++)
		if (sideWall(&r->warps[i]))
			colAddRect(r->warps[i].x0 - r->origin_x, r->warps[i].y0 - r->origin_y - 200,
			           r->warps[i].x1 - r->origin_x, r->warps[i].y1 - r->origin_y);
	pipeFrame = -1;
	if (strcmp(r->id, "8-E1-1") == 0) {
		if (!pipeSheet)
			pipeSheet = C2D_SpriteSheetLoad("romfs:/gfx/warppipe.t3x");
		pipeFrame = 0;
	} else if (pipeSheet) {
		C2D_SpriteSheetFree(pipeSheet);
		pipeSheet = NULL;
	}
	if (!ok)
		logError("%s: no collision mask", r->id);
	if (!startObjects()) {
		logError("%s: some of its objects didn't load", r->id);
		ok = false;
	}
	if (!levelOk)
		ok = false;
	if (!early)
		ok = bowserReload() && ok;
	marioLoadPlayer();
	aheadForget();
	hudReset(); // StartChar attaches a new "Stats Clip"
	u64 t4 = osGetTime();
	loadMs[0] = t1 - t0;
	loadMs[1] = t2 - t1;
	loadMs[2] = t3 - t2;
	loadMs[3] = t4 - t3;
	logRoomLoaded(r->id, loadMs, missing);
	return ok;
}

// the tiles of r near the view (camX, camY: top-left, the room's own pixels)
static void wantView(const Room *r, float camX, float camY, int margin, int prio)
{
	int mx = margin, my = margin * 2 / 3;
	for (int i = 0; i < r->tile_count && i < MAX_TILES; i++)
		if (near(&r->tiles[i], camX - mx, camY - my, camX + 400 + mx, camY + 240 + my))
			wantTile(r->tiles[i].name, prio);
}

// What r will load when it starts with Mario at (x, y) and StartChar's view
// on (cx, cy) (changecourse's arguments), read ahead while the transition, the
// door or the pipe takes Mario out: the view, the masks, the backgrounds that
// aren't there yet, the atlases its objects use (roomsheets.c), then the tiles
// around the view
void worldPrefetchRoom(const Room *r, float x, float y, float cx, float cy)
{
	if (!r || !aheadRunning())
		return;
	// in the order worldLoad() takes them
	edgesPrefetch(r->id, LOAD_NOW);
	wantView(r, x + r->origin_x - 200, y + r->origin_y - 140, 0, LOAD_NOW);
	wantView(r, cx + r->origin_x - 200, cy + r->origin_y - 120, 0, LOAD_NOW);
	for (int k = 0; k < BG_COUNT; k++) {
		const RoomBackground *bg = r->backgrounds[k];
		for (int i = 0; bg && bgLoaded[k] != bg && i < bg->tile_count && i < MAX_BG_TILES; i++)
			if (bgNearStart(k, bg, i, x, y, cx, cy))
				wantTile(bg->tiles[i].name, LOAD_NOW);
	}
	colPrefetch(r, LOAD_NOW);
	roomSheetsWant(r->id, LOAD_NOW);
	wantView(r, cx + r->origin_x - 200, cy + r->origin_y - 120, PRELOAD_X, LOAD_LATER);
}

// the Starnamenum that a room's BackGFX sets (what the pause shows: "Secret
// Course"), or -1
int worldRoomStarnum(const char *id)
{
	static const struct { const char *room; int star; } starnames[] = {
		{"9-03", 46}, {"9-03-2", 52}, {"9-04", 47}, {"9-05", 48}, {"9-06", 49}, {"9-10", 53}, {"9-11", 54},
		{"8-1", 36}, {"8-12", 36}, // 8-1's and 8-12's BackGFX
		{"8-E1-1", 39}, {"8-E1-2-2", 39}, {"8-E2-1", 40}, {"8-E3-1", 41}, {"8-E5-1", 42}, {"8-E5-2", 42},
		{"Castle", 0}, {"C-1", 0}, {"C-4H", 0}, {"C-8", 0}, {"C-9", 0}, {"C-10", 0}, {"C-12", 0}, {"C-13", 0},
		{"8-E5-3", 42}, {"9-01", 44}, {"9-02", 45},
	};
	for (int i = 0; i < (int)(sizeof(starnames) / sizeof(starnames[0])); i++)
		if (!strcmp(id, starnames[i].room))
			return starnames[i].star;
	return -1;
}

bool worldIsCastle(const char *id)
{
	return id && (!strcmp(id, "Castle") || !strncmp(id, "C-", 2));
}

// _root.Playinglevel for the nozzles: 0 in the castle, as in the original, where
// FluddArray[0] is "": a castle box only gives SaveFluddH (R, T), cleared by
// Restartcoins() (the saves' old castle bit, 15, is no longer read)
int worldNozzleLevel(void)
{
	const Room *r = worldRoom();
	return r && worldIsCastle(r->id) ? 0 : game.level;
}

const Room *worldRoom(void)
{
	return room;
}

int worldMissingTiles(void)
{
	return missing;
}

void worldRestart(void)
{
	worldOpenGate(); // attackFrame == "Respawn"
	if (room)
		startObjects();
}

bool worldGateUp(void)
{
	return gate >= 0;
}

void worldOpenGate(void)
{
	colRemoveRect(gate); // _root.Course.Platforms.gotoAndStop(2)
	gate = -1;
}

void worldSetEntry(float x, float y)
{
	entryX = x;
	entryY = y;
}

void worldEntry(float *x, float *y)
{
	*x = entryX;
	*y = entryY;
}

bool worldWarping(void)
{
	return state == OUT || state == DOOR_OUT || state == PIPE_OUT || state == DOOR_UNLOCK || state == BIGDOOR_OUT;
}

// port: a way out at the side of a room to one that isn't there yet (8-E1-2-2's warp2
// to 8-E3-1, 8-E1-1's warp2 to 8-E2-1) is a wall
// 8-E1-2-2's warp2 to 8-E3-1 is only on frame 4 of its BackGFX: nextFrame() once for
// Star[39] (the tutorial's Shine), once more for Star[41] (Bowser's first fight)
static bool sideWall(const RoomWarp *w)
{
	if (w->kind == WARP_ZONE && !strcmp(w->room, "8-E3-1") && room && !strcmp(room->id, "8-E1-2-2") &&
	    !(game.star[39] && game.star[41]))
		return true;
	return w->kind == WARP_ZONE && !roomThere(w->room) && w->out &&
	       (!strcmp(w->out, "righttransition") || !strcmp(w->out, "lefttransition"));
}

// the door clip at a door warp
static const RoomEntity *doorClip(const RoomWarp *w)
{
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind == ENT_DOOR && e->x == w->x0 && e->y == w->y0)
			return e;
	}
	return NULL;
}

// the "8-Front Door Animation" at a door warp, NULL for another kind of door
static const RoomEntity *bigDoorClip(const RoomWarp *w)
{
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind == ENT_BIG_DOOR && e->x == w->x0 && e->y == w->y0)
			return e;
	}
	return NULL;
}

// it has walk = "front"
static bool frontDoor(const RoomWarp *w)
{
	const RoomEntity *e = doorClip(w);
	return e && e->text && paramIs(e->text, "walk", "front", false);
}

// its scale: its "box" grows with it (4-2's big front doors)
static float doorScale(const RoomWarp *w)
{
	const RoomEntity *e = doorClip(w);
	return e && e->m[3] > 1 ? e->m[3] : 1;
}

// "Main Door Clip": its "box" (a Blank Movieclip, +-26.5 x +-8, scaled 0.3389 x
// 0.6375 at (2.4, 13.1)) hit by Mario's feet2. It only reaches a few pixels
// above the floor in front of the door, so Mario standing on a ledge over a
// door (C-1's 9-01 painting) doesn't go in. Bounding boxes, as hitTest(clip).
static bool doorBoxHit(const Mario *m, const RoomEntity *e)
{
	float fx0, fy0, fx1, fy1;
	if (!marioFeet2Box(m, &fx0, &fy0, &fx1, &fy1))
		return false;
	float a = 1, b = 0, c = 0, d = 1;
	if (e->m[0] || e->m[1] || e->m[2] || e->m[3]) {
		a = e->m[0];
		b = e->m[1];
		c = e->m[2];
		d = e->m[3];
	}
	float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
	for (int i = 0; i < 4; i++) {
		float x = 2.4f + (i & 1 ? 26.5f : -26.5f) * 0.3389f;
		float y = 13.1f + (i & 2 ? 8.0f : -8.0f) * 0.6375f;
		float rx = e->x + a * x + c * y, ry = e->y + b * x + d * y;
		bx0 = fminf(bx0, rx);
		bx1 = fmaxf(bx1, rx);
		by0 = fminf(by0, ry);
		by1 = fmaxf(by1, ry);
	}
	fx0 += room->origin_x;
	fx1 += room->origin_x;
	fy0 += room->origin_y;
	fy1 += room->origin_y;
	return fx0 <= bx1 && fx1 >= bx0 && fy0 <= by1 && fy1 >= by0;
}

// in front of a door: its clip's box, or (a door warp with no "Main Door Clip")
// Mario's feet near the warp's point
static bool atDoor(const Mario *m, const RoomWarp *w)
{
	const RoomEntity *e = doorClip(w);
	if (e)
		return doorBoxHit(m, e);
	float k = doorScale(w);
	float fx = m->x + room->origin_x, fy = m->y + room->origin_y;
	return fabsf(fx - w->x0) <= 18 * k && fy >= w->y0 - 40 * k && fy <= w->y0 + 30 * k;
}

static bool touches(const Mario *m, const RoomWarp *w)
{
	float x0, y0, x1, y1;
	if (!marioFeetBox(m, &x0, &y0, &x1, &y1))
		return false;
	x0 += room->origin_x;
	x1 += room->origin_x;
	y0 += room->origin_y;
	y1 += room->origin_y;
	return x0 <= w->x1 && x1 >= w->x0 && y0 <= w->y1 && y1 >= w->y0;
}

// where changecourse() puts Mario (x, y) and the view (cx, cy) in the next room
static void warpTarget(float *cx, float *cy, float *x, float *y)
{
	*cx = warp->camX + (warp->rel & REL_CAM_X ? warpX : 0);
	*cy = warp->camY + (warp->rel & REL_CAM_Y ? warpY : 0) + (warp->rel & REL_X_Y ? warpX : 0);
	*x = warp->x + (warp->rel & REL_X ? warpX : 0);
	if (warp->minX || warp->maxX) { // 8-E1-2-2's warp3 clamps the X it uses for both
		*cx = fmaxf(warp->minX, fminf(warp->maxX, *cx));
		*x = fmaxf(warp->minX, fminf(warp->maxX, *x));
	}
	*y = warp->y + (warp->rel & REL_Y ? warpY : 0) + (warp->rel & REL_X_Y ? warpX : 0);
}

// Mario starts out of the room: what the next one needs is read ahead
static void prefetchWarp(void)
{
	// v1.0.0: the ways that play a film first read the film's first sheets
	// (changeRoom()); its room comes after it
	if (warp && room) {
		if (!strcmp(warp->room, "Credits")) {
			moviePrefetch(MOVIE_CREDITS);
			return;
		}
		if (!strcmp(room->id, "8-15") && !strcmp(warp->room, "8-16")) {
			moviePrefetch(MOVIE_BOWSER3);
			return;
		}
		if (!strcmp(room->id, "C-11") && !strcmp(warp->room, "9-08")) {
			moviePrefetch(MOVIE_KAMEK);
			return;
		}
		if ((warp->flags & WARP_PIPE) && !strcmp(room->id, "8-E1-2-2") && !strcmp(warp->room, "Castle") && !game.castleStar) {
			moviePrefetch(MOVIE_INTRO2);
			return;
		}
	}
	const Room *next = warp ? roomFind(warp->room) : NULL;
	if (!next)
		return;
	float cx, cy, x, y;
	warpTarget(&cx, &cy, &x, &y);
	worldPrefetchRoom(next, x, y, cx, cy);
}

// changecourse(): the next room, with Mario and the view where the script says
static void changeRoom(Mario *m, float *camX, float *camY)
{
	// a Level Designer level's ways go with the section Mario leaves
	static RoomWarp taken;
	taken = *warp;
	warp = &taken;
	if (!strcmp(warp->room, "Credits")) {
		// BC-3's warp1, once the up transition has covered the screen:
		// _root.gotoAndStop("Credits"), RemoveCourse() (main.c)
		credits = true;
		state = IDLE;
		return;
	}
	if (!strcmp(warp->room, "9-07") && !game.bossCheckpoint)
		game.gardenClosed = false; // 9-07's Platforms back on frame 1 (roomFind: its variant)
	const Room *next = roomFind(warp->room);
	if (next)
		areaTextStartChar(); // StartChar, before the new room's BackGFX changes Starnamenum
	if (!next) {
		cprintf("\x1b[31mRoom %s isn't there yet\x1b[0m\n", warp->room);
		m->action = m->shownAction = ACT_NONE;
		state = IDLE;
		return;
	}
	float cx, cy, x, y;
	warpTarget(&cx, &cy, &x, &y);
	if (next == room && ldIs(room)) {
		// DoorTrasition("XY"): Mario is put somewhere else in the same level
		marioEnterRoom(m, x, y);
		m->action = m->shownAction = ACT_NONE;
		*camX = cx + room->origin_x - 200;
		*camY = cy + room->origin_y - 120;
		warp = NULL;
		trans = NULL;
		worldStartIris();
		return;
	}
	const char *in = warp->in;
	bool newMusic = warp->flags & WARP_MUSIC;
	// C-4's door "C-4-L" (32 Star Coins), "Luigi Door": CurrentPlayer switches
	if (!strcmp(room->id, "C-4") && !strcmp(next->id, "C-4") && warp->x == 1100)
		game.luigi = !game.luigi;
	if ((warp->flags & WARP_PIPE) && !strcmp(room->id, "8-E1-2-2") && !strcmp(warp->room, "Castle") && !game.castleStar) {
		// door "C-Opening" without Star[39]: gotoAndStop("Intro2"); the film ends with
		// Restartcoins(), CharXscale = 100, CheatCastleRestore = false and
		// StartChar("Castle", 80, 60, 80, 60, ..., "StarIn")
		cx = x = 80;
		cy = y = 60;
		cheatCastleRestore = false;
		gameRestartCoins();
		intro2 = true;
		// Restartcoins() clears SaveFluddH, and StartChar gets Fluddpow ""
		m->fludd = FLUDD_NONE;
		marioFindNozzles(m);
		newMusic = true;
	}

	// 7-6's BackGFX, frame 2: Fluddpow = "", CanSwitchFludd = false (minifx.c).
	// Port: Bowser's fight (8-E2-2) too. The original only takes away
	// CanSwitchFludd there, though the sign before the pipes says it "disables"
	// FLUDD: Mario fought with the nozzle he came with.
	// 6-5's BackGFX (its stop() frame) and 8-E5-3's warp1 (to 8-E5-4): Fluddpow = "" too
	if ((warp->flags & WARP_NO_NOZZLE) || !strcmp(next->id, "7-6") || !strcmp(next->id, "8-E2-2") || !strcmp(next->id, "6-5") ||
	    !strcmp(next->id, "8-E5-4"))
		m->fludd = FLUDD_NONE;

	// 8-16's BackGFX, frame 1: SaveFluddH, R and T false, Fluddpow = ""
	if (!strcmp(next->id, "8-16")) {
		// 8-15's warp1: gotoAndStop("BowserBattle3"), the film, then 8-16
		if (!strcmp(room->id, "8-15"))
			bowser3Film = true;
		m->fludd = FLUDD_NONE;
		game.saveFludd = 0;
		m->hasHover = m->hasRocket = m->hasTurbo = false;
	}

	// the pipes between C-13 and 8-12 (doors "8-12-Warp" and "C-13-Warp"):
	// Fluddpow = "", lvl8keyA to D false, lvl8keyE true, and their music
	bool c13 = !strcmp(room->id, "C-13") && !strcmp(next->id, "8-12");
	if (c13 || (!strcmp(room->id, "8-12") && !strcmp(next->id, "C-13"))) {
		m->fludd = FLUDD_NONE;
		game.lvl8Keys = LVL8_KEY_E;
		if (c13)
			musicPlay("romfs:/music/bowsertrapintro.ogg", "romfs:/music/bowsertraprepeat.ogg");
		else
			musicPlay("romfs:/music/bowserplan_intro.ogg", "romfs:/music/bowserplan_repeat.ogg");
	}

	if (!strcmp(next->id, "9-08")) {
		// C-11's warp1: BossCheckpoint = false, gotoAndStop("KamekBattle2"): the film,
		// then StartChar("9-08", 0, 0, 0, 0, ...); 9-08's BackGFX, frame 0:
		// Starnamenum = 51, Restartcoins()
		if (!strcmp(room->id, "C-11"))
			kamekFilm = true;
		game.bossCheckpoint = false;
		game.starnum = 51;
		gameRestartCoins();
		game.bigBullyDefeated = false;
	}

	// the castle's ways into 9-03, 9-03-2, 9-05, 9-10 and 9-11: Fluddpow = "",
	// Restartcoins() before changecourse()
	static const char *const restart[] = {"9-03", "9-03-2", "9-05", "9-10", "9-11"};
	for (int i = 0; i < (int)(sizeof(restart) / sizeof(restart[0])); i++) {
		if (!strcmp(next->id, restart[i]) && worldIsCastle(room->id)) {
			gameRestartAll();
			m->fludd = FLUDD_NONE;
			marioFindNozzles(m);
		}
	}
	if (!strcmp(next->id, "8-1") || !strcmp(next->id, "8-12")) {
		// "C-13 BG" (the Sling Star's film) and the 8-12-Warp door: Playinglevel = 8
		game.level = 8;
	}
	if (!strcmp(next->id, "C-13") && !strcmp(room->id, "8-12"))
		game.level = 0; // the C-13-Warp door: Playinglevel = 0
	int sn = worldRoomStarnum(next->id);
	if (sn >= 0)
		game.starnum = sn;

	// the grounds' warp2 (to K-1): Fluddpow = "", Restartcoins()
	if (!strcmp(next->id, "K-1") && !strcmp(room->id, "Castle")) {
		gameRestartCoins();
		m->fludd = FLUDD_NONE;
		marioFindNozzles(m);
	}

	if (!strcmp(next->id, "9-07") && !strcmp(room->id, "C-O")) {
		// C-O's warp1: RestartFludd() (SaveFluddH, R, T and Fluddpow cleared),
		// BossCheckpoint = false
		game.saveFludd = 0;
		m->fludd = FLUDD_NONE;
		marioFindNozzles(m);
		game.bossCheckpoint = false;
	}

	if (!strcmp(next->id, "8-E3-1")) {
		// 8-E3-1 BackGFX, frame 0: Playinglevel = 0, Fluddpow = "", Restartcoins()
		gameRestartCoins();
		m->fludd = FLUDD_NONE;
		marioFindNozzles(m);
	}

	// the song asked for first: it opens on the music thread while the room loads
	if (newMusic)
		musicPlayRoom(next->id);
	bool wasCastle = worldIsCastle(room->id);
	nextCourseX = cx;
	nextCourseY = cy;
	bool loaded = worldLoad(next, x, y);
	areaTextRoom(loaded ? next : NULL);
	if (!loaded)
		cprintf("\x1b[31mCould not load room %s\x1b[0m\n", next->id);
	if (missing)
		cprintf("\x1b[31m%d tiles of %s missing\x1b[0m\n", missing, next->id);
	if (newMusic)
		powerupsReset(); // StartChar(..., resetmusic)
	marioEnterRoom(m, x, y);
	// in or out of the castle by a door or a pipe (9-02, Bowser's trapdoor...):
	// changecourse() would keep Fluddpow, but FLUDD only comes with what the
	// course (or the castle) gives, as when a course starts from its painting
	if (wasCastle != worldIsCastle(next->id)) {
		m->fludd = FLUDD_NONE;
		game.saveFludd = 0;
		marioFindNozzles(m);
	}
	// 8-12's and 8-13's BackGFX, frame 0: SaveFluddH = true, SaveFluddR and T
	// false, Fluddpow = "H" (and CanSwitchFludd = false: minifx.c)
	if (!strcmp(next->id, "8-12") || !strcmp(next->id, "8-13")) {
		game.saveFludd = 1;
		marioFindNozzles(m);
		m->hasRocket = m->hasTurbo = false;
		m->fludd = FLUDD_HOVER;
	}
	// a nozzle taken away above is not drawn on the first frame of the room
	// either (shownFludd only follows on Mario's next update)
	if (m->fludd == FLUDD_NONE)
		m->shownFludd = FLUDD_NONE;
	// StartChar puts the point (camX, camY) of the room in the middle of the stage
	*camX = cx + next->origin_x - 200;
	*camY = cy + next->origin_y - 120;
	bool door = warp->kind == WARP_DOOR;
	warp = NULL;
	trans = findTransition(in);
	transFrame = 0;
	state = trans ? IN : IDLE;
	if (door)
		worldStartIris();
}

// "Invisible Door" with walk = "warppipe": Down with Mario's feet on its box, not
// in the air and not busy. Checked before Mario's engine, which would take Down
// on the ground for a dive.
// Up (Down for walk = "front") in front of a door
static void enterDoor(Mario *m, const RoomWarp *w)
{
	// a locked door: doorlockfunction() says why
	if (castleDoorLocked(room, w->x0, w->y0, m))
		return;
	if (!roomThere(w->room)) {
		castleDoorMessage(missingText, w->x0 - room->origin_x, m);
		return;
	}
	warp = w;
	warpX = m->x;
	warpY = m->y;
	doorX = w->x0;
	prefetchWarp();
	marioStartWarp(m);
	trans = NULL;
	doorTicks = marioFrame = 0;
	if (castleDoorFirstOpen(room, w->x0, w->y0, &unlockItem)) {
		doorsUnlockItem(unlockItem);
		state = DOOR_UNLOCK;
		return;
	}
	doorsOpen(w->x0, w->y0);
	state = DOOR_OUT;
}

// "8-Front Door Animation", frame 2: its box (a Blank Movieclip 1.467 x 1.012 at
// (0.5, 60.5)) hit by Mario's feet, not in the air and not busy, Up without
// Left or Right
static bool bigDoorHere(const Mario *m, const RoomWarp *w, const RoomEntity *e)
{
	float k = e->m[3] ? e->m[3] : 1;
	float cx = w->x0 + 0.5f * k, cy = w->y0 + 60.5f * k;
	float fx = m->x + room->origin_x, fy = m->y + room->origin_y;
	return fabsf(fx - cx) <= 26.5f * 1.467f * k && fabsf(fy - cy) <= 8 * 1.012f * k + 2;
}

static void enterBigDoor(Mario *m, const RoomWarp *w)
{
	if (!roomThere(w->room)) {
		castleDoorMessage(missingText, w->x0 - room->origin_x, m);
		return;
	}
	// attack = true, xspeed = 0, attackFrame = "BigDoor", _root.door = doorplace, play()
	warp = w;
	warpX = m->x;
	warpY = m->y;
	doorX = w->x0;
	prefetchWarp();
	marioStartWarp(m);
	trans = NULL;
	doorTicks = marioFrame = 0;
	doorsOpen(w->x0, w->y0);
	state = BIGDOOR_OUT;
}

// WARP_GATED: 8-12's warp1 and pipe come with BackGFX's frames 2 and 3, once
// the Clown Car is beaten; C-13's pipe (FrontGFX frame 3, "C-13 WarpPipe") with BowserKey3;
// C-10's warp1 to C-2 with BowserKey2
static bool gateOpen(const RoomWarp *w)
{
	if (!(w->flags & WARP_GATED))
		return true;
	if (!strcmp(room->id, "C-13"))
		return game.bowserKey3;
	if (!strcmp(room->id, "C-10"))
		return game.bowserKey2 || cheatCastleUnlock;
	return game.lvl8Keys & LVL8_KEY_E;
}

void worldPipeCheck(Mario *m)
{
	if (!room || state != IDLE || !downHeld || sideHeld || m->air || m->action != ACT_NONE)
		return;
	float fx = m->x + room->origin_x, fy = m->y + room->origin_y;
	for (int i = 0; i < room->warp_count; i++) {
		const RoomWarp *w = &room->warps[i];
		if (w->kind == WARP_DOOR && !(w->flags & WARP_PIPE) && frontDoor(w)) {
			// walk = "front" (4-2's way out): Down, before Down makes Mario crouch
			if (atDoor(m, w)) {
				enterDoor(m, w);
				return;
			}
			continue;
		}
		if (w->kind != WARP_DOOR || !(w->flags & WARP_PIPE) || fabsf(fx - w->x0) > 18 ||
		    fy < w->y0 - 40 || fy > w->y0 + 30 || !roomThere(w->room) || !gateOpen(w))
			continue;
		// "Castle Grounds Warpipe" and its ground: only there once Star[41] is got
		if (!strcmp(w->room, "8-E3-1") && !strcmp(room->id, "Castle") && !game.star[41])
			continue;
		warp = w;
		warpX = m->x;
		warpY = m->y;
		doorX = w->x0;
		prefetchWarp();
		// attack = true, xspeed = 0, attackFrame = "WarpPipe"
		m->xspeed = 0;
		m->yspeed = fmaxf(0, m->yspeed);
		m->action = m->shownAction = ACT_PIPE;
		trans = NULL;
		doorTicks = marioFrame = 0;
		state = PIPE_OUT;
		return;
	}
}

static RoomWarp scripted;
static bool scriptedWarp;

void worldWarpTo(const char *id, float x, float y, const char *in, bool music)
{
	scripted = (RoomWarp){ WARP_ZONE, 0, 0, 0, 0, id, NULL, in, x, y, x, y, 0, music ? WARP_MUSIC : 0, 0, 0 };
	scriptedWarp = true;
}

void worldSwapVariant(void)
{
	const Room *v = room ? roomFind(room->id) : NULL;
	if (!v || v == room)
		return;
	bool masks = v->solid_path != room->solid_path || v->semi_path != room->semi_path;
	freeTiles();
	memset(failed, 0, sizeof(failed));
	room = v;
	if (masks)
		colReloadMasks(v);
}

void worldUpdate(Mario *m, float *camX, float *camY)
{
	if (!room)
		return;
	// wanted again on every tick until the next room starts
	if (warp && worldWarping())
		prefetchWarp();
	if (scriptedWarp && state == IDLE) {
		scriptedWarp = false;
		warp = &scripted;
		warpX = m->x;
		warpY = m->y;
		changeRoom(m, camX, camY);
		if (scripted.in && !strcmp(scripted.in, "StarIn"))
			worldStartIris();
		return;
	}
	castleColorTick();
	if (pipeFrame >= 0 && pipeFrame < 40)
		pipeFrame++; // stop() on frame 40
	if (state == OUT) {
		// the frame that sets _root.warpframe has been shown: next room
		if (transFrame >= trans->warpAt || transFrame >= trans->length - 1)
			changeRoom(m, camX, camY);
		else
			transFrame++;
		return;
	}
	if (state == PIPE_OUT) {
		// "Invisible Door" from its "play" frame: Mario is pulled to its middle for 13 ticks
		if (doorTicks++ < DOOR_PULL_TICKS)
			m->x += (doorX - room->origin_x - m->x) / 5;
		if (marioFrame >= PIPE_CHANGE_AT) {
			changeRoom(m, camX, camY);
			return;
		}
		marioFrame = doorsMarioNext(MARIO_ANIM_PIPE, marioFrame, m->fludd != FLUDD_NONE);
		if (marioFrame == PIPE_SOUND_AT)
			sfxPlay(SFX_WARP_PIPE);
		return;
	}
	if (state == DOOR_UNLOCK) {
		// "UnlockDoor": Mario is pulled to the door's middle until charClip.frame.done,
		// then goes in ("Door"). "Mario Unlock Door": "Star Swish" on frame 5, done on
		// 31; with an unlockitem (_root.unlockdooritem == "Item") frame 3 goes to "Item"
		// (32), where he holds it up: "TimerEnd" on 63, done on 83
		m->x += (doorX - room->origin_x - m->x) / 5;
		if (++marioFrame == 2 && unlockItem >= 0)
			marioFrame = 32;
		if (marioFrame == 4)
			sfxPlay(SFX_STAR_SWISH);
		if (marioFrame == 63)
			sfxPlay(SFX_TIMER_END);
		if (marioFrame >= (unlockItem >= 0 ? doorsMarioFrames(MARIO_ANIM_UNLOCK) : 32)) {
			doorsOpen(warp->x0, warp->y0);
			doorTicks = marioFrame = 0;
			state = DOOR_OUT;
		}
		return;
	}
	if (state == BIGDOOR_OUT) {
		// the door's frames 3 to 18: X = _x + _parent._x; Char._x += (X - Char._x) / 10
		if (doorTicks++ < 16)
			m->x += (doorX - room->origin_x - m->x) / 10;
		if (marioFrame >= BIGDOOR_CHANGE_AT)
			changeRoom(m, camX, camY);
		else
			marioFrame = doorsMarioNext(MARIO_ANIM_BIGDOOR, marioFrame, m->fludd != FLUDD_NONE);
		return;
	}
	if (state == DOOR_OUT) {
		// Mario goes to the door's middle ("Main Door Clip": _x += (X - _x) / 5) and in
		if (doorTicks++ < DOOR_PULL_TICKS)
			m->x += (doorX - room->origin_x - m->x) / 5;
		if (marioFrame >= DOOR_CHANGE_AT)
			changeRoom(m, camX, camY);
		else
			marioFrame = doorsMarioNext(MARIO_ANIM_DOOR, marioFrame, m->fludd != FLUDD_NONE);
		return;
	}
	if (state == IRIS_IN && ++irisFrame >= iris->length)
		state = IDLE;
	if (state == IN && ++transFrame >= trans->length)
		state = IDLE;
	// a locked door that leads nowhere (2-2A's house): only its message
	for (int i = 0; i < room->entity_count && state == IDLE && upHeld && !m->air && m->action == ACT_NONE; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_DOOR || !e->text || paramFind(e->text, "doorplace") ||
		    !paramIs(e->text, "locked", "true", false))
			continue;
		if (doorBoxHit(m, e) && castleDoorLocked(room, e->x, e->y, m))
			return;
	}
	bool touchingMissing = false;
	for (int i = 0; i < room->warp_count; i++) {
		const RoomWarp *w = &room->warps[i];
		if (w->kind == WARP_DOOR) {
			bool pipe = w->flags & WARP_PIPE;
			// walk = "front": worldPipeCheck ("FrontDoor": the port shows the usual "Door" frames)
			if (frontDoor(w))
				continue;
			const RoomEntity *big = bigDoorClip(w);
			if (big) {
				if (state == IDLE && upHeld && !sideHeld && !m->air && m->action == ACT_NONE && bigDoorHere(m, w, big)) {
					enterBigDoor(m, w);
					return;
				}
				continue;
			}
			// 5-4's way into the volcano: "if (_root.L5VolErupt == true || _root.L5VolStar == true) _y = 2000"
			if (!strcmp(w->room, "5-5") && !strcmp(room->id, "5-4") && (game.l5VolErupt || game.l5VolStar))
				continue;
			if (pipe)
				continue; // worldPipeCheck
			if (state != IDLE || !upHeld || m->air || m->action != ACT_NONE || !atDoor(m, w))
				continue;
			// C-1: the 9-01 painting is right above C-9's door, Up there is for it
			if (castlePaintingHere(m))
				continue;
			enterDoor(m, w);
			return;
		}
		if (w->kind != WARP_ZONE)
			continue;
		if (kamekWarpsOff())
			continue; // 9-07: the garden closed by Kamek
		if (sideWall(w))
			continue; // a wall (worldLoad)
		if (!touches(m, w))
			continue;
		if (w->flags & WARP_RISING && m->yspeed > 0)
			continue;
		if ((w->flags & WARP_UP && m->yspeed >= 0) || (w->flags & WARP_DOWN && m->yspeed <= 0))
			continue;
		// "_root.Star[n] == true && this.warpN.hitTest(...)" (Star[39] is kept apart)
		if (w->flags & WARP_STAR && !((w->flags >> 8) == 39 ? game.castleStar : game.star[w->flags >> 8]))
			continue;
		if (!gateOpen(w))
			continue;
		if (!roomThere(w->room) && strcmp(w->room, "Credits")) {
			// port: once each time Mario comes in (C-7's tower up to 9-05)
			touchingMissing = true;
			if (missingZone != w) {
				missingZone = w;
				castleDoorMessage(missingText, m->x, m);
				return;
			}
			continue;
		}
		warp = w;
		warpX = m->x;
		warpY = m->y;
		prefetchWarp();
		marioStartWarp(m);
		trans = findTransition(w->out);
		transFrame = 0;
		state = OUT;
		if (!trans)
			changeRoom(m, camX, camY);
		return;
	}
	if (!touchingMissing)
		missingZone = NULL;
}

// The castle's colors: the tutorial's "Color Back GFX" / "Color Front GFX" and
// the "Castle Colored" backgrounds get darker with fewer Shines. Their code:
// color = round(TotalStars * 1.5) + 25, then each tick
// color += round(TotalStars * 1.5 + 25 - color) / 7, and a color transform
// multiplies red, green and blue by (color / 2 + 50 - |100 - color| / 3) %.
// Over 100 it gets brighter than the art, which a tint can't do: kept at 100%.
// _root.CheatCastleRestore puts the color at 100: it is set when a file with
// no Shine starts (the tutorial is in daylight) and cleared by "Intro Movie 2",
// after the tutorial (worldSetCastleRestore).
static float castleColor;

static bool castleRestore(void)
{
	return cheatCastleRestore;
}

bool worldCastleRestore(void)
{
	return cheatCastleRestore;
}

static void castleColorStart(void)
{
	castleColor = castleRestore() ? 100 : roundf(game.shines * 1.5f) + 25;
}

static void castleColorTick(void)
{
	castleColor += roundf(game.shines * 1.5f + 25 - castleColor) / 7;
	if (castleRestore())
		castleColor = 100;
}

static bool coloredRoom(const char *id)
{
	return strncmp(id, "8-E1", 4) == 0;
}

static bool coloredBackground(const char *id)
{
	return strncmp(id, "CastleColored", 13) == 0 || strncmp(id, "8-E1", 4) == 0;
}

// NULL when drawn as they are
static const C2D_ImageTint *castleTint(bool colored)
{
	static C2D_ImageTint tint;
	if (!colored)
		return NULL;
	float c = castleColor;
	if (c > 100)
		c += fabsf(100 - c) * 2.5f;
	float k = (c * 0.5f + 50 - fabsf(100 - c) / 3) / 100;
	if (k >= 1)
		return NULL;
	C2D_PlainImageTint(&tint, C2D_Color32(0, 0, 0, 255), 1 - fmaxf(k, 0));
	return &tint;
}

// the castle's grounds: "Castle Back GFX" and "Castle Front GFX" darken themselves
// like the "Castle Colored" backgrounds (myColor = new Color(this)). Everything in
// BackGFX is darkened, its objects too: main.c covers the backgrounds, the back
// tiles and the objects with black (worldCastleShade) before Mario; FrontGFX's
// tiles are tinted
static bool castleGrounds(void)
{
	return room && !strcmp(room->id, "Castle");
}

float worldCastleShade(void)
{
	if (!castleGrounds())
		return 0;
	const C2D_ImageTint *t = castleTint(true);
	return t ? t->corners[0].blend : 0;
}

void worldDrawLayer(int layer, int camX, int camY, int screenW, int screenH)
{
	if (!room)
		return;
	if (ldOn()) {
		ldDraw(layer, camX, camY, screenW, screenH);
		return;
	}
	const C2D_ImageTint *tint = castleTint(coloredRoom(room->id) || (layer == LAYER_FRONT && castleGrounds()));
	// C-13's cinema fades BackGFX and FrontGFX out
	C2D_ImageTint fade;
	if (c13bgRoomAlpha() < 1) {
		C2D_AlphaImageTint(&fade, c13bgRoomAlpha());
		tint = &fade;
	}
	for (int i = 0; i < room->tile_count && i < MAX_TILES; i++) {
		const RoomTile *t = &room->tiles[i];
		if (t->layer != layer || !sheets[i])
			continue;
		int w = images[i].subtex->width, h = images[i].subtex->height;
		if (t->x + w <= camX || t->x >= camX + screenW || t->y + h <= camY || t->y >= camY + screenH)
			continue;
		C2D_DrawImageAt(images[i], t->x - camX, t->y - camY, 0.5f, tint, 1.0f, 1.0f);
	}
	// 8-E1-1's pipe: still for 9 frames, 50 pixels down over 30 (easing 100), gone on frame 40
	if (layer == LAYER_BACK && pipeSheet && pipeFrame >= 0 && pipeFrame < 40) {
		float u = pipeFrame < 9 ? 0 : fminf((pipeFrame - 9) / 30.0f, 1);
		float dy = 50 * (u + u * (1 - u));
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(pipeSheet, 0), floorf(PIPE_X + WARPPIPE_X - camX),
		                floorf(PIPE_Y + dy + WARPPIPE_Y - camY), 0.5f, tint, 1.0f, 1.0f);
	}
}

void worldDrawBackgrounds(int camX, int camY, int viewW, int viewH, float zoom)
{
	if (!room)
		return;
	// the point of the room in the middle of the screen, in the original's coordinates
	float midX = camX + viewW / 2.0f - room->origin_x, midY = camY + viewH / 2.0f - room->origin_y;
	// a Level Designer level: BGCourse.BG._x += xdiff / 10...
	float shiftX, shiftY;
	ldBackgroundShift(&shiftX, &shiftY);
	midX -= shiftX;
	midY -= shiftY;
	for (int k = 0; k < BG_COUNT; k++) {
		const RoomBackground *bg = bgLoaded[k];
		// 8-13 to 8-15's "Background" is only small meteors (meteor8.c)
		bool meteors = k == 1 && meteor8BgOn();
		if (!bg && !meteors)
			continue;
		// the clip's origin: the middle of the screen, minus a part of the view's moves
		float ox = 200, oy = 120;
		if (bgDivide[k] > 0) {
			ox -= midX / bgDivide[k];
			oy -= midY / bgDivide[k];
		}
		// CharCode scales them by a part of the zoom, around the middle of the
		// screen: BGCourse (coursescale-100)/5+100, MidBackground /2, BGCloseCourse /1
		float s = 1 + (zoom - 1) * bgZoom[k];
		float hw = 200 / s, hh = 120 / s;
		if (s != 1) {
			C2D_ViewTranslate(200, 120);
			C2D_ViewScale(s, s);
			C2D_ViewTranslate(-200, -120);
		}
		// C-13's cinema moves "C-13BG" and draws on both
		if (meteors)
			meteor8DrawBg(floorf(ox), floorf(oy));
		if (!bg) {
			if (s != 1)
				C2D_ViewReset();
			continue;
		}
		c13bgDraw(k, false, floorf(ox), floorf(oy));
		int x0 = (int)floorf(ox) - bg->origin_x, y0 = (int)floorf(oy + c13bgTilesY(k)) - bg->origin_y;
		for (int i = 0; i < bg->tile_count && i < MAX_BG_TILES; i++) {
			int x = x0 + bg->tiles[i].x, y = y0 + bg->tiles[i].y;
			if (!bgSheets[k][i]) {
				// not loaded yet: asked for once it's near the view
				bgWanted[k][i] = x + TILE_SIZE > 200 - hw - BG_MARGIN && x < 200 + hw + BG_MARGIN &&
				                 y + TILE_SIZE > 120 - hh - BG_MARGIN && y < 120 + hh + BG_MARGIN;
				bgShown[k][i] = x + TILE_SIZE > 200 - hw && x < 200 + hw && y + TILE_SIZE > 120 - hh && y < 120 + hh;
				continue;
			}
			int w = bgImages[k][i].subtex->width, h = bgImages[k][i].subtex->height;
			if (x + w <= 200 - hw || x >= 200 + hw || y + h <= 120 - hh || y >= 120 + hh)
				continue;
			C2D_DrawImageAt(bgImages[k][i], x, y, 0.5f, castleTint(coloredBackground(bg->id) && !castleGrounds()), 1.0f, 1.0f);
		}
		c13bgDraw(k, true, floorf(ox), floorf(oy));
		if (!strcmp(bg->id, "8-16BG"))
			decorDrawBg816(floorf(ox), floorf(oy));
		if (s != 1)
			C2D_ViewReset();
	}
}

static void drawSpans(const Transition *t, int f)
{
	u32 black = C2D_Color32(0, 0, 0, 255);
	const unsigned short *s = t->spans + f * t->lines * 2;
	// the shapes stop a few pixels short of the screen's edges on some frames
	// ("lefttransition" ends at 394, "downtransition" at 235): a thin band of the
	// room showed there, so a span that nearly reaches an edge goes to it
	// The side ones also stop 4 pixels above the bottom (their last two rows are
	// empty on almost every frame): the room's bottom row showed as a line under
	// the black, so empty rows at the end take the last row that has a span
	const int full = t->vertical ? 240 : 400, snap = 8;
	const unsigned short *last = NULL;
	for (int i = 0; i < t->lines; i++, s += 2) {
		const unsigned short *p = s;
		if (s[1] <= s[0]) {
			bool trailing = true;
			for (int j = i + 1; j < t->lines && trailing; j++)
				trailing = s[(j - i) * 2 + 1] <= s[(j - i) * 2];
			if (!trailing || !last)
				continue;
			p = last;
		} else
			last = s;
		int a = p[0] <= snap ? 0 : p[0], b = p[1] >= full - snap ? full : p[1];
		if (t->vertical)
			C2D_DrawRectSolid(i * TRANSITION_LINE, a, 0.5f, TRANSITION_LINE, b - a, black);
		else
			C2D_DrawRectSolid(a, i * TRANSITION_LINE, 0.5f, b - a, TRANSITION_LINE, black);
	}
}

// the star of a door, a pipe or a warp on the screen now (frame of its iris)
static const Iris *currentIris(int *f)
{
	*f = 0;
	if (state == IRIS_IN) {
		*f = irisFrame;
		return iris;
	}
	if (state == DOOR_OUT && marioFrame >= DOOR_BLACKOUT_AT) {
		*f = marioFrame - DOOR_BLACKOUT_AT;
		return findIris("Blackout");
	}
	if (state == PIPE_OUT && marioFrame >= PIPE_BLACKOUT_AT) {
		*f = marioFrame - PIPE_BLACKOUT_AT;
		return findIris("Blackout");
	}
	if (state == BIGDOOR_OUT && marioFrame >= BIGDOOR_BLACKOUT_AT) {
		*f = marioFrame - BIGDOOR_BLACKOUT_AT;
		return findIris("Blackout");
	}
	return NULL;
}

void worldDrawTransition(void)
{
	int f;
	const Iris *ir = currentIris(&f);
	if (ir) {
		drawIrisFrame(ir, f, 0, 400);
		return;
	}
	if (state == IDLE || !trans)
		return;
	drawSpans(trans, transFrame);
}

int worldIrisKey(void)
{
	int f;
	const Iris *ir = currentIris(&f);
	if (!ir)
		return -1;
	if (f >= ir->length)
		f = ir->length - 1;
	return (int)(ir - irises) * 1024 + f;
}

void worldDrawIris(float dx, float w)
{
	int f;
	const Iris *ir = currentIris(&f);
	if (ir)
		drawIrisFrame(ir, f, dx, w);
}

// black everywhere but the star: the complement of the holes on each line, the
// top screen's lines moved by dx, on a screen w wide
static void drawIrisFrame(const Iris *ir, int f, float dx, float w)
{
	u32 black = C2D_Color32(0, 0, 0, 255);
	if (f >= ir->length)
		f = ir->length - 1;
	const int lines = 120, lineH = 240 / lines;
	const unsigned short *h = ir->holes + f * lines * IRIS_HOLES * 2;
	for (int i = 0; i < lines; i++, h += IRIS_HOLES * 2) {
		float x = 0;
		for (int k = 0; k < IRIS_HOLES; k++) {
			float a = h[k * 2] + dx, b = h[k * 2 + 1] + dx;
			if (b <= a)
				continue;
			if (a > w)
				a = w;
			if (a > x)
				C2D_DrawRectSolid(x, i * lineH, 0.5f, a - x, lineH, black);
			if (b > x)
				x = b;
		}
		if (x < w)
			C2D_DrawRectSolid(x, i * lineH, 0.5f, w - x, lineH, black);
	}
}

void worldDrawIrisFrame(const char *id, int frame)
{
	const Iris *ir = findIris(id);
	if (ir && frame >= 0 && frame < ir->length)
		drawIrisFrame(ir, frame, 0, 400);
}

void worldDrawTransitionFrame(const char *id, int frame)
{
	const Transition *t = findTransition(id);
	if (t && frame >= 0 && frame < t->length)
		drawSpans(t, frame);
}
