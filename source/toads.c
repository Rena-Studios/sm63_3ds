// Talking Toads: "Toad Main Clip" and the HUD's "Toad Message Clip".
//
// A Toad has messages M1, M2... (text, mood, optionally a frame: "idle" or
// "walk"). M1 starts when Z is pressed with the Toad's "Z" bubble shown,
// which needs Mario on the ground, not attacking, inside its hitTest box, for
// long enough that the bubble's _alpha gets to 98. Each next message starts
// right after Z closes the one before, once it's fully written out. After the
// last one the game goes on. Meanwhile _root.playpause is on, Mario shows his
// "Talk" clip, the camera centers on the Toad and zooms in to 150.
//
// The Toads' onClipEvent(load) are written out by hand in setup(), in the
// order of the rooms' timelines (some of them share flags, like "toaddisp2").

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "lang.h"
#include "toads.h"
#include "camera.h"
#include "game.h"
#include "rooms.h"
#include "toad_sprites.h"
#include "platforms.h"

#define MAX_TOADS 12
#define MAX_MSGS 13
#define SCALE 0.8f
#define PT (0.6f / 16)
#define DEG (180.0f / (float)M_PI)

// the labels of "Toad - MAIN Head": where each mood starts
enum {
	SMILE = 1, TALK = 69, SAD = 99, MAD = 160, SHOCKED = 185, HAPPY = 270,
	CONFUSED = 299, CRAZY = 360, SLEEP = 398, WAKEUP = 410,
	NO_LABEL = -1, // "Talking": no such label, gotoAndPlay does nothing
};

// what a message's MnF does
enum {
	HOOK_NONE, HOOK_MARIO_YES, HOOK_MARIO_STAND,
	HOOK_EDDIE,         // M1Sta returns false from now on (C-1)
	HOOK_EDDIE_SLING,   // M1Sta = BP(); OEF2: _root.Camcenter = the Sling Star (C-4H)
	HOOK_EDDIE_LEAVE,   // OEF2 = null; M1Sta: 10 ticks, then _y = 500 (C-4H)
	HOOK_EDDIE_WATCH,   // M1Sta = BP(), M1Txt changes (C-4)
	HOOK_RETURNSTAR,    // M2 goes away; Mario plays "returnstar" (C-4)
	HOOK_FLIP,          // _xscale *= -1
	HOOK_FACE_LEFT,     // _xscale = -100
	HOOK_FACE_RIGHT,    // _xscale = 100
	HOOK_MARIO_NO,      // charClip.frame.gotoAndPlay("no")
	HOOK_MARIO_NOO,     // gotoAndPlay("noo")
	HOOK_RUN_OFF,       // OEF: runs off to the left, then he's gone (C-2-2)
	HOOK_THANK_YOU,     // M1 becomes "Thank You!", M2 goes away (C-2-2)
	HOOK_TELEPORT,      // OEF: fades out, then he's gone (C-12)
	HOOK_LAB_FADE,      // Mario "talk"; OEF: _alpha -= 2 (8-6)
	HOOK_LAB_HIDE,      // Mario back to 1; _visible = false, _x += 70; OEF: _x += 1 to 1600 (8-6)
	HOOK_LAB_HIDE2,     // _visible = false; OEF: _x += 1 to 1600 (8-6)
	HOOK_LAB_PLATFORM,  // BackGFX.gotoAndStop(4); OEF = null; _x = 1535, _y = 920 (8-6)
	HOOK_LAB_END,       // CameraZoom = 100, the talk ends and he's gone (8-6)
	HOOK_FLIP4,         // _xscale *= -1, then 3 more times 17 ticks apart (OEF, C-4H)
	HOOK_MARIO_TALK,    // charClip.frame.gotoAndPlay("talk")
	HOOK_GO_AWAY,       // Mario back to 1, _xscale *= -1, Mad; M1 "......Go Away!!", M2 undefined (C-4H)
};

// what the Toad's OEF does every tick, talking or not
enum { OEF_NONE, OEF_FLIP, OEF_FLIP3, OEF_BOB, OEF_RANDOM_FLIP, OEF_RUN_OFF, OEF_FADE, OEF_LAB_FADE, OEF_LAB_WALK };

typedef struct {
	const char *text;
	short mood;
	signed char walk;  // MnFra: -1 none, 0 "idle", 1 "walk"
	unsigned char hook;
} Msg;

typedef struct {
	float x, y;          // the room's coordinates, from its origin
	int xscale;          // 1 or -1
	bool walk, startWalk;
	int mood, startMood, shownMood;
	int phase;
	bool action, talking, camerazoom, standnext;
	int count, count2;
	float speed;
	int oef2;            // 0 none, 1 walking left and right, 2 up and down the stairs
	int oef, oefCount;   // OEF_...
	int oefFlips;        // OEF_FLIP3's flips so far
	float baseY, sine, alpha;
	float angle;         // the placement's turn (C-10's Toad on the wall)
	float rideX, rideY;  // the Moving Green Platform that carries him (C-4H's td1, td2), if rideOn
	bool rideOn;
	bool silent;         // nothing to say, and no "Z" (Henry, once out of the wall)
	bool hidden;         // _visible = false (8-6's Toad, once he's taken the cap)
	bool eddie, eddieDone;
	bool camSling;       // the camera goes to the room's Sling Star
	bool leaving, gone;  // Eddie leaves 10 ticks after his talk
	int leaveCount;
	bool keepWatch;      // after his talk, only M1 is left (C-4)
	int saveAfter;       // MnEnd sets _parent.SaveGame (C-4): "Save" / "Don't Save"
	int z;               // 0 up, 1 held, 2 pressed this tick
	float bzAlpha, bzAim;
	int bzFrame;
	int bodyFrame, headFrame;
	Msg msgs[MAX_MSGS];
	int msgCount;
	char buf[2][128];
} Toad;

static Toad toads[MAX_TOADS];
static int toadCount, tick;
static int originX, originY;
static C2D_SpriteSheet sheet;
static C2D_TextBuf textBuf;

// _root.ToadMessage and "Toad Message Clip" (_root.Stats.tm)
static const char *toadMessage = "";
static char shown[400];      // the message without its HTML tags
static float tmAlpha, tmBzAlpha;
static int tmNum, tmFrame;
static const char *tmLast;

static bool keyZ;            // _root.KeyZ(): L held

// the room's Sling Star ("ss1"), where Eddie sends the camera in C-4H
static bool slingFound;
static float slingX, slingY;

// ---------------------------------------------------------------------------
// The Toads' onClipEvent(load)

static void say(Toad *t, short mood, const char *text)
{
	if (t->msgCount < MAX_MSGS)
		t->msgs[t->msgCount++] = (Msg){ text, mood, -1, HOOK_NONE };
}

static void sayHello(Toad *t)
{
	snprintf(t->buf[0], sizeof(t->buf[0]), tr("Hello, %s"), game.luigi ? "Luigi" : "Mario"); // _root.CurrentPlayer
	say(t, TALK, t->buf[0]);
}

// flags shared by the Toads of a room (_parent.toaddisp2...): 0 undefined
static int toaddisp1, toaddisp2, toaddisp3, toaddisp8, toadmove4;
static int toaddisp10, toaddisp20; // -1 undefined, or random(2)
static bool henryFree;             // _root.StarCoin[61]: C-2-2's Star Coin taken

static int random2(int *flag)
{
	if (*flag < 0)
		*flag = rand() % 2;
	return *flag;
}

static void sayF(Toad *t, short mood, const char *text, int walk, int hook)
{
	if (t->msgCount < MAX_MSGS)
		t->msgs[t->msgCount++] = (Msg){ text, mood, walk, hook };
}
enum { TOP = 1, BOTTOM = 2 };

// fills in a Toad; false if it's taken away (or moved out of sight)
// the place in the room's timeline, rounded like rooms.c
static bool at(float x, float y, float tx, float ty)
{
	return fabsf(x - tx) <= 1 && fabsf(y - ty) <= 1;
}

