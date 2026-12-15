// The title screen and the menus before the game, drawn with the original's
// pieces (tools/export_anim.py for the title movie, tools/export_menu.py for
// the rest). The buttons move like the original's scripts: they wobble, grow
// when picked and spin away when pressed. The pad picks what the mouse
// pointed at in the original.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "menu.h"
#include "anim.h"
#include "title_anim.h"
#include "titlestar_anim.h"
#include "menu_sprites.h"
#include "credits_list.h"
#include "game.h"
#include "music.h"
#include "sfx.h"
#include "pause.h"
#include "score.h"
#include "lang.h"

#define OPTIONS_PATH "sdmc:/3ds/sm63_3ds/options.bin"
// the title movie: frames 0 to 339, then its end (" star appears", 1035 to 1103),
// then back to "repeat" (81). The original plays courses behind a small logo from
// 340 to 1034 (StartCreditsCourse): left out
#define TITLE_LEN (TITLE_FRAMES + TITLESTAR_FRAMES)
#define TITLE_REPEAT 81
#define TITLE_START_AT 64 // "Start Clip" layer
#define TITLE_LOGO_PIECE 2
#define FADE 8

typedef enum { SCR_TITLE, SCR_MAIN, SCR_STORY, SCR_OPTIONS, SCR_EXTRAS, SCR_CREDITS } Scr;

// a menu button and its script ("Menu Story Button 2" and the like)
typedef struct {
	float X, Y, R;           // where it was put
	float y, rot, xscale, r; // where it is now
	float ywave, rwave, txt;
	float rspeed, scalespeed;
	bool cl;
} Button;

static C2D_SpriteSheet titleSheet, titleStarSheet, menuSheet;
static C2D_TextBuf textBuf;
static Scr scr, next;
static int tick, fadeOut, fadeIn, result;
static int titleFrame;
static float startScale, startAlpha, startWave;
static int startCount;
static bool startPressed;
static int cursor;
static Button mainBtn[3], backBtn, fileBtn[4], sideBtn[4], yesBtn, noBtn;
static const int mainPiece[3] = { MS_STORY_BTN, MS_EXTRAS_BTN, MS_OPTIONS_BTN };

// file select ("Menu Story Frame")
static int hlFile = -1;   // HL: the file picked, -1 for none
static int storyFrame;    // 0 to 22: the side panel slides in while a file is picked
static int panelFile;     // the file the panel was opened for, kept while it slides out
static bool copying, deleting;
// the language's row in Options (not in the original), under Mute Music's
#define LANG_ROW_Y 5.0f
// "Menu (Main Clip)", frame 1, also has two Xtra Buttons (red and green, 17.5
// pixels square above the stage, out of sight) that set CurrentPlayer to "Mario"
// or "Luigi": left out, Luigi comes from C-4's Luigi Door (main.c)
// the original's transitions: "TitleScreenTransition" (a black gradient that
// sweeps the screen, 40 frames, the menu shows on frame 19) and "MenuTransition"
// (the ground scrolls up 70 pixels a frame from y 200; the next menu shows at
// -150, it is gone below -500)
enum { TRANS_NONE, TRANS_TITLE, TRANS_MENU };
#define TITLE_TRANS_SWITCH 19
#define TITLE_TRANS_LEN 40
static int trans, transTick, transFlipX, transFlipY;
static C2D_SpriteSheet transSheet;
static int redAlpha;      // "Menu Red Transition": are you sure?
static int deleteChoice;  // 0 yes, 1 no
static int fileShines[4], fileCoins[4], fileKeys[4];
static bool fileUsed[4];
static char message[64];
static int messageTime;

