// Signs ("Coded Sign"). Standing in front of one shows a "Z" above it; Z
// (L here) makes Mario read it: the game holds him still and opens the
// message box, or a picture for some signs, until Z is pressed again.
//
// The message box and the pictures are laid out on the original 450x300
// screen, scaled to fit 240 lines like the Star Coin message.
//
// While Mario reads, _root.playpause is on and the camera goes to the sign
// (_root.Camcenter), then to the sign's othercamcenter if it has one. 8-E1-1's
// first sign ("Start") reads itself on a file without Shines: Mario lands,
// waits a moment, takes a few steps to the right and reads it.

#include <math.h>
#include <string.h>
#include "lang.h"
#include "signs.h"
#include "world.h"
#include "camera.h"
#include "object_sprites.h"
#include "objects.h"
#include "game.h"
#include "picture_sprites.h"
#include <stdio.h>
#include <stdlib.h>

#define MAX_SIGNS 16
#define SCALE 0.8f
#define PT (0.6f / 16)

typedef struct {
	float x, y;       // room coordinates
	const char *text; // the message, or "@name" for a picture, then "#x,y" for othercamcenter
	int picture;      // in pictures[], or -1 for a message
	bool cam;         // othercamcenter, at camX, camY (the ActionScript coordinates)
	float camX, camY;
	int frame;        // of the sign's timeline, from 0
	float zAlpha, zTarget;
	bool space;       // SPACE: Z has to be let go before it closes the message
} Sign;

static Sign signs[MAX_SIGNS];
static int signCount, tick;
static int originX, originY;
static C2D_TextBuf textBuf;

// "Message Pop-up Clip" or "Message Picture Clip", whichever the sign uses
static int popupFrame = 10;  // 10: closed
static const Sign *popupSign;
static char popupText[1024]; // (the Spanish texts are longer: lang.h)
static int popupTick;        // since the picture opened: its clips play

static C2D_SpriteSheet pictureSheets[PICTURE_SHEETS];
static bool pausing;         // _root.playpause turned on by a sign

// 8-E1-1's "Start" sign, read by itself on a new file
static Sign *startSign;
static bool startRead, startReplaced, startHold;
static int startWaiting, startCount;

static void parseSign(Sign *s)
{
	s->picture = -1;
	s->cam = false;
	const char *hash = strchr(s->text, '#');
	if (hash) {
		s->cam = true;
		s->camX = strtof(hash + 1, NULL);
		s->camY = strtof(strchr(hash, ',') + 1, NULL);
	}
	if (s->text[0] != '@')
		return;
	size_t n = hash ? (size_t)(hash - s->text - 1) : strlen(s->text + 1);
	for (int i = 0; i < (int)(sizeof(pictures) / sizeof(pictures[0])); i++)
		if (strlen(pictures[i].name) == n && !strncmp(pictures[i].name, s->text + 1, n))
			s->picture = i;
	// a clip of the picture that shows Luigi when he plays ("<name>@luigi")
	for (int i = 0; game.luigi && s->picture >= 0 && i < (int)(sizeof(pictures) / sizeof(pictures[0])); i++)
		if (strlen(pictures[i].name) == n + 6 && !strncmp(pictures[i].name, s->text + 1, n) && !strcmp(pictures[i].name + n, "@luigi"))
			s->picture = i;
}

// the picture's image (mini: 25 pixels wide, on the sign): "silverstar" is
// "PicutreClip Silver Stars" on frame 6 - SilverStars (12 - on the sign), the
// stars still to find, then the Shine once all 5 are taken
static int pictureImage(const Picture *p, bool mini)
{
	if (!strcmp(p->name, "silverstar") && game.silverStars < 5)
		return picture_silver[mini][game.silverStars < 0 ? 0 : game.silverStars];
	return mini ? p->mini : p->image;
}

