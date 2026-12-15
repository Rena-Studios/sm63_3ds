// The star select of Bob-omb Battlefield ("CourseSelect" in the original):
// pick one of the five stars, its name and description show below. Stars
// already got are lit; the others are only their outline.

#include <math.h>
#include <stdio.h>
#include "lang.h"
#include "select.h"
#include "sfx.h"
#include "game.h"
#include "music.h"
#include "objects.h"
#include "object_sprites.h"
#include "mario.h"

// _root.StarNameArray and _root.StarDescArray
static const struct { int star; const char *name, *desc; } stars[] = {
	{1, "Battle with King Bob-omb",
	 "In this land, Goomba's and Bob-Ombs have always been rivals.  Ontop of Mount Bob-Omb, the King awaits any "
	 "challenger, however, Goomba's have never proved strong enough.  Are you willing enough to risk a Battle with King Bob-Omb?"},
	{2, "Island in the Sky",
	 "Theres an island in the sky; journey upwards, past turbulent winds, past flying koopas, past even a "
	 "butterfly(!!!), to reach the Floating Island in the Sky"},
	{3, "The Five Silver Stars",
	 "Sometimes, a Shine Sprite can break down into 5 Silver Stars and get scattered throughout the land.  "
	 "You'll have to collect all 5 fragments, to recover it..."},
	{4, "Collect the 8 Red Coins",
	 "For some unknown reason, when 8 different Red Coins come together, a Shine Sprite is formed...  Nobody "
	 "understands why, but it works, so take advantage of it."},
	{5, "The Secret of the Mountain",
	 "Do I know where the Secret of the Mountain is?  Well, that's a Secret, in fact, it's so much a secret, that "
	 "wheterh or not I know it is also a secret!  By the way, this discussion is also to be kept secret... Understand?"},
	{6, "The Snowmans Head",
	 "Snowman's Land, as you can tell by the name, is named after the giant Snowman here.  On such an important landmark "
	 "must lie a Shine Sprite."},
	{7, "The Iceblock Maze",
	 "To the East of Snowman's Land sits a majestic scuplture of ice..  But wait!!  There's a Shine Sprite in it!!"},
	{8, "Chief Chilly",
	 "Near the Iceblock Maze, Chief Chilly awaits anyone who darse challenge him..  Who knows, maybe the reward for "
	 "beating him is a Shine Sprite."},
	{9, "Red-Coins of the Summit and Skies",
	 "Somehwere above us floats those 8 maroonish coins.  If you collect all of them, then a Shine Sprite appears."},
	{10, "The Secret of the Igloo",
	 "Buried deep in the upper mountains of Snowman's Land lies an Igloo;  it may be small on the outside, but inside, "
	 "... well, that's a secret."},
	{11, "The Underground Lake",
	 "Find the pool hidden in Hazy Maze Cave and recover the Shine Sprite."},
	{12, "The Deadly Toxic Maze",
	 "Located under the Side Room, there exists a Maze so Toxic, no non-metallic creature could survive.  "},
	{13, "The Caged Shine Sprite",
	 "Maybe there's a way into that cage (perhaps from above)."},
	{14, "Excavating the 8 Red Coins",
	 "Search high and low for these hidden red coins."},
	{15, "The Secret of the Lake",
	 "There must be a way to <i>Stomp</i> underwater, but how?"},
	{16, "Big Boo's Balcony",
	 "I heard that Big Boo always keeps a Shine Sprite up on his balcony...  If only all those doors weren't locked, then "
	 "you'd be able to reach the top easily!  Oh wait, even with the doors unlocked, it'll still be a challenge..."},
	{17, "'Switch' to the Secret Room",
	 "Get a Grip!  This ghostly Shine Sprite has been gobbled up by the Ghost's secret room.  By getting to the Ghostly "
	 "Golden and Ghostly Green switches, by golly, you might get the garment, but be on the guard from the gruesome ghosts."},
	{18, "Basement Shine Sprite",
	 "Travel to the empty Basement and collect the lonely Shine Sprite there...  Don't worry about finding that poor thing, "
	 "it's just sitting out there in the open... It's not as if it's a trap or anything..."},
	{19, "Hunting for Red-Coins",
	 "Find the Hidden 8 Red-Coins in the Mansion"},
	{20, "The Secret of the Library",
	 "The Library floats above your head in the Main Room... Just imagine what awaits inside it."},
	{21, "The Bully's Tower",
	 "The Bully-Toad War (abbreviated as: B.T.W.) is reaching it's climax!  The Blue Toad's now have the key to victory, but can "
	 "you help them achieve it?"},
	{22, "Into the Volcano",
	 "The Volcano has been rather volatile recently, perhaps due to a Shine Sprite?"},
	{23, "The Lava Wheel",
	 "The Toad's Lava-Wheel, which power's their Lava Castle, appears to have Silver Stars in it!"},
	{24, "Red-Hot Red-Coins",
	 "Around <i>the Steps</i> lie 8 Red Coins,  but can you even touch them without burning yourself?"},
	{25, "The Secret of the Fortress",
	 "A Secret passage lies hidden inside the Blue Toad's Fortress... if only you could find it.."},
	{26, "Scale the Mountain",
	 "Here in Tall Tall Mountain, anyone who can climb all the way to the top deserves a reward.  Your reward... is a Shine Sprite..."},
	{27, "Silver Stars in the Skies",
	 "It's Silver, it's in a Star shape, and it's in the Sky!  Yay!"},
	{28, "Blast off to the Lonely Mushroom",
	 "Utilize the prowess of thus Cannon to facilitate one's approach upon the golden disk awaiting atop mycelium."},
	{29, "The Red Coins of the Mountain",
	 "Go to the right and explore that sliver of mountainistic mountainside!"},
	{30, "The Secret of the Mountainside",
	 "The Secret to Tall Tall Mountain... remains hidden near a Waterfall.  search around there and maybe you'll find it."},
	{31, "Cruiser Crossin' the Rainbow",
	 "Ride the magic rainbow carpets all the way to beautiful blue sky and across fluffy clouds of cotton candy and golden "
	 "concoctions of sweet riches to the magical floating ship in the sky!"},
	{32, "Tricky Triangles",
	 "Whoever said math can't hurt is dead wrong;  these Triangles will flip, murder, squish, rotate, bite and scratch you until "
	 "you're dead!  Well, maybe not all of those, but you get the idea..."},
	{33, "The Floating Mansion in the Sky",
	 "For some reason, an old, cranky rich geezer decided to buy a giant floating house,  and he's left a Shine Sprite in there."},
	{34, "The Maze of Red Coins",
	 "OMG!  To the left is a Huge Maze!!  This gonna be so impossible!!  There are enemies, moving platforms, and -- Oh No -- "
	 "Dead Ends!!!   AHHH!!!"},
	{35, "The Secret of the Triangle Tower",
	 "That Blue-Brick tower t0 the right has a small ledge full of secrets, but it's too high to reach without Rocket Fludd..."},
	{41, "Mushroom Kingdom 2", "The outskirts of the Mushroom Kingdom (also known here as Tutorial #2)"},
	{55, "Inside the Pyramid",
	 "The Ancent Pyramid of Shifting Sand Land is the burial site of the Koopa Pharoah, Yuuzgonadai."},
	{56, "Trekking for 8 Red-Coins",
	 "Some of the Red Coins are cursed, so that you'll need some Ancient Magic to reach some of them..."},
	{57, "Shining Atop the Ancient Pyramid",
	 "The Shine Sprite glows brightly from on top of the Pyramid, but how to get there?"},
	{58, "The Top of the Town",
	 "Wet-Dry World is called Wet-Dry World for a reason, use that to reach the top."},
	{59, "Red Coins in the Underwater City",
	 "A Long time ago, Wet-Dry World suffered from Global Warming, and the lower City sunk from rising water-levels.  "
	 "Using the Cannon, find the lost city and the Red-Coins inside it."},
	{60, "The 5 Secrets of the Shallows and Sky",
	 "Five Silver Stars are hidden around this place... Now to find them...."},
	{61, "The Top of the Clock",
	 "Make your way across this wacky world of Chronoic Chaos."},
	{62, "The Flippin' Red Coins",
	 "Red Coins can be tricky, but did you know that they can actually flip you off (the platform)?"},
	{63, "The Pit of the Pendelums",
	 "Swing across along the Giant Pendelums to reach this Shine Sprite."},
};