// "Extras" (frame 3 of "Menu (Main Clip)"): the Credits button ("Menu - Credit
// Clsidoa", its own script: it sways more and spins away when pressed) and the
// Sound Test ("Menu - SoundTest Box"). The Level Designer and "Share levels at"
// are left out (no level editor). The pad: up and down pick Back, Credits or the
// Sound Test; on the Sound Test, left and right are its arrows, A its Play or
// Pause button (Pause when the song shown is the one playing)
enum { EX_BACK, EX_CREDITS, EX_SOUND };
typedef struct {
	float Y, R, y, rot, xscale, sc, r, rspeed, ywave, rwave;
	bool cl;
} CreditsBtn;
static CreditsBtn creditsBtn;
// the songs of the Sound Test (its Song1 to Song26; Song27, "Credits", is never
// shown: Next hides at 26)
typedef struct {
	const char *intro, *repeat, *name, *info;
} TestSong;
#define M(f) "romfs:/music/" f ".ogg"
static const TestSong testSongs[] = {
	{ M("fileselectsong_intro"), M("fileselectsong_repeat"), "File Select", "Remixed by HouseMasta (see credits)" },
	{ M("princesspeachescastle_intro"), M("princesspeachescastle_repeat"), "Castle Grounds", "Ripped from Super Smash Bros. Melee" },
	{ NULL, M("insidethecastlewalls"), "Inside the Castle Walls", "Ripped from Super Mario 64" },
	{ M("bombomb_battlefield_intro"), M("bombomb_battlefield_repeat"), "Bobomb Battlefield", "Ripped from Super Mario 64" },
	{ M("gritzy_desert_intro"), M("gritzy_desert_repeat"), "Sinking Sand Land", "Ripped from Super Smash Bros. Brawl" },
	{ M("snowmans_land_intro"), M("snowmans_land_repeat"), "Snowmans Land", "Ripped from Super Mario 64" },
	{ M("hazymazecave_intro"), M("hazymazecave_rock"), "Hazy Maze Cave", "Ripped from Super Mario 64" },
	{ NULL, M("hazymazecave_haze"), "Hazy Maze Cave - Haze", "Ripped from Super Mario 64" },
	{ M("boos_mansion_intro"), M("boos_mansion_repeat"), "Boos Mansion", "Ripped from Super Mario Galaxy" },
	{ M("melty_molten_galaxy_intro"), M("melty_molten_galaxy_repeat"), "Lethal Lava Land", "Ripped from Super Mario Galaxy" },
	{ M("rainbow_ride_intro"), M("rainbow_ride_repeat"), "Rainbow Ride", "Ripped from Super Smash Bros Melee" },
	{ M("secret_course_intro"), M("secret_course_repeat"), "Secret Course", "Remixed by m477zorz (see Credits)" },
	{ M("supermariogalaxypurplecoin_intro"), M("supermariogalaxypurplecoin_repeat"), "Purple Coin Theme", "Ripped from Super Mario Galaxy" },
	{ M("boss_music_64_intro"), M("boss_music_64_repeat"), "Boss Theme", "Ripped from Super Mario 64" },
	{ NULL, M("boss_music"), "Run! Run... Run!!!!", "Ripped from Super Mario Galaxy" },
	{ M("wingcap_intro"), M("wingcap_repeat"), "Invisiblility", "Ripped from Super Mario 64" },
	{ M("metalcap_intro"), M("metalcap_repeat"), "Metal Cap Theme", "Ripped from Super Mario 64" },
	{ M("wingcap_intro"), M("wingcap_repeat"), "Invincibility", "Ripped from Super Mario 64" },
	{ NULL, M("endlessstairs_repeat"), "Endless Stairs", "Ripped from Super Mario 64" },
	{ M("bowserplan_intro"), M("bowserplan_repeat"), "Bowsers Plan", "Ripped from Super Mario Galaxy" },
	{ M("bowsertrapintro"), M("bowsertraprepeat"), "Bowsers Trap", "Remixed by ParagonX9  (see Credits)" },
	{ M("bowsers_theme_intro"), M("bowsers_theme_repeat"), "Bowsers Theme", "Ripped from Super Mario 64" },
	{ M("buoybasegalaxy_dry_intro"), M("buoybasegalaxy_dry_repeat"), "Floater Land", "Ripped from Super Mario Galaxy" },
	{ M("airship_theme_intro"), M("airship_theme_repeat"), "Terror Theme", "Ripped from Super Smash Bros Brawl" },
	{ M("super_mario_galaxy_bowser_battle_2_intro"), M("super_mario_galaxy_bowser_battle_2_repeat"), "The Final Battle", "Ripped from Super Mario Galaxy" },
	{ M("super_mario_galaxy_bowser_battle_intro"), M("super_mario_galaxy_bowser_battle_repeat"), "The Meteor", "Ripped from Super Mario Galaxy" },
};
#undef M
#define TEST_SONGS (int)(sizeof(testSongs) / sizeof(testSongs[0]))
// Songnum and Songplaying are kept on the menu clip (they last while the game
// runs); Mode starts at "none" each time the box shows
static int songNum = 1, songPlaying;
static bool songMode;
// the box's buttons: back, next, play, pause (their _xscale, eased by half)
static float stScale[4] = { 100, 100, 100, 100 }, stAlpha[2] = { 100, 100 };
#define ST_X 0
#define ST_Y 107.4f
// "Credits" (frame 5): "Credits Clip" at (-6.75, 27.75), its "Credits Mask" at
// (-154.95, -100): "Credits List" (txt) shows through a 290x200 mask from there
#define CR_X (-6.75f - 154.95f)
#define CR_Y (27.75f - 100)
#define CR_MASK_H 200
// the bottom of the list (credits_list.png: 943 pixels at 0.8889 from y 5.62).
// The original stops at txt._height - 300, which leaves its last 100 or so out
// of the mask: port, down to the end, so that the icon's line can be read
#define CR_LIST_BOTTOM 1066.5f
static C2D_SpriteSheet creditsSheet;
static float crNum, crTxtY; // "Credits Mask": num, and txt._y easing to it
typedef struct {
	float y, xscale, alpha;
	int count;
} CreditsArrow;
static CreditsArrow crArrow[2]; // up (num + 8), down (rotated, num - 8)
static const float crArrowY[2] = { 6.35f, 26.35f };

static float frand(int n)
{
	return (float)(rand() % n);
}

static void buttonInit(Button *b, float x, float y, float rot)
{
	*b = (Button){ .X = x, .Y = y, .R = rot, .y = y, .rot = rot, .xscale = 100, .txt = 100 };
	b->ywave = frand(90);
	b->rwave = frand(90);
}

// norm, large: the scale when not picked and picked; turn: how fast it leans
// into it (10 for the main buttons, 15 for the files)
static void buttonUpdate(Button *b, bool hl, float norm, float large, float turn, float txtNorm, float txtLarge)
{
	if (b->cl) {
		b->rspeed += 1;
		b->r -= b->rspeed;
		b->rspeed *= 0.95f;
		b->xscale += b->scalespeed;
		b->scalespeed -= 1;
		if (b->xscale < 60) {
			b->scalespeed += 1;
			b->scalespeed *= 0.7f;
		}
	} else if (hl) {
		b->xscale += (large - b->xscale) / 4;
		b->r += (large - b->xscale) / turn;
		b->txt += (txtLarge - b->txt) / 4;
		b->ywave -= 0.03f;
	} else {
		b->xscale += (norm - b->xscale) / 4;
		b->r += (norm - b->xscale) / turn;
		b->txt += (txtNorm - b->txt) / 4;
	}
	b->ywave += 0.03f;
	b->rwave += 0.025f;
	b->y = b->Y + sinf(b->ywave) * 5.5f;
	b->rot = b->R + b->r + sinf(b->rwave) * b->xscale / 20;
}

static void buttonPress(Button *b)
{
	b->cl = true;
	b->rspeed = 0;
	b->scalespeed = 8;
}

static void piece(int id, float x, float y, float s, float rot, float alpha)
{
	animDrawPiece(menuSheet, id, menu_sprite_info[id], x, y, s, s, rot, alpha);
}

// a piece inside a button: (cx, cy) in the button, at scale cs
static void child(const Button *b, float bx, int id, float cx, float cy, float cs, float alpha)
{
	float s = b->xscale / 100, a = b->rot * (float)M_PI / 180;
	float x = bx + (cx * cosf(a) - cy * sinf(a)) * s, y = b->y + (cx * sinf(a) + cy * cosf(a)) * s;
	piece(id, x, y, s * cs, b->rot, alpha);
}

static void text(const char *s, float x, float y, float scale, u32 color)
{
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	u32 shadow = C2D_Color32(0, 0, 0, 200);
	for (int i = 0; i < 4; i++)
		C2D_DrawText(&t, C2D_WithColor | C2D_AlignCenter, x + (i & 1 ? 1 : -1), y + (i & 2 ? 1 : -1), 0.5f, scale, scale, shadow);
	C2D_DrawText(&t, C2D_WithColor | C2D_AlignCenter, x, y, 0.5f, scale, scale, color);
}

