// The pause menu, "Pause New Clip" in the original: the course and the star
// being played, the Star Map, the nozzles found, the options, and the way out.
// It fades in over the game (frames 1 to 14 of "Pause New") and back out.

#include <math.h>
#include <stdio.h>
#include "lang.h"
#include "pause.h"
#include "rooms.h"
#include "anim.h"
#include "pause_sprites.h"
#include "game.h"
#include "music.h"
#include "select.h"
#include "menu.h"
#include "score.h"
#include "powerups.h"
#include "sfx.h"

#define IN_FRAMES 13

typedef enum { PG_DEFAULT, PG_MAP, PG_FLUDD, PG_OPTIONS, PG_EXIT } Page;

// something the pad can pick: a piece at a place, and what A does
typedef struct {
	int piece;
	float x, y;
	int action;
} Item;

enum { A_MAP = 1, A_FLUDD, A_OPTIONS, A_EXIT, A_BACK, A_HOVER, A_NONE_NOZZLE, A_ROCKET, A_TURBO, A_MUTE, A_EXIT_LEVEL, A_QUIT,
       A_MAP_UP, A_MAP_DOWN, A_TO_SHINES, A_TO_COINS };

static C2D_SpriteSheet sheet;
static C2D_TextBuf textBuf;
static Page page;
static int frame;      // 0 to IN_FRAMES: fading in, back to 0 when closing
static bool closing;
static int cursor;
static float scale[12];
static Item items[12];
static int itemCount;
static bool castle;
// the debug list of the rooms (X+Y)
static bool debugOn;
static int debugSel, debugRoom = -1;
#define DEBUG_LINES 11
bool debugEnabled;
// its pages (X): the rooms, the nozzles and the four power-ups, the cheats
enum { DEBUG_ROOMS, DEBUG_POWERS, DEBUG_CHEATS, DEBUG_PAGES };
static int debugPage;
static int cheatSel, cheatShine = 1, cheatCoin = 1;
enum { CH_UNLOCK, CH_SHINE, CH_COIN, CH_KEY1, CH_KEY2, CH_KEY3, CH_1UP, CH_LINES };
static int powerSel;
static const char *const powerNames[] = {
	"Hover, Rocket and Turbo nozzles",
	"Wing Cap",
	"Vanish Cap (invisible)",
	"Metal Cap",
	"Star (invincible)",
};
#define POWER_LINES (int)(sizeof(powerNames) / sizeof(powerNames[0]))