static bool setup(Toad *t, const char *room, float x, float y)
{
	int stars = 0; // staramount
	bool r2 = rand() % 2 == 0;

	if (strcmp(room, "C-1") == 0) {
		if (at(x, y, -425.95f, -30.8f)) {
			if (!(r2 && toaddisp2 != TOP)) {
				toaddisp2 = TOP;
				return false;
			}
			toaddisp2 = BOTTOM;
			stars = 4;
			sayHello(t);
			say(t, TALK, "Did you know that there is a secret passage near the Snowman's Land painting?");
		} else if (at(x, y, 345.95f, -30.8f)) {
			stars = 5;
			say(t, TALK, "Did you know that by pressing X, you can preform a Spin Attack?");
			say(t, TALK, "It can be used to launch enemies near you far away, or break blocks in your path.");
			say(t, TALK, "...But I also heard you could hold the button down while in the air so that you can glide down slower and farther...");
			say(t, HAPPY, "...making jumping over difficult obstacles much easier, or even possible in the first place!");
		} else if (at(x, y, -343.85f, -30.8f)) {
			stars = 3;
			sayHello(t);
			say(t, TALK, "Since the Shine Sprites are starting to return to the Castle, most of the Toads are returning too.");
			if (game.shines < 20) {
				say(t, TALK, "Before Bowser came, this place was full of Toads running all over the place.");
				say(t, MAD, "Now it feels empty and secluded.");
			} else {
				say(t, HAPPY, "With all the other Toads returning, this place is starting to feel lively again! ");
			}
		} else if (at(x, y, 245.0f, -30.85f)) {
			if (r2 && !toadmove4) {
				t->y = -172;
				toadmove4 = 1;
			}
			stars = 15;
			t->speed = 2;
			t->oef2 = 1;
			t->walk = true;
			t->mood = MAD;
			say(t, CRAZY, "....Oh No!!!!....");
			say(t, MAD, ".......I was told to deliver this letter to General Pepper, Commander-in-Cheif of the Cornerian Defense Forces.....");
			say(t, CRAZY, "......But I have no idea what a Corneria is!!");
			say(t, MAD, "......................My only hint was to \"Do a Barrel Roll!\" .................... What does that Mean!?!?!");
		} else if (at(x, y, -281.4f, -67.9f)) {
			if (!(r2 && !toaddisp3)) {
				toaddisp3 = 1;
				return false;
			}
			stars = 18;
			t->speed = 2;
			t->oef2 = 2;
			t->walk = true;
			say(t, SAD, "........*pant....*pant*....");
			say(t, NO_LABEL, ".......You know, Running up and down stairs is great exercise......");
		} else if (at(x, y, 150.5f, -172.15f)) {
			if (!(r2 && !toaddisp1)) {
				toaddisp1 = 1;
				return false;
			}
			stars = 8;
			sayHello(t);
			say(t, TALK, "Did you know that there is a secret passage near the Snowman's Land painting?");
		} else if (at(x, y, -350.4f, -172.15f)) {
			if (!(r2 && toaddisp2 != BOTTOM)) {
				toaddisp2 = BOTTOM;
				return false;
			}
			toaddisp2 = TOP;
			stars = 4;
			say(t, TALK, "Whenever you get hurt by an attack, your HP is displayed on the top of the screen in a Pie shape.");
			say(t, TALK, "Above it, it says POWER....");
			say(t, TALK, "...Did you know that when you collect a Yellow Coin, one of the letters on POWER glows...");
			say(t, HAPPY, "...And when all 5 letters glow, you <b>heal 1 HP!!!</b>");
		} else if (at(x, y, -225.95f, -30.8f)) {
			if (!(r2 && toaddisp8 != TOP)) {
				toaddisp8 = TOP;
				return false;
			}
			toaddisp8 = BOTTOM;
			stars = 12;
			say(t, TALK, "......Yesterday, I was bored, so I decided to buy that new Final Fantasy game");
			say(t, SHOCKED, "...FFMMDCCCLXXXVIII.... That is the two-thousand eight-hundred and ninety-eighth game in the series!?!?!");
			say(t, TALK, ".... I thought it was the <b>FINAL</b> Fantasy, meaning the LAST...... <i>EVER</i> .......");
			say(t, MAD, "....It should really be Final-but-not-really-final-because-we-will-undoubtably-release-more-and-more-sequels-despite-half-the-");
			say(t, MAD, "-games-released-are-spin-offs-of-other-previous-f-f-titles-so-that-the-number-that-represents-this-new-game-is-so-large-that-it-");
			say(t, MAD, "-it-even-overtakes-the-normal-letter-name-of-final-fantasy-in-terms-of-length-and-number-of-characters Fantasy...");
			say(t, TALK, "But none the less, I am still enjoying that game thoroughly, so I have no other complaints...");
		} else if (at(x, y, -120.4f, -172.15f)) {
			if (!(r2 && toaddisp8 != BOTTOM)) {
				toaddisp8 = BOTTOM;
				return false;
			}
			toaddisp8 = TOP;
			stars = 12;
			snprintf(t->buf[0], sizeof(t->buf[0]), tr("So you say you've collected %d Shine Sprites already...."), game.shines);
			say(t, TALK, t->buf[0]);
			say(t, CONFUSED, "O RLY?");
			say(t, SHOCKED, ".....................NO WAI!!!");
			t->msgs[2].hook = HOOK_MARIO_YES;
			say(t, HAPPY, "....Wow!!!...............");
			t->msgs[3].hook = HOOK_MARIO_STAND;
		} else if (at(x, y, -240.5f, -171.85f)) {
			// random(3) == 0 && _root.BowserKey2, else this._y = 500. M3 is
			// commented out: M4 and M5 are never said
			if (rand() % 3 != 0 || !(game.bowserKey2 || cheatCastleUnlock))
				return false;
			t->mood = MAD;
			say(t, CRAZY, "<b>AAAAAHHHHH!!!!!!!!!!</b>");
			sayF(t, CRAZY, "<b>Apocalypse is coming!!    Run!!!        Run before it's too late!!!!!!!!</b>", 1, HOOK_NONE);
		} else if (at(x, y, -43.5f, -204.35f)) {
			// Eddie, in the dark before the first Shine: talks on his own
			// (and _root.Star[39] == false, _root.newstar !== true: no Shine yet anyway)
			if (game.shines > 0)
				return false;
			t->eddie = true;
			t->standnext = false;
			say(t, MAD, "<b><i>Eddie: </i></b>.........It's so Dark in here ...... ");
			say(t, HAPPY, "<b><i>Eddie: </i></b> Oh well!  Just go right through this door!");
			t->msgs[1].hook = HOOK_EDDIE;
			// M3 is commented out: the talk ends after M2
		} else {
			return false;
		}
	} else if (strcmp(room, "C-4H") == 0) {
		if (at(x, y, -170.45f, -102.3f)) {
			// random(3) == 0 && _root.BowserKey2, else this._y = 500. M4 is
			// commented out: M5 is never said
			if (rand() % 3 != 0 || !(game.bowserKey2 || cheatCastleUnlock))
				return false;
			t->mood = MAD;
			say(t, CRAZY, "<b>NNNOOOOOOOO!!!!!!!!!!</b>");
			sayF(t, CRAZY, "<b>What is Bowser doing with that Meteor of his!!?!?!?</b>", 1, HOOK_NONE);
			say(t, CRAZY, "<b>We're All Gonna DIE!!!</b>");
			return true;
		}
		if (at(x, y, -397.4f, -208)) {
			// td1, on the elevator "toadpl": its enterframe sets _parent.td1._y
			stars = 5;
			t->rideOn = true;
			t->rideX = -406.4f;
			t->rideY = -187;
			sayHello(t);
			say(t, HAPPY, "Aren't elevators so fun?!?!");
			say(t, HAPPY, "I could ride this thing all day!!");
		} else if (at(x, y, -337.4f, -208)) {
			// td2, on the other elevator "toadpl2"
			stars = 12;
			t->xscale = -1;
			t->rideOn = true;
			t->rideX = -336.4f;
			t->rideY = -567;
			say(t, HAPPY, "....WEEEEEEEEEE!!!!!");
			say(t, TALK, "....er... I mean.......");
			say(t, HAPPY, ".........Wii!!!!!!");
		} else if (at(x, y, -313.45f, -180.15f)) {
			stars = 2;
			sayHello(t);
			say(t, TALK, "The old elevator here was expanded about a month ago...");
			say(t, TALK, "You see....");
			say(t, MAD, "Before Bowser came and stole all the Shine Sprites.......");
			say(t, TALK, "This elevator was getting way too crowded, so we....");
			say(t, HAPPY, "Made a different way up there!  Via SLINGSTAR!!!");
			sayF(t, HAPPY, "You just jump into it and press X to Spin around and blast up!!", 1, HOOK_NONE);
		} else if (at(x, y, -141.5f, -524.4f)) {
			if (rand() % 2 == 0)
				return false; // this._y = 500
			stars = 13;
			t->xscale = -1;
			say(t, HAPPY, "I just got a copy of Super Smash Bros. Brawl yesterday!");
			say(t, MAD, "....Why am I not a playable character!?!?!");
			say(t, TALK, "I mean, well.......");
			say(t, CRAZY, " It's just a perfect idea!!!!");
			say(t, TALK, "My B-down would be \"Mushroom\" where I grow large and strong for a few seconds");
			say(t, HAPPY, "My B-Side would be.... um..... \"Kart!\"  Similar to that fat Wario guy's bike move thingy.");
			say(t, TALK, "My B-Up would be........ Hmmmmm...... I don't know.... well,");
			say(t, MAD, "And My B-neutral would be \"Princess Peach\" where I pull out Princess Peach and uses her as a Shield to oncoming attacks!");
			say(t, CRAZY, "Captain Falcon: \"FALCON PAAAUUUWWNCH!!!!\"\nMe: \"Go! Princess Peach Shield!!\"");
			say(t, CRAZY, "Peach: \"NO!! NOT A FALCON PUNCH!!!   AAAAAAAAAHHHHH!!!!!11!!!!111!oneoneone!\"");
		} else if (at(x, y, -221.5f, -524.4f)) {
			if (rand() % 2 == 0)
				return false; // this._y = 500
			stars = 20;
			say(t, TALK, "This game, even though it doesn't seem like it, uses a lot of textures ripped from Nintendo's Super Mario 64.");
			say(t, TALK, "The ground I'm standing on is the tiles used for the bottom floor of the Castle,");
			say(t, TALK, "This wall tile existed all over the place in the Castle from Super Mario 64");
			say(t, TALK, "However, all the rooms and places are wildly different;  this room doesn't even exist in Super Mario 64!");
			// M5 is commented out: the talk ends after M4
		} else if (at(x, y, 177, -6.8f)) {
			stars = 25;
			if (random2(&toaddisp10) != 0)
				return false; // this._y = 500
			t->mood = SAD;
			say(t, TALK, "Wow!  I'm really impressed...");
			snprintf(t->buf[0], sizeof(t->buf[0]), tr("I can hardly believe that you've collected %d Shine Sprites already."), game.shines);
			say(t, SHOCKED, t->buf[0]);
			say(t, MAD, "I'd never be able to do that...");
			say(t, SAD, "...I'm Jealous of you...");
			sayF(t, MAD, "Why are you staring at me?!?!?!?", -1, HOOK_FLIP4);
			sayF(t, CRAZY, "<b>Are you trying to annoy me?</b>", -1, HOOK_MARIO_NO);
			sayF(t, SHOCKED, "..........................You know,", -1, HOOK_MARIO_STAND);
			snprintf(t->buf[1], sizeof(t->buf[1]), tr("I once looked up to you, %s"), game.luigi ? "Luigi" : "Mario"); // _root.CurrentPlayer
			say(t, SAD, t->buf[1]);
			say(t, MAD, "I thought you were a nice person!!");
			say(t, SAD, "And then you come here and Destroyed all my Dreams!");
			sayF(t, CRAZY, "DESTROYED IT!!!!", -1, HOOK_MARIO_NOO);
			sayF(t, MAD, "......", -1, HOOK_MARIO_TALK);
			sayF(t, MAD, "...Gee, Thanks for ruining my life...", -1, HOOK_GO_AWAY);
		} else if (at(x, y, 137, -6.8f)) {
			stars = 25;
			t->xscale = -1;
			if (random2(&toaddisp10) != 1)
				return false; // this._y = 500
			say(t, MAD, ".....AAaaAAAaaa..... AAaaAAAAaaA!!!!");
			sayF(t, CRAZY, "<b>AAAAaaaAaAAaChCHCHCHOOOOOO!!!!!!</b>", -1, HOOK_MARIO_NOO);
			sayF(t, MAD, "Um.... Sorry about that....", -1, HOOK_MARIO_STAND);
			// M4 is commented out: M5 to M9 are never said
		} else if (!at(x, y, -262.45f, -524.4f)) {
			return false;
		} else {
			// Eddie, on the way to the Shine Sprite Orb
			if (game.shines > 0 || game.castleStar)
				return false; // this._y = 400
			t->eddie = true;
			t->standnext = false;
			say(t, TALK, "<b><i>Eddie: </i></b>Up this elevator;  actually, you know what, take the Sling Star over there.");
			say(t, HAPPY, "<b><i>Eddie: </i></b>It's faster... Don't worry, we had it installed as a suprise for the Party...");
			t->msgs[1].hook = HOOK_EDDIE_SLING;
			say(t, CRAZY, "<b><i>Eddie: </i></b>..... That is, before Bowser came.");
			say(t, HAPPY, "<b><i>Eddie: </i></b>Just jump into it and press X to Spin around and blast up to the top!");
			t->msgs[3].hook = HOOK_EDDIE_LEAVE;
		}
	} else if (strcmp(room, "C-4") == 0) {
		if (!at(x, y, -779.9f, -396.05f))
			return false; // the Level Designer room's Toads: not yet
		if (game.shines <= 0 && !game.castleStar) {
			// Eddie, by the Shine Sprite Orb, takes the first Shine
			t->eddie = true;
			t->standnext = false;
			say(t, TALK, "<b><i>Eddie: </i></b>OK, Give me the Shine Sprite;");
			say(t, HAPPY, "<b><i>Eddie: </i></b> I'll keep watch over the Shine Sprite Orb as you go retrieve more of the Shine Sprites....");
			t->msgs[1].hook = HOOK_EDDIE_WATCH;
			say(t, SAD, "<b><i>Eddie: </i></b>....  ...... ...   .... ");
			t->msgs[2].hook = HOOK_RETURNSTAR;
			say(t, HAPPY, "<b><i>Eddie: </i></b>There! Whenever you collect a Shine Sprite, it should automatically place itself here!");
			say(t, TALK, "<b><i>Eddie: </i></b>Now we just need enough to overrule the spells Bowser just placed on the Castle...");
			say(t, TALK, "<b><i>Eddie: </i></b>For our next Shine Sprite, I thought I saw a door on the Left Side of the Main Room...");
			say(t, TALK, "<b><i>Eddie: </i></b>Go over there; I'll stay here and make sure Kamek or Bowser doesn't do anything to the Shine Sprite we have...");
			// M7End: _parent.SaveGame = true: the BackGFX attaches "SaveMessage"
			t->saveAfter = t->msgCount;
		} else {
			t->xscale = -1;
			say(t, HAPPY, "<b><i>Eddie: </i></b> Hi Mario!");
			if (game.shines > 10 && game.shines < 22) {
				say(t, TALK, "<b><i>Eddie: </i></b> Wow!  We've collected quite a few Shine Sprites...");
			} else if (game.shines >= 22 && game.shines < 30) {
				say(t, TALK, "<b><i>Eddie: </i></b>Amazing!  We've collected a lot of Shine Sprites...");
				say(t, TALK, "<b><i>Eddie: </i></b>But there is still more to go before we can stop Bowser's evil plan.");
			} else {
				// (Star[36] and later: not in the game yet)
				say(t, TALK, "<b><i>Eddie: </i></b> There must be lots of Shine Sprites hidden in the Castle...");
			}
		}
	} else if (strcmp(room, "C-2") == 0) {
		if (at(x, y, -71.5f, -6.5f)) {
			stars = 1;
			if (game.lastStar != 1)
				return false;
			t->xscale = -1;
			say(t, TALK, "Wow!!");
			say(t, HAPPY, "I can't believe you beat King Bob-Omb in a Battle!!");
			say(t, TALK, "It looks so hard even REACHING him!");
			say(t, HAPPY, "Let alone pwning him, like you did!");
			say(t, SMILE, "......");
			say(t, HAPPY, "...YOUR'RE MY HERO!!");
		} else if (at(x, y, -91.5f, -6.5f)) {
			stars = 4;
			if (!game.star[1])
				return false;
			say(t, TALK, "Wow!!");
			say(t, HAPPY, "I can't believe you beat King Bob-Omb in a Battle!!");
			say(t, NO_LABEL, "It looks so hard even REACHING him!");
			say(t, HAPPY, "Let alone pwning him, like you did!");
			say(t, SMILE, "......");
			say(t, HAPPY, "...You're my Hero!");
		} else {
			return false;
		}
	} else if (strcmp(room, "8-6") == 0) {
		// Bowser's Secret Lab: the Toad behind the bars (invisground), reached with
		// the Invisibility Cap; M8F puts BackGFX on its frame 4, where a Touch-Move
		// Green Platform takes Mario back up (rooms.c: "bgframe=4")
		if (!at(x, y, 872.3f, 926))
			return false;
		t->mood = SHOCKED;
		sayF(t, HAPPY, "<b>YES!!!</b>", 1, HOOK_NONE);
		sayF(t, HAPPY, "I've been trapped in <b>Bowser's Secret Lab</b> for 3 years!  I'm finally rescued!!", 0, HOOK_NONE);
		sayF(t, TALK, "Bowser was just about to experiment on me!  I'm so glad I could get away before I get mutated...", 0, HOOK_NONE);
		sayF(t, TALK, "Here, give me some of your Invisibility Cap, and I'll be able to walk through these bars.", 0, HOOK_NONE);
		sayF(t, TALK, "There we go ....     ...        ..  .....   ..  ....  .   .......  ..  .  Oh!   Too Much Invisibility!", 0, HOOK_LAB_FADE);
		sayF(t, TALK, "Oh well, I can still get out of here...    ...", 0, HOOK_LAB_HIDE);
		sayF(t, TALK, "...  Oh! And before I forget...", 0, HOOK_LAB_HIDE2);
		sayF(t, TALK, "There was an <b>Invisible Platform</b> here all along;  ...   ..   .... Good-Bye", 0, HOOK_LAB_PLATFORM);
		sayF(t, TALK, "blah", 0, HOOK_LAB_END);
	} else if (strcmp(room, "8-E1-1") == 0) {
		say(t, TALK, ".....Did you know that you could also talk to Toads like me with the Z button?");
		// M2 is undefined: the talk ends there
	} else if (strcmp(room, "8-E1-2") == 0) {
		t->xscale = -1;
		t->walk = true;
		t->mood = MAD;
		say(t, TALK, ".....I keep pressing the UP button, but my character can't jump...");
		say(t, CRAZY, "Why didn't Runouw (the developer) program me to be able to Jump?!?!");
	} else if (strcmp(room, "8-E1-2-2") == 0) {
		snprintf(t->buf[0], sizeof(t->buf[0]), tr("...Hello %s, How are you?"), game.luigi ? "Luigi" : "Mario");
		say(t, TALK, t->buf[0]);
		say(t, CONFUSED, "...What... What you say??");
		say(t, SHOCKED, "...Huh?  You mean we are both standing 100's of feet off the ground on a floating cloud?!?!");
		say(t, SHOCKED, "..........................................How did I end up here?!?!?!");
	} else if (strcmp(room, "C-2-2") == 0) {
		if (at(x, y, 402.6f, -60.75f)) {
			if (henryFree) {
				// Henry, out of the wall: no messages, the "Z" taken away
				t->mood = HAPPY;
				t->x = -376;
				t->y = 42;
				t->silent = true;
			} else {
				t->mood = SLEEP;
				say(t, SLEEP, ".....Zzzz...Zzzzz..Zzzz");
				sayF(t, NO_LABEL, "....Huh?......", -1, HOOK_FLIP); // "Wake-up": no such label
				say(t, SHOCKED, "The Blocks!!!");
				say(t, SHOCKED, "They are broken!!!!!");
				sayF(t, CRAZY, "I've been trapped in here for over 9,000 years!!!!!!", -1, HOOK_FLIP);
				say(t, HAPPY, "And you just saved me!!!");
				sayF(t, HAPPY, "YES!!!!", 1, HOOK_FACE_LEFT);
				sayF(t, HAPPY, "*runs off laughing*", -1, HOOK_RUN_OFF);
			}
		} else if (at(x, y, -336.45f, 42.3f)) {
			t->mood = MAD;
			if (!henryFree) {
				stars = 1;
				say(t, TALK, "........You know..................");
				sayF(t, MAD, "This room always makes me feel sad.", -1, HOOK_FLIP);
				say(t, TALK, "My best friend, Henry, somehow disappeared in this room,");
				say(t, CRAZY, "Over 9,000 Years ago.........");
				sayF(t, TALK, "...The last thing he said to me was:", -1, HOOK_FLIP);
				say(t, HAPPY, "\"<i> I'm gonna get some Ice Cream in Snowman's Land</i>\"");
				say(t, TALK, "...........He never returned......");
			} else {
				// (M1F's _xscale = -100 is undone by Mario and the Toad facing each other)
				say(t, SHOCKED, "..........HENRY!!!!!");
				sayF(t, HAPPY, "After all these years, I finally see you again.", -1, HOOK_FACE_LEFT);
				sayF(t, HAPPY, PLAYER_TEXT("<b>Henry:</b> <i>Thank you ", " for saving me from being stuck in wall.</i>"), -1, HOOK_FACE_RIGHT);
				sayF(t, HAPPY, "Thank You!!!", -1, HOOK_FACE_LEFT);
				say(t, HAPPY, "<b>Henry:</b> <i>For saving me, I'll let you keep that Star Coin I was trapped with...</i>");
				sayF(t, HAPPY, "By collecting enough Star Coins, you can unlock stuff for the Level Designer!!", -1, HOOK_THANK_YOU);
			}
		} else {
			return false;
		}
	} else if (strcmp(room, "C-3") == 0) {
		t->xscale = -1;
		t->mood = SAD;
		sayF(t, HAPPY, "YES!! Finally I see someone else in the Castle other than me!!", 1, HOOK_NONE);
		sayF(t, CRAZY, "Ever since Bowser attacked the Castle, he scared away all the Toads.......", 0, HOOK_NONE);
		say(t, MAD, "...All, but me and a few Toads, ran away.");
		say(t, TALK, "...Hopefully now that your starting to restore the Shine Sprites to the Castle, some of the Toads will come back.");
	} else if (strcmp(room, "C-3-2") == 0) {
		stars = 3;
		t->xscale = -1;
		say(t, HAPPY, "Have you been to the <b>Tidal Isles</b> yet?");
		say(t, HAPPY, "It's a lovely place, with beaches, waves, sunken treasure, and lots of tropical fish!!");
	} else if (strcmp(room, "C-9") == 0) {
		stars = 1;
		if (rand() % 2)
			return false;
		t->mood = SAD;
		// M2 is commented out: the talk ends after M1
		sayF(t, HAPPY, "<b>Obama!!  Obama!!</b>", 1, HOOK_NONE);
	} else if (strcmp(room, "C-10") == 0) {
		if (at(x, y, 70.55f, -9.65f)) {
			stars = 10;
			t->mood = SAD;
			say(t, TALK, "The name's Bond, James Bond.");
			say(t, HAPPY, "I am a Toad...");
			say(t, TALK, "I'm investigating this area for a secret Passageway.");
			say(t, TALK, "Word is that the entrance is above a Staircase of somekind, and it drops off here.");
			say(t, SAD, "However, since I have a REALLY REALLY short memory span...");
			say(t, CRAZY, "I keep forgetting where the Secret Passage is once I find it!!");
			say(t, SAD, ".......................");
			say(t, CONFUSED, "...Huh?.......Who are you?!");
		} else if (at(x, y, -384.45f, -9.65f)) {
			stars = 10;
			t->x -= rand() % 50;
			t->mood = SAD;
			say(t, TALK, "It's kind of sad...");
			say(t, TALK, "That Toad over there near the Tall Tall Mountain Painting...");
			say(t, TALK, "...keeps on pretending that he's James Bond!!");
			say(t, MAD, "He <i>'Claims'</i> that there is a secret passage that leads to this room.");
			say(t, TALK, "<b>Nonsense!</b>");
			say(t, TALK, "There's no such thing as a Secret Passage in Princess Peach's Castle!");
		} else if (at(x, y, -559.95f, -26.65f)) {
			// on the wall, turned a quarter
			if (!(rand() % 2 == 0 && !toaddisp1)) {
				toaddisp1 = 1;
				return false;
			}
			say(t, HAPPY, "(Singing) Spider-Toad! Spider-Toad!");
			sayF(t, HAPPY, "Does whatever a Spider-Toad can!", 1, HOOK_NONE);
		} else if (at(x, y, 441.9f, -9.55f)) {
			t->x -= rand() % 50;
			if (rand() % 2 == 0) {
				t->xscale = -1;
				stars = 30;
				say(t, HAPPY, "I just got a copy of Super Smash Bros. Brawl yesterday!");
				say(t, MAD, "....I'm mad that I'm not a playable character...");
				say(t, TALK, "I mean, Come On! .......");
				say(t, CRAZY, "......It's a perfect idea!!!!");
				say(t, TALK, "My B-down would be \"Mushroom\" where I grow large and strong for a few seconds");
				say(t, TALK, "My B-Side would be.... um..... \"Kart!\"  Similar to that fat Wario guy's bike move thingy.");
				say(t, TALK, "My B-Up would be........ Hmmmmm...... I don't know.... well,");
				say(t, HAPPY, "And My B-neutral would be.....dot dot dot....");
				say(t, CRAZY, ".....\"Princess Peach!\"  I pull out Princess Peach and uses her as a Shield to oncoming attacks!");
				say(t, HAPPY, "Captain Falcon: \"FALCON PAAAUUUWWNCH!!!!\"\nMe: \"Go! Princess Peach Shield!!\"");
				say(t, HAPPY, "Peach: \"NO!! NOT A FALCON PUNCH!!!   AAAAAAAAAHHHHH!!!!!11!!!!111!\"");
			} else {
				t->x -= 90;
				say(t, TALK, "...I heard the Castle is <b>full</b> of Secrets...");
				say(t, TALK, "....I think there is a secret passageway right above the Hazy Maze Cave painting...");
				say(t, MAD, "......But I haven't yet confirmed that...");
			}
		} else if (at(x, y, 262.45f, -9.65f)) {
			stars = 21;
			t->x += rand() % 30;
			if (random2(&toaddisp10) != 1)
				return false;
			t->mood = MAD;
			say(t, TALK, "I'm kind of sad, right now....");
			say(t, TALK, "You see, I found this Sumbit-Your-Joke contest on the internet...");
			say(t, TALK, "...And so I decided to sumbit 10 jokes, so that I'd have 10 times more likely to win.");
			say(t, TALK, "...But when the results were released....");
			say(t, MAD, "....Mine didn't get first, in fact, no <b>Pun in Ten did</b>....");
			sayF(t, HAPPY, ".........................", -1, HOOK_MARIO_NO);
			say(t, CRAZY, "<b>.....................Why Aren't you Laughing?!?!?</b>");
			// M8 is commented out: the talk ends after M7
		} else if (at(x, y, -255.0f, -9.55f)) {
			stars = 15;
			if (random2(&toaddisp10) != 0)
				return false;
			t->speed = 2;
			t->oef2 = 1;
			t->walk = true;
			t->mood = CRAZY;
			say(t, CRAZY, "<b>....Ahhh!!!</b>");
			say(t, CRAZY, "<b>.......I touched a flame, and so I'm uncontrollably hopping and running around!!</b>");
		} else if (at(x, y, -90.45f, -10.55f)) {
			stars = 2;
			if (rand() % 2 == 0)
				return false;
			t->x += rand() % 20;
			t->mood = SAD;
			say(t, MAD, ".... Ugghhh..... You know about the 2008 Economic Crash?");
			say(t, MAD, "....Well, I had all my money placed in those stocks.....");
			say(t, CRAZY, "And now thy're all gone!!!");
			say(t, MAD, ".......<i>Lousy Bush...</i>");
		} else {
			return false;
		}
	} else if (strcmp(room, "C-11") == 0) {
		stars = 1;
		if (rand() % 2)
			return false;
		if (at(x, y, 144.85f, -9.9f)) {
			say(t, HAPPY, "I just <i>Love</i> this large, panoramic window!");
			say(t, HAPPY, "....<i>Just</i> being able to <i>stand</i> here makes my life <i>feel complete</i>...");
		} else {
			say(t, TALK, "This here looks like one powerful Sling Star...");
			say(t, TALK, "I wonder where it's aimed at...");
		}
	} else if (strcmp(room, "C-12") == 0) {
		if (at(x, y, 241.2f, -15.35f)) {
			stars = 21;
			t->x += rand() % 30;
			if (random2(&toaddisp10) != 0)
				return false;
			say(t, TALK, "That clock over there is unsually large....");
			say(t, TALK, "I heard the Princess got it imported over from some strange magical place.");
			say(t, TALK, "And so the clock has lots of weird, strange properties to it, almost as if there is an entire world inside it!");
		} else if (at(x, y, -337.25f, -15.3f)) {
			stars = 15;
			if (random2(&toaddisp20) != 0)
				return false;
			t->speed = 2;
			t->oef2 = 1;
			t->walk = true;
			t->mood = MAD;
			say(t, TALK, "<b>....Right now...... I'm exercising.....</b>");
			say(t, TALK, "<b>.......So that when Bowser's Meteor comes........ I can run all the way......... to Bowser's Castle ....</b>");
			say(t, TALK, "<b>......You know..... just in case you fail....</b>");
		} else if (at(x, y, -563.0f, -14.35f)) {
			// "Mewtwo"
			stars = 27;
			t->xscale = -1;
			t->mood = SAD;
			say(t, MAD, "Mwahahahaha!!!! What are you doing in my Lair!?");
			say(t, CRAZY, "...You dare Challange the All Powerful <b>MEWTWO</b> to a Poke-Match?!?!?!");
			say(t, MAD, ".......Tremble at the face of my all powerful <i>PSYCHIC ABILITIES!!</i>");
			sayF(t, MAD, "........I Said <b>Tremble</b>!!!!!              .....For I am MEWTWO!!!!", -1, HOOK_MARIO_NO);
			sayF(t, CRAZY, "....I COMMAND YOU TO OBEY ME NOW!!!!!!!", -1, HOOK_MARIO_STAND);
			// M6F's OEF adds "speed", which is undefined ("sped = 8"): it does nothing
			sayF(t, SHOCKED, "..........WHAT??     You think that I'm just <i>pretending</i> I'm Mewtwo!?!?!", -1, HOOK_MARIO_STAND);
			sayF(t, SHOCKED, "........That I'm <i>not really</i> the MASTER OF THE POKE-UNIVERSE?!?!?!", -1, HOOK_MARIO_YES);
			sayF(t, MAD, "...I'LL SHOW YOU!!!!", -1, HOOK_MARIO_STAND);
			// "ShadowBall": a label after the frames kept in toads.t3x; the "InvertWave" waves aren't drawn
			sayF(t, NO_LABEL, "<b>.............SHADOW BALL!!!!!!!!!!!!!!!!!!!!!!!!!!!!</b>", -1, HOOK_MARIO_NOO);
			sayF(t, CONFUSED, "-fatal-error-occured-.........-forced-shut-down-of-system-........-error-M3W2-occured-", -1, HOOK_MARIO_STAND);
			say(t, MAD, "...Aw Darn it.........Not again........ I ran out of <i>Pokemon Power!!</i>");
			say(t, CRAZY, "....TELEPORT!!!!");
			sayF(t, CRAZY, " ", -1, HOOK_TELEPORT);
		} else if (at(x, y, 325.9f, -152.9f)) {
			stars = 27;
			t->x += rand() % 30;
			if (random2(&toaddisp10) != 0)
				return false;
			t->oef = OEF_RANDOM_FLIP;
			t->mood = SAD;
			say(t, TALK, "Hungry");
			say(t, TALK, "Hungry Hungry");
			say(t, TALK, "Hungry Hungry Hungry");
			say(t, TALK, "Hungry Hungry Hungry Hungry");
			say(t, TALK, "Hungry Hungry Hungry Hungry Hungry");
			say(t, TALK, "Hungry Hungry Hungry Hungry Hungry Hungry");
		} else if (at(x, y, -459.55f, -99.6f)) {
			stars = 15;
			if (random2(&toaddisp20) != 1)
				return false;
			say(t, SAD, "...............................");
			say(t, SAD, ".................................");
			say(t, SAD, "....................................");
			sayF(t, HAPPY, "<b><i>Never gonna    Give    you   up!  </b></i>", 1, HOOK_NONE);
			say(t, HAPPY, "<b><i>Never gonna    Let   you   down!    </b></i>");
			sayF(t, SAD, "...........................................................................Sorry.....", 0, HOOK_NONE);
		} else {
			// the others: random(2) == 0, or this._y = 500
			if (rand() % 2)
				return false;
			t->mood = SAD;
			if (at(x, y, -131.5f, -215.9f)) {
				stars = 27;
				say(t, TALK, "<i>Oooooooooooohh!</i>");
				say(t, TALK, "Giant spooky staircase.....<i> Very original Bowser!</i>");
			} else if (at(x, y, -98.5f, -15.35f)) {
				stars = 1;
				say(t, TALK, "....I've been waiting here for about 12 hours...");
				say(t, MAD, "... But this room apparently only is Night-time....");
			} else if (at(x, y, 184.45f, -260.85f)) {
				stars = 2;
				say(t, HAPPY, "I just <i>Love</i> leaning over railings!");
				say(t, HAPPY, "............... Don't you?!");
			} else if (at(x, y, -395.55f, -152.9f)) {
				stars = 27;
				say(t, TALK, "Have you tried out the Endless Stairs yet?");
				say(t, MAD, "It is very creepy... you walk up it, and there is <i>no end!!</i>");
				say(t, TALK, "....Although, with 32 Shine Sprites, you can get rid of that evil spell...");
			} else if (at(x, y, 369.45f, -14.4f)) {
				t->xscale = -1; // (no staramount)
				say(t, TALK, "I heard that underneath a painting of clouds is a secret....");
				say(t, TALK, "If you stomp, it'll reveal a secret passageway to a secret course....");
				say(t, MAD, "....But there are several different cloud paintings!  Which one is it?!?!");
			} else {
				return false;
			}
		}
	} else if (strcmp(room, "C-7") == 0) {
		if (at(x, y, 359.2f, 42.45f)) {
			stars = 3;
			if (rand() % 3 < 1)
				return false;
			t->mood = CONFUSED;
			say(t, TALK, "You know....");
			say(t, TALK, "I wonder why Princess Peach even ordered this slide to be built in the first place.");
			say(t, TALK, "It serves no realistic purpose, since it's 1-way.");
			say(t, MAD, "If it was a Doorway, or just even a Hallway, it would at least make sense.");
		} else if (at(x, y, -695.3f, 42.45f)) {
			t->x += rand() % 180 + rand() % 2 * 330;
			t->oef = OEF_FLIP;
			t->mood = SAD;
			say(t, TALK, "...I heard that there's a hidden door somewhere here.");
			say(t, TALK, "It's a door that almost perfectly camouflages itself against a wall.");
			say(t, TALK, "All you can see is a small outline for the doorframe...");
			say(t, MAD, "I'm absolutely sure it's in this hallway;");
			say(t, CRAZY, "But I can't seem to find it!");
		} else if (at(x, y, 166.9f, 41.75f)) {
			stars = 15;
			if (random2(&toaddisp10) != 0)
				return false;
			t->mood = SAD;
			say(t, TALK, "I heard that there's a Secret Hallway around here.");
			say(t, HAPPY, "But the thing is, this hallway is <b>Vertical</b>!!");
			say(t, HAPPY, "And so I have no idea where it is!");
			// M4 is commented out: the talk ends after M3
		} else if (at(x, y, -266.0f, 42.05f)) {
			stars = 11;
			t->x -= rand() % 50;
			if (random2(&toaddisp10) != 1)
				return false;
			say(t, TALK, "I'm <i>not</i> entering Hazy Maze Cave!!");
			say(t, CRAZY, "...<b>No</b>! Of Course Not! I'm not scared!!....");
			say(t, MAD, "..............I just.......... don't............ <i>feel</i> like it...");
		} else {
			return false;
		}
	} else if (strcmp(room, "C-8") == 0) {
		if (at(x, y, 384.35f, 25.05f)) {
			// the "Platypus", in the water
			t->x += rand() % 400;
			t->walk = true;
			t->oef = OEF_BOB;
			t->mood = SHOCKED;
			say(t, SHOCKED, "....*gulp*...............*gulp*................*gulp*...........");
			say(t, SHOCKED, "...........Help Me I'm Drowning!!!!!!!.............*gulp*.........");
			say(t, SHOCKED, "..........*gulp*..........*gulp*..............*gulp*..................");
			say(t, HAPPY, "...Just Kidding!!!!");
			say(t, TALK, "I'm not really drowning;  You see...");
			sayF(t, SAD, "I'm not even a Toad!!! .......I'm just disguised as one....... I'm really a.......", 0, HOOK_NONE);
			sayF(t, HAPPY, ".......a Platypus!!!!!.........Yeah..... I'm a Platypus in a Toad Costume!!!", 1, HOOK_NONE);
			sayF(t, TALK, "......I'm here to investigate the water quality at the Castle.....", 0, HOOK_NONE);
			sayF(t, HAPPY, ".....It's part of my role at the Aquatics Sanitary Society!!", 1, HOOK_NONE);
		} else if (at(x, y, 1082.4f, 38.0f)) {
			stars = 15;
			if (random2(&toaddisp10) != 0)
				return false;
			t->mood = SAD;
			say(t, TALK, "There are <b>Switches up there...</b>");
			say(t, TALK, "One of them drains out all the Water");
			say(t, TALK, "And the other floods it.");
		} else if (at(x, y, 873.45f, 38.0f)) {
			if (random2(&toaddisp10) != 1)
				return false;
			// M2 is commented out: the talk ends after M1
			sayF(t, HAPPY, "<i>*singing*</i>:  <b><i>I'm standing Underwater</i></b>!!", 1, HOOK_NONE);
		} else if (at(x, y, 255.95f, -14.55f)) {
			stars = 17;
			if (random2(&toaddisp20) != 0)
				return false;
			t->mood = SAD;
			say(t, MAD, ".......I'm Scared......");
			say(t, SHOCKED, ".....I'd move away from this Evil painting, but I'm <i>Paralyzed with Fright</i>!!!");
			say(t, MAD, "And so my legs won't move...................<i>(Help Me!)</i>....");
		} else if (at(x, y, 748.95f, -26.9f)) {
			if (random2(&toaddisp20) != 1)
				return false;
			say(t, TALK, game.bowserKey2 || cheatCastleUnlock ? "...Bowser is just beyond this door..." : "...Bowser must be hiding upstairs...");
			sayF(t, HAPPY, "<b>Go defeat him and save this Castle!</b>", 1, HOOK_NONE);
		} else {
			return false;
		}
	// Snowman's Land and Lethal Lava Land (written out by tools: their onClipEvent(load) as they are)
	} else if (strcmp(room, "2-1") == 0) {
		if (at(x, y, 891.85f, -275.4f)) {
			t->mood = SMILE;
			say(t, SHOCKED, "Wow!!! Look how huge that Snowman is!!");
		} else {
			return false;
		}
	} else if (strcmp(room, "2-2") == 0) {
		if (at(x, y, 1500.05f, -59.65f)) {
			t->xscale = -1;
			t->mood = MAD;
			sayF(t, CRAZY, "..................Not Again!!!!", -1, HOOK_FACE_RIGHT);
			sayF(t, MAD, ".....My House has been buried in snow!!", -1, HOOK_FACE_RIGHT);
			sayF(t, SAD, ".......Ah Well.......", -1, HOOK_FACE_RIGHT);
			sayF(t, SHOCKED, "...<b>Oh!!</b>..... You scared me for a second...", -1, HOOK_FACE_LEFT);
			say(t, TALK, ".....You can take that Sling Star to get up into the mountains or....");
			say(t, TALK, "......You can continue right towards the gaint Snowman.......");
		} else {
			return false;
		}
	} else if (strcmp(room, "2-2A") == 0) {
		if (at(x, y, 130.45f, -82.45f)) {
			t->mood = SMILE;
			say(t, HAPPY, "...........Look!!!");
			say(t, HAPPY, ".......You can see the Iceblock Maze from here!");
		} else {
			return false;
		}
	} else if (strcmp(room, "2-4") == 0) {
		if (at(x, y, -627.5f, -257.45f)) {
			t->mood = SMILE;
			sayF(t, TALK, ".......Wow!!........", -1, HOOK_FACE_RIGHT);
			sayF(t, HAPPY, "...........I never realized how large this Iceblock Maze really was!", -1, HOOK_FACE_RIGHT);
			sayF(t, MAD, "....However, you better be careful in there.  It <i>is</i> a maze;  an <i>icy</i> one too.", -1, HOOK_FACE_RIGHT);
		} else {
			return false;
		}
	} else if (strcmp(room, "5-1") == 0) {
		// its BackGFX: gotoAndStop(Starnum + 2), the Toads of frames 2, 3 and 4 (stars 3 to 5)
		int frame51 = game.starnum <= 1 ? 2 : game.starnum == 2 ? 3 : 4;
		if (at(x, y, 303.45f, 148.1f) && frame51 == 2) {
			t->mood = MAD;
			say(t, TALK, ".......Right now, we're in the middle of a War;  can't you see?");
			say(t, MAD, ".......If you need something, please talk to our General inside this Fortress.");
		} else if (at(x, y, 897.4f, 148.1f) && frame51 == 2) {
			t->walk = true;
			t->speed = 2;
			t->oef2 = 1;
			t->mood = MAD;
			say(t, CRAZY, "....Oh No!!!!....");
			say(t, MAD, "....The Left Flank just got hit by a Bob-Omb!!!!");
			say(t, MAD, "..........................!!!");
		} else if (at(x, y, 967.4f, -79.4f) && frame51 == 2) {
			t->mood = MAD;
			say(t, TALK, ".......Oh Hi!  Are you a new recruit?");
			say(t, CONFUSED, ".......You aren't?   Well then, go inside and talk to General Todd.");
			say(t, MAD, ".......He'll give you something to do..... because right now, YOU'RE DISTRACTING ME!!");
		} else if (at(x, y, 410.5f, -141.9f) && frame51 == 2) {
			t->walk = true;
			t->speed = 2;
			t->oef2 = 1;
			t->mood = MAD;
			say(t, CRAZY, "....Take that!! Evil Bullies....");
		} else if (at(x, y, 303.45f, 148.1f) && frame51 == 3) {
			t->xscale = -1;
			t->mood = MAD;
			say(t, TALK, ".......Head the other direction....  Something's up at the Volcano.....");
		} else if (at(x, y, 967.4f, -79.4f) && frame51 == 3) {
			t->mood = MAD;
			say(t, TALK, ".......Because the War ended, I'm no longer needed to run the Cannons.");
			say(t, MAD, "......I'm out of a job!!!");
			say(t, CRAZY, ".......How 'bout you start another war... just for me????");
		} else if (at(x, y, 410.5f, -141.9f) && frame51 == 3) {
			t->mood = HAPPY;
			say(t, SMILE, "......Yay!  The war is over!");
		} else if (at(x, y, 353.45f, 148.1f) && frame51 == 4) {
			t->mood = MAD;
			say(t, TALK, ".......Because the Bully-Toad War ended, this place has been slowly returning to normal.");
		} else if (at(x, y, 939.4f, -79.4f) && frame51 == 4) {
			t->mood = MAD;
			say(t, TALK, ".......Because the War ended, I'm no longer needed to run the Cannons.");
			say(t, MAD, "......I'm out of a job!!!");
			say(t, CRAZY, ".......How 'bout you start another war... just for me????");
		} else if (at(x, y, 510.5f, -141.9f) && frame51 == 4) {
			t->mood = HAPPY;
			say(t, SMILE, "......Yay!  The war is over!");
		} else {
			return false;
		}
	} else if (strcmp(room, "5-2") == 0) {
		if (at(x, y, 703.5f, -8.45f)) {
			t->xscale = -1;
			t->mood = SMILE;
			say(t, TALK, "<i>(Shouting):</i>  <b>Oh... Why Hello There!</b>");
			say(t, CONFUSED, "<b>.....WHAT???... What did you say?!?!</b>");
			say(t, MAD, "<b>I can't here a word you are saying over the roar of the Lava Wheel!!</b>");
			say(t, CRAZY, "..........................");
			say(t, HAPPY, "Just Kidding!!!!");
		} else if (at(x, y, 883.5f, -8.45f)) {
			t->mood = SMILE;
			say(t, TALK, "This is our Lava-Wheel!!");
			say(t, HAPPY, "The Current of the Lava spins it so that we can generate power!");
			say(t, MAD, "However, after Bowser invaded the castle, 5 Silver Stars have gotten themselves trapped within our Lava Wheel.");
			say(t, TALK, "If you can get them all, we'll let you keep them!");
			say(t, TALK, "But <b>Beware:</b>  The Lava Wheel can easily pull you into the lava, resulting in an <b>Instant Death.....</b>");
		} else {
			return false;
		}
	} else if (strcmp(room, "5-7") == 0) {
		if (at(x, y, -127.45f, 23.1f)) {
			t->mood = SAD;
			say(t, SAD, "..............................................................");
			say(t, SAD, ".............................................................");
			say(t, HAPPY, "Welcome to the Toad Fortress!!!");
			say(t, TALK, "It is one of the few Safe Haven's here in Lethal Lava Land ever since the Bully-Toad War started.");
		} else if (at(x, y, 52.5f, -267.3f)) {
			t->mood = SMILE;
			say(t, TALK, ".......You're probably wondering how we got Water to float on the sides of the walls, right?");
			say(t, MAD, ".......................");
			say(t, TALK, ".......Aren't you surprised by how we got Water to blatantly ignore Gravity?!");
			say(t, CRAZY, "....................What?!?!  You think it is easy altering the Laws of Physics, like Gravity?!?!?  How 'bout you try?!?");
		} else if (at(x, y, 44.75f, -488.3f)) {
			if (game.starnum == 1) {
				t->xscale = -1;
				t->mood = SAD;
				say(t, TALK, "....For the past several years, the Bullies and Toads have lived peacefully among each other.");
				say(t, MAD, "........But with the arrival of these 5 Shine Sprites, somehow the Bullies have turned evil.");
				say(t, TALK, "............The Bully-Toad War (initials are B.T.W.) started and has been raging on for sometime now....");
				say(t, HAPPY, "...But I think an end is in sight!!!! You see......");
				say(t, TALK, "......One of our Toad sqaudrons managed to inflitrate the Bully Tower;  he found this <b>Key</b>, it in doing so, got himself badly injured.");
				say(t, TALK, "The Bully's Door is unlocked!  But we don't have anybody else to infiltrate");
				say(t, TALK, "<b>We need you to finally end this War.</b>\n<i>(Plus, you get to keep the Shine Sprite)</i>");
			} else if (game.starnum == 2) {
				t->xscale = -1;
				t->mood = SAD;
				say(t, TALK, ".......Something's been going on with the Volcano recently....");
				say(t, MAD, "........Could you go over there and check out what's going on?");
			} else if (game.starnum == 5) {
				t->xscale = -1;
				t->mood = SAD;
				say(t, TALK, ".......There is a Secret Passage way in this fortress......");
				say(t, MAD, "........It's location was passed down through generations, but eventually it got lost.");
				say(t, TALK, ".....I have no idea where the Secret of the Fortress is...");
			} else {
				t->xscale = -1;
				t->mood = SAD;
				say(t, TALK, ".......I'm sorry, but there's nothing I can help you with.........");
			}
		} else if (at(x, y, -265.15f, -247.7f)) {
			t->walk = true;
			t->oef = OEF_BOB;
			t->mood = HAPPY;
			say(t, TALK, PLAYER_TEXT("..................Oh Hi,", "!..........."));
			say(t, TALK, "You know, swimming is <b>great</b> exercise, you should try it!");
			say(t, SHOCKED, "....................<b>Wait a minute</b>!!!  If I'm underwater, then <i>how</i> can I talk?!?");
			say(t, NO_LABEL, " "); // MnTxt = undefined: an empty box
			say(t, TALK, "I'm not really drowning;  You see...");
			sayF(t, SAD, "I'm not even a Toad!!! .......I'm just disguised as one....... I'm really a.......", 0, HOOK_NONE);
			sayF(t, HAPPY, ".......a Platypus!!!!!.........Yeah..... I'm a Platypus in a Toad Costume!!!", 1, HOOK_NONE);
		} else if (at(x, y, 261.5f, -145.6f)) {
			// if (_root.Starnum !== 5) this._y = 2000
			if (game.starnum != 5)
				return false;
			t->walk = true;
			t->oef = OEF_BOB;
			t->mood = HAPPY;
			say(t, TALK, "......Nope, the secret's not on this wall!");
			say(t, NO_LABEL, " "); // MnTxt = undefined: an empty box
			say(t, SHOCKED, "....................<b>Wait a minute</b>!!!  If I'm underwater, then <i>how</i> can I talk?!?");
			say(t, NO_LABEL, " "); // MnTxt = undefined: an empty box
			say(t, TALK, "I'm not really drowning;  You see...");
			sayF(t, SAD, "I'm not even a Toad!!! .......I'm just disguised as one....... I'm really a.......", 0, HOOK_NONE);
			sayF(t, HAPPY, ".......a Platypus!!!!!.........Yeah..... I'm a Platypus in a Toad Costume!!!", 1, HOOK_NONE);
		} else {
			return false;
		}
	} else if (strcmp(room, "M1-1") == 0) {
		if (at(x, y, 430.45f, 101.85f)) {
			// "if (random(2 == 0)) _y = 500": random(false) is 0, he always stays
			t->mood = SHOCKED;
			say(t, SHOCKED, ".......<i>Whew!</i> ...........It's <i>so</i> <b>hot</b> here!...");
			say(t, CRAZY, ".......<i>I can barely stand it!</i>........");
		} else if (at(x, y, 1630.4f, 101.1f)) {
			t->xscale = -1;
			t->mood = CONFUSED;
			sayF(t, TALK, "....Our excavational teams haven't yet dug up this temple structure here....", -1, HOOK_FACE_LEFT);
			sayF(t, CONFUSED, ".......However, this sand doesn't seem to be any <i>normal</i> sand..........", -1, HOOK_FACE_LEFT);
		} else if (at(x, y, 459.5f, -360.45f)) {
			if (rand() % 2 == 0)
				return false; // _y = 500
			t->mood = SHOCKED;
			say(t, SHOCKED, "........................<b>So</b>.......<b>High</b>.......<b>Up</b>.......");
			say(t, MAD, ".......<i>Why Did I even take that Sling Star!!</i>........");
		} else {
			return false;
		}
	} else {
		return false;
	}

	// if (_root.TotalStars < staramount && _root.CheatCastleUnlock !== true) removeMovieClip()
	return game.shines >= stars || cheatCastleUnlock;
}