static void say(const char *s)
{
	snprintf(message, sizeof(message), "%s", s);
	messageTime = 96;
}

// options.bin: "Mute Music", then the language (lang.h; files from before it
// have only the first byte: English)
void menuLoadOptions(void)
{
	FILE *f = fopen(OPTIONS_PATH, "rb");
	unsigned char opt[2] = { 0, LANG_EN };
	if (f) {
		size_t n = fread(opt, 1, 2, f);
		if (n < 1)
			opt[0] = 0;
		if (n < 2 || opt[1] >= LANG_COUNT)
			opt[1] = LANG_EN;
		fclose(f);
	}
	musicMute(opt[0]);
	gameLang = opt[1];
}

void menuSaveOptions(void)
{
	mkdir("sdmc:/3ds", 0777);
	mkdir("sdmc:/3ds/sm63_3ds", 0777);
	FILE *f = fopen(OPTIONS_PATH, "wb");
	if (!f)
		return;
	unsigned char opt[2] = { musicMuted(), (unsigned char)gameLang };
	fwrite(opt, 1, 2, f);
	fclose(f);
}

static void readFiles(void)
{
	for (int i = 0; i < 4; i++)
		fileUsed[i] = gameFileInfo(i, &fileShines[i], &fileCoins[i], &fileKeys[i]);
}

static void enter(Scr s)
{
	scr = s;
	cursor = 0;
	fadeIn = FADE;
	switch (s) {
	case SCR_MAIN:
		buttonInit(&mainBtn[0], -135.75f, 47, -5.75f);
		buttonInit(&mainBtn[1], 20.85f, 96.5f, 0);
		buttonInit(&mainBtn[2], 135, 33.9f, 15);
		break;
	case SCR_STORY:
		readFiles();
		hlFile = -1;
		storyFrame = 0;
		copying = deleting = false;
		redAlpha = 0;
		for (int i = 0; i < 4; i++)
			buttonInit(&fileBtn[i], i & 1 ? -9.75f : -157.15f, i & 2 ? 60.35f : -52.15f, 0);
		buttonInit(&backBtn, 131.2f, -111.8f, 0);
		for (int i = 0; i < 4; i++)
			buttonInit(&sideBtn[i], 131.7f, i == 0 ? -54.75f : -55.75f + i * 60 - (i == 3 ? 10 : 0), 0);
		break;
	case SCR_OPTIONS:
		buttonInit(&backBtn, 167.45f, -109.5f, 0);
		break;
	case SCR_EXTRAS:
		buttonInit(&backBtn, 167.45f, -109.5f, 0);
		creditsBtn = (CreditsBtn){ .Y = -13.7f, .y = -13.7f, .xscale = 100, .sc = 100 };
		creditsBtn.ywave = frand(90);
		creditsBtn.rwave = frand(90);
		songMode = false;
		for (int i = 0; i < 4; i++)
			stScale[i] = 100;
		cursor = EX_CREDITS;
		break;
	case SCR_CREDITS:
		buttonInit(&backBtn, 167.45f, -109.5f, 0);
		crNum = crTxtY = 0;
		for (int i = 0; i < 2; i++)
			crArrow[i] = (CreditsArrow){ crArrowY[i], 100, i ? 100 : 0, 0 };
		if (!creditsSheet)
			creditsSheet = C2D_SpriteSheetLoad("romfs:/gfx/credits_list.t3x");
		break;
	default:
		break;
	}
}

bool menuOpen(bool title)
{
	titleSheet = C2D_SpriteSheetLoad("romfs:/gfx/title.t3x");
	titleStarSheet = C2D_SpriteSheetLoad("romfs:/gfx/titlestar.t3x");
	menuSheet = C2D_SpriteSheetLoad("romfs:/gfx/menu.t3x");
	transSheet = C2D_SpriteSheetLoad("romfs:/gfx/menutrans.t3x");
	trans = TRANS_NONE;
	if (!textBuf)
		textBuf = C2D_TextBufNew(512);
	menuLoadOptions();
	tick = fadeOut = 0;
	result = -2;
	message[0] = 0;
	messageTime = 0;
	if (title) {
		scr = SCR_TITLE;
		titleFrame = 0;
		startScale = 25;
		startAlpha = 0;
		startWave = 90;
		startCount = 1;
		startPressed = false;
		fadeIn = 0;
		musicPlay(NULL, MUSIC_TITLE);
	} else {
		enter(SCR_STORY);
		musicPlay(MUSIC_FILE_SELECT_INTRO, MUSIC_FILE_SELECT);
	}
	return titleSheet && titleStarSheet && menuSheet;
}

void menuClose(void)
{
	if (titleSheet)
		C2D_SpriteSheetFree(titleSheet);
	if (titleStarSheet)
		C2D_SpriteSheetFree(titleStarSheet);
	if (menuSheet)
		C2D_SpriteSheetFree(menuSheet);
	if (transSheet)
		C2D_SpriteSheetFree(transSheet);
	if (creditsSheet)
		C2D_SpriteSheetFree(creditsSheet);
	titleSheet = titleStarSheet = menuSheet = transSheet = creditsSheet = NULL;
}

// Not in the original: the language (lang.h), only in the main menu's Options.
// The pictures with writing are loaded again in the new language: the menus'
// now, the pause menu's and the course scores' (loaded once for the game) too
static void setLanguage(int lang)
{
	if (lang == gameLang)
		return;
	gameLang = lang;
	menuSaveOptions();
	consoleClear(); // the bottom screen's help is written again in the new language
	// the new pictures first: if there is no room for them, the old ones stay
	C2D_SpriteSheet s = C2D_SpriteSheetLoad("romfs:/gfx/menu.t3x");
	if (s) {
		if (menuSheet)
			C2D_SpriteSheetFree(menuSheet);
		menuSheet = s;
	}
	pauseReload();
	scoreReload();
}

static void go(Scr s)
{
	next = s;
	transTick = 0;
	if (scr == SCR_TITLE) {
		// _xscale and _yscale: (random(2) - 0.5) * 200
		trans = TRANS_TITLE;
		transFlipX = rand() & 1 ? 1 : -1;
		transFlipY = rand() & 1 ? 1 : -1;
	} else {
		trans = TRANS_MENU;
	}
	if (s == SCR_TITLE) {
		// back to the title: start its movie over
		titleFrame = 0;
		startScale = 25;
		startAlpha = 0;
		startCount = 1;
		musicPlay(NULL, MUSIC_TITLE);
	}
}