// The Star Map, "Pause New SM": a list of the courses taller than the window of
// "Pause New Clip" (its mask, y -97 to 50), scrolled by two arrows ("Pause New
// SMA": 4 a frame while held, the first step at once, then after 6 frames) and
// with two pages, the Shines (frame 2) and the Star Coins (frame 3), picked by
// "Pause New SCtoSS" and "Pause New SStoSC"
#define MAP_X -29.9f
#define MAP_Y 0.05f
#define MASK_TOP -97.0f
#define MASK_BOTTOM 50.0f
typedef struct {
	unsigned char n; // the instance's name: Star[n] or StarCoin[n]
	float x, y;
} MapSlot;
static const MapSlot mapShines[] = {
	{1, 46.30f, -73.35f}, {2, 66.30f, -73.35f}, {3, 86.30f, -73.35f}, {4, 106.30f, -73.35f},
	{5, 126.30f, -73.35f}, {6, 46.30f, -53.35f}, {7, 66.30f, -53.35f}, {8, 86.30f, -53.35f},
	{9, 106.30f, -53.35f}, {10, 126.30f, -53.35f}, {11, 46.30f, -33.35f}, {12, 66.30f, -33.35f},
	{13, 86.30f, -33.35f}, {14, 106.30f, -33.35f}, {15, 126.30f, -33.35f}, {16, 46.30f, -13.35f},
	{17, 66.30f, -13.35f}, {18, 86.30f, -13.35f}, {19, 106.30f, -13.35f}, {20, 126.30f, -13.35f},
	{21, 46.30f, 6.65f}, {22, 66.30f, 6.65f}, {23, 86.30f, 6.65f}, {24, 106.30f, 6.65f},
	{25, 126.30f, 6.65f}, {26, 46.30f, 26.65f}, {27, 66.30f, 26.65f}, {28, 86.30f, 26.65f},
	{29, 106.30f, 26.65f}, {30, 126.30f, 26.65f}, {31, 46.30f, 46.65f}, {32, 66.30f, 46.65f},
	{33, 86.30f, 46.65f}, {34, 106.30f, 46.65f}, {35, 126.30f, 46.65f}, {55, 46.30f, 66.65f},
	{56, 66.30f, 66.65f}, {57, 86.30f, 66.65f}, {58, 46.30f, 86.65f}, {59, 66.30f, 86.65f},
	{60, 86.30f, 86.65f}, {61, 46.30f, 106.65f}, {62, 66.30f, 106.65f}, {63, 86.30f, 106.65f},
	{40, 46.30f, 146.65f}, {42, 66.30f, 146.65f}, {37, 86.30f, 146.65f}, {44, 46.30f, 166.65f},
	{45, 66.30f, 166.65f}, {46, 86.30f, 166.65f}, {47, 46.30f, 186.65f}, {48, 66.30f, 186.65f},
	{49, 86.30f, 186.65f}, {52, 46.30f, 206.65f}, {53, 66.30f, 206.65f}, {54, 86.30f, 206.65f},
	{43, 46.30f, 226.65f}, {38, 66.30f, 226.65f}, {64, 86.30f, 226.65f}, {39, 46.30f, 126.65f},
	{41, 66.30f, 126.65f}, {50, 86.30f, 126.65f}, {51, 106.30f, 126.65f}, {36, 126.30f, 126.65f},
};
static const MapSlot mapCoins[] = {
	{1, 44.00f, -72.85f}, {7, 44.00f, -52.85f}, {2, 64.00f, -72.85f}, {8, 64.00f, -52.85f},
	{3, 84.00f, -72.85f}, {9, 84.00f, -52.85f}, {4, 104.00f, -72.85f}, {10, 104.00f, -52.85f},
	{5, 124.00f, -72.85f}, {11, 124.00f, -52.85f}, {6, 144.00f, -72.85f}, {12, 144.00f, -52.85f},
	{13, 44.00f, -32.85f}, {19, 44.00f, -12.85f}, {14, 64.00f, -32.85f}, {20, 64.00f, -12.85f},
	{15, 84.00f, -32.85f}, {21, 84.00f, -12.85f}, {16, 104.00f, -32.85f}, {22, 104.00f, -12.85f},
	{17, 124.00f, -32.85f}, {23, 124.00f, -12.85f}, {18, 144.00f, -32.85f}, {24, 144.00f, -12.85f},
	{25, 44.00f, 7.15f}, {31, 44.00f, 27.15f}, {26, 64.00f, 7.15f}, {32, 64.00f, 27.15f},
	{27, 84.00f, 7.15f}, {33, 84.00f, 27.15f}, {28, 104.00f, 7.15f}, {34, 104.00f, 27.15f},
	{29, 124.00f, 7.15f}, {35, 124.00f, 27.15f}, {30, 144.00f, 7.15f}, {36, 144.00f, 27.15f},
	{37, 44.00f, 47.15f}, {38, 64.00f, 47.15f}, {39, 84.00f, 47.15f}, {40, 104.00f, 47.15f},
	{41, 124.00f, 47.15f}, {42, 144.00f, 47.15f}, {43, 44.00f, 67.15f}, {44, 64.00f, 67.15f},
	{45, 84.00f, 67.15f}, {46, 44.00f, 87.15f}, {47, 64.00f, 87.15f}, {48, 84.00f, 87.15f},
	{49, 44.00f, 107.15f}, {50, 64.00f, 107.15f}, {51, 84.00f, 107.15f}, {52, 84.00f, 127.35f},
	{56, 44.00f, 127.35f}, {57, 64.00f, 127.35f}, {53, 104.00f, 127.35f}, {54, 124.00f, 127.35f},
	{55, 124.00f, 147.25f}, {58, 84.00f, 147.25f}, {59, 44.00f, 147.25f}, {60, 64.00f, 147.25f},
	{61, 44.00f, 167.15f}, {62, 64.00f, 167.15f}, {64, 84.00f, 167.15f}, {63, 104.00f, 147.25f},
};


// "Pause New SMC1" to "SMC7", "SMM1" to "SMM3": "???" until a star of the row is got
static const struct {
	float x, y;
	unsigned char first, count;
} mapRows[10] = {
	{-81.6f, -72.2f, 1, 5}, {-81.6f, -52.2f, 6, 5}, {-81.0f, -31.0f, 11, 5}, {-81.1f, -11.0f, 16, 5},
	{-81.6f, 9.0f, 21, 5}, {-81.6f, 29.0f, 26, 5}, {-81.6f, 49.0f, 31, 5},
	{-117.85f, 67.7f, 55, 3}, {-117.85f, 87.7f, 58, 3}, {-117.85f, 107.7f, 61, 3},
};
// the groups whose stars all shine once every one is got (frame 1 of "Pause New SM")
static const unsigned char mapGroups[][6] = {
	{39, 41, 50, 51, 36}, {40, 42, 37}, {44, 45, 46}, {47, 48, 49}, {52, 53, 54}, {38, 43, 64},
};
// the coin records: hs1 to hs10 are RecordCoin1 to 7, then 9 to 11
static const float mapRecordY[10] = {-75.35f, -55.45f, -35.55f, -15.55f, 4.35f, 24.25f, 44.15f, 66.05f, 85.95f, 105.85f};
static bool mapCoinsPage;
static float mapY;              // sm._y
static int mapHold;             // the arrow's count while held
static float arrowAlpha[2], arrowDy[2], arrowScale[2];
static unsigned char mapStar[65]; // 0: blue, 1: got, 2: its whole row or group got
static bool mapKnown[10];
static unsigned long long mapCoinMask;
static int mapRecords[10];