const char *selectStarName(int star)
{
	for (unsigned i = 0; i < sizeof(stars) / sizeof(stars[0]); i++)
		if (stars[i].star == star)
			return stars[i].name;
	return "";
}

const char *selectStarDescription(int star)
{
	for (unsigned i = 0; i < sizeof(stars) / sizeof(stars[0]); i++)
		if (stars[i].star == star)
			return stars[i].desc;
	return "";
}

// "CourseSelect": Bob-omb Battlefield's 5 stars; "MiniCourseSelect" (Playinglevelnum 1):
// Stars (Playinglevelnum * 3) + 51 + 1 to 3
static int first = 1, count = COURSE_STARS;
static const char *title = "Bob-omb Battlefield";

static int choice = 1, tick, fade;
static bool withNozzles = true;
static int level = 1; // _root.Playinglevel
static int fromWhite; // "In from White" (gotoCourseSelect): 9 frames, eased out
static C2D_TextBuf textBuf;

void selectOpen(int lv)
{
	level = lv;
	if (level >= 9) {
		// MiniCourseSelect: Starnamenum = Playinglevelnum * 3 + 51 + Starnum
		// ("Mini Course Names": CN Shifty, CN Wetty, CN Ticky)
		static const char *const minis[] = { "Shifting Sand Land", "Wet-Dry World", "Tick Tock Clock" };
		first = (level - 8) * 3 + 52;
		count = 3;
		title = minis[level <= 11 ? level - 9 : 0];
	} else {
		// Starnamenum = Playinglevel * 5 - 5 + Starnum
		first = (level - 1) * COURSE_STARS + 1;
		count = COURSE_STARS;
		static const char *const titles[] = { "Bob-omb Battlefield", "Snowman's Land", "Hazy Maze Cave", "Boo's Mansion",
		                                      "Lethal Lava Land", "Tall Tall Mountain", "Rainbow Ride" };
		title = titles[level >= 1 && level <= 7 ? level - 1 : 0];
	}
	// the first star not got yet (a mini-course stops at its last one)
	choice = 1;
	while (choice < count && game.star[first + choice - 1])
		choice++;
	if (game.star[first + choice - 1] && first < 50)
		choice = 1;
	tick = 0;
	fade = 0;
	fromWhite = 9;
	musicPlay(MUSIC_STAR_SWISH, NULL);
}

