// The bottom screen (bottom.h). Not in the original: made after Renalee5's
// drawings, with the pictures of the menus and
// the pause menu (tools/export_bottom.py, gfx/lowhud.t3s).
//
// The console (consoleInit) writes to the screen's framebuffer in RGB565, with
// one buffer; citro2d's display transfer writes RGB8 to two buffers. The
// framebuffers are allocated for RGB8 by gfxInitDefault(), so changing the
// format never moves them: going to the console is consoleInit() again, going
// back is the RGB8 format and double buffering again.

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "bottom.h"
#include "lang.h"
#include "ldlevel.h"
#include "game.h"
#include "world.h"
#include "rooms.h"
#include "areatext.h"
#include "select.h"
#include "score.h"
#include "coins.h"
#include "sfx.h"

#define W 320
#define H 240
#define DEPTH 0.5f
#define ERROR_MS 5000

// gfx/lowhud.t3s, in its order
enum {
	LH_GROUND, LH_STARCOIN, LH_STARCOIN_BLUE, LH_NONE_BOX, LH_HOVER_ON, LH_HOVER_OFF,
	LH_ROCKET_ON, LH_ROCKET_OFF, LH_TURBO_ON, LH_TURBO_OFF, LH_SILVER, LH_RED, LH_COIN,
	LH_EMBLEM_M, LH_EMBLEM_L,
};

// the bands: plain brown, a dark line then a light one where they meet the ground
#define TOP_BAND 44
#define LOW_BAND 204
#define BAND_COLOR C2D_Color32(0xC4, 0x9E, 0x62, 255)
#define BAND_LINE C2D_Color32(0x6E, 0x4A, 0x22, 255)
#define BAND_LIGHT C2D_Color32(0xFF, 0xF4, 0xD6, 255)
// the bands' writing: pale yellow in dark brown; the frame's: white in black
#define BAND_TEXT C2D_Color32(0xFF, 0xF2, 0xB0, 255)
#define BAND_EDGE C2D_Color32(0x3C, 0x1E, 0x08, 255)
#define FRAME_TEXT C2D_Color32(255, 255, 255, 255)
#define FRAME_EDGE C2D_Color32(0, 0, 0, 255)

// the Star Coins' place (left of the frame) and the nozzle boxes' (right)
#define COINS_X0 8
#define COINS_X1 188
#define COINS_Y0 50
#define COINS_Y1 166
#define NOZZLE_SCALE 1.3f
static const struct {
	int pic, action;
	float x, y; // the box's middle
} boxes[4] = {
	// "Pause New Clip"'s nozzle page: none and hover on top, turbo and rocket under
	{ LH_NONE_BOX, FLUDD_NONE, 226, 80 },
	{ LH_HOVER_ON, FLUDD_HOVER, 284, 80 },
	{ LH_TURBO_ON, FLUDD_TURBO, 226, 140 },
	{ LH_ROCKET_ON, FLUDD_ROCKET, 284, 140 },
};

static C3D_RenderTarget *target;
static C2D_SpriteSheet sheet;
static C2D_TextBuf textBuf;
static bool console = true; // consoleInit() has just been called
static bool wantConsole;
static u64 errorUntil;
static int dirty = 2;        // frames still to draw (both buffers)
static unsigned long sig;    // what the last frame drawn showed

// the course Mario is in, worked out when the room changes
enum { G_NONE, G_CASTLE, G_TUTORIAL, G_COURSE, G_MINI, G_BOWSER, G_TRAP, G_SECRET };
static const Room *lastRoom;
static int lastStar = -1;
static int group, groupLevel;
static char groupKey[8];
static unsigned char coinNums[6];
static int coinCount;
static bool hasSilver, hasRed;
static int lastStarCoins = -1;
static unsigned long long coinMask;
// the band's name: the room's own (areatext.c), else the course's first, else
// (a castle room without one) the last castle room's
static const char *place = "";
static const char *castlePlace = "";

// the cover over the screen: black and white, as asked for this frame
// (bottomCover), and as shown: the black follows the top screen's fades out at
// once, and fades in at most a twelfth a tick (32 a second)
static float wantBlack, wantWhite, black, white;
static u64 lastDraw;
#define COVER_TICKS 12.0f

static void hook(const char *s, bool error);

bool bottomInit(void)
{
	target = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	sheet = C2D_SpriteSheetLoad("romfs:/gfx/lowhud.t3x");
	textBuf = C2D_TextBufNew(512);
	cprintfHook = hook;
	return target && sheet && textBuf;
}