// "Pause New Exit Button": greyed out and dead while TotalStars == 0 (the tutorial,
// the castle before the first Shine); the Bowser key part isn't in the port yet
// "Pause New Exit Button": TotalStars == 0 || (Star[41] == false && BowserKey1 == true)
static bool exitLevelOff(void)
{
	return game.shines == 0 || (!game.star[41] && game.bowserKey1);
}

static void add(int piece, float x, float y, int action)
{
	items[itemCount++] = (Item){ piece, x, y, action };
}

// the four buttons at the bottom; the page's own one becomes Back
static void layout(const Mario *m)
{
	(void)m;
	itemCount = 0;
	switch (page) {
	case PG_FLUDD:
		add(PS_NONE_BOX, -39.95f, -55, A_NONE_NOZZLE);
		add(PS_HOVER_ON, 40, -55, A_HOVER);
		add(PS_TURBO_ON, -40, 10, A_TURBO);
		add(PS_ROCKET_ON, 40, 10, A_ROCKET);
		break;
	case PG_OPTIONS:
		add(PS_MUTE_MUSIC, -0.35f, -50.55f, A_MUTE);
		break;
	case PG_EXIT:
		add(PS_EXIT_LEVEL_BTN, 0.1f, -53.6f, A_EXIT_LEVEL);
		add(PS_RETURN_BTN, -0.05f, 4.35f, A_QUIT);
		break;
	case PG_MAP:
		// the down arrow first: holding A scrolls at once
		add(PS_ARROW, 204, -48.15f, A_MAP_DOWN);
		add(PS_ARROW, 204, -73.15f, A_MAP_UP);
		add(PS_TO_SS, 203.5f, -6.55f, A_TO_SHINES);
		add(PS_TO_SC, 203.4f, 42.45f, A_TO_COINS);
		break;
	default:
		break;
	}
	add(page == PG_MAP ? PS_BACK_BTN : PS_STAR_BTN, -119.95f, 76, page == PG_MAP ? A_BACK : A_MAP);
	add(page == PG_OPTIONS ? PS_BACK_BTN : PS_OPTIONS_BTN, 120, 76.2f, page == PG_OPTIONS ? A_BACK : A_OPTIONS);
	add(page == PG_FLUDD ? PS_BACK_BTN : PS_FLUDD_BTN, -119.95f, 122.2f, page == PG_FLUDD ? A_BACK : A_FLUDD);
	add(page == PG_EXIT ? PS_BACK_BTN : PS_EXIT_BTN, 119.95f, 124, page == PG_EXIT ? A_BACK : A_EXIT);
}

static bool starGot(int n)
{
	if (n == 39 && game.castleStar)
		return true;
	return n >= 0 && n < GAME_STARS && game.star[n];
}

// what the clips' scripts work out when the map comes up
static void mapOpen(void)
{
	for (int n = 0; n <= 64; n++)
		mapStar[n] = starGot(n);
	for (int r = 0; r < 10; r++) {
		int got = 0;
		for (int i = 0; i < mapRows[r].count; i++)
			got += starGot(mapRows[r].first + i);
		mapKnown[r] = got > 0;
		if (got == mapRows[r].count)
			for (int i = 0; i < mapRows[r].count; i++)
				mapStar[mapRows[r].first + i] = 2;
	}
	for (int g = 0; g < (int)(sizeof(mapGroups) / sizeof(mapGroups[0])); g++) {
		bool all = true;
		for (int i = 0; i < 6 && mapGroups[g][i]; i++)
			all &= starGot(mapGroups[g][i]);
		for (int i = 0; all && i < 6 && mapGroups[g][i]; i++)
			mapStar[mapGroups[g][i]] = 2;
	}
	mapCoinMask = gameStarCoinMask();
	for (int i = 0; i < 10; i++)
		mapRecords[i] = scoreRecord(i < 7 ? i + 1 : i + 2);
	mapY = MAP_Y;
	mapCoinsPage = false;
	mapHold = 0;
	for (int i = 0; i < 2; i++) {
		arrowAlpha[i] = 100;
		arrowDy[i] = 0;
		arrowScale[i] = 100;
	}
}

// sm._height + 100 below 0: the up arrow goes at sm._y >= 0, the down one at
// sm._y <= -sm._height + 100 (the height of each page's drawing)
static float mapBottom(void)
{
	return -(mapCoinsPage ? 259.0f : 319.5f) + 100;
}

static void go(Page p, const Mario *m)
{
	if (p == PG_MAP && page != PG_MAP)
		mapOpen();
	page = p;
	layout(m);
	for (int i = 0; i < 12; i++)
		scale[i] = i < itemCount && items[i].action == A_EXIT_LEVEL && exitLevelOff() ? 90 : 100;
	// start on the page's own things, else on the button that was pressed
	cursor = 0;
}