int selectUpdate(u32 down)
{
	tick++;
	if (fromWhite > 0)
		fromWhite--;
	if (fade > 0) {
		if (++fade > 12)
			return first + choice - 1;
		return 0;
	}
	if (first > 50) {
		// MiniCourseSelect: a star can be picked once it or the one before is got,
		// and the choice doesn't wrap around (nothing moves before the first star)
		bool any = false;
		for (int i = 0; i < count; i++)
			any |= game.star[first + i];
		if (any && (down & (KEY_RIGHT | KEY_DRIGHT))) {
			if (choice == 1 && game.star[first])
				choice++;
			else
				for (int i = choice + 1; i <= count; i++)
					if (game.star[first + i - 1] || game.star[first + i - 2]) {
						choice = i;
						break;
					}
		}
		if (any && (down & (KEY_LEFT | KEY_DLEFT)))
			for (int i = choice - 1; i > 0; i--) {
				if (i == 1 || game.star[first + i - 1] || game.star[first + i - 2]) {
					choice = i;
					break;
				}
			}
	} else {
		if (down & (KEY_LEFT | KEY_DLEFT))
			choice = choice > 1 ? choice - 1 : count;
		if (down & (KEY_RIGHT | KEY_DRIGHT))
			choice = choice < count ? choice + 1 : 1;
	}
	if (down & KEY_X && !fade)
		withNozzles = !withNozzles;
	if (down & KEY_A && !fade) {
		fade = 1;
		sfxPlay(SFX_LETS_GO); // StartCourse: "Mario-LetsGo", then the Whiteout
	}
	if (down & (KEY_START | KEY_B))
		return -1;
	return 0;
}