// ---------------------------------------------------------------------------
// The clips

// the head's timeline: "Skip(a)" jumps ahead by random(a)
static int headLabelScript(int f, int mood);

static int changeFrame(int f, int mood)
{
	if (mood < 0)
		return f;
	return headLabelScript(mood, mood);
}

static int headLabelScript(int f, int mood)
{
	switch (f) {
	case 0:
		return changeFrame(f, mood);
	case 1:   return f + rand() % 35;
	case 99:  return f + rand() % 20;
	case 185: return f + rand() % 15;
	case 253: return f + rand() % 15;
	case 299: return f + rand() % 20;
	case 360: return f + rand() % 8;
	case 68: case 98: case 159: case 184: case 269: case 298: case 359: case 397: case 409: case 430:
		return changeFrame(f, mood);
	}
	return f;
}

static void headTick(Toad *t)
{
	int f = t->headFrame + 1;
	if (f >= TOAD_HEAD_FRAMES)
		f = 0;
	if (f == 430 && t->mood == WAKEUP)
		t->mood = SAD;
	t->headFrame = headLabelScript(f, t->mood);
	if (t->headFrame >= TOAD_HEAD_FRAMES)
		t->headFrame = TOAD_HEAD_FRAMES - 1;
}

// "Toad - Idle Body" (120 frames, frames 0 and 59 skip ahead by random(40)) or "Toad - Walk Clip"
static void bodyTick(Toad *t)
{
	if (t->walk) {
		t->bodyFrame = (t->bodyFrame + 1) % 20;
		return;
	}
	int f = t->bodyFrame + 1;
	if (f >= 120)
		f = 0;
	if (f == 0 || f == 59)
		f += rand() % 40;
	t->bodyFrame = f;
}