// "level" in "Pause New Clip": _root.Playinglevel, or the castle (Starnamenum 0)
static const char *levelName(void)
{
	static const char *const names[] = {
		NULL, "Bob-omb Battle Field", "Snowmans Land", "Hazy Maze Cave", "Boo's Mansion", "Lethal Lava Land",
		"Tall Tall Mountain", "Raindbow Ride", "Bowsers Castle", "Sinking Sand Land", "Wet Dry World", "Tick Tock Clock",
	};
	// "Pause New Clip": Playinglevel's name; else (Playinglevel 0) "Castle Grounds"
	// with Starnamenum 0, or "Secret Course"
	if (game.level >= 1 && game.level <= 11)
		return names[game.level];
	return game.starnum == 0 ? "Castle Grounds" : "Secret Course";
}

// the pictures stay loaded from the start: later, the rooms' tiles leave the
// linear memory in small pieces, and the 1 MB texture would not fit anymore
bool pauseLoad(void)
{
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/pause.t3x");
	return sheet != NULL;
}

bool pauseOpen(const Mario *m, bool inCastle)
{
	pauseLoad();
	if (!textBuf)
		textBuf = C2D_TextBufNew(1024);
	castle = inCastle;
	frame = 0;
	closing = false;
	go(PG_DEFAULT, m);
	return sheet != NULL;
}

void pauseClose(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
}

void pauseReload(void)
{
	if (!sheet)
		return;
	// the new pictures first: if there is no room for them, the old ones stay
	C2D_SpriteSheet s = C2D_SpriteSheetLoad("romfs:/gfx/pause.t3x");
	if (!s)
		return;
	C2D_SpriteSheetFree(sheet);
	sheet = s;
}


// the nearest item in the direction pressed
static int move(int c, float dx, float dy)
{
	int best = c;
	float bestD = 1e9f;
	for (int i = 0; i < itemCount; i++) {
		float x = items[i].x - items[c].x, y = items[i].y - items[c].y;
		float along = x * dx + y * dy, across = fabsf(x * dy - y * dx);
		if (i == c || along <= 1)
			continue;
		float d = along + across * 2;
		if (d < bestD) {
			bestD = d;
			best = i;
		}
	}
	return best;
}

// the arrows: "Pause New SMA" (onEnterFrame), held with A or with L / R
static void mapUpdate(u32 down)
{
	u32 held = hidKeysHeld();
	(void)down;
	int dir = 0; // 1: the up arrow (num = 4), 2: the down one (num = -4)
	if (held & KEY_L)
		dir = 1;
	else if (held & KEY_R)
		dir = 2;
	else if (held & KEY_A && items[cursor].action == A_MAP_UP)
		dir = 1;
	else if (held & KEY_A && items[cursor].action == A_MAP_DOWN)
		dir = 2;
	for (int k = 0; k < 2; k++) {
		bool on = k == 0 ? mapY < 0 : mapY > mapBottom();
		bool hover = items[cursor].action == (k == 0 ? A_MAP_UP : A_MAP_DOWN) || dir == k + 1;
		float sc = on && hover ? 105 : 100;
		arrowAlpha[k] += ((on ? 100 : 0) - arrowAlpha[k]) / 2;
		arrowScale[k] += (sc - arrowScale[k]) / 2;
		arrowDy[k] -= arrowDy[k] / 2;
		if (dir == k + 1 && on) {
			if (mapHold == 0 || mapHold > 6) {
				float num = k == 0 ? 4 : -4;
				mapY += num;
				if (mapY > MAP_Y)
					mapY = MAP_Y;
				if (mapY < mapBottom())
					mapY = mapBottom();
				arrowDy[k] += num / 5;
				arrowScale[k] = 130;
			}
			mapHold++;
		}
	}
	if (!dir)
		mapHold = 0;
}