static void transSwitch(void)
{
	if (scr == SCR_TITLE)
		musicPlay(MUSIC_FILE_SELECT_INTRO, MUSIC_FILE_SELECT);
	if (scr == SCR_CREDITS && creditsSheet) {
		C2D_SpriteSheetFree(creditsSheet);
		creditsSheet = NULL;
	}
	enter(next);
	fadeIn = 0;
}

// true while the screen is being covered: the menu doesn't take keys then
static bool transUpdate(void)
{
	if (trans == TRANS_NONE)
		return false;
	transTick++;
	bool covering;
	if (trans == TRANS_TITLE) {
		covering = transTick <= TITLE_TRANS_SWITCH;
		if (covering)
			startScale += 5;
		if (transTick == TITLE_TRANS_SWITCH)
			transSwitch();
		if (transTick >= TITLE_TRANS_LEN)
			trans = TRANS_NONE;
	} else {
		float y = 200 - 70 * transTick;
		covering = y >= -150;
		if (y <= -150 && y > -220)
			transSwitch();
		if (y < -500)
			trans = TRANS_NONE;
	}
	return covering;
}

static void drawTitleTrans(void)
{
	// "Title Screen Transition": a 450x300 rectangle at (225, 150) filled with a
	// linear gradient, black to clear, whose matrix is tweened
	int f = transTick;
	bool second = f >= 20;
	float t = second ? (f - 20) / 19.0f : f / 19.0f;
	float k = second ? -1 : 1;
	float a = -0.028106689f * k, b = -0.048690796f * k, c = 0.15856934f * k, d = -0.091552734f * k;
	float tx = second ? 351.9f + (-263.75f - 351.9f) * t : 211.65f + (-233.85f - 211.65f) * t;
	float ty = second ? 153.45f + (-195 - 153.45f) * t : 209.6f + (-197.15f - 209.6f) * t;
	float det = a * d - b * c;
	enum { GX = 20, GY = 12 };
	u32 col[GY + 1][GX + 1];
	for (int j = 0; j <= GY; j++)
		for (int i = 0; i <= GX; i++) {
			// the screen is the 450x300 stage, stretched
			float px = (i * 400.0f / GX) * 450 / 400 - 225, py = (j * 240.0f / GY) * 300 / 240 - 150;
			px *= transFlipX;
			py *= transFlipY;
			float gx = (d * (px - tx) - c * (py - ty)) / det;
			float r = fminf(fmaxf((gx + 819.2f) / 1638.4f, 0), 1);
			col[j][i] = C2D_Color32(0, 0, 0, (u8)((1 - r) * 255));
		}
	for (int j = 0; j < GY; j++)
		for (int i = 0; i < GX; i++)
			C2D_DrawRectangle(i * 400.0f / GX, j * 240.0f / GY, 0.5f, 400.0f / GX, 240.0f / GY,
			                  col[j][i], col[j][i + 1], col[j + 1][i], col[j + 1][i + 1]);
}

static void drawMenuTrans(void)
{
	// "Menu Transition Object" (its corner at (-230, -162)) is at y + 146 in the
	// transition, itself at (0, y) in the menu clip, at (225, 150) on the stage
	if (!transSheet)
		return;
	float y = 200 - 70 * transTick;
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(transSheet, 0), (225 - 230) * 400 / 450.0f,
	                (150 + y + 146 - 162) * 240 / 300.0f, 0.5f, NULL, 1, 1);
}

static int grid(int c, u32 down)
{
	// files: 0 1 / 2 3, then 4 for Back (top right)
	if (down & KEY_LEFT) c = c == 4 ? 1 : (c & 1 ? c - 1 : c);
	if (down & KEY_RIGHT) c = c & 1 ? (c == 1 ? 4 : c) : (c == 4 ? 4 : c + 1);
	if (down & KEY_UP) c = c >= 2 && c < 4 ? c - 2 : c;
	if (down & KEY_DOWN) c = c == 4 ? 3 : (c < 2 ? c + 2 : c);
	return c;
}