// the stage (450x300) on the top screen: 0.8, centered
static float stageX(float x) { return 20 + x * 0.8f; }
static float stageY(float y) { return y * 0.8f; }

// "No Fludd Code Box" (a purple box crossed out) and "Locked Fludd Box" (a grey
// one): the boxes of the nozzles that can't be picked, 32 x 40 around (x, y)
static void plainBox(float x, float y, float s, bool none)
{
	float w = 26 * s, h = 32 * s;
	u32 edge = C2D_Color32(0, 0, 0, 255);
	u32 fill = none ? C2D_Color32(110, 50, 100, 255) : C2D_Color32(85, 85, 115, 255);
	C2D_DrawRectSolid(x - w / 2 - 1.5f * s, y - h / 2 - 1.5f * s, 0.5f, w + 3 * s, h + 3 * s, edge);
	C2D_DrawRectSolid(x - w / 2, y - h / 2, 0.5f, w, h, fill);
	if (none)
		C2D_DrawLine(x - w / 2, y - h / 2 + 6 * s, edge, x + w / 2, y + h / 2, edge, 1.5f * s, 0.5f);
	else
		C2D_DrawRectSolid(x - w / 2, y - h / 2, 0.5f, w, 8 * s, C2D_Color32(115, 115, 150, 255));
}

static void text(const char *s, u32 flags, float x, float y, float scale, u32 color, float wrap)
{
	C2D_Text t;
	C2D_TextParse(&t, textBuf, tr(s));
	C2D_TextOptimize(&t);
	u32 shadow = C2D_Color32(0, 0, 0, 160);
	if (flags & C2D_WordWrap) {
		C2D_DrawText(&t, flags | C2D_WithColor, x + 1, y + 1, 0.5f, scale, scale, shadow, wrap);
		C2D_DrawText(&t, flags | C2D_WithColor, x, y, 0.5f, scale, scale, color, wrap);
	} else {
		C2D_DrawText(&t, flags | C2D_WithColor, x + 1, y + 1, 0.5f, scale, scale, shadow);
		C2D_DrawText(&t, flags | C2D_WithColor, x, y, 0.5f, scale, scale, color);
	}
}