int pauseUpdate(u32 down, Mario *m)
{
	if (closing) {
		if (--frame <= 0) {
			return PAUSE_CLOSED;
		}
		return PAUSE_OPEN;
	}
	if (frame < IN_FRAMES)
		frame++;
	if (debugEnabled && !debugOn && (down & (KEY_X | KEY_Y)) && (hidKeysHeld() & (KEY_X | KEY_Y)) == (KEY_X | KEY_Y)) {
		debugOn = true;
		return PAUSE_OPEN;
	}
	if (debugOn && (down & KEY_X)) {
		debugPage = (debugPage + 1) % DEBUG_PAGES;
		return PAUSE_OPEN;
	}
	if (debugOn && debugPage == DEBUG_CHEATS) {
		if (down & KEY_UP)
			cheatSel = (cheatSel + CH_LINES - 1) % CH_LINES;
		if (down & KEY_DOWN)
			cheatSel = (cheatSel + 1) % CH_LINES;
		int d = (down & KEY_RIGHT ? 1 : 0) - (down & KEY_LEFT ? 1 : 0) + (down & KEY_R ? 10 : 0) - (down & KEY_L ? 10 : 0);
		if (cheatSel == CH_SHINE && d)
			cheatShine = (cheatShine - 1 + d + 640) % 64 + 1;
		if (cheatSel == CH_COIN && d)
			cheatCoin = (cheatCoin - 1 + d + 640) % 64 + 1;
		if (down & KEY_B)
			debugOn = false;
		if (down & KEY_A) {
			switch (cheatSel) {
			case CH_UNLOCK: cheatCastleUnlock = !cheatCastleUnlock; break;
			case CH_SHINE: gameToggleShine(cheatShine); break;
			case CH_COIN: gameToggleStarCoin(cheatCoin); break;
			case CH_KEY1: game.bowserKey1 = !game.bowserKey1; break;
			case CH_KEY2: game.bowserKey2 = !game.bowserKey2; break;
			case CH_KEY3: game.bowserKey3 = !game.bowserKey3; break;
			case CH_1UP:
				game.lives++;
				sfxPlay(SFX_ONE_UP);
				break;
			}
		}
		return PAUSE_OPEN;
	}
	if (debugOn && debugPage == DEBUG_POWERS) {
		if (down & KEY_UP)
			powerSel = (powerSel + POWER_LINES - 1) % POWER_LINES;
		if (down & KEY_DOWN)
			powerSel = (powerSel + 1) % POWER_LINES;
		if (down & KEY_B)
			debugOn = false;
		if (down & KEY_A) {
			if (powerSel == 0) {
				// as if the three nozzle boxes were hit (not saved), the tank full
				m->hasHover = m->hasRocket = m->hasTurbo = true;
				if (m->fludd == FLUDD_NONE)
					m->fludd = FLUDD_HOVER;
				m->water = TOTAL_WATER;
				m->power = TOTAL_POWER;
			} else {
				powerupsGive(powerSel - 1);
			}
			// back to the game, where the power-up's timer runs
			debugOn = false;
			closing = true;
		}
		return PAUSE_OPEN;
	}
	if (debugOn) {
		if (down & KEY_UP)
			debugSel = (debugSel + room_count - 1) % room_count;
		if (down & KEY_DOWN)
			debugSel = (debugSel + 1) % room_count;
		if (down & (KEY_LEFT | KEY_L))
			debugSel = debugSel >= 10 ? debugSel - 10 : 0;
		if (down & (KEY_RIGHT | KEY_R))
			debugSel = debugSel + 10 < room_count ? debugSel + 10 : room_count - 1;
		if (down & KEY_B)
			debugOn = false;
		if (down & KEY_A) {
			debugOn = false;
			debugRoom = debugSel;
			frame = 0;
			return PAUSE_DEBUG_WARP;
		}
		return PAUSE_OPEN;
	}
	if (down & KEY_START) {
		closing = true;
		return PAUSE_OPEN;
	}
	if (down & KEY_LEFT) cursor = move(cursor, -1, 0);
	if (down & KEY_RIGHT) cursor = move(cursor, 1, 0);
	if (down & KEY_UP) cursor = move(cursor, 0, -1);
	if (down & KEY_DOWN) cursor = move(cursor, 0, 1);
	for (int i = 0; i < itemCount; i++) {
		float sc = 100;
		int a = items[i].action;
		if (a == A_EXIT_LEVEL && exitLevelOff())
			sc = 90;
		else if (i == cursor)
			sc = a >= A_HOVER && a <= A_TURBO ? 115 : 120;
		// the nozzle worn stays big ("Hover Fludd Code Box")
		if ((a == A_HOVER && m->fludd == FLUDD_HOVER) || (a == A_NONE_NOZZLE && m->fludd == FLUDD_NONE) ||
		    (a == A_ROCKET && m->fludd == FLUDD_ROCKET) || (a == A_TURBO && m->fludd == FLUDD_TURBO))
			sc = 115;
		// "Pause New SStoSC" / "SCtoSS": the page shown greys its own button
		if ((a == A_TO_SHINES && !mapCoinsPage) || (a == A_TO_COINS && mapCoinsPage))
			sc = 75;
		scale[i] += (sc - scale[i]) / 2;
	}
	if (page == PG_MAP)
		mapUpdate(down);
	if (down & KEY_B) {
		if (page == PG_DEFAULT)
			closing = true;
		else
			go(PG_DEFAULT, m);
		return PAUSE_OPEN;
	}
	if (!(down & KEY_A))
		return PAUSE_OPEN;
	switch (items[cursor].action) {
	case A_MAP: go(PG_MAP, m); break;
	case A_FLUDD: go(PG_FLUDD, m); break;
	case A_OPTIONS: go(PG_OPTIONS, m); break;
	case A_EXIT: go(PG_EXIT, m); break;
	case A_BACK: go(PG_DEFAULT, m); break;
	case A_TO_SHINES:
	case A_TO_COINS:
		if (mapCoinsPage != (items[cursor].action == A_TO_COINS)) {
			mapCoinsPage = !mapCoinsPage;
			scale[cursor] = 140;
			if (mapY < mapBottom())
				mapY = mapBottom();
		}
		break;
	case A_HOVER:
		if (m->hasHover && game.canSwitchFludd)
			m->fludd = FLUDD_HOVER;
		break;
	case A_ROCKET:
		if (m->hasRocket && game.canSwitchFludd)
			m->fludd = FLUDD_ROCKET;
		break;
	case A_TURBO:
		if (m->hasTurbo && game.canSwitchFludd)
			m->fludd = FLUDD_TURBO;
		break;
	case A_NONE_NOZZLE:
		if (game.canSwitchFludd)
			m->fludd = FLUDD_NONE;
		break;
	case A_MUTE:
		musicMute(!musicMuted());
		menuSaveOptions();
		break;
	case A_EXIT_LEVEL:
		if (exitLevelOff())
			break;
		return PAUSE_EXIT_LEVEL;
	case A_QUIT:
		return PAUSE_QUIT;
	default:
		break;
	}
	return PAUSE_OPEN;
}

