#include <3ds.h>

// from the Makefile
#ifndef APP_VERSION
#define APP_VERSION "?"
#endif
#ifndef BUILD_COMMIT
#define BUILD_COMMIT "?"
#endif
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

#include "room.h"
#include "rooms.h"
#include "collision.h"
#include "mario.h"
#include "areatext.h"
#include "hud.h"
#include "coins.h"
#include "objects.h"
#include "object_sprites.h"
#include "message.h"
#include "game.h"
#include "enemies.h"
#include "signs.h"
#include "hints.h"
#include "boxes.h"
#include "items.h"
#include "readahead.h"
#include "world.h"
#include "doors.h"
#include "music.h"
#include "platforms.h"
#include "koopas.h"
#include "trap.h"
#include "bowser.h"
#include "kamek.h"
#include "cinema.h"
#include "cheeps.h"
#include "orb.h"
#include "stars.h"
#include "king.h"
#include "edges.h"
#include "select.h"
#include "movie.h"
#include "ldeditor.h"
#include "ldlevel.h"
#include "ldmenu.h"
#include "sfx.h"
#include "cannon.h"
#include "menu.h"
#include "preloader.h"
#include "pause.h"
#include "camera.h"
#include "castle.h"
#include "score.h"
#include "powerups.h"
#include "sling.h"
#include "castlefx.h"
#include "minifx.h"
#include "puffs.h"
#include "hazy.h"
#include "mansion.h"
#include "castle8.h"
#include "meteor8.h"
#include "credits.h"
#include "clowncar.h"
#include "lavaland.h"
#include "rainbow.h"
#include "conveyor.h"
#include "decor.h"
#include "steps.h"
#include "zones.h"
#include "toads.h"
#include "oneup.h"
#include "water.h"
#include "balls.h"
#include "mariocinema.h"
#include "ambient.h"
#include "controls.h"
#include "lang.h"
#include "bottom.h"
#include "log.h"

#define SCREEN_W 400
#define SCREEN_H 240

// The original game runs at 32 fps, the 3DS screen at ~59.83 Hz
// The original runs at 32 frames a second. The ticks are counted from the
// time that went by, not from the frames shown: at 52 frames a second (New
// 2DS XL) the game ran 13% too slowly. After a long frame (a room loading) it
// catches up 50 ms at most.
#define TICKS_PER_SECOND 32.0f
#define MAX_FRAME_TIME 0.05f

// the stage of the original is black: indoor rooms without a background
// (the painting rooms of the castle among them) show black around the
// tiles; the castle grounds keep their sky
static u32 roomClearColor(const Room *room, u32 sky)
{
	if (!room || !strcmp(room->id, "Castle"))
		return sky;
	for (int i = 0; i < BG_COUNT; i++)
		if (room->backgrounds[i])
			return sky;
	return C2D_Color32(0, 0, 0, 255);
}

// a line of the debug screen: cut or padded to the console's width (40
// columns: a full line wraps, and the lines under it would move down and stay
// doubled on the screen)
static void dbgLine(const char *fmt, ...)
{
	char line[96];
	va_list a;
	va_start(a, fmt);
	vsnprintf(line, sizeof(line), tr(fmt), a);
	va_end(a);
	// 39 letters, padded with spaces: a Spanish letter is two bytes of UTF-8
	// but one character on the console (cprintf turns it into the font's own)
	int n = 0, letters = 0;
	while (line[n] && letters < 39) {
		n++;
		while (((unsigned char)line[n] & 0xC0) == 0x80)
			n++;
		letters++;
	}
	cprintf("%.*s%*s\n", n, line, 39 - letters, "");
}

typedef enum { SCREEN_MENU, SCREEN_MOVIE, SCREEN_SELECT, SCREEN_PLAY, SCREEN_PRELOAD, SCREEN_EDIT } Screen;

static Mario mario;
static float camX, camY;
// the view is put on Mario at once, through CamEdge: a room put up, a respawn
// (ReviveMario builds the room again), a door within the room
static bool camSnap = true;
static bool camLost; // Mario fell into CamEdge: the view doesn't go down (edges.h)

static bool inCastle;
static int respawn; // the frame of "Mario (none) Respawn", 0: not respawning
// StartChar("Castle", -1100, 100, ...): the far left of the castle grounds
#define HUB_START_X -1100
#define HUB_START_Y 100

// StartChar(room, x, y, ...): Mario and the view in a room, its music started over
// StartChar without resetmusic: the song goes on
static bool startKeepMusic;

static bool startRoom(const char *id, float x, float y, int facing)
{
	const Room *r = roomFind(id);
	respawn = 0;
	// asked for first: the track opens on the music thread while the room loads
	if (!startKeepMusic)
		musicPlayRoom(id);
	// RemoveCourse() took the Stats Clip (and an area name) away; StartChar
	areaTextClear();
	areaTextStartChar();
	bool ok = r && worldLoad(r, x, y);
	areaTextRoom(ok ? r : NULL);
	marioInit(&mario, x, y);
	if (facing)
		mario.facing = facing;
	// StartChar(..., "", ...) after Restartcoins(): no nozzle on (Fluddpow = ""), the hover one
	// can be picked in the pause menu if it was found in this level (FluddArray, SaveFluddH)
	marioFindNozzles(&mario);
	mario.fludd = FLUDD_NONE;
	starsReset();
	castleReset();
	const Room *room = worldRoom();
	camX = room ? mario.x + room->origin_x - SCREEN_W / 2 : 0;
	camY = room ? mario.y + room->origin_y - SCREEN_H / 2 : 0;
	camSnap = true;
	if (!ok)
		cprintf("\x1b[31mCould not load room %s\x1b[0m\n", id);
	return ok;
}

// _root.TestLevel(): a Level Designer level, from its code (no room may be up)
static bool levelFromMenu; // it was picked in the menus' list: back there after it
static bool levelFromEditor; // or tried from the Level Designer
static const char *levelError;

static bool startLevel(const char *code, size_t len)
{
	const char *id;
	float x, y;
	int facing;
	gameStartCourse(0);
	LdError e = ldOpen(code, len);
	if (e != LD_OK || !ldStart(&id, &x, &y, &facing)) {
		levelError = ldErrorText(e != LD_OK ? e : LD_ERR_MEMORY);
		cprintf("\x1b[31m%s\x1b[0m\n", levelError);
		ldClose();
		inCastle = true;
		return false;
	}
	inCastle = false;
	bool ok = startRoom(id, x, y, facing);
	if (*ldName())
		areaTextCall(ldName()); // AreaTextClipF(LDCourseName)
	return ok;
}

static int selectLevel = 1; // _root.Playinglevel set by gotoCourseSelect(n) / gotoMiniCourseSelect(n)

static void firstRoom(int level, char *id, size_t len)
{
	if (level >= 9)
		snprintf(id, len, "M%d-1", level - 8);
	else
		snprintf(id, len, "%d-1", level);
}

// _root.StartNewCourse("1-1"): every room of the course starts over
static bool startCourse(int star)
{
	gameStartCourse(star);
	game.level = selectLevel;
	inCastle = false;
	// _root.StartBombombBattlefield(): StartChar("1-1", 0, 0, 0, 0) puts Mario at the room's origin;
	// a mini course: StartNewCourse("M" + Playinglevelnum + "-1")
	// StartNewCourse(Playinglevel + "-1", false, "Fromwhite")
	char first[16];
	firstRoom(selectLevel, first, sizeof first);
	if (selectLevel == 10) // _root["M2-1WaterLevel"] = -200
		game.m21WaterLevel = -200;
	bool ok = startRoom(first, 0, 0, 0);
	if (!selectWithNozzles()) // the star select's choice (asked for)
		mario.hasHover = mario.hasRocket = mario.hasTurbo = false;
	return ok;
}

// where ReturnToCastle() puts Mario: in front of the painting with a new star
// (PaintingPosition[Playinglevel]: C-1 for a Shine of the castle), else outside;
// LastItemGot == "BowserKey1": out of C-5's trapdoor
static void castleReturn(bool newStar, const char **id, float *x, float *y)
{
	*id = "Castle";
	*x = 0;
	*y = -100;
	if (newStar && game.lastKey) {
		*id = "C-5";
		*x = -450;
		*y = 50;
	} else if (newStar) {
		castlePaintingPosition(game.lastLevel, id, x, y);
	}
}

// _root.ReturnToCastle()
static void startCastle(bool newStar, bool gameOver)
{
	gameStartCourse(0);
	inCastle = true;
	const char *id;
	float x, y;
	castleReturn(newStar, &id, &x, &y);
	bool key = newStar && game.lastKey;
	if (key)
		castleFxTrapOpen = true; // the trapdoor open
	game.lastKey = false;
	startRoom(id, x, y, 0);
	if (key)
		castleExitStartKey();
	else if (newStar)
		castleExitStart(game.lastStarOld); // attackFrame = "ExitPainting"
	if (gameOver)
		castleExitStartGameOver();
}

