// The area names: _root.AreaTextClipF(txt, frame) attaches "HUD Area Text Clip"
// to _root.Stats at (225, 75) of the 450x300 stage, over the HUD.
//
// "HUD Area Text Clip", frame 0: removeMovieClip() when _root.AreaTextAppear isn't
// true and Starnamenum isn't 0, then AreaTextAppear = false when Starnamenum isn't
// 0: in a course the name only shows in the first room after the castle (StartChar
// sets AreaTextAppear with Starnamenum 0), in the castle each time. Its "frame"
// argument only picks a frame of the band's tween, which hardly changes it.
// "HUD Area Text Texty": waits until count > 8, then frames 1 to 9 (the band's
// _alpha += 10, the text comes out of a 100 x 10 blur, here a fade), 10 to 83
// (held, band at 100), 84 to 93 (band -= 10, the text blurs away) and 94 (gone).
// The text: ArialMT 20, white, centered in a 283.9 wide field at (-141.95, -23.35),
// a black GlowFilter (blur 2, strength 10) around it; the second lines are in
// <i>...</i> (the system font has no italic). The band ("HUD Area Text Clip BG
// Clip"): 300 x 48 around the middle, red (#F40202 to #EC0202) at 50%, fading out
// over 3.9% at each end.
// StartCreditsCourse doesn't attach the Stats Clip: no names in the credits.

#include <string.h>
#include <stdio.h>
#include <citro2d.h>
#include "lang.h"
#include "areatext.h"
#include "game.h"
#include "credits.h"

typedef struct {
	const char *room;
	int frame;        // the BackGFX frame of the call (0: when the room loads)
	int key1;         // 1: only with _root.BowserKey1 false, 2: only with it true
	const char *text;
} AreaCall;

// every AreaTextClipF() of the BackGFX frame scripts (9-09's room isn't in the game)
static const AreaCall calls[] = {
	{ "1-1", 2, 0, "Bob-Omb Battlefield:\n(Course #1)" },
	{ "1-5", 0, 0, "Bob-Omb Battlefield:\nSecret of the Mountain" },
	{ "2-1", 2, 0, "Snowman's Land\n(Course #2)" },
	{ "2-5", 2, 0, "Snowman's Land:\nInside the Igloo" },
	{ "3-1", 2, 0, "Hazy Maze Cave\n(Course #3)" },
	{ "3-8", 0, 0, "Hzy Maze Cave:\nSecret of the Lake" },
	{ "4-1", 1, 0, "Boo's Mansion\n(Course #4)" },
	{ "4-11", 0, 0, "Boo's Mansion:\nSecret of the Library" },
	{ "5-1", 2, 0, "Lethal Lava Land\n(Course #5)" },
	{ "5-5", 2, 0, "Lethal Lava Land:\nInside the Volcano" },
	{ "5-9", 2, 0, "Lethal Lava Land:\nSecret of the Fortress" },
	{ "6-1", 2, 0, "Tall Tall Mountain\n(Course #6)" },
	{ "6-1-2", 3, 0, "Tall Tall Mountain" },
	{ "6-5", 2, 0, "Tall Tall Mountain:\nSecret of the Mountainside" },
	{ "7-1", 2, 0, "Rainbow Ride:\n(Course #7)" },
	{ "7-6", 2, 0, "Rainbow Ride:\nSecret of the Triangle Tower" },
	{ "8-1", 2, 0, "Bowser's Castle\n(The Final Challange)" },
	{ "8-E1-1", 2, 0, "Mushroom Kingdom\n(Tutorial)" },
	{ "8-E2-1", 2, 1, "Bowser's Trap\n(In the Dark World)" },
	{ "8-E2-1", 2, 2, "Bowser's First Trap\n(In the Dark World)" },
	{ "8-E3-1", 4, 0, "Outskirts of Castle Grounds\n(Tutorial #2)" },
	{ "8-E5-1", 2, 0, "Bowser's Second Trap\n(The Ancient Fortress)" },
	{ "9-01", 1, 0, "Castle Secret Star:\nSecret of the Mushroom" },
	{ "9-02", 1, 0, "Castle Secret Star:\nTropical Island" },
	{ "9-03", 3, 0, "Castle Secret Star:\nJolly Roger Bay" },
	{ "9-03-2", 3, 0, "Castle Secret Star:\nThe Cave of Empuzzlement" },
	{ "9-04", 2, 0, "Castle Secret Star:\nFrosty Fludd" },
	{ "9-05", 2, 0, "Castle Secret Star:\nSecret of the Sky" },
	{ "9-06", 0, 0, "Castle Secret Star:\nThwomp's Castle" },
	{ "9-07", 2, 0, "Castle Grounds\nPeach's Garden" },
	{ "9-08", 0, 0, "Outskirts of Bowser's Castle:\nKamek's Castle" },
	{ "9-10", 2, 0, "Castle Secret Star" },
	{ "9-11", 2, 0, "Castle Secret Star:\nA Galaxy of Stars" },
	{ "Castle", 0, 0, "Castle Grounds:\nOutside the Castle" },
	{ "C-O", 0, 0, "Castle Grounds:\nBackyard" },
	{ "C-1", 0, 0, "Inside the Castle:\nMain Hall" },
	{ "C-6", 0, 0, "Inside the Castle:\nHall Staircase" },
	{ "C-7", 1, 0, "Under the Castle:\nBasement" },
	{ "C-10", 3, 0, "Inside the Castle:\nUpper Hallway" },
	{ "C-12", 1, 0, "Top of the Castle:\nStar Room" },
	{ "C-13", 3, 0, "Top of the Castle:\nThe Staircase" },
	{ "M1-1", 2, 0, "Shifting Sand Land\n(Mini Course #1)" },
	// two calls: the second is removed at once (AreaTextAppear is false by then)
	{ "M2-1", 0, 0, "Wet-Dry World\n(Mini Course #2)" },
	{ "M2-1", 2, 0, "Wet-Dry World" },
	{ "M2-2", 2, 0, "Bosers Trap 2" },
	{ "M3-1", 2, 0, "Tick-Tock Clock\n(Mini Course #3)" },
	{ "K-1", 2, 0, "The Edge of \nMushroom Kingdom" },
};