static void piece(int id, float x, float y, float s, float alpha)
{
	animDrawPiece(sheet, id, pause_sprite_info[id], x, y, s, s, 0, alpha);
}

static void text(const char *s, float x, float y, float sc, u32 color, float wrap)
{
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	u32 flags = C2D_WithColor | C2D_AlignCenter | (wrap > 0 ? C2D_WordWrap : 0);
	u32 shadow = C2D_Color32(0, 0, 0, (color >> 24) * 3 / 4);
	if (wrap > 0) {
		C2D_DrawText(&t, flags, MENU_X(x) + 1, MENU_Y(y) + 1, 0.5f, sc, sc, shadow, wrap);
		C2D_DrawText(&t, flags, MENU_X(x), MENU_Y(y), 0.5f, sc, sc, color, wrap);
	} else {
		C2D_DrawText(&t, flags, MENU_X(x) + 1, MENU_Y(y) + 1, 0.5f, sc, sc, shadow);
		C2D_DrawText(&t, flags, MENU_X(x), MENU_Y(y), 0.5f, sc, sc, color);
	}
}

static void number(int n, float x, float y, float alpha)
{
	char s[16];
	snprintf(s, sizeof(s), "%d", n);
	text(s, x, y, 0.62f, C2D_Color32(255, 255, 255, (u8)(alpha * 255)), 0);
}

// a piece of the Star Map, cut to the mask of "Pause New Clip"
static void pieceClip(int id, float x, float y, float alpha)
{
	const float *f = pause_sprite_info[id];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	float h = img.subtex->height / f[2], top = y + f[1];
	float a = top < MASK_TOP ? MASK_TOP : top, b = top + h > MASK_BOTTOM ? MASK_BOTTOM : top + h;
	if (b <= a)
		return;
	if (a == top && b == top + h) {
		piece(id, x, y, 1, alpha);
		return;
	}
	// the rows cut off: texture coordinates from top to bottom (also right for
	// a picture turned in the atlas, see Tex3DS_SubTextureTopLeft)
	Tex3DS_SubTexture sub = *img.subtex;
	float t0 = (a - top) / h, t1 = (b - top) / h, v = img.subtex->bottom - img.subtex->top;
	sub.top = img.subtex->top + v * t0;
	sub.bottom = img.subtex->top + v * t1;
	sub.height = (u16)(img.subtex->height * (t1 - t0) + 0.5f);
	img.subtex = &sub;
	C2D_DrawParams dp = {
		{ MENU_X(x + f[0]), MENU_Y(a), img.subtex->width / f[2] * MENU_K, (b - a) * MENU_K }, { 0, 0 }, 0.5f, 0
	};
	C2D_ImageTint t;
	C2D_AlphaImageTint(&t, alpha);
	C2D_DrawImage(img, &dp, alpha >= 0.999f ? NULL : &t);
}

static void textLeft(const char *s, float x, float y, float sc, u32 color)
{
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor, MENU_X(x), MENU_Y(y), 0.5f, sc, sc, color);
}

const char *pauseDebugRoom(void)
{
	return debugRoom >= 0 && debugRoom < room_count ? rooms[debugRoom].id : NULL;
}