static void storyUpdate(u32 down)
{
	// the side panel: in while a file is picked
	if (hlFile >= 0 && !copying) {
		panelFile = hlFile;
		if (storyFrame < 22)
			storyFrame++;
	} else if (storyFrame > 0) {
		storyFrame--;
	}

	if (deleting) {
		redAlpha = redAlpha + 5 > 100 ? 100 : redAlpha + 5;
		buttonUpdate(&yesBtn, deleteChoice == 0, 100, 125, 10, 100, 130);
		buttonUpdate(&noBtn, deleteChoice == 1, 100, 125, 10, 100, 130);
		if (redAlpha < 100)
			return;
		if (down & (KEY_LEFT | KEY_RIGHT))
			deleteChoice ^= 1;
		if (down & KEY_B)
			deleteChoice = 1;
		if (down & (KEY_A | KEY_B)) {
			if (deleteChoice == 0 && !(down & KEY_B)) {
				gameDeleteFile(hlFile);
				readFiles();
			}
			deleting = false;
			redAlpha = 0;
			hlFile = -1;
			cursor = 0;
		}
		return;
	}

	bool panel = hlFile >= 0 && !copying;
	if (panel && storyFrame >= 20) {
		// Play / Create, Copy, Delete, Cancel
		if (down & KEY_UP)
			cursor = cursor > 0 ? cursor - 1 : 3;
		if (down & KEY_DOWN)
			cursor = cursor < 3 ? cursor + 1 : 0;
		if (down & KEY_B) {
			hlFile = -1;
			cursor = 0;
		} else if (down & KEY_A) {
			switch (cursor) {
			case 0:
				buttonPress(&sideBtn[0]);
				result = hlFile;
				fadeOut = 1;
				break;
			case 1:
				if (!fileUsed[hlFile]) {
					say("Can't Copy an Empty File");
				} else {
					copying = true;
					cursor = 0;
				}
				break;
			case 2:
				if (!fileUsed[hlFile]) {
					say("This File is already Empty");
				} else {
					deleting = true;
					deleteChoice = 1;
					redAlpha = 0;
					buttonInit(&yesBtn, -113, 100.95f, 0);
					buttonInit(&noBtn, 119.3f, 106, 0);
				}
				break;
			default:
				hlFile = -1;
				cursor = 0;
				break;
			}
		}
	} else if (!panel && storyFrame == 0) {
		cursor = grid(cursor, down);
		if (down & KEY_B) {
			if (copying) {
				copying = false;
				cursor = hlFile;
				hlFile = -1;
			} else {
				go(SCR_MAIN);
			}
		} else if (down & KEY_A) {
			if (cursor == 4) {
				if (copying) {
					copying = false;
					hlFile = -1;
				} else {
					buttonPress(&backBtn);
					go(SCR_MAIN);
				}
			} else if (copying) {
				if (cursor == hlFile) {
				} else if (fileUsed[cursor]) {
					say("Can Only Copy into an Empty File..");
				} else {
					gameCopyFile(hlFile, cursor);
					readFiles();
					copying = false;
					hlFile = -1;
				}
			} else {
				// the brother stays the one picked with Y ("Xtra Button"s set
				// _root.CurrentPlayer): a file doesn't choose him
				hlFile = cursor;
				cursor = 0;
			}
		}
	}

	for (int i = 0; i < 4; i++) {
		float norm, large;
		if (copying) {
			norm = hlFile == i ? 50 : 105;
			large = hlFile == i ? 75 : 135;
		} else {
			norm = hlFile == i ? 135 : hlFile < 0 ? 100 : 75;
			large = hlFile == i ? 145 : hlFile < 0 ? 125 : 90;
		}
		buttonUpdate(&fileBtn[i], !panel && storyFrame == 0 && cursor == i, norm, large, 15, 80, 100);
	}
	buttonUpdate(&backBtn, !panel && storyFrame == 0 && cursor == 4, 100, 125, 10, 100, 130);
	for (int i = 0; i < 4; i++)
		buttonUpdate(&sideBtn[i], panel && storyFrame >= 20 && cursor == i, 100, 125, 10, 100, 130);
}

static void creditsBtnUpdate(bool hl)
{
	CreditsBtn *b = &creditsBtn;
	if (b->cl) {
		b->r += b->rspeed;
		b->rspeed *= 0.97f;
		if (b->sc > 10)
			b->sc -= 10;
	} else {
		b->sc = hl ? 120 : 100;
	}
	b->xscale += (b->sc - b->xscale) / 4;
	b->ywave += 0.035f;
	b->rwave += 0.025f;
	b->y = b->Y + sinf(b->ywave) * 6;
	b->rot = b->R + b->r + sinf(b->rwave) * b->xscale / 20;
}

// "Menu - Sound Test Play" shows it is playing (and A is its Pause) when Mode is
// "play" and the song shown is the one playing
static bool songShownPlaying(void)
{
	return songMode && songPlaying == songNum;
}

static void extrasUpdate(u32 down)
{
	u32 held = hidKeysHeld();
	if (down & KEY_UP)
		cursor = cursor > EX_BACK ? cursor - 1 : EX_SOUND;
	if (down & KEY_DOWN)
		cursor = cursor < EX_SOUND ? cursor + 1 : EX_BACK;
	bool sound = cursor == EX_SOUND;
	// "Menu - SoundTest Next-Back": Back shows from song 2, Next up to song 25
	bool can[2] = { songNum > 1, songNum < TEST_SONGS };
	bool hover[4] = { sound && can[0] && (held & KEY_LEFT), sound && can[1] && (held & KEY_RIGHT),
	                  sound && !songShownPlaying(), sound && songShownPlaying() };
	for (int i = 0; i < 4; i++)
		stScale[i] += ((hover[i] ? 105 : 100) - stScale[i]) / 2;
	for (int i = 0; i < 2; i++)
		stAlpha[i] += ((can[i] ? 100 : 0) - stAlpha[i]) / 2;
	if (sound && (down & KEY_LEFT) && can[0]) {
		songNum--;
		stScale[0] = 130;
	}
	if (sound && (down & KEY_RIGHT) && can[1]) {
		songNum++;
		stScale[1] = 130;
	}
	if (sound && (down & KEY_A)) {
		if (songShownPlaying()) {
			// Pause: Mode = "none", StopBGsong()
			stScale[3] = 130;
			songMode = false;
			musicStop();
		} else {
			// Play: StartNewMusicAndIntroNoVar(intro, repeat), the loop alone
			// when there is no intro
			stScale[2] = 130;
			songMode = true;
			songPlaying = songNum;
			const TestSong *t = &testSongs[songNum - 1];
			musicPlay(t->intro, t->repeat);
		}
	}
	creditsBtnUpdate(cursor == EX_CREDITS);
	buttonUpdate(&backBtn, cursor == EX_BACK, 100, 125, 10, 100, 130);
	if ((down & KEY_A) && cursor == EX_CREDITS) {
		// its onMouseDown: TransitionF("Credits"), and it spins away
		CreditsBtn *b = &creditsBtn;
		b->cl = true;
		b->sc = 120;
		b->xscale = 150;
		b->r = 0;
		b->rspeed = 12;
		go(SCR_CREDITS);
	} else if (((down & KEY_A) && cursor == EX_BACK) || (down & KEY_B)) {
		if (down & KEY_A)
			buttonPress(&backBtn);
		go(SCR_MAIN);
	}
}

// "Credits Arrow Upfd": while held, the list moves 8 at once, then each tick
// after 6 more; an arrow hides (and stops) at its end of the list
static void creditsUpdate(u32 down)
{
	u32 held = hidKeysHeld();
	for (int i = 0; i < 2; i++) {
		CreditsArrow *a = &crArrow[i];
		u32 key = i ? KEY_DOWN : KEY_UP;
		bool end = i ? crNum <= -(CR_LIST_BOTTOM - CR_MASK_H) : crNum >= 0;
		bool hl = !end && (held & key);
		a->alpha += ((end ? 0 : 100) - a->alpha) / 2;
		a->xscale += ((hl ? 105 : 100) - a->xscale) / 2;
		a->y += (crArrowY[i] - a->y) / 2;
		if (down & key)
			a->count = 0;
		if (hl) {
			if (a->count == 0 || a->count > 6) {
				float num = i ? -8 : 8;
				crNum += num;
				a->y += num / 5;
				a->xscale = 130;
			}
			a->count++;
		}
	}
	crTxtY += (crNum - crTxtY) / 2;
	buttonUpdate(&backBtn, true, 100, 125, 10, 100, 130);
	// its Back: TransitionF("Start"), the main menu
	if (down & (KEY_A | KEY_B)) {
		if (down & KEY_A)
			buttonPress(&backBtn);
		go(SCR_MAIN);
	}
}