static void freePictures(void)
{
	for (int i = 0; i < PICTURE_SHEETS; i++) {
		if (pictureSheets[i])
			C2D_SpriteSheetFree(pictureSheets[i]);
		pictureSheets[i] = NULL;
	}
}

static void drawPicture(int frame, float x, float y, float scale, float alpha)
{
	C2D_SpriteSheet sheet = pictureSheets[picture_sheet[frame]];
	if (!sheet)
		return;
	const SpriteFrame *f = &picture_frames[frame];
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, f->image), x + f->x * scale, y + f->y * scale, 0.5f,
	                alpha < 1 ? &tint : NULL, scale, scale);
}

bool signsInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	signCount = 0;
	popupFrame = 10;
	popupSign = NULL;
	pausing = false;
	startSign = NULL;
	startRead = startReplaced = startHold = false;
	startWaiting = startCount = 0;
	if (!textBuf)
		textBuf = C2D_TextBufNew(1024);
	unsigned need = 0; // the atlases the room's pictures are in
	for (int i = 0; i < room->entity_count && signCount < MAX_SIGNS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_SIGN || !e->text)
			continue;
		Sign *s = &signs[signCount++];
		*s = (Sign){ e->x, e->y, e->text };
		s->frame = 2;
		parseSign(s);
		if (s->picture >= 0) {
			const Picture *p = &pictures[s->picture];
			need |= 1u << picture_sheet[p->image] | 1u << picture_sheet[p->mini];
			if (!strcmp(p->name, "silverstar"))
				need |= 1u << picture_sheet[picture_silver[0][0]] | 1u << picture_sheet[picture_silver[1][0]];
			for (int c = 0; c < p->clip_count; c++)
				for (int k = 0; k < p->clips[c].count; k++)
					need |= 1u << picture_sheet[p->clips[c].frames[k]];
		}
		if (!strncmp(e->text, "@Start#", 7))
			startSign = s;
	}
	// the pictures' atlases, only in rooms that have some
	// only those (1 MB each); the others are freed first
	for (int i = 0; i < PICTURE_SHEETS; i++) {
		if (!(need >> i & 1) && pictureSheets[i]) {
			C2D_SpriteSheetFree(pictureSheets[i]);
			pictureSheets[i] = NULL;
		}
	}
	for (int i = 0; i < PICTURE_SHEETS; i++) {
		if (need >> i & 1 && !pictureSheets[i]) {
			char path[40];
			snprintf(path, sizeof(path), "romfs:/gfx/pictures%d.t3x", i);
			pictureSheets[i] = C2D_SpriteSheetLoad(path);
			if (!pictureSheets[i])
				return false;
		}
	}
	return true;
}

void signsExit(void)
{
	freePictures();
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	textBuf = NULL;
}

static bool isPicture(const Sign *s)
{
	return s->picture >= 0;
}

// the message without its HTML tags (<i>...</i>)
static void plainText(const char *in, char *out, size_t size)
{
	size_t n = 0;
	bool tag = false;
	for (; *in && n + 1 < size; in++) {
		if (*in == '<')
			tag = true;
		else if (*in == '>')
			tag = false;
		else if (!tag)
			out[n++] = *in;
	}
	out[n] = 0;
}

static void openPopup(const Sign *s)
{
	popupSign = s;
	popupFrame = 1; // gotoAndPlay(1)
	popupTick = 0;
	// 9-03-2: 'The Invisible Cap turns '+_root.CurrentPlayer+" invisible, ..."
	const char *t = s->text;
	if (game.luigi && !strcmp(t, "The Invisible Cap turns Mario invisible, so he can travel through certain walls."))
		t = "The Invisible Cap turns Luigi invisible, so he can travel through certain walls.";
	plainText(tr(t), popupText, sizeof(popupText));
}

// _root.PlayMessage(): the message box, opened by a cutscene
static Sign scripted = { .picture = -1 };