static void debugDraw(void)
{
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, 200));
	u32 grey = C2D_Color32(170, 170, 170, 255), whiteC = C2D_Color32(255, 255, 255, 255);
	if (debugPage == DEBUG_CHEATS) {
		text("Cheats: A changes, L/R/Left/Right pick, B back, X rooms", 0, -122, 0.5f, C2D_Color32(255, 220, 80, 255), 0);
		char s[CH_LINES][64];
		snprintf(s[CH_UNLOCK], 64, tr("Unlock Everything: %s"), cheatCastleUnlock ? tr("On") : tr("Off"));
		snprintf(s[CH_SHINE], 64, tr("Shine Sprite < %d >: %s"), cheatShine, game.star[cheatShine] ? tr("got") : tr("not got"));
		snprintf(s[CH_COIN], 64, tr("Star Coin < %d >: %s"), cheatCoin, gameStarCoinGot(cheatCoin) ? tr("got") : tr("not got"));
		snprintf(s[CH_KEY1], 64, tr("Bowser's Key 1: %s"), game.bowserKey1 ? tr("yes") : tr("no"));
		snprintf(s[CH_KEY2], 64, tr("Bowser's Key 2: %s"), game.bowserKey2 ? tr("yes") : tr("no"));
		snprintf(s[CH_KEY3], 64, tr("Bowser's Key 3: %s"), game.bowserKey3 ? tr("yes") : tr("no"));
		snprintf(s[CH_1UP], 64, tr("1-Up (lives: %d)"), game.lives);
		for (int i = 0; i < CH_LINES; i++)
			text(s[i], 0, -88 + i * 25, i == cheatSel ? 0.62f : 0.5f, i == cheatSel ? whiteC : grey, 0);
		char tot[64];
		snprintf(tot, sizeof(tot), tr("Shines: %d   Star Coins: %d   (saved with the game)"), game.shines, game.starCoins);
		text(tot, 0, 100, 0.45f, grey, 0);
		return;
	}
	if (debugPage == DEBUG_POWERS) {
		text("Power-ups: give (A), B back, X cheats", 0, -122, 0.5f, C2D_Color32(255, 220, 80, 255), 0);
		for (int i = 0; i < POWER_LINES; i++) {
			bool sel = i == powerSel;
			text(powerNames[i], 0, -75 + i * 28, sel ? 0.62f : 0.5f, sel ? C2D_Color32(255, 255, 255, 255) : C2D_Color32(170, 170, 170, 255), 0);
		}
		text("Power-ups last 30 s, as most of the game's stars", 0, 100, 0.45f, C2D_Color32(170, 170, 170, 255), 0);
		return;
	}
	text("Rooms: go there (A), B back, L/R ten at a time, X power-ups", 0, -122, 0.5f, C2D_Color32(255, 220, 80, 255), 0);
	int first = debugSel - DEBUG_LINES / 2;
	for (int i = 0; i < DEBUG_LINES; i++) {
		int k = first + i;
		if (k < 0 || k >= room_count)
			continue;
		char s[40];
		snprintf(s, sizeof(s), "%d. %s", k + 1, rooms[k].id);
		bool sel = k == debugSel;
		text(s, 0, -95 + i * 20, sel ? 0.62f : 0.5f, sel ? C2D_Color32(255, 255, 255, 255) : C2D_Color32(170, 170, 170, 255), 0);
	}
}