static void toConsole(void)
{
	if (console)
		return;
	consoleInit(GFX_BOTTOM, NULL);
	console = true;
}

static void toPictures(void)
{
	if (!console)
		return;
	gfxSetScreenFormat(GFX_BOTTOM, GSP_BGR8_OES);
	gfxSetDoubleBuffering(GFX_BOTTOM, true);
	console = false;
	dirty = 2;
}

// cprintf(): written while the console is shown; an error (in red) brings it
// back for a few seconds; the rest is dropped
static void hook(const char *s, bool error)
{
	if (error) {
		toConsole();
		errorUntil = osGetTime() + ERROR_MS;
	}
	if (console)
		fputs(s, stdout);
}

void bottomUseConsole(bool on)
{
	wantConsole = on;
	if (on)
		toConsole();
}

bool bottomConsole(void)
{
	return console;
}

void bottomClear(void)
{
	if (console)
		consoleClear();
}

// ---- the course

static int groupOf(const char *id, char key[8])
{
	key[0] = 0;
	if (!id)
		return G_NONE;
	if (worldIsCastle(id) || !strcmp(id, "K-1"))
		return G_CASTLE;
	if (!strncmp(id, "8-E2", 4) || !strncmp(id, "8-E5", 4)) {
		snprintf(key, 8, "%.4s", id);
		return G_TRAP;
	}
	if (!strncmp(id, "8-E", 3))
		return G_TUTORIAL;
	if (!strncmp(id, "8-", 2))
		return G_BOWSER;
	if (!strncmp(id, "9-", 2)) {
		snprintf(key, 8, "%.4s", id); // 9-03 and 9-03-2 are one course
		return G_SECRET;
	}
	if (id[0] == 'M' && id[1] >= '1' && id[1] <= '3' && id[2] == '-') {
		snprintf(key, 8, "%.2s", id);
		return G_MINI;
	}
	if (id[0] >= '1' && id[0] <= '7' && id[1] == '-') {
		snprintf(key, 8, "%.1s", id);
		return G_COURSE;
	}
	return G_NONE;
}

static void setCoins(int first, int n)
{
	coinCount = n;
	for (int i = 0; i < n; i++)
		coinNums[i] = (unsigned char)(first + i);
}

// the Star Coins of the course (StarCoinNum, as the Star Map groups them), and
// whether it has silver stars or red coins for the star picked
static void findCourse(const Room *r)
{
	group = groupOf(r ? r->id : NULL, groupKey);
	coinCount = 0;
	groupLevel = 0;
	switch (group) {
	case G_CASTLE:
		// the Star Map's last row: C-2-2, C-4 and K-1's
		coinNums[0] = 61, coinNums[1] = 62, coinNums[2] = 64;
		coinCount = 3;
		break;
	case G_COURSE:
		groupLevel = groupKey[0] - '0';
		setCoins(groupLevel * 6 - 5, 6);
		break;
	case G_MINI:
		groupLevel = groupKey[1] - '0' + 8;
		setCoins(43 + (groupLevel - 9) * 3, 3);
		break;
	case G_BOWSER:
		groupLevel = 8;
		setCoins(52, 3);
		break;
	case G_TRAP:
		setCoins(groupKey[3] == '2' ? 56 : 57, 1);
		break;
	case G_SECRET: {
		static const struct { const char *key; int coin; } secrets[] = {
			{ "9-01", 59 }, { "9-02", 60 }, { "9-04", 63 }, { "9-05", 58 }, { "9-10", 55 },
		};
		for (unsigned i = 0; i < sizeof(secrets) / sizeof(secrets[0]); i++)
			if (!strcmp(groupKey, secrets[i].key))
				setCoins(secrets[i].coin, 1);
		break;
	}
	default:
		break;
	}
	const char *name = r ? areaTextRoomName(r->id, 0) : NULL;
	if (ldOn())
		name = ldName();
	else if (group == G_CASTLE) {
		if (name)
			castlePlace = name;
		name = castlePlace;
	} else if (!name && r && group != G_NONE) {
		name = areaTextRoomName(r->id, 4); // 8-E1-2 shows 8-E1-1's, 9-03-2-B 9-03's
	}
	place = name ? name : "";
	hasSilver = hasRed = false;
	if (group == G_CASTLE || group == G_TUTORIAL || group == G_NONE)
		return;
	for (int i = 0; i < room_count; i++) {
		char key[8];
		if (groupOf(rooms[i].id, key) != group || strcmp(key, groupKey))
			continue;
		const Room *v = roomFind(rooms[i].id); // as it is for the star picked
		for (int e = 0; v && e < v->entity_count; e++) {
			hasSilver |= v->entities[e].kind == ENT_SILVER_STAR;
			hasRed |= v->entities[e].kind == ENT_RED_COIN;
		}
	}
}