// a file opens on "StarIn": a new one in the tutorial (the last frame of
// "Intro Movie": CheatCastleRestore = true, StartChar("8-E1-1", 0, 0, ...)),
// else on the castle grounds, Mario turned left
static void startFile(void)
{
	worldSetCastleRestore(game.shines == 0);
	if (game.shines == 0)
		startRoom("8-E1-1", 0, 0, 0);
	else if (!game.star[41] && game.bowserKey1) // Bowser's cursed key
		startRoom("8-E3-1", 0, 0, 0);
	else
		startRoom("Castle", HUB_START_X, HUB_START_Y, 1);
	worldStartIris();
}

// port: nothing under Mario down to the bottom of the room (ground, platforms, water)
static bool fallingIntoVoid(const Mario *m, const Room *room)
{
	for (float y = m->y; y < room->height - room->origin_y; y += 4)
		if (colSolid(m->x, y) || colSemi(m->x, y) || waterHit(m->x, y))
			return false;
	return true;
}

// The credits: StartCreditsCourse() attaches no "Char", the course plays on without
// Mario (its enemies, platforms and fish move), quietly (CreditsQuiet). A Mario far
// above the course stands for the missing one
static void creditsWorld(float midX, float midY)
{
	static Mario ghost;
	MarioInput none = {0};
	ghost = mario;
	ghost.x = ghost.prevX = midX;
	ghost.y = ghost.prevY = -100000;
	ghost.xspeed = ghost.yspeed = 0;
	sfxQuiet(true);
	platformsUpdate(&ghost, midX, midY);
	enemiesUpdate(&ghost, &none, midX, midY);
	koopasUpdate(&ghost, &none, midX, midY);
	cheepsUpdate(&ghost, midX, midY);
	sfxQuiet(false);
}

// "Life Lost Animation" (59 frames, at the middle of the screen): black, going dark
// red (#660000, frames 15 to 27, easing out) and back (27 to 37, easing in); the
// head, "=" and the lives, one fewer from frame 27; explosions from frame 14 to
// 47 (here the Bob-omb's, at half size and alpha 0.5, where the original's
// clips start); a black cover going away (0 to 9) and coming back (49 to 58)
static void drawLifeLost(C2D_TextBuf buf, int frame)
{
	(void)buf;
	float red = 0;
	if (frame >= 15 && frame < 27) {
		float t = (frame - 15) / 12.0f;
		red = t + t * (1 - t);
	} else if (frame >= 27 && frame < 37) {
		float t = (frame - 27) / 10.0f;
		red = 1 - t * t;
	}
	C2D_DrawRectSolid(0, 0, 0.5f, SCREEN_W, SCREEN_H, C2D_Color32((u8)(0x66 * red), 0, 0, 255));
	float cx = SCREEN_W / 2, cy = SCREEN_H / 2;
	hudDrawLifeLost(cx, cy, frame < 27 ? game.lives + 1 : game.lives);
	// (first frame, x, y, scale): the explosion clips of layers 1 to 12
	static const float booms[][4] = {
		{14, 3.35f, 9.35f, 2.26f}, {14, -31.45f, 1.15f, 2.17f}, {15, -26.65f, -0.65f, 1.6f}, {15, -5.25f, -5.65f, 1},
		{15, -1.45f, 11.15f, 2.17f}, {16, -1.45f, 1.15f, 2.17f}, {16, -21.45f, 18.15f, 2.17f}, {16, -21.45f, -11.85f, 2.17f},
		{17, -15.25f, 14.35f, 1}, {17, -11.45f, -1.85f, 2.17f}, {17, -8.65f, 9.35f, 2.26f}, {17, -41.45f, 11.15f, 2.07f},
		{18, -5.65f, -11.65f, 1}, {18, 4.35f, 18.35f, 1.4f}, {18, 4.35f, -11.65f, 1.55f}, {18, 1.65f, 1.7f, 2.57f},
		{19, -12.25f, 26.35f, 1}, {19, -35.45f, 19.15f, 2.17f}, {19, 1.65f, 1.7f, 2.47f},
		{20, 1.65f, 1.75f, 2.23f}, {20, -25.45f, -0.85f, 2.4f},
		{21, -16.6f, 6.35f, 1}, {21, 3.4f, 16.35f, 1.43f}, {21, -16.6f, -22.6f, 1.07f},
	};
	C2D_ImageTint half;
	C2D_AlphaImageTint(&half, 0.5f);
	for (unsigned i = 0; i < sizeof(booms) / sizeof(booms[0]); i++) {
		int k = frame - (int)booms[i][0];
		if (k < 0 || k >= 12 || frame >= 47)
			continue;
		float sc = booms[i][3] * 0.5f;
		objectsDrawSpriteEx(obj_anim_bomb_explode[k], cx + booms[i][1], cy + booms[i][2], sc, sc, 0, &half);
	}
	float black = frame < 9 ? 1 - frame / 9.0f : frame >= 49 ? fminf((frame - 49) / 9.0f, 1) : 0;
	if (black > 0)
		C2D_DrawRectSolid(0, 0, 0.5f, SCREEN_W, SCREEN_H, C2D_Color32(0, 0, 0, (u8)(255 * black)));
}

// "Mario (none) Respawn": nothing for 14 frames, then (motion and shape tweens to
// frame 29) Mario comes down 100 pixels while fading in, over an ellipse of light
// (a radial gradient #E9F479 to #F7FFD5, 41 x 11 around (2, 1) from his feet)
// that fades in with him and stays until the clip's end
static void drawRespawn(C2D_SpriteSheet sheet, float alpha, float camX, float camY)
{
	if (respawn < 14)
		return;
	float t = fminf((respawn - 14) / 15.0f, 1);
	float x = mario.prevX + (mario.x - mario.prevX) * alpha - camX;
	float y = mario.prevY + (mario.y - mario.prevY) * alpha - camY;
	u32 out = C2D_Color32(0xF7, 0xFF, 0xD5, (u8)(255 * t)), mid = C2D_Color32(0xE9, 0xF4, 0x79, (u8)(255 * t));
	C2D_DrawEllipse(x + 2 - 20.5f, y + 1 - 5.5f, 0.5f, 41, 11, mid, mid, out, out);
	// "Mario (none) Standing Clips", from 100 above and see-through to his place
	marioDrawPose(sheet, false, x, y - 100 * (1 - t), mario.facing, 1, t);
}

// the credits show a course (credits.c), without Mario; NULL: none
static void startCreditsRoom(const Room **room)
{
	const char *id;
	if (!creditsTakeRoom(&id))
		return;
	if (id) {
		startKeepMusic = true;
		worldStreamTight(true);
		startRoom(id, 0, 0, 0);
		worldStreamTight(false);
		startKeepMusic = false;
		marioStartWarp(&mario); // hidden
		*room = worldRoom();
	} else {
		worldFree();
		*room = NULL;
	}
}

// Back to the title from a game: the pictures kept from room to room are let go
// and loaded again after the menu's, so that the menu's big atlases find room in
// a linear heap left in pieces by a long play (the credits load and free many
// films and courses: a menu atlas that can't be loaded crashed the game)
// levels: not the title but the list of Level Designer levels, with a line said;
// after a level tried from the Level Designer, back there instead
static bool openTitle(C2D_SpriteSheet *marioSheet, const char *levels, bool editor)
{
	trapRelease();
	objectsExit();
	hudExit();
	pauseClose();
	if (*marioSheet)
		C2D_SpriteSheetFree(*marioSheet);
	*marioSheet = NULL;
	bool ok = editor ? ldeditorWake() : levels ? menuOpenLevels(levels) : menuOpen(true);
	*marioSheet = C2D_SpriteSheetLoad("romfs:/gfx/mario.t3x");
	hudInit();
	objectsSheet();
	if (!ok || !*marioSheet)
		cprintf("\x1b[31mCould not load the menus (%.1f MB free)\x1b[0m\n", linearSpaceFree() / 1048576.0f);
	return ok;
}

// the end of a level (won, lost or left): the list it was picked in, the Level
// Designer it was tried from, or the title (levels: NULL)
static Screen leaveLevel(C2D_SpriteSheet *marioSheet, const char *levels, bool editor, bool *ok)
{
	levelFromMenu = levelFromEditor = false;
	*ok = openTitle(marioSheet, levels, editor);
	if (!editor) {
		ldeditorClose(); // a level left by the debug menu's list
		return SCREEN_MENU;
	}
	if (*ok) {
		ldeditorSay(levels ? levels : "");
		return SCREEN_EDIT;
	}
	ldeditorClose();
	*ok = menuOpenLevels("Out of memory.");
	return SCREEN_MENU;
}