// the buttons keep growing back while the screen goes
static void pressedButtons(void)
{
	for (int i = 0; i < 3; i++)
		if (scr == SCR_MAIN)
		buttonUpdate(&mainBtn[i], false, 100, 125, 10, 100, 130);
	if (scr == SCR_STORY)
		buttonUpdate(&sideBtn[0], true, 100, 125, 10, 100, 130), buttonUpdate(&backBtn, false, 100, 125, 10, 100, 130);
	if (scr == SCR_EXTRAS)
		creditsBtnUpdate(false), buttonUpdate(&backBtn, false, 100, 125, 10, 100, 130);
	if (scr == SCR_CREDITS)
		buttonUpdate(&backBtn, false, 100, 125, 10, 100, 130);
}

// the debug mode's code (pause.h): L, R, X, Y and Left held together on the
// menus, as "cheat" typed on the original's main menu opened its Cheat Menu
static void debugCode(void)
{
	const u32 code = KEY_L | KEY_R | KEY_X | KEY_Y | KEY_DLEFT;
	if (!debugEnabled && (hidKeysHeld() & code) == code) {
		debugEnabled = true;
		sfxPlay(SFX_ONE_UP);
		say("Debug mode on (X+Y in the pause menu)");
	}
}

int menuUpdate(u32 down)
{
	tick++;
	debugCode();
	if (messageTime > 0)
		messageTime--;
	if (transUpdate()) {
		pressedButtons();
		return -2;
	}
	if (fadeIn > 0)
		fadeIn--;
	if (fadeOut > 0) {
		pressedButtons();
		if (++fadeOut > FADE * (result >= 0 ? 2 : 1)) {
			fadeOut = 0;
			if (result >= 0)
				return result;
			enter(next);
		}
		return -2;
	}

	switch (scr) {
	case SCR_TITLE:
		if (++titleFrame >= TITLE_LEN)
			titleFrame = TITLE_REPEAT; // gotoAndPlay("repeat")
		if (titleFrame >= TITLE_START_AT) {
			// "Start Button": grows in, then its alpha waves
			if (startCount > 20) {
				startWave += 0.03f;
				startAlpha = fminf(75 + sinf(startWave) * 30, 100);
			} else {
				startScale += (100 - startScale) / 5;
				startCount++;
				startAlpha += (100 - startAlpha) / 5;
			}
			if (down & (KEY_A | KEY_START)) {
				startPressed = true;
				go(SCR_MAIN);
			}
		}
		if (down & KEY_SELECT)
			return -1;
		break;
	case SCR_MAIN:
		if (down & KEY_LEFT)
			cursor = cursor > 0 ? cursor - 1 : 2;
		if (down & KEY_RIGHT)
			cursor = cursor < 2 ? cursor + 1 : 0;
		for (int i = 0; i < 3; i++)
			buttonUpdate(&mainBtn[i], cursor == i, 100, 125, 10, 100, 130);
		if (down & KEY_A) {
			buttonPress(&mainBtn[cursor]);
			go(cursor == 0 ? SCR_STORY : cursor == 1 ? SCR_EXTRAS : SCR_OPTIONS);
		}
		if (down & KEY_B) {
			go(SCR_TITLE);
			next = SCR_TITLE;
		}
		break;
	case SCR_STORY:
		storyUpdate(down);
		break;
	case SCR_OPTIONS:
		// Mute Music, the language (not in the original), Back
		if (down & KEY_UP)
			cursor = cursor > 0 ? cursor - 1 : 2;
		if (down & KEY_DOWN)
			cursor = cursor < 2 ? cursor + 1 : 0;
		buttonUpdate(&backBtn, cursor == 2, 100, 125, 10, 100, 130);
		if (cursor == 1 && (down & (KEY_LEFT | KEY_RIGHT)))
			setLanguage(gameLang == LANG_EN ? LANG_ES : LANG_EN);
		if (down & KEY_A) {
			if (cursor == 0) {
				musicMute(!musicMuted());
				menuSaveOptions();
			} else if (cursor == 1) {
				setLanguage(gameLang == LANG_EN ? LANG_ES : LANG_EN);
			} else {
				buttonPress(&backBtn);
				go(SCR_MAIN);
			}
		}
		if (down & KEY_B)
			go(SCR_MAIN);
		break;
	case SCR_EXTRAS:
		extrasUpdate(down);
		break;
	case SCR_CREDITS:
		creditsUpdate(down);
		break;
	}
	return -2;
}

static void drawLogo(float scale, float y)
{
	// the logo of the title movie, where it sits still (frame 100: scale 1 at y -10)
	int f = 100;
	for (int i = title_frames[f]; i < title_frames[f + 1]; i++) {
		if (title_parts[i].piece != TITLE_LOGO_PIECE)
			continue;
		AnimPart p = title_parts[i];
		p.a *= scale; p.b *= scale; p.c *= scale; p.d *= scale;
		p.tx *= scale;
		p.ty = (p.ty + 10) * scale + y;
		animDraw(titleSheet, &p, 1, 1);
	}
}