// gotoAndStop(frame) to the other frame: a new body, and a new head on its first frame
static void newBody(Toad *t)
{
	t->bodyFrame = t->walk ? 0 : rand() % 40;
	t->headFrame = changeFrame(0, t->mood);
}

// where the body and the head go, from the Toad's origin, unmirrored
static void parts(const Toad *t, int *body, float *bx, float *by, int *head, float *hx, float *hy, bool *headBehind)
{
	*head = toad_head[t->headFrame];
	*headBehind = false;
	if (t->walk) {
		int k = t->bodyFrame % 20 / 5; // (the idle frame, for the tick the body changes)
		*body = toad_body[2 + k];
		*bx = -0.5f;
		*by = 8.4f;
		static const float hxs[4] = { 0.5f, 0, 0.5f, 0 }, hys[4] = { -12.95f, -14.95f, -12.95f, -15.45f };
		*hx = *bx + hxs[k];
		*hy = *by + hys[k];
		*headBehind = k == 3;
	} else {
		bool second = t->bodyFrame >= 59;
		*body = toad_body[second];
		*bx = 0;
		*by = 13.9f;
		*hx = -0.5f;
		*hy = *by + (second ? -19.4f : -18.4f);
	}
}

// the body clip's bounding box, in the room
static void bodyBox(const Toad *t, float *x0, float *y0, float *x1, float *y1)
{
	int body, head;
	float bx, by, hx, hy;
	bool behind;
	parts(t, &body, &bx, &by, &head, &hx, &hy, &behind);
	const ObjectFrame *b = &toad_frames[body], *h = &toad_frames[head];
	float l = fminf(bx + b->f.x, hx + h->f.x), r = fmaxf(bx + b->f.x + b->w, hx + h->f.x + h->w);
	*y0 = t->y + fminf(by + b->f.y, hy + h->f.y);
	*y1 = t->y + fmaxf(by + b->f.y + b->h, hy + h->f.y + h->h);
	*x0 = t->x + (t->xscale > 0 ? l : -r);
	*x1 = t->x + (t->xscale > 0 ? r : -l);
}

