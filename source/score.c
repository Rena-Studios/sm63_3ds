// "Highscores Screen", "Save Message" and the buttons they share with
// "Starcoin Save Message". Laid out on the original 450x300 stage, centred.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <citro2d.h>
#include "lang.h"
#include "score.h"
#include "anim.h"
#include "game.h"
#include "select.h"
#include "sfx.h"
#include "score_sprites.h"

#define RECORD_PATH "sdmc:/3ds/sm63_3ds/highscores.bin"
#define LEVELS 12
// points to the system font's scale: a 16 point field is drawn at 0.6
#define PT (0.6f / 16)

static C2D_SpriteSheet sheet;
static C2D_TextBuf textBuf;

// ---- the buttons

// "Highscores Save & Continue" (1), "Highscores No Save" (2), "Highscores Savexit" (3)
static const int bg[3] = { SC_SAVE, SC_NOSAVE, SC_EXIT };
static const int txt[3] = { SC_SAVE_TXT, SC_NOSAVE_TXT, SC_EXIT_TXT };

static bool loadSheet(void)
{
	if (!sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/score.t3x");
	if (!textBuf)
		textBuf = C2D_TextBufNew(512);
	return sheet != NULL;
}

void scoreReload(void)
{
	// loaded again when next shown, in the language just picked (lang.h)
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
}

void choiceInit(Choice *c, int n, int first, int gap, int step1, int step2)
{
	memset(c, 0, sizeof(*c));
	c->n = n;
	c->first = first;
	c->gap = gap;
	c->step1 = step1;
	c->step2 = step2;
	for (int i = 0; i < 3; i++) {
		c->scale[i] = c->txt[i] = 100;
		c->alpha[i] = 100;
	}
	loadSheet();
}

int choiceUpdate(Choice *c, u32 down, bool active)
{
	int pressed = 0;
	if (active && !c->chosen) {
		// CheckChange(): the first press picks button 1, then they go round
		int d = down & (KEY_RIGHT | KEY_DOWN) ? 1 : down & (KEY_LEFT | KEY_UP) ? -1 : 0;
		if (d)
			c->hl = !c->hl ? 1 : (c->hl + d + c->n - 1) % c->n + 1;
		if (down & KEY_A && c->hl) {
			pressed = c->chosen = c->hl;
			int i = c->hl - 1;
			c->cl[i] = true;
			c->rotspeed[i] = 5;
			c->scaly[i] = 14;
		}
	}
	if (!active && !c->chosen)
		return 0;
	for (int i = 0; i < c->n; i++) {
		if (c->cl[i]) {
			// spun away: rotspeed -= 1, scaly to -50, _xscale down to 20, _alpha -= 3
			c->rotspeed[i] -= 1;
			c->scaly[i] = fmaxf(-50, c->scaly[i] - 1.2f);
			c->scale[i] = fmaxf(20, c->scale[i] + c->scaly[i]);
			c->alpha[i] -= 3;
			c->rot[i] += c->rotspeed[i];
		} else if (c->hl == i + 1) {
			c->scale[i] += (125 - c->scale[i]) / 5;
			c->txt[i] += (115 - c->txt[i]) / 8;
		} else {
			c->scale[i] += (100 - c->scale[i]) / 5;
			c->txt[i] += (100 - c->txt[i]) / 8;
		}
	}
	return pressed;
}

// the buttons' places: x by number, y from 181.6 to 144.6 to 111.6 on their keyframes
static const float BX2[2] = { -95.5f, 95.55f }, BX3[3] = { -145.5f, -2.75f, 143.2f };

static bool buttonY(const Choice *c, int i, float *y)
{
	int f0 = c->first + i * c->gap, f1 = f0 + c->step1, f2 = f1 + c->step2;
	if (c->frame < f0)
		return false;
	if (c->frame < f1)
		*y = 181.6f + (144.6f - 181.6f) * (c->frame - f0) / c->step1;
	else if (c->frame < f2)
		*y = 144.6f + (111.6f - 144.6f) * (c->frame - f1) / c->step2;
	else
		*y = 111.6f;
	return true;
}

void choiceDraw(const Choice *c, float alpha, float dy)
{
	if (!sheet)
		return;
	for (int i = 0; i < c->n; i++) {
		float y;
		if (!buttonY(c, i, &y))
			continue;
		float x = c->n == 2 ? BX2[i] : BX3[i];
		float a = alpha * fmaxf(0, c->alpha[i]) / 100;
		float s = c->scale[i] / 125; // the pieces are drawn at 125%
		bool hl = c->hl == i + 1 && !c->cl[i];
		animDrawPiece(sheet, bg[i] + (hl ? 1 : 0), score_sprite_info[bg[i] + (hl ? 1 : 0)], x, y + dy, s, s, c->rot[i], a);
		float t = s * c->txt[i] / 115; // the texts at 125% * 115%
		animDrawPiece(sheet, txt[i], score_sprite_info[txt[i]], x, y + dy, t, t, c->rot[i], a);
	}
}

// ---- text

static void text(const char *s, u32 flags, float x, float y, float pt, u8 r, u8 g, u8 b, float alpha)
{
	if (alpha <= 0)
		return;
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	float k = pt * PT * MENU_K;
	u8 a = (u8)(fminf(alpha, 1) * 255);
	// GlowFilter #000000, strength 10: a black outline
	static const float o[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
	for (int i = 0; i < 4; i++)
		C2D_DrawText(&t, flags | C2D_WithColor, MENU_X(x) + o[i][0], MENU_Y(y) + o[i][1], 0.5f, k, k, C2D_Color32(0, 0, 0, a));
	C2D_DrawText(&t, flags | C2D_WithColor, MENU_X(x), MENU_Y(y), 0.5f, k, k, C2D_Color32(r, g, b, a));
}

// ---- records

static u16 records[LEVELS];
static bool recordsRead;

static void readRecords(void)
{
	if (recordsRead)
		return;
	recordsRead = true;
	FILE *f = fopen(RECORD_PATH, "rb");
	if (!f)
		return;
	if (fread(records, sizeof(records), 1, f) != 1)
		memset(records, 0, sizeof(records));
	fclose(f);
}

int scoreRecord(int level)
{
	readRecords();
	return level > 0 && level < LEVELS ? records[level] : 0;
}

// _root.SaveHighScores()
static void saveRecords(void)
{
	mkdir("sdmc:/3ds", 0777);
	mkdir("sdmc:/3ds/sm63_3ds", 0777);
	FILE *f = fopen(RECORD_PATH, "wb");
	if (!f)
		return;
	fwrite(records, sizeof(records), 1, f);
	fclose(f);
}

// ---- the screens

enum { NONE, HIGHSCORES, SAVE_MESSAGE };

static const char *const levelNames[LEVELS] = {
	"Secret Course", "Bob-omb Battle Field", "Snowmans Land", "Hazy Maze Cave", "Boo's Mansion",
	"Lethal Lava Land", "Tall Tall Mountain", "Rainbow Ride", "Bowsers Castle", "Sinking Sand Land",
	"Wet Dry World", "Tick Tock Clock",
};

static struct {
	int kind;
	int frame, stopnum;
	int level, starnum, coins, record;
	// "HighScores Coin Count"
	int count;     // the coins counted so far
	bool counted;
	int newHigh;   // its frames after "New Highscore!" starts (0: not playing)
	// SAVE / NOSAVE: fading out
	int fade;
	float alpha, dy;
	bool exit;
	Choice choice;
} s;

void scoreOpenHighscores(int level, int starnum, int coins)
{
	memset(&s, 0, sizeof(s));
	s.kind = HIGHSCORES;
	s.level = level >= 0 && level < LEVELS ? level : 0;
	s.starnum = starnum;
	s.coins = coins;
	s.record = scoreRecord(s.level);
	s.alpha = 1;
	s.stopnum = 16;
	choiceInit(&s.choice, 3, 18, 2, 9, 8);
}

void scoreOpenSave(void)
{
	memset(&s, 0, sizeof(s));
	s.kind = SAVE_MESSAGE;
	s.alpha = 1;
	s.stopnum = 14;
	choiceInit(&s.choice, 2, 1, 1, 5, 4);
}

bool scoreActive(void)
{
	return s.kind != NONE;
}

ScoreResult scoreUpdate(u32 down)
{
	if (s.kind == NONE)
		return SCORE_DONE;
	if (s.exit)
		return SCORE_SAVE_EXIT;
	if (s.fade) {
		choiceUpdate(&s.choice, 0, false);
		// Highscores: _alpha -= 5, _y -= 3 for 20 frames; Save Message: _alpha -= 10 for 10
		int n = s.kind == HIGHSCORES ? 20 : 10;
		s.alpha = 1 - (float)s.fade / n;
		if (s.kind == HIGHSCORES)
			s.dy -= 3;
		if (++s.fade > n) {
			s.kind = NONE;
			return SCORE_DONE;
		}
		return SCORE_OPEN;
	}

	if (s.kind == HIGHSCORES && s.frame == 16 && !s.counted) {
		// "HighScores Coin Count": one coin a frame, a sound every second one
		if (s.newHigh) {
			// twice as fast as the original's 74 frames (asked for)
			if ((s.newHigh += 2) > 74)
				s.counted = true; // stop(); _parent.play()
		} else if (s.count < s.coins) {
			if (++s.count % 2 == 0)
				sfxPlay(SFX_COIN_SMALL);
		} else {
			sfxPlay(SFX_COIN);
			if (s.coins > s.record && s.level != 0)
				s.newHigh = 1;
			else
				s.counted = true;
		}
		if (!s.counted)
			return SCORE_OPEN;
	}
	int stop = s.kind == HIGHSCORES ? 39 : 14;
	if (s.frame < stop && (s.kind != HIGHSCORES || s.frame != 16 || s.counted))
		s.frame++;
	s.choice.frame = s.frame;
	int b = choiceUpdate(&s.choice, down, s.frame == stop);
	if (b == 1) {
		// SAVE: SaveFile(), and the course's record if it was beaten
		gameSave();
		if (s.kind == HIGHSCORES && s.coins > s.record && s.level > 0) {
			records[s.level] = s.coins;
			saveRecords();
		}
		s.fade = 1;
	} else if (b == 2) {
		s.fade = 1;
	} else if (b == 3) {
		// SAVEXIT: newstar = false, SaveFile(), Blackout(), ReturnToTitle()
		gameSave();
		s.exit = true;
	}
	return SCORE_OPEN;
}

void scoreDraw(void)
{
	if (s.kind == NONE || !loadSheet())
		return;
	C2D_TextBufClear(textBuf);
	float a = s.alpha, dy = s.dy;
	if (s.kind == HIGHSCORES) {
		// cou (Arial bold 21, green), sta (18, yellow) from frame 2, the coins from frame 4
		text(levelNames[s.level], C2D_AlignCenter, 0, -115 + dy, 21, 0, 255, 0, a);
		if (s.frame >= 2)
			text(selectStarName(s.starnum), C2D_AlignCenter, 0, -37 + dy, 18, 255, 255, 0, a);
		if (s.frame >= 4) {
			float cy = 44.95f + dy;
			animDrawPiece(sheet, SC_COIN, score_sprite_info[SC_COIN], -117, cy, 1, 1, 0, a);
			char n[24];
			snprintf(n, sizeof(n), "x %d", s.count);
			text(n, 0, -107, cy - 10.05f, 18, 255, 255, 0, a);
			if (s.level != 0) {
				// hi: the old record, the new one once "New Highscore!" is over
				snprintf(n, sizeof(n), tr("Highscore:  %d"), s.newHigh >= 74 ? s.coins : s.record);
				text(n, 0, -10, cy - 10.05f, 18, 255, 255, 0, a);
			}
			if (s.newHigh) {
				// "New Highscore!" (purple, 24) rises from (-134.4, 26.55) to (-60.4, -12.45)
				static const float k[][3] = { { 1, -134.4f, 26.55f }, { 5, -127.4f, 11 }, { 19, -103.4f, -43.45f },
				                              { 33, -86.4f, -52.45f }, { 51, -65.4f, -36.1f }, { 68, -60.4f, -12.45f } };
				int f = s.newHigh > 68 ? 68 : s.newHigh;
				float x = k[5][1], y = k[5][2];
				for (int i = 0; i < 5; i++)
					if (f >= k[i][0] && f <= k[i + 1][0]) {
						float t = (f - k[i][0]) / (k[i + 1][0] - k[i][0]);
						x = k[i][1] + (k[i + 1][1] - k[i][1]) * t;
						y = k[i][2] + (k[i + 1][2] - k[i][2]) * t;
					}
				if (s.newHigh <= 68)
					text("New Highscore!", 0, x, cy + y, 24, 0x99, 0, 0xff, a);
			}
		}
	}
	choiceDraw(&s.choice, a, dy);
}

void scoreExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	textBuf = NULL;
}