void signsPlayMessage(const char *text)
{
	scripted.text = text;
	openPopup(&scripted);
}

void signsStopMessage(void)
{
	if (popupSign == &scripted && popupFrame < 6)
		popupFrame = 6;
}

bool signsHoldMario(void)
{
	return startHold;
}

static void startReading(Sign *s, Mario *m)
{
	m->xspeed = m->yspeed = 0;
	m->action = ACT_SIGN;
	s->frame = 3;
	s->space = true;
}

// "Start": onClipEvent(enterFrame), while there's no Shine and Mario is left of it
static void startSignUpdate(Sign *s, Mario *m)
{
	startHold = false;
	float sx = s->x - originX;
	if (game.shines != 0 || m->x >= sx + 5)
		return;
	if (!startReplaced) {
		m->y = 60;
		startReplaced = true;
	}
	if (startRead)
		return;
	startHold = true; // _root.Controll = false, attack = true
	if (!m->air && startWaiting < 60)
		m->yspeed = 0;
	if (!m->air && startWaiting++ > 60) {
		if (startCount++ > 12) {
			startReading(s, m);
			startRead = true;
			startHold = false;
		} else {
			m->yspeed = 0;
			m->facing = -1;
			m->xspeed += 3;
			m->xspeed *= 0.6f;
		}
	} else if (m->air) {
		m->xspeed = 0;
	}
}

void signsUpdate(Mario *m, const MarioInput *in)
{
	tick++;
	popupTick++;
	if (startSign)
		startSignUpdate(startSign, m);

	// the popups play on their own: open over frames 2-5, stop, close over 7-10
	if (popupFrame != 5 && popupFrame < 10)
		popupFrame++;

	float feet[4];
	bool hasFeet = marioFeet2Box(m, &feet[0], &feet[1], &feet[2], &feet[3]);

	for (int i = 0; i < signCount; i++) {
		Sign *s = &signs[i];
		float sx = s->x - originX, sy = s->y - originY;
		bool near = hasFeet && feet[0] <= sx + 7.5f && feet[2] >= sx - 7.5f && feet[1] <= sy + 7.25f && feet[3] >= sy - 7.75f;
		bool reading = m->action == ACT_SIGN;

		if (s->frame == 2) {
			if (near && m->action == ACT_NONE && in->pound && !in->right && !in->left && !game.playpause)
				startReading(s, m);
			s->zTarget = near && m->action == ACT_NONE && !in->right && !in->left && !reading ? 1 : 0;
			s->zAlpha += (s->zTarget - s->zAlpha) / 3;
			continue;
		}

		// reading: the "Z" fades, Mario walks to the middle of the sign
		s->zAlpha += (0 - s->zAlpha) / 3;
		if (s->frame < 15) {
			game.playpause = true;
			pausing = true;
		}
		if (s->frame < 15)
			m->x += (sx - m->x) / 5;
		if (s->frame == 9) {
			if (popupFrame >= 10 || popupSign != s)
				openPopup(s);
			if (!in->pound)
				s->space = false;
			if (in->pound && !s->space) {
				popupFrame = 6; // StopMessage(): gotoAndPlay(7)
				s->frame++;
			}
			continue;
		}
		s->frame++;
		if (s->frame == 15) {
			m->action = ACT_NONE;
			if (pausing)
				game.playpause = false;
			pausing = false;
			// completefunction(): only 8-E1-1's "controls" sign has one
			if (strcmp(s->text, "@controls") == 0)
				worldOpenGate();
		} else if (s->frame >= 16) {
			s->frame = 2; // the timeline loops back to its stop()
		}
	}
}

bool signsCamera(float *x, float *y)
{
	for (int i = 0; i < signCount; i++) {
		const Sign *s = &signs[i];
		if (s->frame < 3 || s->frame >= 15)
			continue;
		if (s->frame < 9) { // _root.Camcenter = this
			*x = s->x - originX;
			*y = s->y - originY;
			return true;
		}
		if (s->cam) { // _root.Camcenter = othercamcenter
			*x = s->camX;
			*y = s->camY;
			return true;
		}
	}
	return false;
}