// HitTestF(): count > 4, and the "box" (a hitTest Box at 183% by 58%: 47 by 10
// pixels each way) touches Mario's body, or the point 15 pixels over his feet
static bool hitTestF(const Toad *t, const Mario *m)
{
	if (t->count <= 4)
		return false;
	float w = 47.115f, h = 9.879f;
	if (fabsf(sinf(t->angle)) > 0.5f) { // turned a quarter: the box's bounds turn too
		w = 9.879f;
		h = 47.115f;
	}
	float x0 = t->x - w, x1 = t->x + w, y0 = t->y - h, y1 = t->y + h;
	float a, b, c, d;
	if (marioBodyBox(m, &a, &b, &c, &d) && a <= x1 && c >= x0 && b <= y1 && d >= y0)
		return true;
	return m->x >= x0 && m->x <= x1 && m->y - 15 >= y0 && m->y - 15 <= y1;
}

// ---------------------------------------------------------------------------

bool toadsInit(const Room *room)
{
	originX = room->origin_x;
	originY = room->origin_y;
	toadCount = 0;
	toadMessage = "";
	tmAlpha = tmBzAlpha = 0;
	tmNum = 0;
	tmLast = NULL;
	shown[0] = 0;
	toaddisp1 = toaddisp2 = toaddisp3 = toaddisp8 = toadmove4 = 0;
	toaddisp10 = toaddisp20 = -1;
	henryFree = false;
	for (int i = 0; i < room->entity_count; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind == ENT_STAR_COIN && e->text && strstr(e->text, "StarCoinNum=61"))
			henryFree = gameStarCoinTaken(roomIndex(room), i);
	}
	slingFound = false;
	for (int i = 0; i < room->entity_count && !slingFound; i++) {
		if (room->entities[i].kind == ENT_SLING) {
			slingFound = true;
			slingX = room->entities[i].x - originX;
			slingY = room->entities[i].y - originY;
		}
	}
	for (int i = 0; i < room->entity_count && toadCount < MAX_TOADS; i++) {
		const RoomEntity *e = &room->entities[i];
		if (e->kind != ENT_TOAD)
			continue;
		Toad *t = &toads[toadCount];
		memset(t, 0, sizeof(*t));
		t->x = e->x - originX;
		t->y = e->y - originY;
		t->xscale = 1;
		t->mood = SMILE;
		t->standnext = true;
		t->alpha = 100;
		if (e->m[0] || e->m[1] || e->m[2] || e->m[3])
			t->angle = atan2f(e->m[1], e->m[0]);
		if (!setup(t, room->id, t->x, t->y))
			continue;
		t->baseY = t->y;
		t->startMood = t->shownMood = t->mood;
		t->startWalk = t->walk;
		t->phase = 1;
		newBody(t);
		toadCount++;
	}
	if (toadCount && !sheet)
		sheet = C2D_SpriteSheetLoad("romfs:/gfx/toads.t3x");
	if (!textBuf)
		textBuf = C2D_TextBufNew(1024);
	return !toadCount || sheet;
}