static bool appear;          // _root.AreaTextAppear
static const char *room;     // the room whose BackGFX calls are still to come
static int roomTicks;
static bool shown;           // the clip is there
static int frame, count;     // "HUD Area Text Texty"'s frame, and its count on frame 0
static char text[96];
static C2D_TextBuf buf;

void areaTextStartChar(void)
{
	if (game.starnum == 0)
		appear = true;
}

void areaTextCall(const char *txt)
{
	if (creditsActive())
		return;
	bool removed = !appear && game.starnum != 0;
	if (game.starnum != 0)
		appear = false;
	if (removed)
		return;
	strncpy(text, txt, sizeof(text) - 1);
	text[sizeof(text) - 1] = 0;
	shown = true;
	frame = count = 0;
}

static void callFrame(int f)
{
	for (unsigned i = 0; i < sizeof(calls) / sizeof(calls[0]); i++)
		if (calls[i].frame == f && !strcmp(calls[i].room, room) &&
		    (!calls[i].key1 || (calls[i].key1 == 2) == game.bowserKey1))
			areaTextCall(calls[i].text);
}

void areaTextRoom(const Room *r)
{
	room = r ? r->id : NULL;
	roomTicks = 0;
	if (room)
		callFrame(0);
}

void areaTextClear(void)
{
	shown = false;
	room = NULL;
}

void areaTextUpdate(const Mario *m)
{
	if (room) {
		roomTicks++;
		callFrame(roomTicks);
		// 8-E1-2-2 BackGFX, frame 1: a Blank Movieclip (54 x 16) scaled -13.756 x 22.737
		// at (960.4, -870.25), onClipEvent(load): hitTest(Char.charClip.body)
		float b[4];
		if (roomTicks == 1 && !strcmp(room, "8-E1-2-2") && marioBodyBox(m, &b[0], &b[1], &b[2], &b[3]) &&
		    b[0] <= 960.4f + 371.4f && b[2] >= 960.4f - 371.4f && b[1] <= -870.25f + 181.9f && b[3] >= -870.25f - 181.9f)
			areaTextCall("Mushroom Kingdom (Tutorial)");
		if (roomTicks > 4)
			room = NULL;
	}
	if (!shown)
		return;
	if (frame == 0) {
		if (++count > 8)
			frame = 1;
	} else if (++frame >= 94) {
		shown = false;
	}
}

void areaTextDraw(float screenW)
{
	if (!shown || frame == 0 || creditsActive())
		return;
	if (!buf)
		buf = C2D_TextBufNew(192);
	// the band's _alpha, and the text's fade (for its blur)
	float band = frame <= 9 ? (frame - 1) * 0.1f : frame <= 84 ? 1 : 1 - (frame - 84) * 0.1f;
	float alpha = frame <= 9 ? frame / 9.0f : frame <= 83 ? 1 : (94 - frame) / 10.0f;
	float cx = screenW / 2, cy = 75;
	u8 a = (u8)(band * 0.502f * 255);
	u32 red = C2D_Color32(240, 2, 2, a), clear = C2D_Color32(240, 2, 2, 0);
	float ramp = 300 * 0.039f;
	C2D_DrawRectangle(cx - 150, cy - 24, 0.5f, ramp, 48, clear, red, clear, red);
	C2D_DrawRectSolid(cx - 150 + ramp, cy - 24, 0.5f, 300 - 2 * ramp, 48, red);
	C2D_DrawRectangle(cx + 150 - ramp, cy - 24, 0.5f, ramp, 48, red, clear, red, clear);
	C2D_TextBufClear(buf);
	C2D_Text t;
	C2D_TextParse(&t, buf, tr(text));
	C2D_TextOptimize(&t);
	const float scale = 0.72f; // Arial 20 next to the HUD's 16 point at 0.6
	float y = cy - 23.35f + 1;
	u32 black = C2D_Color32(0, 0, 0, (u8)(alpha * 255)), white = C2D_Color32(255, 255, 255, (u8)(alpha * 255));
	static const float out[8][2] = { { -1.5f, 0 }, { 1.5f, 0 }, { 0, -1.5f }, { 0, 1.5f },
	                                 { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
	for (int i = 0; i < 8; i++)
		C2D_DrawText(&t, C2D_WithColor | C2D_AlignCenter, cx + out[i][0], y + out[i][1], 0.5f, scale, scale, black);
	C2D_DrawText(&t, C2D_WithColor | C2D_AlignCenter, cx, y, 0.5f, scale, scale, white);
}