// ---- drawing

static void pic(int id, float x, float y, float scale, float alpha)
{
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImageAt(img, x, y, DEPTH, alpha < 1 ? &tint : NULL, scale, scale);
}

// centred on (x, y)
static void picMid(int id, float x, float y, float scale, float alpha)
{
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, id);
	pic(id, x - img.subtex->width * scale / 2, y - img.subtex->height * scale / 2, scale, alpha);
}

static void ground(void)
{
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, LH_GROUND);
	int tw = img.subtex->width, th = img.subtex->height;
	for (int y = 0; y < H; y += th)
		for (int x = 0; x < W; x += tw)
			C2D_DrawImageAt(img, x, y, DEPTH, NULL, 1, 1);
}

// text with an edge (8 copies around it), its left at x (or its right, or
// its middle), its top at y, narrowed to maxW
enum { AL_LEFT, AL_RIGHT, AL_MID };
static void text(const char *s, float x, float y, float size, int align, float maxW, u32 color, u32 edge)
{
	if (!s || !*s)
		return;
	C2D_Text t;
	C2D_TextParse(&t, textBuf, s);
	C2D_TextOptimize(&t);
	float w, h, sx = size;
	C2D_TextGetDimensions(&t, size, size, &w, &h);
	if (maxW > 0 && w > maxW) {
		sx = size * maxW / w;
		w = maxW;
	}
	if (align == AL_RIGHT)
		x -= w;
	else if (align == AL_MID)
		x -= w / 2;
	float d = size >= 0.6f ? 1.5f : 1.2f;
	static const float out[8][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 },
	                                 { -0.7f, -0.7f }, { 0.7f, -0.7f }, { -0.7f, 0.7f }, { 0.7f, 0.7f } };
	for (int i = 0; i < 8; i++)
		C2D_DrawText(&t, C2D_WithColor, x + out[i][0] * d, y + out[i][1] * d, DEPTH, sx, size, edge);
	C2D_DrawText(&t, C2D_WithColor, x, y, DEPTH, sx, size, color);
}

static void bandText(const char *s, float x, float y, float size, int align, float maxW)
{
	text(s, x, y, size, align, maxW, BAND_TEXT, BAND_EDGE);
}

static void bands(void)
{
	C2D_DrawRectSolid(0, 0, DEPTH, W, TOP_BAND, BAND_COLOR);
	C2D_DrawRectSolid(0, TOP_BAND, DEPTH, W, 2, BAND_LINE);
	C2D_DrawRectSolid(0, TOP_BAND + 2, DEPTH, W, 1, BAND_LIGHT);
	C2D_DrawRectSolid(0, LOW_BAND, DEPTH, W, H - LOW_BAND, BAND_COLOR);
	C2D_DrawRectSolid(0, LOW_BAND - 2, DEPTH, W, 2, BAND_LINE);
	C2D_DrawRectSolid(0, LOW_BAND - 3, DEPTH, W, 1, BAND_LIGHT);
}

// the top band's two lines
static void titleLines(char *a, char *b, size_t n)
{
	a[0] = b[0] = 0;
	const char *mission = game.starnum > 0 ? selectStarName(game.starnum) : "";
	const char *course = selectCourseName(groupLevel);
	if ((group == G_COURSE || group == G_MINI || group == G_BOWSER) && course) {
		snprintf(a, n, tr(group == G_MINI ? "Mini-Course: %s" : "Course: %s"), tr(course));
		if (mission && *mission)
			snprintf(b, n, tr("Mission: %s"), tr(mission));
		return;
	}
	// the castle, the tutorials, the traps and the secret courses: the room's
	// name ("Castle Grounds:\nOutside the Castle"), as its area text has it
	const char *name = tr(place);
	const char *nl = strchr(name, '\n');
	if (nl) {
		snprintf(a, n, "%.*s", (int)(nl - name), name);
		snprintf(b, n, "%s", nl + 1);
	} else {
		snprintf(a, n, "%s", name);
	}
	if (group == G_SECRET && !b[0] && mission && *mission)
		snprintf(b, n, "%s", tr(mission));
}

static bool coinGot(int n)
{
	return n >= 1 && n <= 64 && (coinMask >> (n - 1) & 1);
}