void toadsExit(void)
{
	if (sheet)
		C2D_SpriteSheetFree(sheet);
	sheet = NULL;
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	textBuf = NULL;
	toadCount = 0;
}

static bool msgDefined(const Toad *t)
{
	return t->phase >= 1 && t->phase <= t->msgCount && t->msgs[t->phase - 1].text;
}

// MnSta: M1 waits for Z (Eddie's for 6 ticks, then never again), the others start right away
static bool msgStart(Toad *t)
{
	if (t->phase != 1)
		return true;
	if (t->leaving)
		return false; // M4F's M1Sta: false for 10 ticks, then undefined
	if (t->eddie)
		return !t->eddieDone && t->count2++ > 5;
	return t->z == 2;
}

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

static bool messageWritten(void);

// the end of a talk cut short by the Toad himself (C-2-2, C-12): he's gone
static void toadGone(Toad *t, Mario *m)
{
	cameraSetZoom(100);
	game.playpause = false;
	if (m->action == ACT_TALK)
		m->action = ACT_NONE;
	toadMessage = "";
	t->talking = t->action = false;
	t->gone = true;
}

// OEF(): true when the Toad is gone
static bool oefTick(Toad *t, Mario *m)
{
	switch (t->oef) {
	case OEF_FLIP: // count2 > 32: _xscale *= -1
		if (++t->oefCount > 32) {
			t->oefCount = 0;
			t->xscale = -t->xscale;
		}
		break;
	case OEF_FLIP3: // M5F (C-4H): count2 > 16: _xscale *= -1, three times, then OEF = null
		if (++t->oefCount > 16) {
			t->oefCount = 0;
			t->xscale = -t->xscale;
			if (++t->oefFlips >= 3)
				t->oef = OEF_NONE;
		}
		break;
	case OEF_BOB: // floating in the water: _y = Y + sin(sin) * 5
		t->sine += 0.05f;
		t->y = t->baseY + sinf(t->sine) * 5;
		if (++t->oefCount > 32) {
			t->oefCount = 0;
			t->xscale = -t->xscale;
		}
		break;
	case OEF_RANDOM_FLIP: // count2 += random(4) + 2, past 64: _xscale *= -1
		t->oefCount += rand() % 4 + 2;
		if (t->oefCount > 64) {
			t->oefCount = 0;
			t->xscale = -t->xscale;
		}
		break;
	case OEF_RUN_OFF: // _x -= 4 until _x < 100, the camera coming back to 100
		t->x -= 4;
		if (cameraZoomTarget() > 100)
			cameraSetZoom(cameraZoomTarget() - 1);
		if (t->x < 100) {
			toadGone(t, m);
			return true;
		}
		break;
	case OEF_LAB_FADE: // if (_alpha > 0) _alpha -= 2
		if (t->alpha > 0)
			t->alpha -= 2;
		break;
	case OEF_LAB_WALK: // if (_x < 1600) _x += 1 (he's invisible)
		if (t->x < 1600)
			t->x += 1;
		break;
	case OEF_FADE: // _alpha -= 6, CameraZoom -= 6 + 3
		t->alpha -= 6;
		cameraSetZoom(cameraZoomTarget() - 9);
		if (t->alpha <= 0) {
			toadGone(t, m);
			return true;
		}
		break;
	}
	return false;
}