static void drawFile(int i)
{
	const Button *b = &fileBtn[i];
	float s = b->xscale / 100;
	float bx = b->X;
	bool box = copying && hlFile == i;
	if (box) {
		child(b, bx, MS_COPY_TO, 0, 0, 1, 1);
	} else {
		child(b, bx, MS_FILE_BG, 0, 0, 0.75f, 1);
		child(b, bx, MS_FILE_A + i, 0, 0, b->txt / 100, 1);
	}
	if (!fileUsed[i]) {
		float a = b->rot * (float)M_PI / 180;
		text("New", MENU_X(bx - 30 * s * sinf(a)), MENU_Y(b->y + 30 * s * cosf(a)) - 4, 0.6f * s, C2D_Color32(255, 255, 255, 255));
		return;
	}
	// "Menu File Bowser Key": gotoAndStop(2 + the keys got)
	child(b, bx, MS_KEYS_0 + (fileKeys[i] > 3 ? 3 : fileKeys[i]), -39, 47, 1, 1);
	child(b, bx, MS_COINS_ICON, -4.65f, 24.75f, 1, 1);
	int c = fileCoins[i], st = fileShines[i];
	if (c >= 10)
		child(b, bx, MS_DIGIT_0 + c / 10 % 10, -4.65f - 18.45f, 24.75f + 6.4f, 0.4697f, 1);
	child(b, bx, MS_DIGIT_0 + c % 10, -4.65f - 10.65f, 24.75f + 6.4f, 0.4697f, 1);
	child(b, bx, MS_STARS_ICON, 38.1f, 32.45f, 1, 1);
	if (st >= 10)
		child(b, bx, MS_DIGIT_0 + st / 10 % 10, 38.1f - 15, 32.45f + 8.55f, 0.75f, 1);
	child(b, bx, MS_DIGIT_0 + st % 10, 38.1f - 2.6f, 32.45f + 8.55f, 0.75f, 1);
}

// a dynamic text field: left aligned from its corner (Flash's 2 pixel gutter),
// squeezed if the 3DS's font doesn't fit in the field's width
static void textField(const char *s, float x, float y, float w, float scale, u32 color)
{
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	float tw, th;
	C2D_TextGetDimensions(&t, scale, scale, &tw, &th);
	float sx = scale, maxW = (w - 4) * MENU_K;
	if (tw > maxW)
		sx *= maxW / tw;
	float px = MENU_X(x + 2), py = MENU_Y(y + 2);
	u32 shadow = C2D_Color32(0, 0, 0, 255);
	for (int i = 0; i < 4; i++)
		C2D_DrawText(&t, C2D_WithColor, px + (i & 1 ? 1 : -1), py + (i & 2 ? 1 : -1), 0.5f, sx, scale, shadow);
	C2D_DrawText(&t, C2D_WithColor, px, py, 0.5f, sx, scale, color);
}

static void drawExtras(void)
{
	const CreditsBtn *c = &creditsBtn;
	piece(MS_EXTRAS_TITLE, -108.95f, -100.55f, 2.3576f, 0, 1);
	piece(MS_BACK, backBtn.X, backBtn.y, backBtn.xscale / 100, backBtn.rot, 1);
	piece(MS_CREDITS_BTN, 96.75f, c->y, c->xscale / 100, c->rot, 1);
	// "Menu - SoundTest Box"
	bool sound = cursor == EX_SOUND && trans == TRANS_NONE, on = songShownPlaying();
	u32 held = hidKeysHeld();
	piece(MS_ST_BOX, ST_X, ST_Y, 1, 0, 1);
	piece(sound && (held & KEY_LEFT) && songNum > 1 ? MS_ST_ARROW_HL : MS_ST_ARROW, ST_X - 112.5f, ST_Y - 12.5f,
	      stScale[0] / 100, 180, stAlpha[0] / 100);
	piece(sound && (held & KEY_RIGHT) && songNum < TEST_SONGS ? MS_ST_ARROW_HL : MS_ST_ARROW, ST_X - 87.5f, ST_Y - 12.5f,
	      stScale[1] / 100, 0, stAlpha[1] / 100);
	piece(sound && !on ? MS_ST_PLAY_HL : on ? MS_ST_PLAY_ON : MS_ST_PLAY, ST_X + 112.5f, ST_Y - 12.55f, stScale[2] / 100, 0, 1);
	piece(sound && on ? MS_ST_PAUSE_HL : songMode ? MS_ST_PAUSE : MS_ST_PAUSE_OFF, ST_X + 112.5f, ST_Y + 12.45f,
	      stScale[3] / 100, 0, 1);
	// Songname (Arial bold 13, #5E8EFF) and Songinfo (Arial italic 12, white)
	char name[64];
	const TestSong *t = &testSongs[songNum - 1];
	snprintf(name, sizeof(name), "%d: %s", songNum, tr(t->name));
	textField(name, ST_X - 70.75f, ST_Y - 19.25f, 168.75f, 0.5f, C2D_Color32(0x5E, 0x8E, 0xFF, 255));
	textField(t->info, ST_X - 120.85f, ST_Y + 5.25f, 216.35f, 0.45f, C2D_Color32(255, 255, 255, 255));
}

// "Credits List" through the mask of "Credits Mask": only its rows inside
static void drawCreditsList(void)
{
	if (!creditsSheet)
		return;
	const float *f = credits_list_info;
	C2D_Image img = C2D_SpriteSheetGetImage(creditsSheet, 0);
	float h = img.subtex->height / f[2], top = CR_Y + crTxtY + f[1];
	float a = fmaxf(top, CR_Y), b = fminf(top + h, CR_Y + CR_MASK_H);
	if (b <= a)
		return;
	Tex3DS_SubTexture sub = *img.subtex;
	float t0 = (a - top) / h, t1 = (b - top) / h, v = img.subtex->bottom - img.subtex->top;
	sub.top = img.subtex->top + v * t0;
	sub.bottom = img.subtex->top + v * t1;
	sub.height = (u16)(img.subtex->height * (t1 - t0) + 0.5f);
	img.subtex = &sub;
	C2D_DrawParams dp = {
		{ MENU_X(CR_X + f[0]), MENU_Y(a), img.subtex->width / f[2] * MENU_K, (b - a) * MENU_K }, { 0, 0 }, 0.5f, 0
	};
	C2D_DrawImage(img, &dp, NULL);
}

static void drawCredits(void)
{
	piece(MS_BACK, backBtn.X, backBtn.y, backBtn.xscale / 100, backBtn.rot, 1);
	piece(MS_CR_BOX, -6.75f, 27.75f, 1, 0, 1);
	drawCreditsList();
	u32 held = hidKeysHeld();
	for (int i = 0; i < 2; i++) {
		const CreditsArrow *a = &crArrow[i];
		bool hl = a->alpha > 50 && (held & (i ? KEY_DOWN : KEY_UP));
		piece(hl ? MS_CR_ARROW_HL : MS_CR_ARROW, CR_X + 297.25f, CR_Y + a->y, a->xscale / 100, i ? 180 : 0, a->alpha / 100);
	}
	piece(MS_CR_TITLE, 0, 0, 1, 0, 1);
}