void pauseDraw(const Mario *m)
{
	if (!sheet)
		return;
	C2D_TextBufClear(textBuf);
	// "Pause New": the clip comes in from 20 below, alpha from 7 %
	float t = frame / (float)IN_FRAMES;
	float al = 0.07f + 0.93f * t, dy = 20 * (1 - t);
	animFitStage(dy * MENU_K * 0.9f);
	piece(PS_BACKDROP, 0, 0, 1, al);
	u32 white = C2D_Color32(255, 255, 255, (u8)(al * 255));
	switch (page) {
	case PG_DEFAULT: {
		// the counters at the top ("Pause New Clip", frame "default")
		piece(PS_SHINE, -221.25f, -144.35f, 1, al);
		number(game.shines, -165, -142, al);
		piece(PS_STAR_COIN, -130.75f, -138.2f, 0.75f, al);
		number(game.starCoins, -75, -142, al);
		piece(PS_LIVES, 81.15f, -134.9f, 1, al);
		number(game.lives, 103, -142, al);
		piece(PS_COIN, 117.45f, -139.45f, 1, al);
		number(game.coins, 152, -142, al);
		piece(PS_PAUSED, 0, -97.35f, 1, al);
		// _root.Playinglevel and the star's name and description
		text(levelName(), 0, -67, 0.62f, white, 0);
		if (!castle) {
			text(selectStarName(game.starnum), 0, -43, 0.5f, C2D_Color32(255, 230, 120, (u8)(al * 255)), 0);
			text(selectStarDescription(game.starnum), 0, -19, 0.4f, white, 380);
		}
		break;
	}
	case PG_MAP: {
		piece(PS_STAR_MAP, -2.95f, -118.5f, 1.4f, al);
		float sx = MAP_X, sy = mapY;
		pieceClip(mapCoinsPage ? PS_MAP_SC : PS_MAP, sx, sy, al);
		for (int r = 0; r < 10; r++)
			pieceClip(PS_MAP_C1 + 2 * r + mapKnown[r], sx + mapRows[r].x, sy + mapRows[r].y, al);
		if (mapCoinsPage) {
			for (int i = 0; i < (int)(sizeof(mapCoins) / sizeof(mapCoins[0])); i++) {
				const MapSlot *c = &mapCoins[i];
				pieceClip(mapCoinMask >> (c->n - 1) & 1 ? PS_SC_YES : PS_SC_NO, sx + c->x, sy + c->y, al);
			}
		} else {
			static const int sta[3] = { PS_STA_NO, PS_STA_YES, PS_STA_ALL };
			for (int i = 0; i < (int)(sizeof(mapShines) / sizeof(mapShines[0])); i++) {
				const MapSlot *c = &mapShines[i];
				pieceClip(sta[mapStar[c->n]], sx + c->x, sy + c->y, al);
			}
			for (int i = 0; i < 10; i++) {
				pieceClip(PS_COIN, sx + 146.3f, sy + mapRecordY[i], al);
				// hs1..hs10, Arial Bold 12 from (158.05, -79.1)
				float ty = sy - 79.1f + 20 * i;
				if (ty + 8 > MASK_TOP && ty + 8 < MASK_BOTTOM) {
					char t[12];
					snprintf(t, sizeof(t), "%d", mapRecords[i]);
					textLeft(t, sx + 160, ty + 1, 0.42f, C2D_Color32(0, 0, 0, (u8)(al * 255)));
				}
			}
		}
		break;
	}
	case PG_FLUDD:
		piece(PS_FLUDD, 0.05f, -122.05f, 1.4f, al);
		text("None", -100, -64, 0.55f, C2D_Color32(0, 0, 0, (u8)(al * 255)), 0);
		text("Hover", 95, -64, 0.55f, C2D_Color32(0, 0, 0, (u8)(al * 255)), 0);
		text("Turbo", -100, 2, 0.55f, C2D_Color32(0, 0, 0, (u8)(al * 255)), 0);
		text("Rocket", 97, 2, 0.55f, C2D_Color32(0, 0, 0, (u8)(al * 255)), 0);
		// Mario with the nozzle he wears
		piece(PS_MARIO, -8.9f, -38.45f, 1, al);
		if (m->fludd == FLUDD_HOVER)
			piece(PS_FLUDD_H, -1.15f, -22.15f, 1, al);
		else if (m->fludd == FLUDD_ROCKET)
			piece(PS_FLUDD_R, -1.15f, -22.15f, 1, al);
		else if (m->fludd == FLUDD_TURBO)
			piece(PS_FLUDD_T, -1.15f, -22.15f, 1, al);
		break;
	case PG_OPTIONS:
		piece(PS_OPTIONS, 0, -120, 1.4f, al);
		break;
	case PG_EXIT:
		piece(PS_EXIT, 0, -120, 1.4f, al);
		break;
	}
	for (int i = 0; i < itemCount; i++) {
		const Item *it = &items[i];
		int id = it->piece;
		// a nozzle not found yet is greyed ("Fludd Code Box" frame 2)
		if (id == PS_HOVER_ON && !m->hasHover)
			id = PS_HOVER_OFF;
		if (id == PS_ROCKET_ON && !m->hasRocket)
			id = PS_ROCKET_OFF;
		if (id == PS_TURBO_ON && !m->hasTurbo)
			id = PS_TURBO_OFF;
		float s = scale[i] / 100;
		if (it->action == A_MAP_UP || it->action == A_MAP_DOWN) {
			int k = it->action == A_MAP_DOWN;
			bool hl = arrowScale[k] > 102 && arrowAlpha[k] > 50;
			float as = arrowScale[k] / 100;
			// the down arrow is the up one turned round (_rotation = 180)
			animDrawPiece(sheet, hl ? PS_ARROW_HL : PS_ARROW, pause_sprite_info[hl ? PS_ARROW_HL : PS_ARROW],
			              it->x, it->y + arrowDy[k], as, as, k ? 180 : 0, al * arrowAlpha[k] / 100);
			continue;
		}
		if (it->action == A_TO_SHINES || it->action == A_TO_COINS) {
			bool off = (it->action == A_TO_SHINES) != mapCoinsPage;
			piece(off ? id + 1 : id, it->x, it->y, s, al * (off ? 0.5f : 1));
			continue;
		}
		if (id == PS_EXIT_LEVEL_BTN && exitLevelOff()) {
			piece(PS_EXIT_LEVEL_OFF, it->x, it->y, s, al * 0.75f);
			continue;
		}
		piece(id, it->x, it->y, s, al);
		if (id == PS_MUTE_MUSIC) {
			piece(PS_ON, it->x + 74.75f * s, it->y - 10.1f * s, s, al * (musicMuted() ? 1 : 0.3f));
			piece(PS_OFF, it->x + 75.7f * s, it->y + 8.05f * s, s, al * (musicMuted() ? 0.3f : 1));
		}
	}
	C2D_ViewReset();
	if (debugOn)
		debugDraw();
}