static void toadTick(Toad *t, Mario *m)
{
	float py, sp;
	// the elevator's enterframe: _parent.td1._y = _y - 20 - currentspeedY
	if (t->rideOn && platformsMovingGreen(t->rideX, t->rideY, &py, &sp))
		t->y = t->baseY = py - 20 - sp;
	if (t->count < 32)
		t->count++;
	if (oefTick(t, m))
		return;

	if (!msgDefined(t)) {
		t->phase = 1;
		if (t->talking || t->action) {
			game.playpause = false;
			if (m->action == ACT_TALK)
				m->action = ACT_NONE; // attack = false
		}
		t->mood = t->startMood;
		t->walk = t->startWalk;
		t->talking = false;
		t->action = false;
		if (t->keepWatch) {
			// M3F: M2 is undefined; M2F changed M1
			t->keepWatch = false;
			t->msgCount = 1;
			t->msgs[0] = (Msg){ "<b><i>Eddie: </i></b> I'll keep watch over the Shine Sprite Orb as you go retrieve more of the Shine Sprites....",
			                    TALK, -1, HOOK_NONE };
		}
	}
	// M4F's M1Sta: count2++ > 10, then this._y = 500 (out of sight)
	if (t->leaving && !t->talking && ++t->leaveCount > 10)
		t->gone = true;

	bool ground = !m->air || m->inWater; // Char.air == false || Char.Water == true
	t->bzAim = !t->silent && hitTestF(t, m) && !game.playpause && ground && m->action == ACT_NONE ? 100 : 0;

	t->z = keyZ ? (t->z == 0 ? 2 : 1) : 0;

	bool wasWalk = t->walk;
	if (msgStart(t) && !t->action && !toadMessage[0] &&
	    ((!game.playpause && (t->bzAlpha >= 98 || !t->standnext)) || t->phase != 1)) {
		const Msg *msg = &t->msgs[t->phase - 1];
		if (msg->hook == HOOK_LAB_END) {
			// M9F: CameraZoom = 100, ToadMessage = "", playpause = false, attack = false,
			// removeMovieClip()
			toadGone(t, m);
			return;
		}
		toadMessage = tr(msg->text);
		t->talking = true;
		t->mood = msg->mood;
		if (msg->walk >= 0)
			t->walk = msg->walk;
		if (msg->hook == HOOK_MARIO_YES)
			marioTalkGoto(m, 37); // charClip.frame.gotoAndPlay("yes")
		else if (msg->hook == HOOK_MARIO_STAND)
			marioTalkGoto(m, 0);
		else if (msg->hook == HOOK_EDDIE)
			t->eddieDone = true; // M1Sta now returns false
		else if (msg->hook == HOOK_EDDIE_SLING) {
			t->eddie = false;    // M1Sta = BP()
			t->camSling = true;
		} else if (msg->hook == HOOK_EDDIE_LEAVE) {
			t->camSling = false;
			t->leaving = true;
		} else if (msg->hook == HOOK_EDDIE_WATCH) {
			t->eddie = false;
			t->keepWatch = true;
		} else if (msg->hook == HOOK_RETURNSTAR)
			marioTalkGoto(m, 59); // charClip.frame.gotoAndPlay("returnstar")
		else if (msg->hook == HOOK_FLIP)
			t->xscale = -t->xscale;
		else if (msg->hook == HOOK_FACE_LEFT)
			t->xscale = -1;
		else if (msg->hook == HOOK_FACE_RIGHT)
			t->xscale = 1;
		else if (msg->hook == HOOK_MARIO_NO)
			marioTalkGoto(m, 20);
		else if (msg->hook == HOOK_MARIO_NOO)
			marioTalkGoto(m, 52);
		else if (msg->hook == HOOK_MARIO_TALK)
			marioTalkGoto(m, 3);
		else if (msg->hook == HOOK_FLIP4) {
			t->xscale = -t->xscale;
			t->oef = OEF_FLIP3;
			t->oefCount = t->oefFlips = 0;
		} else if (msg->hook == HOOK_GO_AWAY) {
			marioTalkGoto(m, 0);
			t->xscale = -t->xscale;
			t->mood = t->startMood = MAD;
			t->msgs[0] = (Msg){ "......Go Away!!", MAD, -1, HOOK_NONE };
			t->msgs[1].text = NULL;
		}
		else if (msg->hook == HOOK_RUN_OFF)
			t->oef = OEF_RUN_OFF;
		else if (msg->hook == HOOK_TELEPORT)
			t->oef = OEF_FADE;
		else if (msg->hook == HOOK_LAB_FADE) {
			marioTalkGoto(m, 3); // charClip.frame.gotoAndPlay("talk")
			t->oef = OEF_LAB_FADE;
		} else if (msg->hook == HOOK_LAB_HIDE || msg->hook == HOOK_LAB_HIDE2) {
			if (msg->hook == HOOK_LAB_HIDE) {
				marioTalkGoto(m, 0); // gotoAndPlay(1)
				t->x += 70;
			}
			t->hidden = true;    // _visible = false
			t->oef = OEF_LAB_WALK;
		} else if (msg->hook == HOOK_LAB_PLATFORM) {
			platformsBackFrame(4); // _root.Course.BackGFX.gotoAndStop(4)
			t->oef = OEF_NONE;
			t->x = 1535;
			t->y = t->baseY = 920;
		}
		else if (msg->hook == HOOK_THANK_YOU) {
			t->mood = t->startMood = HAPPY;
			t->msgs[0] = (Msg){ "Thank You!", HAPPY, 1, HOOK_NONE };
			t->msgs[1].text = NULL;
		}
		t->action = true;
		marioStartTalk(m);
		game.playpause = true;
		if (t->phase == 1) {
			// Mario and the Toad face each other
			t->xscale = m->x > t->x ? 1 : -1;
			m->facing = t->xscale;
		}
	} else if (t->z == 2 && messageWritten() && t->action && t->oef != OEF_RUN_OFF) {
		// (M8End of C-2-2's Toad: only once he's past _x 100, but by then he's gone)
		t->action = false;
		toadMessage = "";
		if (t->saveAfter && t->phase == t->saveAfter) {
			t->saveAfter = 0;
			game.askSave = true;
		}
		t->phase++;
	}

	if (t->talking) {
		// Mario is pushed out of the Toad
		float x0, y0, x1, y1;
		bodyBox(t, &x0, &y0, &x1, &y1);
		float a, b, c, d;
		bool body = marioBodyBox(m, &a, &b, &c, &d) && a <= x1 && c >= x0 && b <= y1 && d >= y0;
		bool point = m->x >= x0 && m->x <= x1 && m->y - 15 >= y0 && m->y - 15 <= y1;
		if (body || point)
			m->x += m->x > t->x ? 2 : -2;
		if (cameraZoomTarget() < 150) {
			cameraSetZoom(cameraZoomTarget() + 3);
			t->camerazoom = true;
		} else {
			cameraSetZoom(fminf(cameraZoomTarget() + 3, 150));
		}
	} else if (t->camerazoom) {
		if (cameraZoomTarget() > 100) {
			cameraSetZoom(cameraZoomTarget() - 3);
		} else {
			cameraSetZoom(100);
			t->camerazoom = false;
		}
	}

	if (t->walk != wasWalk)
		newBody(t);
	else {
		bodyTick(t);
		headTick(t);
	}
	if (t->shownMood != t->mood)
		t->headFrame = changeFrame(t->headFrame, t->mood);
	t->shownMood = t->mood;

	// OEF2: the walking Toads
	if (t->oef2) {
		t->x += t->speed;
		if (t->oef2 == 2)
			t->y -= t->speed;
		if (++t->count2 > (t->oef2 == 1 ? 60 : 32)) {
			t->count2 = 0;
			t->speed = -t->speed;
		}
		t->xscale = t->speed > 0 ? 1 : -1; // _xscale = speed*50
	}

	// "Toad Button Z": _alpha += (aa - _alpha) / 4, its timeline loops on frames 1-50
	t->bzAlpha += (t->bzAim - t->bzAlpha) / 4;
	t->bzFrame = t->bzFrame >= 50 ? 1 : t->bzFrame + 1;
}