static bool nozzleFound(const Mario *m, int f)
{
	switch (f) {
	case FLUDD_HOVER: return m->hasHover;
	case FLUDD_ROCKET: return m->hasRocket;
	case FLUDD_TURBO: return m->hasTurbo;
	default: return m->hasHover || m->hasRocket || m->hasTurbo;
	}
}

static bool nozzleUsable(const Mario *m, int f)
{
	return game.canSwitchFludd && nozzleFound(m, f);
}

static void drawHud(const Mario *m)
{
	ground();
	bands();
	char a[96], b[96], s[48];
	titleLines(a, b, sizeof(a));
	bandText(a, 8, 2, 0.6f, AL_LEFT, 256);
	bandText(b, 8, 22, 0.6f, AL_LEFT, 256);
	picMid(game.luigi ? LH_EMBLEM_L : LH_EMBLEM_M, 294, TOP_BAND / 2, 0.95f, 1);

	// the Star Coins: gold when got, blue when not; one alone is drawn bigger
	if (coinCount > 0) {
		int cols = coinCount > 3 ? 3 : coinCount, rows = (coinCount + cols - 1) / cols;
		float scale = coinCount == 1 ? 60 / 32.0f : 40 / 32.0f, step = coinCount == 1 ? 0 : 52;
		float cx = (COINS_X0 + COINS_X1) / 2.0f, cy = (COINS_Y0 + COINS_Y1) / 2.0f;
		for (int i = 0; i < coinCount; i++) {
			int c = i % cols, r = i / cols;
			picMid(coinGot(coinNums[i]) ? LH_STARCOIN : LH_STARCOIN_BLUE, cx + (c - (cols - 1) / 2.0f) * step,
			       cy + (r - (rows - 1) / 2.0f) * step, scale, 1);
		}
	}

	// the nozzles: the one worn bigger, the ones not found faded
	for (int i = 0; i < 4; i++) {
		int f = boxes[i].action, id = boxes[i].pic;
		bool found = nozzleFound(m, f);
		if (f != FLUDD_NONE && !found)
			id++; // the "_off" picture
		float sc = NOZZLE_SCALE * (m->fludd == (Fludd)f && found ? 1.15f : 1);
		picMid(id, boxes[i].x, boxes[i].y, sc, nozzleUsable(m, f) ? 1 : 0.45f);
	}

	// silver stars and red coins, when the course has them for this star
	float x = 12;
	if (hasSilver) {
		picMid(LH_SILVER, x + 12, 186, 1, 1);
		snprintf(s, sizeof(s), "= %d/5", game.silverStars);
		text(s, x + 28, 176, 0.6f, AL_LEFT, 0, FRAME_TEXT, FRAME_EDGE);
		x += 92;
	}
	if (hasRed) {
		picMid(LH_RED, x + 10, 186, 1.25f, 1);
		snprintf(s, sizeof(s), "= %d/8", game.redCoins);
		text(s, x + 26, 176, 0.6f, AL_LEFT, 0, FRAME_TEXT, FRAME_EDGE);
	}

	// the coins, and the course's record (none in the castle, the secret courses and
	// Bowser's Castle: the Star Map only shows the courses' and mini-courses')
	coinsDrawIconScaled(18, (LOW_BAND + H) / 2.0f, 1.25f);
	snprintf(s, sizeof(s), "%04d", game.coins);
	bandText(s, 32, LOW_BAND + 8, 0.65f, AL_LEFT, 0);
	if (groupLevel > 0 && groupLevel != 8) {
		snprintf(s, sizeof(s), tr("Best: %d"), scoreRecord(groupLevel));
		bandText(s, W - 8, LOW_BAND + 8, 0.65f, AL_RIGHT, 0);
	}
}

static void drawTitle(void)
{
	ground();
	bandText(tr("Press Start!"), W / 2, 100, 0.9f, AL_MID, 300);
	char s[64];
	snprintf(s, sizeof(s), "V%s  Build:%s", APP_VERSION, BUILD_COMMIT);
	bandText(s, 6, H - 22, 0.5f, AL_LEFT, 0);
	bandText("Renalee5", W - 6, H - 22, 0.5f, AL_RIGHT, 0);
}