int main(void)
{
	// New 3DS: 804 MHz and the L2 cache (nothing on an Old 3DS)
	osSetSpeedupEnable(true);
	romfsInit();
	logInit();
	bool sound = musicInit();
	if (sound)
		sfxInit();
	// after music.c, which asks for the Old 3DS's second core first
	aheadInit();
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();
	consoleInit(GFX_BOTTOM, NULL);
	// the options first: the language picks the pictures loaded below (lang.h)
	menuLoadOptions();

	C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	u32 sky = C2D_Color32(120, 180, 255, 255);
	C2D_TextBuf pauseText = C2D_TextBufNew(64);
	if (!bottomInit())
		cprintf("\x1b[31mCould not load the bottom screen\x1b[0m\n");

	cprintf("Super Mario 63 3DS\n\n");
	bool loaded = true;
	C2D_SpriteSheet marioSheet = C2D_SpriteSheetLoad("romfs:/gfx/mario.t3x");
	if (!marioSheet) {
		cprintf("\x1b[31mCould not load Mario\x1b[0m\n");
		loaded = false;
	}
	gameInit();
	if (!hudInit()) {
		cprintf("\x1b[31mCould not load the HUD\x1b[0m\n");
		loaded = false;
	}
	if (!objectsSheet()) {
		cprintf("\x1b[31mCould not load the objects\x1b[0m\n");
		loaded = false;
	}
	if (!pauseLoad())
		cprintf("\x1b[31mCould not load the pause menu\x1b[0m\n");
	if (!sound)
		logLine("no sound");
	if (!sound)
		cprintf("No sound (is sdmc:/3ds/dspfirm.cdc there?)\n");

	// the start of the original: the preloader (the root's frame 0), the disclaimer and
	// the Runouw logo (frame 5), then the title (frame 6)
	Screen screen = SCREEN_PRELOAD;
	bool menuOk = false;
	if (!preloaderOpen()) {
		cprintf("\x1b[31mCould not load the preloader\x1b[0m\n");
		preloaderClose();
		screen = SCREEN_MENU;
		menuOk = menuOpen(true);
		if (!menuOk)
			cprintf("\x1b[31mCould not load the menus\x1b[0m\n");
	}
	const Room *room = NULL;
	float ticks = 0;
	u32 tickKeys = 0; // the buttons pressed since the last tick
	bool paused = false;
	bool gameOver = false;
	int fadeIn = 0, falling = 0, lifeLost = 0;
	u32 pauseKeys = 0, menuKeys = 0;
	bool paintingDone = false;
	float pauseTicks = 0;

	// frames shown over the last second, for the bottom screen
	u64 fpsStart = osGetTime();
	int fpsFrames = 0, fps = 0;
	u64 lastTick = svcGetSystemTick();
	while (aptMainLoop()) {
		aheadTick();
		u64 now = svcGetSystemTick();
		float frameTime = (float)(now - lastTick) / SYSCLOCK_ARM11;
		lastTick = now;
		static const char *const places[] = { "menus", "film", "star select", "", "start", "level editor" };
		logFrame(frameTime, screen == SCREEN_PLAY ? (worldRoom() ? worldRoom()->id : "-") : places[screen], mario.x, mario.y);
		const float frameTicks = fminf(frameTime, MAX_FRAME_TIME) * TICKS_PER_SECOND;
		hidScanInput();
		u32 down = hidKeysDown();
		// TEST BUILD ONLY: Y and SELECT crash the game
		if ((hidKeysHeld() & (KEY_Y | KEY_SELECT)) == (KEY_Y | KEY_SELECT))
			*(volatile int *)0x10 = 1;

		if (screen != SCREEN_PLAY) {
			ambientSilence(); // the room's ambient sounds (ambient.c) stop with it
			bottomUseConsole(false);
		}
		if (screen == SCREEN_PRELOAD) {
			bool on = true;
			menuKeys |= down;
			for (ticks += frameTicks; ticks >= 1 && on; ticks--) {
				on = preloaderUpdate(menuKeys);
				menuKeys = 0;
			}
			if (!on) {
				// _root.play(): the root's frame 5, "Preloader (after) Disclaimers"
				preloaderClose();
				ticks = 0;
				menuKeys = 0;
				bottomClear();
				if (movieOpen(MOVIE_DISCLAIMER)) {
					screen = SCREEN_MOVIE;
					continue;
				}
				cprintf("\x1b[31mCould not load the disclaimer\x1b[0m\n");
				screen = SCREEN_MENU;
				menuOk = menuOpen(true);
				if (!menuOk)
					cprintf("\x1b[31mCould not load the menus\x1b[0m\n");
				continue;
			}
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
			C2D_SceneBegin(top);
			preloaderDraw();
			bottomDraw(BOTTOM_BLACK, NULL);
			C3D_FrameEnd(0);
			continue;
		}
		if (screen == SCREEN_MENU) {
			// the menus run at 32 ticks a second: a key pressed on a frame
			// without a tick waits for the next one instead of being lost
			int picked = -2;
			menuKeys |= down;
			for (ticks += frameTicks; ticks >= 1 && picked == -2; ticks--) {
				picked = menuUpdate(menuKeys);
				menuKeys = 0;
			}
			if (picked == -1)
				break;
			if (picked == MENU_LEVEL) {
				size_t len;
				const char *code = ldmenuCode(&len);
				menuClose();
				gameNoFile(); // nothing of a level may be saved over a file
				game.luigi = false;
				musicStop();
				ticks = 0;
				menuKeys = 0;
				bottomClear();
				if (!startLevel(code, len)) {
					menuOk = menuOpenLevels(levelError);
					continue;
				}
				levelFromMenu = true;
				room = worldRoom();
				fadeIn = 12;
				screen = SCREEN_PLAY;
				paused = false;
				continue;
			}
			if (picked == MENU_EDIT) {
				size_t len;
				const char *code = ldmenuCode(&len);
				int coins = menuStarCoins();
				menuClose();
				ticks = 0;
				menuKeys = 0;
				if (ldeditorOpen(ldmenuSlot(), code, len, coins))
					screen = SCREEN_EDIT;
				else
					menuOk = menuOpenLevels("This level can't be read.");
				continue;
			}
			if (picked >= 0) {
				levelFromMenu = false;
				menuClose();
				cprintf(gameLoad(picked) ? "File %c loaded\n" : "File %c is new\n", 'A' + picked);
				// the file select sets CurrentPlayer = "Mario": Luigi only through C-4's
				// Luigi Door (32 Star Coins). The menu's two brothers' buttons are left out:
				// a Luigi picked there drew Mario's sprites in places
				game.luigi = false;
				gameStartCourse(0);
				inCastle = true;
				ticks = 0;
				bottomClear();
				// Story with TotalStars == 0: the "Intro Movie" first
				if (game.shines == 0) {
					musicStop();
					if (movieOpen(MOVIE_INTRO)) {
						screen = SCREEN_MOVIE;
						menuKeys = 0;
						continue;
					}
					cprintf("\x1b[31mCould not load the intro movie\x1b[0m\n");
				}
				startFile();
				room = worldRoom();
				screen = SCREEN_PLAY;
				paused = false;
				continue;
			}
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
			C2D_SceneBegin(top);
			if (menuOk)
				menuDraw();
			bottomCover(menuOk ? menuBlackout() : 0, 0);
			bottomDraw(menuOk && menuOnTitle() ? BOTTOM_TITLE : BOTTOM_GROUND, NULL);
			C3D_FrameEnd(0);
			continue;
		}

		if (screen == SCREEN_EDIT) {
			touchPosition t;
			circlePosition c;
			hidTouchRead(&t);
			hidCircleRead(&c);
			u32 held = hidKeysHeld();
			EditorInput e = { .down = down, .held = held, .padX = c.dx, .padY = c.dy, .touching = held & KEY_TOUCH, .touchX = t.px, .touchY = t.py };
			EditorResult r = ldeditorUpdate(&e);
			if (r == LDE_PLAY) {
				size_t len = 0;
				char *code = ldeditorCode(&len);
				ldeditorSleep();
				gameNoFile(); // nothing of a level may be saved over a file
				game.luigi = false;
				musicStop();
				ticks = 0;
				bottomClear();
				bool ok = code && startLevel(code, len);
				free(code);
				if (!ok) {
					if (ldeditorWake()) {
						ldeditorSay(levelError ? levelError : "Out of memory.");
						continue;
					}
					ldeditorClose();
					menuOk = menuOpenLevels("Out of memory.");
					screen = SCREEN_MENU;
					continue;
				}
				levelFromEditor = true;
				room = worldRoom();
				fadeIn = 12;
				screen = SCREEN_PLAY;
				paused = false;
				continue;
			}
			if (r != LDE_STAY) {
				int slot = ldeditorSlot();
				ldeditorClose();
				menuOk = menuOpenLevels("");
				if (r == LDE_SHARE)
					ldmenuShow(slot);
				screen = SCREEN_MENU;
				menuKeys = 0;
				ticks = 0;
				continue;
			}
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
			C2D_SceneBegin(top);
			ldeditorDrawTop();
			if (bottomBegin())
				ldeditorDrawBottom();
			C3D_FrameEnd(0);
			continue;
		}
		if (screen == SCREEN_MOVIE) {
			// a key pressed on a frame without a tick waits for the next one
			static bool filmQuit; // the Bowser 2 film's SaveMessage: "Save and quit"
			bool on = true;
			menuKeys |= down;
			for (ticks += frameTicks; ticks >= 1 && on; ticks--) {
				// "Bowser Battle 2 Cinema", frame 733: the "SaveMessage" over the film
				if (movieTakeSave())
					scoreOpenSave();
				if (scoreActive()) {
					ScoreResult sr = scoreUpdate(menuKeys);
					menuKeys = 0;
					if (sr == SCORE_DONE)
						movieSaveDone(); // DoneWithHighScores
					else if (sr == SCORE_SAVE_EXIT) {
						filmQuit = true;
						on = false;
						break;
					}
				}
				on = movieUpdate(menuKeys);
				menuKeys = 0;
				if (movieCurrent() == MOVIE_CREDITS || movieCurrent() == MOVIE_CREDITS_END)
					creditsSongTick();
			}
			if (!on && movieCurrent() == MOVIE_CREDITS) {
				// "Cinema End Stuff", frame 1317: _parent._parent.play(); "Cinema End"
				// frame 29: the names over the courses (credits.c)
				movieClose();
				// the names show courses without Mario: his atlases (Mario's, Luigi's,
				// the nozzles') and the pause menu's are let go for the rooms and the
				// names' sheets (the linear heap ran out: "Could not load room M2-3");
				// openTitle() loads Mario again at the end
				if (marioSheet)
					C2D_SpriteSheetFree(marioSheet);
				marioSheet = NULL;
				marioExit();
				pauseClose();
				creditsStart();
				if (!movieOpen(MOVIE_CREDITS_TEXT))
					cprintf("\x1b[31mCould not load the credits' names\x1b[0m\n");
				startCreditsRoom(&room);
				screen = SCREEN_PLAY;
				paused = false;
				ticks = 0;
				bottomClear();
				continue;
			}
			if (!on && movieCurrent() == MOVIE_CREDITS_END) {
				// frame 4425: gotoAndStop("Title")
				movieClose();
				creditsStop();
				musicStop();
				inCastle = false;
				screen = SCREEN_MENU;
				menuOk = openTitle(&marioSheet, NULL, false);
				ticks = 0;
				bottomClear();
				continue;
			}
			if (!on && movieCurrent() == MOVIE_DISCLAIMER) {
				// frame 340: _root.nextFrame(), "Title" (the logo's stream sound ends with
				// the clip)
				movieClose();
				musicStop();
				screen = SCREEN_MENU;
				menuOk = menuOpen(true);
				if (!menuOk)
					cprintf("\x1b[31mCould not load the menus\x1b[0m\n");
				ticks = 0;
				menuKeys = 0;
				bottomClear();
				continue;
			}
			if (!on && movieCurrent() == MOVIE_KAMEK) {
				// "end": StartChar("9-08", ..., "lefttransition2", true): 9-08 is already
				// set up, its transition in plays; resetmusic: its song from the intro
				movieClose();
				musicPlayRoom("9-08");
				screen = SCREEN_PLAY;
				ticks = 0;
				bottomClear();
				continue;
			}
			if (!on && movieCurrent() == MOVIE_BOWSER3) {
				// StartChar("8-16", 0, -250, 0, -350, ..., "Fromwhite") with CharHP = 8,
				// Fluddpow = "": 8-16 is already set up; the film's song goes on
				movieClose();
				game.hp = 8;
				mario.fludd = FLUDD_NONE;
				fadeIn = 12;
				screen = SCREEN_PLAY;
				ticks = 0;
				bottomClear();
				continue;
			}
			if (!on && movieCurrent() == MOVIE_ENDING) {
				// StartChar("BC-1", 0, 0, 0, 0, ..., "Fromwhite"), CharHP = 8,
				// Fluddpow = "", without resetmusic: the film's song goes on
				movieClose();
				startKeepMusic = true;
				startRoom("BC-1", 0, 0, 0);
				startKeepMusic = false;
				room = worldRoom();
				game.hp = 8;
				// BC-1's BackGFX, frame 0: SaveFluddH, R and T false, Fluddpow = "", Playinglevel = 0
				mario.fludd = FLUDD_NONE;
				game.saveFludd = 0;
				mario.hasHover = mario.hasRocket = mario.hasTurbo = false;
				game.level = 0;
				fadeIn = 12;
				screen = SCREEN_PLAY;
				paused = false;
				ticks = 0;
				bottomClear();
				continue;
			}
			if (!on && movieCurrent() == MOVIE_BOWSER2 && filmQuit) {
				// "Save and quit" in the SaveMessage: back to the title
				filmQuit = false;
				scoreExit();
				movieClose();
				musicStop();
				inCastle = false;
				screen = SCREEN_MENU;
				menuOk = openTitle(&marioSheet, NULL, false);
				ticks = 0;
				bottomClear();
				continue;
			}
			if (!on && movieCurrent() == MOVIE_BOWSER2) {
				// "end": Restartcoins(); CharXscale = 100 (facing left);
				// StartChar("Castle", 450, 80, 450, 80, 100, CurrentPlayer, "", "StarIn")
				movieClose();
				gameStartCourse(0);
				inCastle = true;
				startRoom("Castle", 450, 80, 1);
				worldStartIris();
				room = worldRoom();
				screen = SCREEN_PLAY;
				paused = false;
				ticks = 0;
				bottomClear();
				continue;
			}
			if (!on && movieCurrent() == MOVIE_INTRO2) {
				// back to the castle grounds, already set up by the pipe ("StarIn"):
				// their song takes over from the film's (here, no song at all)
				movieClose();
				musicStop();
				worldStartIris();
				screen = SCREEN_PLAY;
				ticks = 0;
				bottomClear();
				continue;
			}
			if (!on) {
				movieClose();
				startFile();
				room = worldRoom();
				screen = SCREEN_PLAY;
				paused = false;
				ticks = 0;
				bottomClear();
				continue;
			}
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
			C2D_SceneBegin(top);
			movieDraw();
			scoreDraw();
			// the disclaimer and the Runouw logo: black under them, as during the loading
			bottomDraw(BOTTOM_BLACK, NULL); // asked for: nothing but the film
			C3D_FrameEnd(0);
			continue;
		}

		if (screen == SCREEN_SELECT) {
			// the course's first room is read ahead while a star is picked
			char first[16];
			firstRoom(selectLevel, first, sizeof first);
			worldPrefetchRoom(roomFind(first), 0, 0, 0, 0);
			int star = selectUpdate(down);
			if (star < 0) {
				// back to the castle, in front of the painting (the original's star
				// select has no way back): no Shine, so no "ExitPainting"
				gameStartCourse(0);
				inCastle = true;
				const char *id;
				float px, py;
				castlePaintingPosition(selectLevel, &id, &px, &py);
				startRoom(id, px, py, 0);
				worldStartIris();
				room = worldRoom();
				screen = SCREEN_PLAY;
				paused = false;
				ticks = 0;
				fadeIn = 12;
				bottomClear();
				continue;
			}
			if (star > 0) {
				if (!startCourse(star))
					cprintf("\x1b[31mCould not load room 1-1\x1b[0m\n");
				if (worldMissingTiles())
					cprintf("\x1b[31m%d tiles missing\x1b[0m\n", worldMissingTiles());
				room = worldRoom();
				screen = SCREEN_PLAY;
				paused = false;
				ticks = 0;
				fadeIn = 12;
				bottomClear();
			}
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
			C2D_SceneBegin(top);
			if (screen == SCREEN_SELECT)
				selectDraw(marioSheet);
			// the select's fade to black, then the course's fade in from it
			bottomCover(screen == SCREEN_SELECT ? selectBlackout() : 1, 0);
			bottomDraw(screen == SCREEN_SELECT ? BOTTOM_WHITE : BOTTOM_HUD, &mario);
			C3D_FrameEnd(0);
			continue;
		}

		// the bottom screen's nozzle boxes, like the pause menu's
		if (!paused && !game.playpause && !lifeLost && !creditsActive())
			bottomTouch(&mario, down);
		if (!paused && down & KEY_START && !creditsActive() && !starsGetting() && !lifeLost && !falling && !scoreActive() && castleExitFrame() < 0) {
			paused = true;
			pauseKeys = 0;
			pauseTicks = 0;
			if (!pauseOpen(&mario, inCastle))
				cprintf("\x1b[31mCould not load the pause menu\x1b[0m\n");
			down &= ~KEY_START;
		}
		// LevelDesignerEnterFrame: BACKSPACE goes back to the designer. SELECT here, for a
		// level tried from it, unless an action of the game has that button
		if (!paused && down & KEY_SELECT && levelFromEditor && ldOn()) {
			Control c;
			int at;
			if (!controlFind(KEY_SELECT, &c, &at)) {
				worldFree();
				musicStop();
				sfxLoop(SFX_FLUDD, false);
				room = NULL;
				bottomClear();
				lifeLost = falling = 0;
				screen = leaveLevel(&marioSheet, "", true, &menuOk);
				menuKeys = 0;
				ticks = 0;
				continue;
			}
		}
		if (paused) {
			// the pause menu runs at the game's 32 ticks a second too
			int r = PAUSE_OPEN;
			pauseKeys |= down;
			for (pauseTicks += frameTicks; pauseTicks >= 1 && r == PAUSE_OPEN; pauseTicks--) {
				r = pauseUpdate(pauseKeys, &mario);
				pauseKeys = 0;
				// the scenery without a pause test goes on moving
				decorTick();
				ambientBirds();
			}
			if (r == PAUSE_CLOSED)
				paused = false;
			if (r == PAUSE_DEBUG_WARP && pauseDebugRoom()) {
				// the debug list (X+Y): to the room's origin (StartChar(room, 0, 0))
				paused = false;
				const char *id = pauseDebugRoom();
				worldFreeAll();
				musicStop();
				sfxLoop(SFX_FLUDD, false);
				bottomClear();
				inCastle = worldIsCastle(id);
				// _root.Playinglevel of the room's course, so that the pause menu, the
				// nozzles found and the Star Coins are those of its course: "1-..." is
				// Bob-omb Battlefield, "2-..." Snowman's Land, "3-..." Hazy Maze Cave (and so on),
				// "M1-..." Sinking Sand Land (9), the rest (castle, tutorials, Bowser's rooms) none
				int lv = id[0] >= '1' && id[0] <= '7' && id[1] == '-' ? id[0] - '0' :
				         !strncmp(id, "M1-", 3) ? 9 : 0;
				if (lv)
					selectLevel = lv;
				game.level = lv;
				// Starnamenum as the room's BackGFX (or the way in) would set it; 0
				// outside the courses, so that their area texts appear (K-1)
				int sn = worldRoomStarnum(id);
				if (sn >= 0 || !lv)
					game.starnum = sn >= 0 ? sn : 0;
				// port: at the place where a way from another room comes in, when
				// there is one (M1-2's origin is in the quicksand)
				float dx = 0, dy = 0;
				bool found = false;
				for (int i = 0; i < room_count && !found; i++)
					for (int k = 0; k < rooms[i].warp_count && !found; k++) {
						const RoomWarp *w = &rooms[i].warps[k];
						if (!w->rel && strcmp(rooms[i].id, id) && !strcmp(w->room, id)) {
							dx = w->x;
							dy = w->y;
							found = true;
						}
					}
				startRoom(id, dx, dy, 0);
				room = worldRoom();
				fadeIn = 12;
				ticks = 0;
				continue;
			}
			if (r == PAUSE_EXIT_LEVEL || r == PAUSE_QUIT) {
				// leave the course: back to the star select, or to the title
				paused = false;
				bool editor = levelFromEditor && ldOn();
				if (ldOn()) // port: a Level Designer level is left for the castle's grounds
					inCastle = true;
				worldFree();
				musicStop();
				sfxLoop(SFX_FLUDD, false);
				room = NULL;
				bottomClear();
				if (r == PAUSE_QUIT || levelFromMenu || editor) {
					inCastle = false;
					screen = leaveLevel(&marioSheet, r == PAUSE_QUIT ? NULL : "", editor, &menuOk);
				} else if (inCastle) {
					// Exit Level in the castle: back to where the hub starts
					startRoom("Castle", HUB_START_X, HUB_START_Y, 1);
					room = worldRoom();
					fadeIn = 12;
					ticks = 0;
				} else {
					// Exit: newstar = true, LastItemGot = "Exit", ReturnToCastle():
					// in front of the course's painting, out of it ("exit" of
					// Mario Exit Painting)
					game.lastLevel = game.level;
					game.lastKey = false;
					startCastle(true, false);
					castleExitStartExit();
					room = worldRoom();
					fadeIn = 12;
					ticks = 0;
				}
				continue;
			}
		}

		int zoomKeys;
		MarioInput in = controlsInput(&zoomKeys);
		cameraZoomKeys(zoomKeys);
		tickKeys |= down;
		bool toTitle = false;
		bool creditsEnd = false;
		for (ticks += frameTicks; ticks >= 1 && !paused; ticks--) {
			if (creditsActive()) {
				// the camera and the names follow the song, the course plays on
				creditsSongTick();
				if (creditsTick()) {
					creditsEnd = true;
					break;
				}
				startCreditsRoom(&room);
				if (room && loaded)
					creditsWorld(camX + viewW / 2 - room->origin_x, camY + viewH / 2 - room->origin_y);
				continue;
			}
			const Room *tickRoom = worldRoom();
			float tickX = mario.x, tickY = mario.y;
			u32 keys = tickKeys;
			tickKeys = 0;
			messageUpdate(keys);
			if (scoreActive()) {
				ScoreResult sr = scoreUpdate(keys);
				if (sr == SCORE_DONE)
					castleExitResume(); // DoneWithHighScores
				else if (sr == SCORE_SAVE_EXIT) {
					toTitle = true; // Blackout(), then ReturnToTitle()
					break;
				}
			}
			if (game.askSave) {
				game.askSave = false;
				scoreOpenSave();
			}
			if (lifeLost) {
				// "Life Lost Animation": the lives count down, then ReviveMario()
				if (++lifeLost == 13)
					sfxPlay(SFX_EXPLOSION);
				if (lifeLost >= 58) {
					lifeLost = 0;
					float ex, ey;
					worldEntry(&ex, &ey);
					game.hp = MAX_HP;
					game.waterHP = MAX_HP; // "Mario (none) Respawn"
					game.playpause = false;
					hudReset();
					fadeIn = 12;
					// the room is built again: its objects start over
					worldRestart();
					powerupsReset(); // StartChar(..., resetmusic)
					musicReplay(room->id); // PlayMusicAndIntro(): SongIntro, SongRepeat
					marioEnterRoom(&mario, ex, ey);
					mario.water = TOTAL_WATER;
					mario.power = TOTAL_POWER;
					respawn = 1; // "Respawn": Mario fades in on a disc of light
					slingRespawn();
					camSnap = true;
				}
				continue;
			}
			if (game.paused || !room || gameOver)
				continue;
			float midX = camX + viewW / 2 - room->origin_x, midY = camY + viewH / 2 - room->origin_y;
			if (inCastle) {
				CastleExit ce = castleExitUpdate(&mario, in.pound);
				if (ce == EXIT_HIGHSCORES)
					scoreOpenHighscores(game.lastLevel, game.lastStar, game.lastCoins);
				else if (ce == EXIT_SAVE)
					scoreOpenSave();
				else if (ce == EXIT_WARP) {
					// changecourse("StarIn", "8-E3-1", 0, 0, 0, 0, true)
					worldFree();
					musicStop();
					gameRestartCoins();
					startRoom("8-E3-1", 0, 0, 0);
					room = worldRoom();
					worldStartIris();
					continue;
				}
				// "ExitPainting" and "SaveMessage" (attackFrame "Idle"): attack = true
				if (castleExitFrame() >= 0 || scoreActive())
					in = (MarioInput){0};
				int course = castleUpdate(&mario, in.up && !in.left && !in.right);
				if (course > 0) {
					paintingDone = true;
					selectLevel = course;
				}
				if (castlePainting())
					in = (MarioInput){0};
				// the course is read ahead while Mario jumps into its painting
				int pc = castlePaintingCourse();
				if (pc > 0 && pc != PAINTING_LEVELS) {
					char first[16];
					firstRoom(pc, first, sizeof first);
					const char *direct = castleDirectRoom(pc);
					worldPrefetchRoom(roomFind(direct ? direct : first), 0, 0, 0, 0);
				}
			}
			// a locked door's message (castle.c), in the castle or a course (2-2A)
			castleDoorsUpdate(&mario, in.pound);
			// "Fall" (Mario Main): attack = true, no control (and held in place below)
			if (falling || signsHoldMario() || bowserHoldMario() || kamekHoldMario() || clowncarHoldMario())
				in = (MarioInput){0};
			// "Mario (none) Respawn": attack = true for its 45 frames, then the blinking;
			// meanwhile the engine holds him where he came back (yspeed = -gravity,
			// xspeed = 0), on the disc of light
			// "Fall" too: the engine sets xspeed = 0 and yspeed = -gravity every frame,
			// so Mario stays where he touched the Edge (and the view with him)
			bool respawnHeld = respawn > 0 || falling > 0;
			float heldX = mario.x, heldY = mario.y;
			if (respawn) {
				in = (MarioInput){0};
				if (++respawn > 44) {
					respawn = 0;
					mario.blink = 90; // _root.respawnblink
				}
			}
			worldInput(in.up, in.down, in.left || in.right);
			worldPipeCheck(&mario);
			platformsPause(game.playpause);
			koopasPause(game.playpause);
			trapPause(game.playpause);
			zonesUpdate(&mario);
			stepsUpdate(&mario);
			decorUpdate(&mario);
			marioUpdate(&mario, &in);
			if (respawnHeld) {
				mario.x = mario.prevX = heldX;
				mario.y = mario.prevY = heldY;
				mario.xspeed = mario.yspeed = 0;
			}
			// jumping into a painting or out of one, Mario plays "Painting" or
			// "ExitPainting" instead of the walk clip: its idle count and its
			// voices ("Let's go", "Hmm"...) start over once he's back on it
			if (castleMarioFrame() >= 0 || castleExitFrame() >= 0) {
				mario.idleClip = -1;
				mario.stillNaN = true;
				mario.stillCount = 0;
			}
			waterUpdate(&mario);
			platformsUpdate(&mario, midX, midY);
			cannonsUpdate(&mario, &in);
			coinsUpdate(&mario);
			objectsUpdate(&mario);
			starsUpdate(&mario);
			ballsUpdate(&mario);
			powerupsUpdate(&mario);
			slingUpdate(&mario);
			castleFxUpdate(&mario, &in);
			if (castleEndlessStairs(&mario)) {
				camX -= 240;
				camY += 240;
			}
			miniFxUpdate(&mario);
			puffsUpdate(&mario);
			hazyUpdate(&mario);
			mansionUpdate(&mario, &in);
			castle8Update(&mario);
			meteor8Update(&mario);
			lavalandUpdate(&mario, &in, midX, midY);
			ambientUpdate(midX, midY);
			rainbowUpdate(&mario);
			conveyorUpdate();
			kamekUpdate(&mario, &in);
			enemiesUpdate(&mario, &in, midX, midY);
			koopasUpdate(&mario, &in, midX, midY);
			trapUpdate(&mario, &in, midX, midY);
			bowserUpdate(&mario, &in);
			clowncarUpdate(&mario, &in);
			cheepsUpdate(&mario, midX, midY);
			orbUpdate(&mario);
			kingUpdate(&mario, &in);
			signsUpdate(&mario, &in);
			hintsUpdate(&mario);
			toadsUpdate(&mario, &in);
			oneupUpdate(&mario);
			boxesUpdate(&mario, midX, midY);
			ldUpdate(&mario);
			itemsUpdate(&mario, midX, midY);
			gameUpdate();
			hudUpdate();
			areaTextUpdate(&mario);
			doorsUpdate();
			worldUpdate(&mario, &camX, &camY);
			if (worldTakeIntro2()) {
				// "Intro Movie 2" ends with CharXscale = 100: facing left
				mario.facing = 1;
				musicStop();
				if (movieOpen(MOVIE_INTRO2)) {
					// the room is drawn once more, then the movie plays
					screen = SCREEN_MOVIE;
					menuKeys = 0;
					ticks = 0;
					bottomClear();
					cameraUpdate(&mario);
					room = worldRoom();
					break;
				}
				cprintf("\x1b[31mCould not load the intro movie 2\x1b[0m\n");
			}
			if (worldTakeBowser3Film()) {
				if (movieOpen(MOVIE_BOWSER3)) {
					screen = SCREEN_MOVIE;
					menuKeys = 0;
					ticks = 0;
					bottomClear();
					cameraUpdate(&mario);
					room = worldRoom();
					break;
				}
				cprintf("\x1b[31mCould not load the Bowser 3 film\x1b[0m\n");
			}
			// 8-E5-4's BackGFX: Bowser out of HP for 51 frames, gotoAndStop("BowserBattle2")
			if (bowserTakeBattle2()) {
				worldFree();
				// Bowser's atlases too (up to 6, kept for the next fight otherwise): the
				// film streams 10 sheets of its own, and they no longer fit with them
				bowserRelease();
				room = NULL;
				sfxLoop(SFX_FLUDD, false);
				if (movieOpen(MOVIE_BOWSER2)) {
					screen = SCREEN_MOVIE;
					menuKeys = 0;
					ticks = 0;
					bottomClear();
					break;
				}
				cprintf("\x1b[31mCould not load the Bowser 2 film\x1b[0m\n");
				startRoom("Castle", 450, 80, 1);
				room = worldRoom();
			}
			// 8-16's BackGFX: Bowser out of HP for 12 frames, gotoAndStop("Ending")
			if (bowserTakeEnding()) {
				worldFree();
				room = NULL;
				sfxLoop(SFX_FLUDD, false);
				if (movieOpen(MOVIE_ENDING)) {
					screen = SCREEN_MOVIE;
					menuKeys = 0;
					ticks = 0;
					bottomClear();
					break;
				}
				cprintf("\x1b[31mCould not load the ending film\x1b[0m\n");
				startRoom("BC-1", 0, 0, 0);
				room = worldRoom();
			}
			if (worldTakeCredits()) {
				// BC-3's warp1: gotoAndStop("Credits"), RemoveCourse(); "Cinema End",
				// frame 0: Star[36] = true, CalculateStars(), SaveFile()
				worldFree();
				room = NULL;
				sfxLoop(SFX_FLUDD, false);
				game.star[36] = true;
				game.shines = gameShineCount();
				gameSave();
				if (movieOpen(MOVIE_CREDITS)) {
					screen = SCREEN_MOVIE;
					menuKeys = 0;
					ticks = 0;
					bottomClear();
					break;
				}
				cprintf("\x1b[31mCould not load the credits\x1b[0m\n");
				startRoom("BC-3", 0, 0, 0);
				room = worldRoom();
			}
			if (worldTakeKamekFilm()) {
				if (movieOpen(MOVIE_KAMEK)) {
					screen = SCREEN_MOVIE;
					menuKeys = 0;
					ticks = 0;
					bottomClear();
					cameraUpdate(&mario);
					room = worldRoom();
					break;
				}
				cprintf("\x1b[31mCould not load the 9-08 film\x1b[0m\n");
			}
			cameraUpdate(&mario);
			room = worldRoom();
			// a door or a pipe within the room: the view is put on Mario at once
			if (room == tickRoom && (fabsf(mario.x - tickX) > 120 || fabsf(mario.y - tickY) > 120))
				camSnap = true;
			if (room != tickRoom || camSnap || !mario.air)
				camLost = false;
			else if (!camLost && mario.yspeed > 0 && edgesCamInside(mario.x + room->origin_x, mario.y - mario.tall / 2 + room->origin_y))
				camLost = fallingIntoVoid(&mario, room);

			// fell out of the room ("Fall": Mario-Fall plays, then the life is lost), or fainted
			// or touched the Edge layer: Edge.hitTest(_x, _y - tall/2)
			bool fell = !worldWarping() && (mario.y + room->origin_y > room->height + 200 ||
			            edgesFall(mario.x + room->origin_x, mario.y - mario.tall / 2 + room->origin_y) ||
			            castle8SideLavaHit(mario.x, mario.y - mario.tall / 2));
			if (fell && !falling) {
				falling = 1;
				musicStop();
				sfxPlay(SFX_FALL);
			}
			if (falling && ++falling > 90)
				mario.dead = true;
			// the view stays where CamEdge stopped it while he falls to his death,
			// even on a floor inside the Edge (5-9's bottom)
			if (falling)
				camLost = true;
			if (mario.dead) {
				falling = 0;
				mario.dead = false;
				// _root.LifeLost(): no life is lost before the first Shine Sprite
				if (game.shines == 0)
					game.lives++;
				if (--game.lives < 0) {
					game.lives = 4;
					gameOver = true; // back to the castle (the star select here)
				} else {
					lifeLost = 1;
					musicStop();
				}
			}
			if (fadeIn > 0)
				fadeIn--;
		}
		if (paused)
			ticks = 0;
		if (creditsEnd) {
			// frame 4141, "castle": "Cinema End Castle Course", then "Thanks for playing"
			movieClose();
			worldFree();
			room = NULL;
			cameraForceScale(0);
			if (movieOpen(MOVIE_CREDITS_END)) {
				screen = SCREEN_MOVIE;
				menuKeys = 0;
				ticks = 0;
				bottomClear();
				continue;
			}
			creditsStop();
			inCastle = false;
			screen = SCREEN_MENU;
			menuOk = openTitle(&marioSheet, NULL, false);
			continue;
		}
		if (toTitle) {
			// "Save & Exit": the game is saved, back to the title
			scoreExit();
			castleExitReset();
			worldFreeAll();
			musicStop();
			sfxLoop(SFX_FLUDD, false);
			room = NULL;
			bottomClear();
			inCastle = false;
			screen = SCREEN_MENU;
			menuOk = openTitle(&marioSheet, NULL, false);
			continue;
		}
		// FLUDD's spray loops while it's on ("fluddrepeat" in Char Main)
		bool spraying = !paused && !game.paused && !game.playpause && room && in.fludd && !(game.wingCap && mario.action == ACT_FLY) && mario.power > 0 && mario.water > 0 &&
		                (mario.fludd == FLUDD_HOVER || mario.fludd == FLUDD_TURBO) && (mario.action == ACT_NONE || mario.action == ACT_DIVE || mario.action == ACT_FRONTFLIP);
		sfxLoop(SFX_FLUDD, spraying);

		if (game.saveNow) {
			game.saveNow = false;
			gameSave();
		}
		// the castle is read ahead during the Shine's jingle
		if (starsGetting()) {
			const char *id;
			float cx, cy;
			castleReturn(true, &id, &cx, &cy);
			worldPrefetchRoom(roomFind(id), cx, cy, cx, cy);
		}
		// the Shine's jingle is over, or Game Over: ReturnToCastle()
		if (starsGetDone() || gameOver) {
			bool newStar = starsGetDone();
			// Game Over: newstar = true, LastItemGot = "GameOver": out of the
			// painting too, hurt ("GameOver" in Mario Exit Painting)
			bool over = gameOver && !newStar;
			if (over)
				game.lastLevel = game.level;
			gameOver = false;
			falling = lifeLost = 0;
			// ReturnToCastle(): TotalCoins = Coins (saving is up to the Highscores Screen)
			game.lastCoins = game.coins;
			starsReset();
			bool level = ldOn(), editor = level && levelFromEditor;
			worldFree();
			musicStop();
			if (level && (levelFromMenu || editor)) {
				inCastle = false;
				room = NULL;
				bottomClear();
				menuKeys = 0;
				screen = leaveLevel(&marioSheet, newStar ? "Level complete!" : "Game over...", editor, &menuOk);
				continue;
			}
			if (level) { // its Shine is nobody's: no painting, no score
				gameStartCourse(0);
				inCastle = true;
				startRoom("Castle", HUB_START_X, HUB_START_Y, 1);
			} else {
				startCastle(newStar || over, over);
			}
			room = worldRoom();
			worldStartIris(); // ReturnToCastle: "StarIn"
			ticks = 0;
			bottomClear();
			continue;
		}
		// the Level Designer Room's paintings: RemoveCourse(), gotoAndStop("LDMenu").
		// Nothing is saved there either
		if (inCastle && paintingDone && selectLevel == PAINTING_LEVELS) {
			paintingDone = false;
			selectLevel = 1;
			castleExitReset();
			worldFreeAll();
			musicStop();
			sfxLoop(SFX_FLUDD, false);
			room = NULL;
			bottomClear();
			inCastle = false;
			menuKeys = 0;
			screen = leaveLevel(&marioSheet, "", false, &menuOk);
			continue;
		}
		// a painting: _root.gotoCourseSelect(n) once Mario has jumped in
		if (inCastle && paintingDone && castleDirectRoom(selectLevel)) {
			// 9-01 / 9-02: Starnamenum = n, Fluddpow = "", Restartcoins(),
			// StartNewCourse(room, true, "Fromwhite"); Playinglevel is left as it was
			paintingDone = false;
			sfxLoop(SFX_FLUDD, false);
			gameStartCourse(selectLevel - PAINTING_DIRECT);
			game.level = 0;
			inCastle = false;
			startRoom(castleDirectRoom(selectLevel), 0, 0, 0);
			room = worldRoom();
			fadeIn = 12;
			continue;
		}
		if (inCastle && paintingDone) {
			paintingDone = false;
			worldFree();
			musicStop();
			sfxLoop(SFX_FLUDD, false);
			room = NULL;
			screen = SCREEN_SELECT;
			selectOpen(selectLevel);
			bottomClear();
			continue;
		}

		// follow Mario, smoothed and kept inside the room
		float alpha = paused ? 1 : ticks;
		if (room) {
			float mx = mario.prevX + (mario.x - mario.prevX) * alpha + room->origin_x;
			float my = mario.prevY + (mario.y - mario.prevY) * alpha + room->origin_y;
			float mx0 = mx, my0 = my;
			float sx, sy; // _root.Camcenter: a Shine appearing
			if (mansionCamera(&sx, &sy)) { // _root.Camcenter = King Boo or a window of 4-10
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (starsCamera(&sx, &sy)) {
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (castleCamera(&sx, &sy)) { // _root.Camcenter = the painting
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (signsCamera(&sx, &sy)) { // _root.Camcenter = the sign, or its othercamcenter
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (toadsCamera(&sx, &sy)) { // _root.Camcenter = the Toad talking
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (trapCamera(&sx, &sy)) { // _root.Camcenter = the Big Bully talking
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (bowserCamera(&sx, &sy)) { // _root.Camcenter in Bowser's fight
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (hazyCamera(&sx, &sy)) { // _root.Camcenter = 3-8's Shine as the room starts
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (cannonsCamera(&sx, &sy)) { // _root.Camcenter = 9-03-2's cannon, its lid opening
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (lavalandCamera(&sx, &sy)) { // _root.Camcenter = 5-6's Target1
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (clowncarCamera(&sx, &sy)) { // _root.Camcenter in 8-12: the Clown Car's boxes
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (kamekCamera(&sx, &sy)) { // _root.Camcenter in 9-08's film and Kamek's clips
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			if (slingCamera(&sx, &sy)) { // _root.Camcenter = C-13's target1
				mx = sx + room->origin_x;
				my = sy + room->origin_y + 20;
			}
			bool following = mx == mx0 && my == my0; // no Camcenter
			// where the camera goes: the middle of the view on Mario (moved by the
			// Camera Control Boxes), the view (400x240 divided by the zoom) kept
			// inside the room and out of CamEdge, then smoothed
			float zoom = cameraScale();
			float vw = SCREEN_W / zoom, vh = SCREEN_H / zoom;
			float offX, offY;
			cameraOffset(&offX, &offY);
			float chX, chY; // a Sling Star throwing Mario puts him there from the middle
			if (slingCameraChange(&chX, &chY)) {
				offX = chX;
				offY = chY - 20;
			}
			float tx = mx - offX - vw / 2, ty = my - 20 - offY - vh / 2;
			if (tx > room->width - vw)  tx = room->width - vw;
			if (ty > room->height - vh) ty = room->height - vh;
			if (tx < 0) tx = 0;
			if (ty < 0) ty = 0;
			if (vw > room->width)  tx = (room->width - vw) / 2;
			if (vh > room->height) ty = (room->height - vh) / 2;
			edgesKeepView(&tx, &ty, (int)vw, (int)vh, my, lavalandRayFloor, camSnap || !following ? NAN : camX);
			// (not while a Camcenter holds the view, nor while the view goes back to
			// Mario after one; not along a side the room is smaller than the view)
			static bool camFree;
			// (a snap puts the view on its target: CamEdge holds it from there, so
			// that 6-6's launch on the next tick doesn't drag it into the void)
			if (!following)
				camFree = true;
			else if (camSnap)
				camFree = false;
			else if (camFree && fabsf(tx - camX) < 8 && fabsf(ty - camY) < 8)
				camFree = false;
			if (!camFree) {
				float bx = tx, by = ty;
				edgesBlockCrossing(camX, camY, &bx, &by, (int)vw, (int)vh);
				if (vw <= room->width)
					tx = bx;
				if (vh <= room->height)
					ty = by;
			}
			float lavaBottom;
			if (lavalandViewBottom(&lavaBottom) && ty + vh > lavaBottom + room->origin_y)
				ty = lavaBottom + room->origin_y - vh;
			float lavaRight; // BC-1 to BC-3: the lava wall coming from the right
			if (castle8ViewRight(&lavaRight) && tx + vw > lavaRight + room->origin_x)
				tx = lavaRight + room->origin_x - vw;
			float wallL, wallR; // 9-08's moving CamEdge walls
			if (kamekViewBounds(&wallL, &wallR)) {
				if (tx + vw > wallR)
					tx = wallR - vw;
				if (tx < wallL)
					tx = wallL;
			}
			// the middle of the view is smoothed, so that the zoom keeps it in place
			float pcx = camX + viewW / 2, pcy = camY + viewH / 2;
			float camDiv = 6, camMax = 0;
			hazyCameraSpeed(&camDiv, &camMax); // 3-8's start: Camspeed and MaxCamspeed
			kamekCameraSpeed(&camDiv);         // 9-08: _root.Camspeed
			float stepX = (tx + vw / 2 - pcx) / camDiv, stepY = (ty + vh / 2 - pcy) / camDiv;
			// burnt ("Lava", Camcenter on Mario): CharCode sets camYspeed = -_y / 500,
			// _y being _root's (0): the view doesn't go up or down until the burn ends
			// (2 bounces, or 300 frames: falling into the void, it stays up there)
			if (following && mario.action == ACT_LAVA)
				stepY = 0;
			// Mario standing inside a wall of CamEdge (through C-10's left wall): the
			// original's camera is kept out of it a pixel at a time and stays where it is
			if (following && !mario.air &&
			    edgesCamWall(mario.x + room->origin_x, mario.y - mario.tall / 2 + room->origin_y, vh / 2))
				stepX = stepY = 0;
			if (camMax > 0) {
				stepX = fmaxf(-camMax, fminf(camMax, stepX));
				stepY = fmaxf(-camMax, fminf(camMax, stepY));
			}
			pcx += stepX;
			pcy += stepY;
			viewW = vw;
			viewH = vh;
			float ncx = pcx - vw / 2, ncy = pcy - vh / 2;
			if (camSnap) {
				ncx = tx;
				ncy = ty;
				camSnap = false;
			} else if (camLost && ncy > camY) {
				ncy = camY;
			}
			camX = ncx;
			camY = ncy;
			worldStreamTiles(camX, camY, (int)ceilf(vw), (int)ceilf(vh), false);
		}
		float crX, crY, crS;
		if (room && creditsView(&crX, &crY, &crS)) {
			// the course under CreditsStageCam: BackGFX at -cam, scaled crS around the
			// middle of the 450 x 300 stage, all of it on the screen (movie.c, CREDITS_K)
			float z = crS * SCREEN_H / 300.0f;
			cameraForceScale(z);
			viewW = SCREEN_W / z;
			viewH = SCREEN_H / z;
			camX = room->origin_x + crX - viewW / 2;
			camY = room->origin_y + crY - viewH / 2;
			worldStreamTight(true);
			worldStreamTiles(camX, camY, (int)ceilf(viewW), (int)ceilf(viewH), false);
			worldStreamTight(false);
		}
		int cx = (int)camX, cy = (int)(camY - lavalandShake());

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TargetClear(top, creditsActive() && !room ? C2D_Color32(0, 0, 0, 255) : roomClearColor(loaded ? room : NULL, sky));
		C2D_SceneBegin(top);
		if (loaded && room) {
			// _root.CameraZoom: the course is scaled around the middle of the screen,
			// the view (viewW x viewH) starts at the top-left corner
			float zoom = cameraScale();
			int vw = (int)ceilf(viewW), vh = (int)ceilf(viewH);
			worldDrawBackgrounds(cx, cy, vw, vh, zoom);
			if (zoom != 1)
				C2D_ViewScale(zoom, zoom);
			worldDrawLayer(LAYER_BACK, cx, cy, vw, vh);
			decorDrawBack(cx, cy); // the castle's flags, the light on Peach's picture
			mansionDrawBack(cx, cy);
			lavalandDrawBack(cx, cy);
			castle8DrawBack(cx, cy);
			orbDrawBack(cx, cy);
			kingDrawShockwaves(false, cx, cy);
			castleDrawFlash(cx - room->origin_x, cy - room->origin_y, false);
			doorsDraw(cx, cy, false);
			platformsDraw(cx, cy);
			hazyDraw(cx, cy, alpha);
			conveyorDraw(cx, cy);
			rainbowDraw(cx, cy, alpha);
			kamekDraw(cx, cy);
			castleFxDraw(cx, cy);
			cannonsDraw(cx, cy);
			signsDraw(cx, cy);
			toadsDraw(cx, cy);
			oneupDraw(cx, cy);
			boxesDraw(cx, cy);
			itemsDraw(cx, cy);
			powerupsDraw(cx, cy);
			slingDraw(cx, cy, false);
			coinsDraw(cx, cy);
			objectsDraw(cx, cy);
			starsDraw(cx, cy);
			miniFxDrawBack(cx, cy);
			ballsDraw(cx, cy);
			kingDraw(cx, cy);
			enemiesDraw(cx, cy);
			koopasDraw(cx, cy);
			trapDraw(cx, cy);
			mansionDraw(cx, cy);
			castle8Draw(cx, cy);
			meteor8Draw(cx, cy);
			lavalandDraw(cx, cy);
			bowserDraw(cx, cy);
			clowncarDraw(cx, cy);
			cheepsDraw(cx, cy);
			miniFxDrawFence(cx, cy);
			// the castle's grounds: BackGFX and what's in it, darker with fewer Shines
			if (worldCastleShade() > 0)
				C2D_DrawRectSolid(0, 0, 0.5f, vw, vh, C2D_Color32(0, 0, 0, (u8)(worldCastleShade() * 255)));
			if (castleMarioFrame() >= 0)
				doorsDrawMario(&mario, MARIO_ANIM_PAINTING, castleMarioFrame(), cx - room->origin_x, cy - room->origin_y);
			else if (castleExitFrame() >= 0)
				doorsDrawMario(&mario, MARIO_ANIM_EXIT, castleExitFrame(), cx - room->origin_x, cy - room->origin_y);
			else if (respawn)
				drawRespawn(marioSheet, alpha, cx - room->origin_x, cy - room->origin_y);
			else if (!falling) // the "Fall" frame of Mario Main is empty
				marioDraw(&mario, marioSheet, alpha, cx - room->origin_x, cy - room->origin_y);
			starsDrawMario(&mario, cx, cy);
			bowserDrawMario(&mario, cx, cy);
			marioCinemaDraw(&mario, cx, cy);
			// in a door: Mario is hidden (ACT_WARP), his "door" animation takes his place
			if (worldDoorFrame() >= 0)
				doorsDrawMario(&mario, worldDoorAnim(), worldDoorFrame(), cx - room->origin_x, cy - room->origin_y);
			// Course.Water is attached after Char: over Mario, under the FrontGFX
			waterDraw(cx - room->origin_x, cy - room->origin_y, vw, vh);
			decorDrawWater(cx, cy); // 9-02's wave, over its water
			slingDraw(cx, cy, true);
			miniFxDrawFront(cx, cy);
			lavalandDrawFrontGFX(cx, cy); // 9-11's turning grounds, at the bottom of FrontGFX
			castle8DrawFrontGFX(cx, cy);  // BC-2's and BC-3's moving platforms, the same
			worldDrawLayer(LAYER_FRONT, cx, cy, vw, vh);
			puffsDraw(cx, cy); // the wind and fog puffs, on top of FrontGFX
			lavalandDrawFront(cx, cy);
			decorDrawFront(cx, cy); // 5-1's lava bubbles, at the top of its FrontGFX
			clowncarDrawFront(cx, cy);
			kamekDrawFront(cx, cy);
			mansionDrawFront(cx, cy);
			castle8DrawFront(cx, cy);
			castleFxDrawFront(cx, cy);
			castleKeyWarpDraw(&mario, cx - room->origin_x, cy - room->origin_y);
			orbDrawFront(&mario, cx, cy);
			waterDrawEffects(cx - room->origin_x, cy - room->origin_y);
			kingDrawShockwaves(true, cx, cy);
			doorsDraw(cx, cy, true);
			starsDrawFront(cx, cy);
			if (zoom != 1)
				C2D_ViewReset();
			// _root.Stats.screenfilter: under the HUD
			float filter = mansionScreenFilter();
			if (filter > 0)
				C2D_DrawRectSolid(0, 0, 0.5f, SCREEN_W, SCREEN_H, C2D_Color32(0, 0, 0, (u8)(filter * 255)));
			if (creditsActive()) {
				movieSetFrame(creditsTextFrame());
				movieDraw();
			} else {
				hudDraw(&mario, coinsCollected(), SCREEN_W, SCREEN_H);
				areaTextDraw(SCREEN_W);
				hintsDraw();
				signsDrawPopup();
				toadsDrawMessage();
				messageDraw();
				cinemaDraw();
				scoreDraw();
			}
			// _root.Blackout() at the end of the faint, and back
			float black = fmaxf(fmaxf(fadeIn / 12.0f, marioBlackout(&mario)), starsBlackout());
			float white = castleWhiteout();
			// the bottom screen fades with the top one (its doors' star: bottom.c)
			bottomCover(black, white);
			if (white > 0)
				C2D_DrawRectSolid(0, 0, 0.5f, SCREEN_W, SCREEN_H, C2D_Color32(255, 255, 255, (u8)(fminf(white, 1) * 255)));
			if (black > 0)
				C2D_DrawRectSolid(0, 0, 0.5f, SCREEN_W, SCREEN_H, C2D_Color32(0, 0, 0, (u8)(fminf(black, 1) * 255)));
			worldDrawTransition();
			if (paused)
				pauseDraw(&mario);
			if (lifeLost) {
				C2D_TextBufClear(pauseText);
				drawLifeLost(pauseText, lifeLost);
			}
		} else if (creditsActive()) {
			// no course (M2-3 and M3-1 aren't in the port, frames 4110-4140): the names only
			movieSetFrame(creditsTextFrame());
			movieDraw();
		}
		bottomDraw(creditsActive() ? BOTTOM_BLACK : BOTTOM_HUD, &mario);
		C3D_FrameEnd(0);
		fpsFrames++;
		if (osGetTime() - fpsStart >= 1000) {
			fps = fpsFrames;
			fpsFrames = 0;
			fpsStart = osGetTime();
		}

		// the debug mode (pause.h): the console instead of the HUD, drawn by the
		// CPU every 4th frame
		bottomUseConsole(debugEnabled);
		if (!debugEnabled || fpsFrames % 4)
			continue;
		cprintf("\x1b[2;0H");
		dbgLine("Room %-6s  %3d/%3d tiles  Star %d", room ? room->id : "-", worldTilesLoaded(),
		       room ? room->tile_count : 0, game.starnum);
		dbgLine("Mario: %7.1f, %7.1f", mario.x, mario.y);
		dbgLine("Speed: %6.2f, %6.2f", mario.xspeed, mario.yspeed);
		dbgLine("Water: %5.0f  Power: %5.1f", mario.water, mario.power);
		if (room && strcmp(room->id, "1-4") == 0) {
			dbgLine("King Bob-omb: %-22s", kingStatus());
		} else {
			int nms, nready, ncount;
			marioNozzleLoadStats(&nms, &nready, &ncount);
			dbgLine("Nozzle load: %d ms (%d/%d read ahead)", nms, nready, ncount);
		}
		dbgLine("Lives: %d  Red coins: %d  Silver: %d", game.lives, game.redCoins, game.silverStars);
		dbgLine("FPS: %2d  CPU: %5.1f%%  GPU: %5.1f%%", fps, C3D_GetProcessingTime() * 6.0f, C3D_GetDrawingTime() * 6.0f);
		// textures go to the linear heap; the app region is what the system gave the game
		dbgLine("RAM: %.1f MB app, %.1f MB linear free", osGetMemRegionSize(MEMREGION_APPLICATION) / 1048576.0f,
		       linearSpaceFree() / 1048576.0f);
		const int *lt = worldLoadTimes();
		dbgLine("Load ms: %d tiles %d bg %d col %d obj", lt[0], lt[1], lt[2], lt[3]);
		int aheadHits, aheadMisses;
		size_t aheadHeld;
		aheadStats(&aheadHits, &aheadMisses, &aheadHeld);
		dbgLine("Read ahead: %d ready %d not  %.1f MB", aheadHits, aheadMisses, aheadHeld / 1048576.0f);
	}

	logExit();
	menuClose();
	pauseClose();
	if (marioSheet)
		C2D_SpriteSheetFree(marioSheet);
	C2D_TextBufDelete(pauseText);
	hudExit();
	coinsExit();
	objectsExit();
	enemiesExit();
	signsExit();
	boxesExit();
	itemsExit();
	starsExit();
	kingExit();
	sfxExit();
	musicExit();
	worldFree();
	aheadExit();
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	romfsExit();
	osSetSpeedupEnable(false);
	return 0;
}