// "Toad Message Clip": fades in while there's a message, then writes it two letters a tick
static bool messageWritten(void)
{
	return tmNum >= (int)strlen(shown) && tmLast == toadMessage && tmBzAlpha >= 98;
}

static void messageTick(void)
{
	tmFrame = (tmFrame + 1) % TOAD_MZ_FRAMES;
	tmAlpha += ((toadMessage[0] ? 100 : 0) - tmAlpha) / 4;
	bool full = false;
	if (tmAlpha > 98) {
		if (tmLast != toadMessage) {
			plainText(toadMessage, shown, sizeof(shown));
			tmNum = 0;
		}
		int len = strlen(shown);
		for (int i = 0; i < 2 && tmNum < len; i++)
			tmNum++;
		if (keyZ)
			tmNum = len;
		full = tmNum >= len;
		tmLast = toadMessage;
	} else if (tmAlpha <= 2) {
		tmNum = 0;
	}
	tmBzAlpha += ((full ? 100 : 0) - tmBzAlpha) / 2;
}

void toadsUpdate(Mario *m, const MarioInput *in)
{
	tick++;
	keyZ = in->pound;
	for (int i = 0; i < toadCount; i++)
		if (!toads[i].gone)
			toadTick(&toads[i], m);
	messageTick();
}

bool toadsCamera(float *x, float *y)
{
	for (int i = 0; i < toadCount; i++) {
		if (toads[i].talking) {
			*x = toads[i].x;
			*y = toads[i].y;
			if (toads[i].camSling && slingFound) {
				*x = slingX;
				*y = slingY;
			}
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// Drawing

static void drawImageTurned(int idx, float x, float y, float sx, float sy, float alpha, float angle);

static void drawImage(int idx, float x, float y, float sx, float sy, float alpha)
{
	drawImageTurned(idx, x, y, sx, sy, alpha, 0);
}

static void drawImageTurned(int idx, float x, float y, float sx, float sy, float alpha, float angle)
{
	const ObjectFrame *of = &toad_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(sheet, of->f.image);
	float w = of->w * fabsf(sx), h = of->h * fabsf(sy);
	float cx = -of->f.x * fabsf(sx), cy = -of->f.y * fabsf(sy);
	if (sx < 0)
		cx = w - cx;
	C2D_DrawParams p = { { x, y, sx < 0 ? -w : w, h }, { cx, cy }, 0.5f, angle };
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImage(img, &p, alpha < 1 ? &tint : NULL);
}

void toadsDraw(float camX, float camY)
{
	if (!sheet)
		return;
	for (int i = 0; i < toadCount; i++) {
		const Toad *t = &toads[i];
		float x = floorf(t->x + originX - camX), y = floorf(t->y + originY - camY);
		if (t->gone || t->hidden || viewOutside(x, y, 60, 60, 60, 40))
			continue;
		int body, head;
		float bx, by, hx, hy;
		bool behind;
		parts(t, &body, &bx, &by, &head, &hx, &hy, &behind);
		float s = t->xscale, al = fminf(t->alpha / 100, 1), ca = cosf(t->angle), sa = sinf(t->angle);
		// a point of the Toad, from his origin, in the room (turned with him)
#define PX(u, v) (x + ca * (u) - sa * (v))
#define PY(u, v) (y + sa * (u) + ca * (v))
		if (behind)
			drawImageTurned(head, PX(hx * s, hy), PY(hx * s, hy), s, 1, al, t->angle);
		drawImageTurned(body, PX(bx * s, by), PY(bx * s, by), s, 1, al, t->angle);
		if (!behind)
			drawImageTurned(head, PX(hx * s, hy), PY(hx * s, hy), s, 1, al, t->angle);
		if (t->bzAlpha > 1) {
			float a = t->bzAlpha / 100, zx = PX(21.8f * s, -31.8f), zy = PY(21.8f * s, -31.8f);
			drawImageTurned(TOAD_Z_TAIL, zx, zy, s, 1, a, t->angle);
			if (t->bzFrame >= 1)
				drawImageTurned(toad_z[t->bzFrame >= 25][s < 0], zx, zy, 1, 1, a, t->angle);
		}
#undef PX
#undef PY
	}
}

static void drawText(const char *str, float x, float y, float alpha)
{
	C2D_Text text;
	C2D_TextParse(&text, textBuf, tr(str));
	C2D_TextOptimize(&text);
	// Arial bold 15, #FFFFB3, with a black glow
	float k = 15 * PT * SCALE, wrap = 286.9f * SCALE;
	u8 a = (u8)(alpha * 255);
	u32 black = C2D_Color32(0, 0, 0, a);
	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
			if (dx || dy)
				C2D_DrawText(&text, C2D_WithColor | C2D_WordWrap, x + dx, y + dy, 0.5f, k, k, black, wrap);
	C2D_DrawText(&text, C2D_WithColor | C2D_WordWrap, x, y, 0.5f, k, k, C2D_Color32(255, 255, 179, a), wrap);
}

void toadsDrawMessage(void)
{
	if (!sheet || tmAlpha < 1)
		return;
	C2D_TextBufClear(textBuf);
	float a = fminf(tmAlpha / 100, 1);
	// tm is at (246, 259) on the 450x300 screen
	float x = 200 + (246 - 225) * SCALE, y = 120 + (259 - 150) * SCALE;
	drawImage(TOAD_BOX, x, y, SCALE, SCALE, a);
	if (tmBzAlpha > 1)
		drawImage(toad_mz[tmFrame], x + 143.45f * SCALE, y + 1 * SCALE, 1.5f * SCALE, 1.5f * SCALE, a * tmBzAlpha / 100);
	if (tmNum <= 0)
		return;
	// txt2: a 286.9 x 57.85 field at (-143.45, -28.9); short messages start on the second line
	char str[404];
	int len = strlen(shown);
	int n = langCut(shown, tmNum < len ? tmNum : len);
	int pre = len < 40 ? 1 : 0;
	if (pre)
		str[0] = '\n';
	memcpy(str + pre, shown, n);
	str[pre + n] = 0;
	drawText(str, x + (-143.45f + 2) * SCALE, y + (-28.9f + 2) * SCALE, a);
}