static float lerpf(float a, float b, float t)
{
	return a + (b - a) * (t < 0 ? 0 : t > 1 ? 1 : t);
}

static void drawStory(void)
{
	piece(MS_STORY_TITLE, -125.45f, -120.55f, 1.0333f, 0, 1);
	for (int i = 0; i < 4; i++)
		drawFile(i);
	piece(MS_BACK, backBtn.X, backBtn.y, backBtn.xscale / 100, backBtn.rot, 1);
	if (storyFrame > 0) {
		// "Menu Story Frame" frames 4 to 18: the board slides in, then each button
		int f = storyFrame;
		piece(MS_PANEL, lerpf(288.8f, 131.8f, (f - 4) / 14.0f), lerpf(26.1f, 27.1f, (f - 4) / 14.0f), 1, 0, f >= 4 ? 1 : 0);
		static const float from[4] = { 281.65f, 221.7f, 181.7f, 151.7f }, ys[4] = { -54.75f, 4.25f, 64.25f, 114.25f };
		static const int at[4] = { 2, 5, 8, 11 };
		static const int ids[4] = { MS_PLAY, MS_COPY, MS_DELETE, MS_CANCEL };
		for (int i = 0; i < 4; i++) {
			if (f <= at[i])
				continue;
			float t = (f - at[i]) / 10.0f;
			Button *b = &sideBtn[i];
			float x = lerpf(from[i], 131.7f, t);
			float y = ys[i] + (f >= 20 ? b->y - b->Y : 0);
			float s = f >= 20 ? b->xscale / 100 : 1, rot = f >= 20 ? b->rot : 0;
			piece(ids[i], x, y, s, rot, lerpf(0, 1, t));
			if (i == 0)
				piece(fileUsed[panelFile] ? MS_PLAY_TEXT : MS_CREATE_TEXT, x, y, s * (f >= 20 ? b->txt / 100 : 1), rot, lerpf(0, 1, t));
		}
	}
	if (deleting) {
		float a = redAlpha / 100.0f;
		// the red screen covers the whole top screen, its text stays in the stage
		C2D_ViewReset();
		piece(MS_RED, 0, 0, 1, 0, a);
		animFitStage(0);
		char q[64];
		snprintf(q, sizeof(q), tr("Are you sure you want to\nDelete File %c?"), 'A' + hlFile);
		if (redAlpha >= 100) {
			text(q, 200, 70, 0.8f, C2D_Color32(255, 255, 255, 255));
			piece(MS_YES, yesBtn.X, yesBtn.y, yesBtn.xscale / 100, yesBtn.rot, 1);
			piece(MS_NO, noBtn.X, noBtn.y, noBtn.xscale / 100, noBtn.rot, 1);
		}
	}
}

void menuDraw(void)
{
	C2D_TextBufClear(textBuf);
	if (scr == SCR_TITLE) {
		int f = titleFrame;
		if (f < TITLE_FRAMES) {
			animDraw(titleSheet, &title_parts[title_frames[f]], title_frames[f + 1] - title_frames[f], 1);
		} else {
			f -= TITLE_FRAMES;
			animDraw(titleStarSheet, &titlestar_parts[titlestar_frames[f]], titlestar_frames[f + 1] - titlestar_frames[f], 1);
		}
		if (titleFrame >= TITLE_START_AT)
			piece(MS_START, 0, 100.65f, startScale / 100, 0, startAlpha / 100);
		// "Star In": the screen opens from black
		if (titleFrame < 14)
			C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, (u8)((14 - titleFrame) * 255 / 14)));
	} else {
		piece(MS_BG, 0, 0, 1, 0, 1);
		if (scr == SCR_MAIN) {
			drawLogo(0.6f, -65.3f);
			for (int i = 0; i < 3; i++) {
				const Button *b = &mainBtn[i];
				piece(mainPiece[i], b->X, b->y, b->xscale / 100, b->rot, 1);
			}
		} else if (scr == SCR_STORY) {
			// the files fill the stage to its edges: all of it is shown
			animFitStage(0);
			drawStory();
			C2D_ViewReset();
		} else if (scr == SCR_OPTIONS) {
			animFitStage(0);
			piece(MS_OPTIONS_TITLE, -95.9f, -113.05f, 2.2017f, 0, 1);
			float s = cursor == 0 ? 1.05f + 0.03f * sinf(tick / 5.0f) : 1;
			piece(MS_MUTE_MUSIC, 0, -49.9f, s, 0, 1);
			piece(MS_ON, 74.75f * s, -49.9f - 10.1f * s, s, 0, musicMuted() ? 1 : 0.3f);
			piece(MS_OFF, 75.7f * s, -49.9f + 8.05f * s, s, 0, musicMuted() ? 0.3f : 1);
			// the language, under it: its button, and the two languages on its
			// right like ON and OFF (the one picked lit)
			float ls = cursor == 1 ? 1.05f + 0.03f * sinf(tick / 5.0f) : 1;
			piece(MS_LANG, 0, LANG_ROW_Y, ls, 0, 1);
			piece(MS_LANG_EN, 66 * ls, LANG_ROW_Y - 10.1f * ls, ls, 0, gameLang == LANG_EN ? 1 : 0.3f);
			piece(MS_LANG_ES, 66 * ls, LANG_ROW_Y + 8.05f * ls, ls, 0, gameLang == LANG_ES ? 1 : 0.3f);
			piece(MS_BACK, backBtn.X, backBtn.y, backBtn.xscale / 100, backBtn.rot, 1);
			C2D_ViewReset();
		} else if (scr == SCR_EXTRAS) {
			drawExtras();
		} else if (scr == SCR_CREDITS) {
			drawCredits();
		}
	}
	if (messageTime > 0)
		text(message, 200, 200, 0.6f, C2D_Color32(255, 80, 80, (u8)(messageTime > 16 ? 255 : messageTime * 16)));
	float black = 0;
	if (fadeOut > 0)
		black = fadeOut / (float)FADE;
	else if (fadeIn > 0)
		black = fadeIn / (float)FADE;
	if (black > 0)
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, (u8)(fminf(black, 1) * 255)));
	if (trans == TRANS_TITLE)
		drawTitleTrans();
	else if (trans == TRANS_MENU)
		drawMenuTrans();
}