void selectDraw(C2D_SpriteSheet marioSheet)
{
	if (!textBuf)
		textBuf = C2D_TextBufNew(1024);
	C2D_TextBufClear(textBuf);
	// the original's white background (a white fill under the course select
	// and the mini course select, root timeline frames 10-11, Layer 3)
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(255, 255, 255, 255));
	u32 titleColor = C2D_Color32(200, 120, 0, 255);
	u32 strong = C2D_Color32(30, 30, 40, 255);
	u32 dim = C2D_Color32(120, 120, 140, 255);
	u32 desc = C2D_Color32(50, 50, 70, 255);
	u32 infoColor = C2D_Color32(170, 100, 0, 255);

	text(title, C2D_AlignCenter, 200, 10, 0.9f, titleColor, 0);

	for (int i = 1; i <= count; i++) {
		float x = 200 + (i - (count + 1) / 2.0f) * 64, y = 82;
		bool on = i == choice;
		float s = on ? 1.25f + 0.08f * sinf(tick / 6.0f) : 0.9f;
		if (game.star[first + i - 1])
			objectsDrawSpriteEx(obj_anim_shine[0], x, y, s, s, 0, NULL);
		else
			objectsDrawSpriteAlpha(obj_anim_shine_invis[0], x, y, s, on ? 0.8f : 0.35f);
		char n[12];
		snprintf(n, sizeof(n), "%d", i);
		text(n, C2D_AlignCenter, x, y + 22, 0.55f, on ? strong : dim, 0);
	}

	text(selectStarName(first + choice - 1), C2D_AlignCenter, 200, 114, 0.65f, strong, 0);
	text(selectStarDescription(first + choice - 1), C2D_AlignCenter | C2D_WordWrap, 200, 138, 0.42f, desc, 370);

	char info[64];
	int got = 0;
	for (int i = 0; i < count; i++)
		got += game.star[first + i];
	// "sta": StarCoin[Playinglevel * 6 - 5 ...], the course's 6. MiniCourseSelect counts
	// StarCoin[50 ...], but the mini courses' are numbered from 43 (StarCoinNum of their
	// rooms: 43-45 Sinking Sand Land, 46-48 Wet-Dry World, 49-51 Tick Tock Clock): those are counted
	if (first < 50)
		snprintf(info, sizeof(info), tr("Shines: %d/%d    Star Coins: %d/6"), got, count, gameStarCoinsIn(first / COURSE_STARS * 6 + 1, 6));
	else
		snprintf(info, sizeof(info), tr("Shines: %d/%d    Star Coins: %d/3"), got, count, gameStarCoinsIn(43 + (level - 9) * 3, 3));
	text(info, C2D_AlignCenter, 96, 200, 0.42f, infoColor, 0);
	text(withNozzles ? "X: start with the nozzles\nfound here" : "X: start without\nany nozzle", C2D_AlignCenter, 96, 214, 0.36f, dim, 0);

	// "Mario Start Course Animation" at (225, 258.35): standing, then a jump up on A
	// (13 frames from the second); the Fludd Code Boxes beside him: no nozzle (the one
	// Mario starts with, at 115 %), then the hover, rocket and turbo nozzles, a
	// locked box for those not found in this course (FluddArray[Playinglevel])
	float jump = fade > 1 ? fminf((fade - 1) / 13.0f, 1) : 0;
	marioDrawPose(marioSheet, fade > 0, stageX(225), stageY(258.35f - 60 * jump * (2 - jump)), 1, 0.8f, 1);
	static const float bx[4] = { 287.15f, 331, 372.5f, 413.5f }, by[4] = { 260.15f, 260, 260.5f, 260.5f };
	int bit = level;
	bool found[4] = { true, withNozzles && (game.fluddLevels >> bit & 1), withNozzles && (game.rocketLevels >> bit & 1),
	                  withNozzles && (game.turboLevels >> bit & 1) };
	static const u16 *const pics[4] = { NULL, obj_anim_nozzle_box, obj_anim_rocket_box, obj_anim_turbo_box };
	for (int i = 0; i < 4; i++) {
		float x = stageX(bx[i]), y = stageY(by[i]), s = (i == 0 ? 1.15f : 1) * 0.8f;
		if (i > 0 && found[i])
			objectsDrawSpriteEx(pics[i][0], x, y, s, s, 0, NULL);
		else
			plainBox(x, y, s, i == 0);
	}

	if (fromWhite > 0) {
		float t = 1 - fromWhite / 9.0f;
		t = t + t * (1 - t); // acceleration 100
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(255, 255, 255, (u8)((1 - t) * 255)));
	}
	if (fade > 0)
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, (u8)(fminf(fade / 12.0f, 1) * 255)));
}

bool selectWithNozzles(void)
{
	return withNozzles;
}