void signsDraw(float camX, float camY)
{
	for (int i = 0; i < signCount; i++) {
		const Sign *s = &signs[i];
		float x = floorf(s->x - camX), y = floorf(s->y - camY);
		if (viewOutside(x, y, 40, 20, 40, 100))
			continue;
		objectsDrawSprite(obj_anim_sign[0], x, y);
		// "Sign Image Clip": lines of writing, or the picture at 25 pixels wide
		if (isPicture(s))
			drawPicture(pictureImage(&pictures[s->picture], true), x, y - 38.2f, 1, 1);
		else if (s->text[0] != '@')
			objectsDrawSprite(obj_anim_sign_text[0], x, y - 38.2f);
		if (s->zAlpha > 0.01f)
			objectsDrawSpriteAlpha(obj_anim_sign_z[tick % 49], x + 0.25f, y - 74.25f, 1, s->zAlpha); // aa
	}
}

static void drawText(const char *str, float x, float y, float pt, u32 color, float wrap)
{
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(str));
	C2D_TextOptimize(&t);
	float k = pt * PT * SCALE;
	C2D_DrawText(&t, C2D_WithColor | C2D_AlignCenter | C2D_WordWrap, x, y, 0.5f, k, k, color, wrap);
}

void signsDrawPopup(void)
{
	if (!popupSign || popupFrame >= 10 || popupFrame < 1)
		return;
	C2D_TextBufClear(textBuf);

	// how open it is, with the tweens' easing (100: slowing down)
	float t;
	if (popupFrame <= 5) {
		float u = (popupFrame - 1) / 4.0f;
		t = u + u * (1 - u);
	} else {
		float u = (popupFrame - 5) / 4.0f;
		t = 1 - (u + u * (1 - u));
	}

	if (isPicture(popupSign)) {
		// the picture grows from 10% at the middle of the screen, its clips playing
		const Picture *p = &pictures[popupSign->picture];
		float s = 0.1f + 0.9f * t;
		drawPicture(pictureImage(p, false), 200, 120, s, 1);
		for (int i = 0; i < p->clip_count; i++) {
			const PictureClip *c = &p->clips[i];
			drawPicture(c->frames[popupTick % c->count], 200 + c->x * s, 120 + c->y * s, s, 1);
		}
		// port: the original's pictures say nothing about the key that closes them
		if (popupFrame == 5) {
			float a = 0.5f + 0.5f * sinf(tick / 6.0f);
			C2D_DrawRectSolid(120, 240 - 19, 0.5f, 160, 17, C2D_Color32(0, 0, 0, 150));
			drawText("Press L to close", 200, 240 - 19, 14, C2D_Color32(160, 255, 255, (u8)(a * 255)), 400);
		}
		return;
	}

	// the box opens from a small rectangle in the middle (a shape tween)
	float s = 0.08f + 0.92f * t;
	objectsDrawSpriteScaled(obj_anim_message_box[0], 200 + (20 - 200) * s, 120 + (0 - 120) * s, s);
	if (popupFrame != 5)
		return;

	// mtext: Arial bold 17, white, in a 342.85 pixel wide field at (53.65, 32.7)
	drawText(popupText, 200 + (225 - 225) * SCALE, 120 + (32.7f - 150) * SCALE, 17, C2D_Color32(255, 255, 255, 255), 342.85f * SCALE);
	// "Press Z to Continue", fading in and out
	float a = 0.5f + 0.5f * sinf(tick / 6.0f);
	drawText("Press L to continue", 200 + (229 - 225) * SCALE, 120 + (262.7f - 11 - 150) * SCALE, 14, C2D_Color32(160, 255, 255, (u8)(a * 255)), 400);
}