// what the screen shows, to draw it only when it changes
static unsigned long signature(BottomScreen s, const Mario *m)
{
	unsigned long h = 2166136261u;
#define MIX(v) (h = (h ^ (unsigned long)(v)) * 16777619u)
	MIX(s);
	MIX(gameLang);
	if (s == BOTTOM_HUD && m) {
		MIX(lastRoom);
		MIX(game.starnum);
		MIX(coinMask);
		MIX(coinMask >> 32);
		MIX(game.coins);
		MIX(game.silverStars);
		MIX(game.redCoins);
		MIX(game.luigi);
		MIX(game.canSwitchFludd);
		MIX(m->fludd);
		MIX(m->hasHover | m->hasRocket << 1 | m->hasTurbo << 2);
		MIX(place);
		MIX(coinsIconFrame());
		MIX(worldIrisKey());
	}
	MIX((int)(black * 255));
	MIX((int)(white * 255));
#undef MIX
	return h;
}

void bottomCover(float b, float w)
{
	wantBlack = fmaxf(wantBlack, fminf(b, 1));
	wantWhite = fmaxf(wantWhite, fminf(w, 1));
}

static void updateCover(BottomScreen s)
{
	u64 now = osGetTime();
	float step = lastDraw ? (now - lastDraw) * 32 / 1000.0f / COVER_TICKS : 1;
	lastDraw = now;
	if (s == BOTTOM_BLACK)
		wantBlack = 1;
	if (step > 0.25f) // a long stop (loading): no fade from what was shown then
		step = 0.25f;
	black = wantBlack >= black ? wantBlack : fmaxf(wantBlack, black - step);
	white = wantWhite; // only the painting's whiteout, which ends on the white star select
	wantBlack = wantWhite = 0;
}

static void cover(void)
{
	if (white > 0)
		C2D_DrawRectSolid(0, 0, DEPTH, W, H, C2D_Color32(255, 255, 255, (u8)(white * 255)));
	if (black > 0)
		C2D_DrawRectSolid(0, 0, DEPTH, W, H, C2D_Color32(0, 0, 0, (u8)(black * 255)));
}

bool bottomBegin(void)
{
	if (wantConsole || !target || (console && osGetTime() < errorUntil))
		return false;
	toPictures();
	dirty = 2; // for the next bottomDraw()
	sig = 0;
	C2D_TargetClear(target, C2D_Color32(0, 0, 0, 255));
	C2D_SceneBegin(target);
	return true;
}

void bottomDraw(BottomScreen s, const Mario *m)
{
	updateCover(s);
	if (wantConsole)
		return;
	if (console) {
		if (osGetTime() < errorUntil)
			return;
		toPictures();
	}
	if (!target || !sheet)
		return;
	if (s == BOTTOM_HUD && m) {
		const Room *r = worldRoom();
		if (r != lastRoom || game.starnum != lastStar) {
			lastRoom = r;
			lastStar = game.starnum;
			findCourse(r);
		}
		if (game.starCoins != lastStarCoins) {
			lastStarCoins = game.starCoins;
			coinMask = gameStarCoinMask();
		}
	} else if (s == BOTTOM_HUD) {
		s = BOTTOM_GROUND;
	}
	unsigned long now = signature(s, m);
	if (now != sig) {
		sig = now;
		dirty = 2; // both framebuffers
	}
	if (dirty <= 0)
		return;
	dirty--;
	C2D_TargetClear(target, C2D_Color32(255, 255, 255, 255));
	C2D_SceneBegin(target);
	C2D_TextBufClear(textBuf);
	switch (s) {
	case BOTTOM_WHITE: break;
	case BOTTOM_BLACK: break;
	case BOTTOM_TITLE: drawTitle(); break;
	case BOTTOM_HUD: drawHud(m); break;
	default: ground(); break;
	}
	// a door's or a warp's star, as on the top screen, on its middle
	if (s == BOTTOM_HUD)
		worldDrawIris(-(400 - W) / 2.0f, W);
	cover();
}

void bottomTouch(Mario *m, u32 down)
{
	if (console || !sheet || !(down & KEY_TOUCH) || !m)
		return;
	touchPosition t;
	hidTouchRead(&t);
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, LH_NONE_BOX);
	float hw = img.subtex->width * NOZZLE_SCALE / 2, hh = img.subtex->height * NOZZLE_SCALE / 2;
	for (int i = 0; i < 4; i++)
		if (t.px >= boxes[i].x - hw && t.px <= boxes[i].x + hw && t.py >= boxes[i].y - hh &&
		    t.py <= boxes[i].y + hh && nozzleUsable(m, boxes[i].action)) {
			// ChangeFludd's sound ("FluddSwitch"), when the nozzle changes (the pause
			// menu's boxes have none)
			if (m->fludd != (Fludd)boxes[i].action)
				sfxPlay(SFX_FLUDD_SWITCH);
			m->fludd = (Fludd)boxes[i].action;
		}
}
