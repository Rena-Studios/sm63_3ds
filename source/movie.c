// The story's movies, played like the original's timelines: each frame lists
// the pieces to draw with their matrices (tools/export_anim.py). Pieces are cut
// into tiles, finer where the camera comes close; tiles off the screen are skipped.
//
// "Intro Movie 2" is played in chapters, one film each: the airship (its first
// 408 frames), then the "Course" clips of scenes 2, 3 and 4, seen through their
// StageCam. Their scripts (messages that wait for Z, sounds, quakes) come with
// the films; the music is set here.
//
// "9-08 Cinema Clip" (C-11 to 9-08): its "Course" (Kamek on his tower) seen
// through its StageCam, under the "transition from up" of its first 16 frames.
//
// "Bowser Battle 3 Cinema" (8-15 to 8-16) and "Bowser Battle 3 Cinema End"
// (8-16 to BC-1) are made the same way, in front of the "Space Far BG": the
// "transition from up" on their first 10 frames, no Skip button, and the
// camera shakes while RumbleNum is above 0.
//
// "Bowser Battle 2 Cinema" (8-E5-4, Bowser beaten) the same way, in two films:
// its "Scene 1 Stuff" changes the backgrounds of the timeline around it as it
// goes (the films carry them), and its Skip button goes to "Scene2" (the second
// film). There the Skip function calls this.gotoAndPlay("end") on the timeline
// around, which has no "end": the button does nothing. Frame 733 sets BowserKey2
// and shows the "SaveMessage"; the end goes back to the castle grounds.

#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "log.h"
#include "lang.h"
#include "readahead.h"
#include "controls.h"
#include "movie.h"
#include "anim.h"
#include "intro_anim.h"
#include "m2air_anim.h"
#include "m2party_anim.h"
#include "m2orb_anim.h"
#include "m2eddie_anim.h"
#include "kamekfilm_anim.h"
#include "bowser3film_anim.h"
#include "endingfilm_anim.h"
#include "bowser2a_anim.h"
#include "bowser2b_anim.h"
#include "credits1_anim.h"
#include "credits2_anim.h"
#include "credits3_anim.h"
#include "credits4_anim.h"
#include "creditstext_anim.h"
#include "disclaimer_anim.h"
#include "credits.h"
#include "cinema_sprites.h"
#include "music.h"
#include "sfx.h"
#include "world.h"
#include "game.h"

#define TILE_TEXELS 126
#define TILES_PER_SHEET 64
#define MAX_SHEETS 24
// a movie with more sheets than that loads them as it gets to them (the credits' names)
#define MAX_LOADED 10
#define STREAM_AHEAD 48

#define HOLD_LEN 64
typedef struct {
	const char *name;
	int sheets, frames, pieces;
	const AnimTile *tiles;
	const unsigned short *pieceTiles;
	int partCount;                    // its parts: romfs:/film/<name>_parts.bin
	const unsigned short *frameParts;
	const AnimEvent *events;          // NULL: none
	const unsigned char *pieceCourse; // pieces the quakes move
	const unsigned char *dark;        // the camera's brightness, NULL: none
	const unsigned int *tint;         // the camera's colour (0xAABBGGRR), NULL: dark only
	const float *ray;                 // "5-1 Lava FG Ray" drawn after a piece (drawRay), NULL: none
	// the frames where the film stops (0xffff after the last): its movie clips play
	// on there, in loops of HOLD_LEN frames (romfs:/film/<name>_holds.bin,
	// tools/export_holds.py)
	const unsigned short *holds;
	const unsigned int *holdFirst;
	const unsigned short (*holdFrames)[HOLD_LEN + 1];
} MovieData;

#define TILED(n, N) #n, N##_SHEETS, N##_FRAMES, N##_PIECES, n##_tiles, n##_piece_tiles, N##_PARTS, n##_frames
#define HOLDS(n, N) n##_holds, n##_hold_first, n##_hold_frames
static const MovieData intro = { TILED(intro, INTRO), NULL, NULL, NULL };
static const MovieData intro2[] = {
	{ TILED(m2air, M2AIR), m2air_events, m2air_piece_course, NULL },
	{ TILED(m2party, M2PARTY), m2party_events, m2party_piece_course, m2party_dark },
	{ TILED(m2orb, M2ORB), m2orb_events, m2orb_piece_course, m2orb_dark },
	{ TILED(m2eddie, M2EDDIE), m2eddie_events, m2eddie_piece_course, m2eddie_dark },
};
#define INTRO2_CHAPTERS 4
static const MovieData kamekfilm = { TILED(kamekfilm, KAMEKFILM), kamekfilm_events, kamekfilm_piece_course, kamekfilm_dark,
                                     NULL, NULL, HOLDS(kamekfilm, KAMEKFILM) };
// "9-08 Cinema Clip": "transition from up" on frames 0-15, the music on frame 16
#define KAMEK_TRANSITION 16
#define KAMEK_MUSIC 16
static const MovieData bowser3film = { TILED(bowser3film, BOWSER3FILM), bowser3film_events, bowser3film_piece_course, bowser3film_dark,
                                       NULL, NULL, HOLDS(bowser3film, BOWSER3FILM) };
static const MovieData endingfilm = { TILED(endingfilm, ENDINGFILM), endingfilm_events, endingfilm_piece_course, endingfilm_dark, endingfilm_tint,
                                      NULL, HOLDS(endingfilm, ENDINGFILM) };
static const MovieData bowser2Films[] = {
	{ TILED(bowser2a, BOWSER2A), bowser2a_events, bowser2a_piece_course, bowser2a_dark, NULL, NULL, HOLDS(bowser2a, BOWSER2A) },
	{ TILED(bowser2b, BOWSER2B), bowser2b_events, bowser2b_piece_course, bowser2b_dark, NULL, NULL, HOLDS(bowser2b, BOWSER2B) },
};
// the second film starts at frame 626 of "Scene 1 Stuff"; "Scene2" is 627
#define BOWSER2_SPLIT 626
#define BOWSER2_SAVE (733 - BOWSER2_SPLIT)
// "Star In" over its first frames
#define BOWSER2_STAR_IN 11
static bool saveAsked, saveWait;
// their "transition from up": frames 0-9 of the film around the Course
#define BOWSER_TRANSITION 10
#define MUSIC_BOWSER_BATTLE2_INTRO "romfs:/music/super_mario_galaxy_bowser_battle_2_intro.ogg"
#define MUSIC_BOWSER_BATTLE2 "romfs:/music/super_mario_galaxy_bowser_battle_2_repeat.ogg"
#define MUSIC_BOWSER_BATTLE_INTRO "romfs:/music/super_mario_galaxy_bowser_battle_intro.ogg"
#define MUSIC_BOWSER_BATTLE "romfs:/music/super_mario_galaxy_bowser_battle_repeat.ogg"
// "Credits": "Cinema End Stuff" in two films (its frame 628 changes the backgrounds),
// then the names over the courses (credits.c), then "Cinema End Castle Stuff" and
// "Thanks for playing" (frames 4166-4425 of "Cinema End")
static const MovieData creditsFilms[] = {
	{ TILED(credits1, CREDITS1), credits1_events, credits1_piece_course, credits1_dark, NULL, credits1_ray },
	{ TILED(credits2, CREDITS2), credits2_events, credits2_piece_course, credits2_dark },
	{ TILED(credits3, CREDITS3), credits3_events, credits3_piece_course, credits3_dark },
	{ TILED(credits4, CREDITS4), credits4_events, credits4_piece_course, NULL },
};
static const MovieData creditstext = { TILED(creditstext, CREDITSTEXT), NULL, NULL, NULL };
#define MUSIC_ENDING_THEME "romfs:/music/super_mario_64_ending_theme.ogg"
// "Cinema End Stuff": StopBGsong() on frame 346, the ending theme from frame 949
// (credits2's 321), played once
#define CREDITS1_MUSIC_STOP 346
#define CREDITS2_MUSIC 321
// "Cinema End", frames 4141-4164: "Cinema End Castle Fadeout" over the castle (port: black fading out)
#define CASTLE_FADE 24

// "Preloader (after) Disclaimers" (the root's frame 5): its frame 63 stops and its
// onEnterFrame plays on once count > 32*2 (frame 63 is seen 66 frames), the logo's
// sound ("RI 1", a stream) starts on frame 157, frame 340 does _root.nextFrame()
// ("Title"); no Skip button
static const MovieData disclaimer = { TILED(disclaimer, DISCLAIMER), NULL, NULL, NULL };
#define DISCLAIMER_WAIT 63
#define DISCLAIMER_WAIT_TICKS 66
#define DISCLAIMER_LOGO 157
#define MUSIC_RUNOUW_LOGO "romfs:/music/runouw_logo.ogg"
static int disclaimerHold;

// "Intro Movie": the Skip button goes to "Scene2" (frame 9) on the first frames,
// then to "end" (frame 1048); the music starts on frame 62
#define INTRO_SCENE2 9
#define INTRO_END 1048
#define INTRO_MUSIC 62
#define MUSIC_INTRO_MOVIE "romfs:/music/intro_movie.ogg"

static const MovieData *cur;
// v1.1: the film's parts, read when it starts (the films' were 4.9 MB of tables
// in the code, kept in memory the whole game)
static AnimPart *parts;
_Static_assert(sizeof(AnimPart) == 32, "romfs:/film/*_parts.bin are 32 bytes a part");
static Movie which;
static int chapter;
static C2D_SpriteSheet sheets[MAX_SHEETS];
static Tex3DS_SubTexture *subs;
static C2D_Image *images;
static int frame;
static const AnimEvent *ev;  // next event
static bool waiting;         // stop(): until Z
static int holdTick;         // ticks the film has waited on this frame (its clips play on)
static AnimPart *holdParts;  // the loop of stop number holdIn
static int holdIn = -1;
static bool over;
static float quakeX, quakeY, rumble, volStep;
static float rumbleNum;      // _root.RumbleNum
static int msgCount;         // the count of a message that goes on by itself
static bool stream;          // sheets loaded as the movie gets to them
static short *slots;         // the texture square of each tile, -1: all black
static short sheetFirst[MAX_SHEETS + 1]; // the first tile of each sheet
static bool sheetWanted[MAX_SHEETS];

// "Cinema Message Clip (Press Z)"
static C2D_SpriteSheet boxSheet;
static C2D_TextBuf textBuf;
static const AnimEvent *msg; // _root.CinemaMessage, NULL: ""
static const AnimEvent *msgLast;
static int msgBox = 1, msgNum, msgFrame;
static float msgX = -1; // where the clip is in the movie
static float msgAlpha, bzAlpha;
static bool msgFinished;

static void loadClose(void)
{
	for (int k = 0; k < MAX_SHEETS; k++) {
		if (sheets[k])
			C2D_SpriteSheetFree(sheets[k]);
		sheets[k] = NULL;
	}
	free(subs);
	free(images);
	free(slots);
	free(parts);
	free(holdParts);
	parts = NULL;
	holdParts = NULL;
	holdIn = -1;
	subs = NULL;
	images = NULL;
	slots = NULL;
}

static void sheetPath(int k, char *path, size_t len)
{
	snprintf(path, len, "romfs:/gfx/%s%d.t3x", cur->name, k);
}

// sheet k is loaded: the images of its tiles (without their border of 1 texel)
static bool sheetLoad(int k)
{
	char path[64];
	sheetPath(k, path, sizeof path);
	sheets[k] = C2D_SpriteSheetLoad(path);
	if (!sheets[k])
		return false;
	C2D_Image whole = C2D_SpriteSheetGetImage(sheets[k], 0);
	const Tex3DS_SubTexture *w = whole.subtex;
	float tw = whole.tex->width, th = whole.tex->height;
	for (int i = sheetFirst[k]; i < sheetFirst[k + 1]; i++) {
		if (slots[i] < 0)
			continue;
		int s = slots[i] % TILES_PER_SHEET;
		float x0 = (s % 8) * 128 + 1, y0 = (s / 8) * 128 + 1;
		subs[i] = (Tex3DS_SubTexture){
			TILE_TEXELS, TILE_TEXELS,
			w->left + (w->right - w->left) * x0 / tw,
			w->top + (w->bottom - w->top) * y0 / th,
			w->left + (w->right - w->left) * (x0 + TILE_TEXELS) / tw,
			w->top + (w->bottom - w->top) * (y0 + TILE_TEXELS) / th,
		};
		images[i] = (C2D_Image){ whole.tex, &subs[i] };
	}
	return true;
}

static void sheetFree(int k)
{
	C2D_SpriteSheetFree(sheets[k]);
	sheets[k] = NULL;
	for (int i = sheetFirst[k]; i < sheetFirst[k + 1]; i++)
		images[i].tex = NULL;
}

// the loop of the stop the film waits on, read when it gets there (a few dozen KB;
// all of them would take up to 2.6 MB). None: the film's frame stays, as it is.
static void holdLoad(void)
{
	if (!cur->holds)
		return;
	int k = 0;
	while (cur->holds[k] != 0xffff && cur->holds[k] != frame)
		k++;
	if (cur->holds[k] == 0xffff || k == holdIn)
		return;
	free(holdParts);
	holdIn = -1;
	size_t n = cur->holdFrames[k][HOLD_LEN];
	holdParts = malloc(n ? n * sizeof(AnimPart) : 1);
	if (!holdParts)
		return;
	char path[64];
	snprintf(path, sizeof path, "romfs:/film/%s_holds.bin", cur->name);
	FILE *f = fopen(path, "rb");
	if (!f)
		return;
	if (!fseek(f, (long)(cur->holdFirst[k] * sizeof(AnimPart)), SEEK_SET) &&
	    fread(holdParts, sizeof(AnimPart), n, f) == n)
		holdIn = k;
	fclose(f);
}

// a streamed movie: the sheets of the next STREAM_AHEAD frames are there, the others freed.
// v1.0.0: readahead.c reads them ahead; one that isn't needed on the next
// STREAM_NOW frames only becomes a texture once it's ready, one a frame
#define STREAM_NOW 2
static void streamSheets(void)
{
	if (!stream || !cur)
		return;
	static bool sheetNow[MAX_SHEETS];
	// where more sheets than MAX_LOADED show up in the frames ahead, look less far:
	// a later frame's sheet must not take the place of one needed now
	for (int ahead = STREAM_AHEAD, count = MAX_LOADED + 1; count > MAX_LOADED && ahead >= STREAM_NOW; ahead /= 2) {
		memset(sheetWanted, 0, sizeof(sheetWanted));
		memset(sheetNow, 0, sizeof(sheetNow));
		int last = frame + ahead < cur->frames ? frame + ahead : cur->frames - 1;
		for (int f = frame; f <= last; f++)
			for (int i = cur->frameParts[f]; i < cur->frameParts[f + 1]; i++) {
				int pc = parts[i].piece;
				for (int k = 0; k < cur->sheets; k++)
					if (sheetFirst[k] < cur->pieceTiles[pc + 1] && sheetFirst[k + 1] > cur->pieceTiles[pc]) {
						sheetWanted[k] = true;
						sheetNow[k] |= f < frame + STREAM_NOW;
					}
			}
		count = 0;
		for (int k = 0; k < cur->sheets; k++)
			count += sheetWanted[k];
	}
	// a stop's loop may show tiles its frames around don't
	if (waiting && holdIn >= 0 && cur->holds[holdIn] == frame)
		for (int i = 0; i < cur->holdFrames[holdIn][HOLD_LEN]; i++) {
			int pc = holdParts[i].piece;
			for (int k = 0; k < cur->sheets; k++)
				sheetWanted[k] |= sheetFirst[k] < cur->pieceTiles[pc + 1] && sheetFirst[k + 1] > cur->pieceTiles[pc];
		}
	for (int k = 0; k < cur->sheets; k++)
		if (sheets[k] && !sheetWanted[k])
			sheetFree(k);
	int loaded = 0, took = 0;
	for (int k = 0; k < cur->sheets; k++)
		loaded += sheets[k] != NULL;
	for (int k = 0; k < cur->sheets && loaded < MAX_LOADED; k++) {
		if (!sheetWanted[k] || sheets[k])
			continue;
		if (!sheetNow[k] && aheadRunning()) {
			char path[64];
			sheetPath(k, path, sizeof path);
			aheadWant(path, LOAD_SOON);
			if (took || !aheadReady(path))
				continue;
			took++;
		}
		if (sheetLoad(k))
			loaded++;
	}
}

// v1.0.0: the first sheets of a film (all of a short one) are read ahead before
// it starts, while the room or the film before it still plays: as many as the
// budget of readahead.c holds (a sheet is 1 MB once unpacked)
#define AHEAD_SHEETS 3
static void partsPath(const MovieData *m, char *path, size_t len)
{
	snprintf(path, len, "romfs:/film/%s_parts.bin", m->name);
}

static void wantFirst(const MovieData *m, int prio)
{
	if (m) {
		char path[64];
		partsPath(m, path, sizeof path);
		aheadWant(path, prio);
	}
	for (int k = 0; m && k < m->sheets && k < AHEAD_SHEETS; k++) {
		char path[64];
		snprintf(path, sizeof path, "romfs:/gfx/%s%d.t3x", m->name, k);
		if (!aheadLive(path))
			aheadWant(path, prio);
	}
}

void moviePrefetch(Movie m)
{
	const MovieData *d = NULL;
	switch (m) {
	case MOVIE_INTRO2:      d = &intro2[0]; break;
	case MOVIE_KAMEK:       d = &kamekfilm; break;
	case MOVIE_BOWSER3:     d = &bowser3film; break;
	case MOVIE_ENDING:      d = &endingfilm; break;
	case MOVIE_BOWSER2:     d = &bowser2Films[0]; break;
	case MOVIE_CREDITS:     d = &creditsFilms[0]; break;
	case MOVIE_CREDITS_END: d = &creditsFilms[2]; break;
	default: return;
	}
	if (!aheadLive("romfs:/gfx/cinema.t3x"))
		aheadWant("romfs:/gfx/cinema.t3x", LOAD_SOON);
	wantFirst(d, LOAD_SOON);
}

// the film that comes after this one (its first sheets read ahead near the end)
static const MovieData *nextFilm(void)
{
	if (which == MOVIE_INTRO2 && chapter + 1 < INTRO2_CHAPTERS)
		return &intro2[chapter + 1];
	if ((which == MOVIE_CREDITS || which == MOVIE_CREDITS_END) && (chapter == 0 || chapter == 2))
		return &creditsFilms[chapter + 1];
	if (which == MOVIE_BOWSER2 && chapter == 0)
		return &bowser2Films[1];
	return NULL;
}

// the sounds of the next frames (those loaded only when played) and the next
// film's sheets, read ahead
#define SOUND_AHEAD 96
#define NEXT_AHEAD 64
static void aheadFilm(void)
{
	for (const AnimEvent *e = ev; e && e->type != EV_END && e->frame <= frame + SOUND_AHEAD; e++)
		if (e->type == EV_SOUND)
			sfxPrefetch(e->a, LOAD_SOON);
	const MovieData *next = nextFilm();
	if (cur && next && frame + NEXT_AHEAD >= cur->frames) {
		wantFirst(next, LOAD_SOON);
		for (const AnimEvent *e = next->events; e && e->type != EV_END && e->frame < NEXT_AHEAD; e++)
			if (e->type == EV_SOUND)
				sfxPrefetch(e->a, LOAD_SOON);
	}
}

static bool load(const MovieData *m)
{
	loadClose();
	cur = m;
	frame = 0;
	ev = m->events;
	waiting = false;
	quakeX = quakeY = rumble = volStep = 0;
	rumbleNum = 0;
	msgCount = 0;
	if (m->sheets > MAX_SHEETS || m->frameParts[m->frames] != m->partCount)
		return false;
	char path[64];
	partsPath(m, path, sizeof path);
	size_t want = m->partCount * sizeof(AnimPart), size = 0;
	void *data = NULL;
	if (!aheadTake(path, &data, &size)) {
		FILE *f = fopen(path, "rb");
		data = f ? malloc(want ? want : 1) : NULL;
		size = data ? fread(data, 1, want, f) : 0;
		if (f)
			fclose(f);
	}
	parts = data;
	if (size != want)
		return false;
	stream = m->sheets > MAX_LOADED;
	int n = m->pieceTiles[m->pieces];
	subs = calloc(n ? n : 1, sizeof(*subs));
	images = calloc(n ? n : 1, sizeof(*images));
	slots = malloc((n ? n : 1) * sizeof(*slots));
	if (!subs || !images || !slots)
		return false;
	// the tiles with a texture take the squares of the sheets in order
	int sq = 0;
	for (int k = 0; k <= MAX_SHEETS; k++)
		sheetFirst[k] = n;
	for (int i = 0; i < n; i++) {
		if (m->tiles[i].size < 0) {
			slots[i] = -1;
			continue;
		}
		slots[i] = sq;
		if (sq % TILES_PER_SHEET == 0 && sq / TILES_PER_SHEET < m->sheets)
			sheetFirst[sq / TILES_PER_SHEET] = i;
		sq++;
	}
	// a black tile before a sheet's first textured one goes with the sheet before
	for (int k = m->sheets - 1; k > 0; k--)
		if (sheetFirst[k] > sheetFirst[k + 1])
			sheetFirst[k] = sheetFirst[k + 1];
	if (m->sheets)
		sheetFirst[0] = 0;
	if (stream) {
		streamSheets();
		return true;
	}
	// what wasn't read ahead is unpacked by the threads while this one makes
	// the textures of the others
	for (int k = 0; k < m->sheets; k++) {
		char path[64];
		sheetPath(k, path, sizeof path);
		aheadWant(path, LOAD_NOW);
	}
	for (int k = 0; k < m->sheets; k++)
		if (!sheetLoad(k))
			return false;
	return true;
}

static void music(void);
static void events(void);
static void creditsMusic(void);

static bool startChapter(int c)
{
	chapter = c;
	msg = NULL;
	if (!load(&intro2[c]))
		return false;
	music();
	events();
	return true;
}

bool movieOpen(Movie m)
{
	static const char *const names[] = { "intro", "intro 2", "Kamek", "Bowser 3", "ending", "credits 1",
	                                     "credits' names", "credits 2", "Bowser 2", "disclaimer" };
	logLine("> film: %s", names[m]);
	which = m;
	over = false;
	msg = msgLast = NULL;
	msgAlpha = bzAlpha = 0;
	msgNum = 0;
	msgX = m == MOVIE_INTRO2 ? -1 : 9;
	if (m == MOVIE_DISCLAIMER) {
		chapter = 0;
		disclaimerHold = 0;
		if (!load(&disclaimer)) {
			movieClose();
			return false;
		}
		return true;
	}
	if (m == MOVIE_CREDITS_TEXT) {
		chapter = 0;
		if (!load(&creditstext)) {
			movieClose();
			return false;
		}
		return true;
	}
	if (m == MOVIE_INTRO2 || m == MOVIE_KAMEK || m == MOVIE_BOWSER3 || m == MOVIE_ENDING ||
	    m == MOVIE_CREDITS || m == MOVIE_CREDITS_END || m == MOVIE_BOWSER2) {
		boxSheet = C2D_SpriteSheetLoad("romfs:/gfx/cinema.t3x");
		textBuf = C2D_TextBufNew(1024);
		bool ok = boxSheet && textBuf;
		if (ok && m == MOVIE_KAMEK) {
			chapter = 0;
			ok = load(&kamekfilm);
			// C-11's warp: StopBGsong()
			musicStop();
			events();
		} else if (ok && (m == MOVIE_CREDITS || m == MOVIE_CREDITS_END)) {
			chapter = m == MOVIE_CREDITS ? 0 : 2;
			ok = load(&creditsFilms[chapter]);
			if (ok) {
				creditsMusic();
				events();
			}
		} else if (ok && m == MOVIE_BOWSER2) {
			chapter = 0;
			saveAsked = saveWait = false;
			ok = load(&bowser2Films[0]);
			musicStop(); // frame 0: StopBGsong()
			events();
		} else if (ok && (m == MOVIE_BOWSER3 || m == MOVIE_ENDING)) {
			chapter = 0;
			ok = load(m == MOVIE_BOWSER3 ? &bowser3film : &endingfilm);
			// 8-15's song goes on until frame 135; the Ending's frame 0: StopBGsong()
			if (m == MOVIE_ENDING)
				musicStop();
			events();
		} else if (ok) {
			ok = startChapter(0);
		}
		if (!ok) {
			movieClose();
			return false;
		}
		return true;
	}
	if (!load(&intro)) {
		movieClose();
		return false;
	}
	return true;
}

void movieClose(void)
{
	loadClose();
	if (boxSheet)
		C2D_SpriteSheetFree(boxSheet);
	boxSheet = NULL;
	if (textBuf)
		C2D_TextBufDelete(textBuf);
	textBuf = NULL;
	cur = NULL;
	musicVolume(1);
}

bool movieCanSkip(void)
{
	switch (which) {
	case MOVIE_INTRO: case MOVIE_INTRO2: case MOVIE_KAMEK:
		return true;
	case MOVIE_BOWSER2:
		return chapter == 0;
	default:
		return false;
	}
}

int movieFrame(void)
{
	return frame;
}

void movieSetFrame(int f)
{
	if (cur && f >= 0 && f < cur->frames)
		frame = f;
}

int movieChapter(void)
{
	return chapter;
}

Movie movieCurrent(void)
{
	return which;
}

// the music of "Intro Movie 2", by chapter and frame (bgsong in the scripts)
static void music(void)
{
	int f = frame;
	switch (chapter) {
	case 0:
		if (f == 21) {
			musicVolume(1);
			musicPlay(NULL, MUSIC_DANGER_AHEAD);
		}
		break;
	case 1:
		if (f == 0) {
			musicVolume(1);
			musicPlay(MUSIC_CASTLE_INTRO, MUSIC_CASTLE);
		} else if (f == 520 || f == 1770) {
			volStep = -0.01f; // count -= 1; setVolume(count)
		} else if (f == 527) {
			volStep = 0;
			musicVolume(1);
			musicPlay(MUSIC_AIRSHIP_INTRO, MUSIC_AIRSHIP);
		} else if (f == 1870) {
			volStep = 0;
			musicStop();
		}
		break;
	case 2:
		if (f == 19) {
			volStep = 0;
			musicVolume(1);
			musicPlay(NULL, MUSIC_DANGER_AHEAD);
		} else if (f == 144) {
			volStep = -0.04f;
		} else if (f == 172) {
			// start(109, 1) at volume 0, then it comes up as the camera shakes
			volStep = 0;
			musicVolume(0);
			musicPlayAt(NULL, MUSIC_AIRSHIP, 109);
		} else if (f == 174) {
			volStep = 0.03f;
			rumble = 1;
		} else if (f == 337) {
			volStep = -0.03f;
		} else if (f == 371) {
			musicVolume(0);
			musicPlay(NULL, MUSIC_DANGER_AHEAD);
			volStep = 0.03f;
		} else if (f == 471) {
			volStep = 0;
			musicStop();
		}
		break;
	case 3:
		if (f == 0)
			musicStop();
		break;
	}
}

// the scripts of the frame just reached
static void events(void)
{
	if (!ev)
		return;
	for (; ev->frame == frame; ev++) {
		switch (ev->type) {
		case EV_MSG:
			msg = ev;
			msgBox = ev->box;
			msgCount = 0;
			if (ev->a)
				waiting = true;
			break;
		case EV_STOP:
			waiting = true;
			break;
		case EV_SOUND:
			sfxPlay((Sfx)ev->a);
			break;
		case EV_QUAKE:
			quakeX = ev->a;
			quakeY = ev->b;
			break;
		case EV_RUMBLE:
			rumbleNum = ev->a;
			break;
		case EV_END:
			over = true;
			return;
		}
	}
}

static int msgLength(void)
{
	return msg ? (int)strlen(tr(msg->text)) : 0;
}

// the message box's onEnterFrame
static void messageTick(bool z)
{
	msgFinished = false;
	msgFrame = (msgFrame + 1) % CINEMA_MZ_FRAMES;
	msgAlpha += ((msg ? 100 : 0) - msgAlpha) / 4;
	if (msgAlpha > 98) {
		int len = msgLength();
		if (msgLast != msg)
			msgNum = 0;
		for (int i = 0; i < 2; i++) {
			if (msgNum < len)
				msgNum++;
			else
				msgFinished = true;
		}
		if (z)
			msgNum = len;
		msgLast = msg;
		bzAlpha += ((msgNum >= len ? 100 : 0) - bzAlpha) / 2;
	} else {
		bzAlpha += (0 - bzAlpha) / 2;
		if (msgAlpha <= 2)
			msgNum = 0;
	}
}

static bool introUpdate(u32 down)
{
	// the Skip button
	if (down & KEY_START) {
		if (frame < INTRO_SCENE2) {
			frame = INTRO_SCENE2;
		} else if (frame < INTRO_END) {
			frame = INTRO_END;
			musicStop();
		}
		return true;
	}
	if (frame == INTRO_MUSIC)
		musicPlay(MUSIC_INTRO_MOVIE, NULL);
	if (frame + 1 >= cur->frames)
		return false;
	frame++;
	return true;
}

// the songs of the two Bowser films (bgsong in their scripts), by frame
static void bowserMusic(void)
{
	int f = frame;
	if (which == MOVIE_BOWSER3) {
		if (f == 135 || f == 282) {
			musicStop();
		} else if (f == 140) {
			musicVolume(1);
			musicPlay(NULL, MUSIC_DANGER_AHEAD);
		} else if (f == 284) {
			// SongIntro, SongRepeat = "Super Mario Galaxy Bowser Battle 2", PlayMusicAndIntro()
			musicVolume(1);
			musicPlay(MUSIC_BOWSER_BATTLE2_INTRO, MUSIC_BOWSER_BATTLE2);
			musicSetSong(MUSIC_BOWSER_BATTLE2_INTRO, MUSIC_BOWSER_BATTLE2);
		} else if (f == 332) {
			musicSetSong(MUSIC_BOWSER_BATTLE2, MUSIC_BOWSER_BATTLE2); // SongIntro = "... - Repeat"
		}
		return;
	}
	if (f == 335) {
		musicVolume(1);
		musicPlay(NULL, MUSIC_DANGER_AHEAD);
	} else if (f >= 414 && f < 469) {
		// count = 100, -2.2 a frame: bgsong.setVolume(count)
		musicVolume(fmaxf(100 - 2.2f * (f - 413), 0) / 100);
	} else if (f == 469) {
		musicStop();
		musicVolume(1);
	} else if (f == 507) {
		// SongIntro, SongRepeat = "Super Mario Galaxy Bowser Battle", PlayMusicAndIntro():
		// what ReviveMario() plays again in BC-1 to BC-3
		musicPlay(MUSIC_BOWSER_BATTLE_INTRO, MUSIC_BOWSER_BATTLE);
		musicSetSong(MUSIC_BOWSER_BATTLE_INTRO, MUSIC_BOWSER_BATTLE);
	} else if (f == 1022) {
		musicSetSong(MUSIC_BOWSER_BATTLE, MUSIC_BOWSER_BATTLE); // SongIntro = "... - Repeat"
	}
}

// "Bowser Battle 2 Cinema Scene 1 Stuff"'s songs and its quake of frames 396-592
// (onEnterFrame: QuakeX = random * 8 - 4, QuakeY = random * 4 - 2), then one jolt
// at 593 and at 649 (QuakeX, QuakeY = random * 12 - 6), by frame
static void bowser2Music(void)
{
	int f = frame + (chapter ? BOWSER2_SPLIT : 0);
	if (f == 135) {
		musicVolume(1);
		musicPlay(MUSIC_AIRSHIP_INTRO, MUSIC_AIRSHIP);
	} else if (f >= 396 && f < 593) {
		quakeX = rand() / (RAND_MAX + 1.0f) * 8 - 4;
		quakeY = rand() / (RAND_MAX + 1.0f) * 4 - 2;
	} else if (f == 593) {
		quakeX = rand() / (RAND_MAX + 1.0f) * 12 - 6;
		quakeY = rand() / (RAND_MAX + 1.0f) * 12 - 6;
	} else if (f == 649) {
		musicStop();
		quakeX = rand() / (RAND_MAX + 1.0f) * 12 - 6;
		quakeY = rand() / (RAND_MAX + 1.0f) * 12 - 6;
	} else if (f == 871) {
		musicVolume(1);
		musicPlay(NULL, MUSIC_AIRSHIP);
	} else if (f >= 948 && f < 960) {
		musicVolume(fmaxf(musicGetVolume() - 0.1f, 0));
	} else if (f == 960) {
		musicVolume(1);
		musicPlay(NULL, MUSIC_DANGER_AHEAD);
	} else if (f >= 970 && f < 991) {
		musicVolume(fmaxf(musicGetVolume() - 0.05f, 0));
	} else if (f == 991) {
		musicStop();
		musicVolume(1);
	}
}

bool movieTakeSave(void)
{
	if (!saveAsked || !saveWait || which != MOVIE_BOWSER2)
		return false;
	saveAsked = false;
	return true;
}

void movieSaveDone(void)
{
	saveWait = false;
	waiting = false;
}

// "Cinema End Stuff"'s scripts the films don't carry: RumbleNum (2, then 8/500 more
// each frame; 15 on frame 456, then times 0.97 each frame, times 0.95 from 503, 0
// on 557), the songs
static void creditsMusic(void)
{
	int f = frame;
	if (chapter == 0) {
		if (f < 456)
			rumbleNum = 2 + f * 8 / 500.0f;
		else if (f > 456 && f < 503)
			rumbleNum *= 0.97f;
		else if (f >= 503 && f < 557)
			rumbleNum *= 0.95f;
		if (f == CREDITS1_MUSIC_STOP)
			musicStop();
	} else if (chapter == 1 && f == CREDITS2_MUSIC) {
		// bgsong.attachSound("Super Mario 64 Ending Theme"); start(0, 1)
		musicVolume(1);
		musicPlay(MUSIC_ENDING_THEME, NULL);
		creditsSongStart();
	}
}

// the credits' next film; false: no more
static bool creditsNext(void)
{
	over = false;
	if (chapter != 0 && chapter != 2)
		return false;
	chapter++;
	msg = NULL;
	if (!load(&creditsFilms[chapter])) {
		cprintf("\x1b[31mCould not load a credits film\x1b[0m\n");
		return false;
	}
	creditsMusic();
	events();
	return true;
}

static bool nextChapter(void)
{
	over = false;
	if (chapter + 1 >= INTRO2_CHAPTERS)
		return false;
	if (!startChapter(chapter + 1)) {
		cprintf("\x1b[31mCould not load a movie\x1b[0m\n");
		return false;
	}
	return true;
}

bool movieUpdate(u32 down)
{
	if (which == MOVIE_INTRO)
		return introUpdate(down);

	if (which == MOVIE_DISCLAIMER) {
		if (frame == DISCLAIMER_WAIT && ++disclaimerHold < DISCLAIMER_WAIT_TICKS)
			return true;
		if (frame + 1 >= cur->frames)
			return false;
		frame++;
		if (frame == DISCLAIMER_LOGO) {
			musicVolume(1);
			musicPlay(MUSIC_RUNOUW_LOGO, NULL);
		}
		return true;
	}
	bool z = controlOn(down, CT_POUND); // _root.KeyZ(): L unless changed in Options
	aheadFilm();
	// "9-08 Cinema Clip": Skip goes to "end", StartChar("9-08", ...)
	if (which == MOVIE_KAMEK && (down & KEY_START))
		return false;
	// the Bowser films and the credits have no Skip button
	if (which == MOVIE_BOWSER2) {
		// Skip: "Scene2" (the second film's frame 1); there it does nothing
		if ((down & KEY_START) && chapter == 0) {
			chapter = 1;
			msg = NULL;
			if (!load(&bowser2Films[1]))
				return false;
			frame = 1;
			while (ev && ev->frame < frame)
				ev++;
			events();
			return true;
		}
		down &= ~KEY_START;
	}
	bool bowser = which == MOVIE_BOWSER3 || which == MOVIE_ENDING;
	bool credits = which == MOVIE_CREDITS || which == MOVIE_CREDITS_END;
	if (bowser || credits || which == MOVIE_CREDITS_TEXT)
		down &= ~KEY_START;
	if (which == MOVIE_CREDITS_TEXT)
		return true; // its frame is set by credits.c
	// Skip: scene 2, 3, 4, then the end
	if (down & KEY_START) {
		volStep = 0;
		return nextChapter();
	}
	// the stopped frame's onEnterFrame: Z once the message is written
	if (which == MOVIE_BOWSER2 && chapter == 1 && frame == BOWSER2_SAVE && waiting && !saveWait && !saveAsked) {
		// BowserKey2 = true; stop(); attachMovie("SaveMessage")
		game.bowserKey2 = true;
		saveAsked = saveWait = true;
	}
	if (saveWait) {
	} else if (z && msg && msgFinished) {
		msg = NULL;
		waiting = false;
	} else if (z && waiting && !msg) {
		waiting = false;
	} else if (waiting && msg && msg->a == 2 && msgCount++ > 32 * 3) {
		// count++ > 32*3: the message goes on by itself
		msg = NULL;
		waiting = false;
	}
	messageTick(z);
	holdTick = waiting ? holdTick + 1 : 0;
	if (holdTick == 1)
		holdLoad();

	if (volStep)
		musicVolume(musicGetVolume() + volStep);
	// StageCam's camControl(): a quake swings back and dies out
	if (rumble > 0) {
		quakeX = (rand() % 16 - 8) * rumble;
		quakeY = (rand() % 20 - 10) * rumble;
		rumble -= 0.01f;
	}
	if (rumbleNum > 0) {
		// trumble = round(sqrt(RumbleNum) + 1) * 1.2, Quake = random * trumble - trumble / 2
		float t = roundf(sqrtf(rumbleNum) + 1) * 1.2f;
		quakeX = rand() / (RAND_MAX + 1.0f) * t - t / 2;
		quakeY = rand() / (RAND_MAX + 1.0f) * t - t / 2;
	} else {
		quakeX = -quakeX * 0.7f;
		quakeY = -quakeY * 0.7f;
		if (fabsf(quakeX) < 0.01f)
			quakeX = 0;
		if (fabsf(quakeY) < 0.01f)
			quakeY = 0;
	}

	if (credits) {
		// the castle and "Thanks for playing" keep up with the song (a few frames a
		// tick at most) when the game runs slower than 32 frames a second
		int steps = 1;
		if (which == MOVIE_CREDITS_END) {
			int want = creditsEndTick() - (chapter == 3 ? CREDITS3_FRAMES : 0);
			if (want > frame + 1)
				steps = want - frame < 4 ? want - frame : 4;
		}
		while (steps--) {
			if (over)
				return creditsNext();
			if (waiting)
				return true;
			if (frame + 1 >= cur->frames)
				return creditsNext();
			frame++;
			creditsMusic();
			events();
		}
		return true;
	}
	if (bowser) {
		// the last frame plays the film around the Course on: StartChar(...)
		if (over)
			return false;
		if (waiting)
			return true;
		if (frame + 1 >= cur->frames)
			return false;
		frame++;
		bowserMusic();
		events();
		return true;
	}
	if (which == MOVIE_BOWSER2) {
		if (over)
			return false;
		if (waiting)
			return true;
		if (frame + 1 >= cur->frames) {
			if (chapter)
				return false; // "end": StartChar("Castle", 450, 80, ...)
			chapter = 1;
			msg = NULL;
			if (!load(&bowser2Films[1]))
				return false;
			bowser2Music();
			events();
			return true;
		}
		frame++;
		bowser2Music();
		events();
		return true;
	}
	if (which == MOVIE_KAMEK) {
		if (waiting)
			return true;
		// frame 101 of the Stuff: _parent._parent.play(), the clip goes on to "end"
		if (frame + 1 >= cur->frames)
			return false;
		frame++;
		if (frame == KAMEK_MUSIC)
			musicPlayRoom("9-08"); // Melty Molten Galaxy, intro then repeat
		events();
		return true;
	}
	if (over)
		return nextChapter();
	if (waiting)
		return true;
	if (frame + 1 >= cur->frames)
		return nextChapter();
	frame++;
	music();
	events();
	return true;
}

// the credits' names: the whole 450 x 300 stage on the screen (300 drawn 240 high), its
// texts sit on the black above and below the course; main.c draws the course the same
#define CREDITS_K (240.0f / 300.0f)

// screen point of a movie point (the 450 wide stage drawn 400 wide, the credits' names
// CREDITS_K)
static inline void toScreen(const AnimPart *p, float u, float v, float dx, float dy, float *x, float *y)
{
	float k = which == MOVIE_CREDITS_TEXT ? CREDITS_K : MENU_K;
	*x = 200 + (p->a * u + p->c * v + p->tx + dx) * k;
	*y = 120 + (p->b * u + p->d * v + p->ty + dy) * k;
}

// "5-1 Lava FG Ray" (credits1's Lava layer, over the lava): a band 4568 wide, from
// 50.5 units above its place down to it, red at the bottom, clear at the top (the
// same as lavaland.c). Its frame 0 script: startscale = _yscale + 50, then each
// frame _yscale = startscale + sin(wave) * flux, wave += 0.05; it shows from the
// film's frame 0. ray: piece, xscale, yscale, x, y in that piece's units
static void drawRay(const AnimPart *p, float dx, float dy)
{
	const float *r = cur->ray;
	float start = r[2] * 100 + 50, flux = roundf(start * 0.02f) * 50 * 0.3f;
	float ys = frame ? (start + sinf(frame * 0.05f) * flux) / 100 : r[2];
	float vs[4] = {-0.475f, -1.45f, -18.4f, -49.5f};
	u8 al = (u8)(p->alpha * 255);
	u32 cols[4] = {C2D_Color32(255, 0, 0, al), C2D_Color32(255, 0, 0, al), C2D_Color32(255, 0, 0, (u8)(90 * p->alpha)), C2D_Color32(255, 55, 34, 0)};
	float u0 = r[3] - 2284 * r[1], u1 = r[3] + 2284 * r[1];
	for (int k = 0; k < 3; k++) {
		float v0 = r[4] + vs[k] * ys, v1 = r[4] + vs[k + 1] * ys;
		float ax, ay, bx, by, cx, cy, ex, ey;
		toScreen(p, u0, v0, dx, dy, &ax, &ay);
		toScreen(p, u1, v0, dx, dy, &bx, &by);
		toScreen(p, u0, v1, dx, dy, &cx, &cy);
		toScreen(p, u1, v1, dx, dy, &ex, &ey);
		C2D_DrawTriangle(ax, ay, cols[k], bx, by, cols[k], cx, cy, cols[k + 1], 0.5f);
		C2D_DrawTriangle(bx, by, cols[k], ex, ey, cols[k + 1], cx, cy, cols[k + 1], 0.5f);
	}
}

static void drawBox(int idx, float x, float y, float k, float alpha)
{
	const ObjectFrame *of = &cinema_frames[idx];
	C2D_Image img = C2D_SpriteSheetGetImage(boxSheet, of->f.image);
	C2D_DrawParams p = { { x + of->f.x * k, y + of->f.y * k, of->w * k, of->h * k }, { 0, 0 }, 0.5f, 0 };
	C2D_ImageTint tint;
	C2D_AlphaImageTint(&tint, alpha);
	C2D_DrawImage(img, &p, alpha < 1 ? &tint : NULL);
}

#define PT (0.6f / 16)

static void drawMessage(void)
{
	if (msgAlpha < 1 || !boxSheet)
		return;
	float a = fminf(msgAlpha / 100, 1), k = MENU_K;
	// the clip is at (-1, 101.95) in the movie
	float x = MENU_X(msgX), y = MENU_Y(101.95f);
	drawBox(cinema_box[(msgBox - 1) & 3], x, y, k, a);
	if (bzAlpha > 1)
		drawBox(cinema_mz[msgFrame], x + 143.45f * k, y + 1 * k, 1.5f * k, a * bzAlpha / 100);
	if (msgNum <= 0 || !msgLast)
		return;
	// txt2: a 286.9 x 57.85 field at (-143.45, -28.9); short messages start on the second line
	char str[404];
	const char *full = tr(msgLast->text);
	int len = strlen(full);
	int n = langCut(full, msgNum < len ? msgNum : len);
	int pre = msgLast->b ? 1 : 0;
	if (n > (int)sizeof(str) - 2)
		n = sizeof(str) - 2;
	if (pre)
		str[0] = '\n';
	memcpy(str + pre, full, n);
	str[pre + n] = 0;
	C2D_TextBufClear(textBuf);
	C2D_Text text;
	C2D_TextParse(&text, textBuf, tr(str));
	C2D_TextOptimize(&text);
	// Arial bold 15, white, with a black glow
	float s = 15 * PT * k, wrap = 286.9f * k;
	float tx = x + (-143.45f + 2) * k, ty = y + (-28.9f + 2) * k;
	u8 al = (u8)(a * 255);
	u32 black = C2D_Color32(0, 0, 0, al);
	for (int dx = -1; dx <= 1; dx++)
		for (int dy = -1; dy <= 1; dy++)
			if (dx || dy)
				C2D_DrawText(&text, C2D_WithColor | C2D_WordWrap, tx + dx, ty + dy, 0.5f, s, s, black, wrap);
	C2D_DrawText(&text, C2D_WithColor | C2D_WordWrap, tx, ty, 0.5f, s, s, C2D_Color32(255, 255, 255, al), wrap);
}

// Port: "3DS Port by Renalee5" (and the icon's artist) at the very end of the credits, under "The End",
// fading in after its "?" (frames 74-96 of credits4: "Credits Wutrisngfd") and out
// with the picture (frames 222-256)
#define PORT_CREDIT_IN 100
#define PORT_CREDIT_FADE 22
#define PORT_CREDIT_OUT 222
static void drawPortCredit(void)
{
	if (!textBuf || frame < PORT_CREDIT_IN)
		return;
	float a = fminf(1, (frame - PORT_CREDIT_IN) / (float)PORT_CREDIT_FADE);
	if (frame > PORT_CREDIT_OUT)
		a *= fmaxf(0, 1 - (frame - PORT_CREDIT_OUT) / 34.0f);
	if (a <= 0)
		return;
	C2D_TextBufClear(textBuf);
	// and, under it, the HOME Menu icon's artist
	static const char *const lines[] = { "3DS Port by Renalee5", "3DS Icon by simoncadieux18" };
	float s = 13 * PT * MENU_K;
	for (int i = 0; i < 2; i++) {
		C2D_Text text;
		C2D_TextParse(&text, textBuf, tr(lines[i]));
		C2D_TextOptimize(&text);
		float w;
		C2D_TextGetDimensions(&text, s, s, &w, NULL);
		C2D_DrawText(&text, C2D_WithColor, floorf(200 - w / 2), 160 + i * 16, 0.5f, s, s,
		             C2D_Color32(255, 255, 255, (u8)(a * 230)));
	}
}

void movieDraw(void)
{
	if (!cur)
		return;
	streamSheets();
	// while the film waits on a stop, its loop (the movie clips play on, as in Flash)
	const AnimPart *from = parts;
	int first = cur->frameParts[frame], last = cur->frameParts[frame + 1];
	if (waiting && holdTick > 0 && holdIn >= 0 && cur->holds[holdIn] == frame) {
		const unsigned short *hf = &cur->holdFrames[holdIn][(holdTick - 1) % HOLD_LEN];
		from = holdParts;
		first = hf[0];
		last = hf[1];
	}
	for (int i = first; i < last; i++) {
		const AnimPart *p = &from[i];
		float sx = hypotf(p->a, p->b), det = p->a * p->d - p->b * p->c;
		float sy = sx > 0 ? det / sx : 0;
		float angle = atan2f(p->b, p->a);
		float dx = 0, dy = 0;
		if (cur->pieceCourse && cur->pieceCourse[p->piece]) {
			dx = quakeX;
			dy = quakeY;
		}
		C2D_ImageTint tint, *t = NULL;
		if (p->alpha < 0.999f) {
			C2D_AlphaImageTint(&tint, p->alpha);
			t = &tint;
		}
		for (int k = cur->pieceTiles[p->piece]; k < cur->pieceTiles[p->piece + 1]; k++) {
			const AnimTile *tl = &cur->tiles[k];
			float x0, y0, x1, y1, x2, y2;
			toScreen(p, tl->x, tl->y, dx, dy, &x0, &y0);
			toScreen(p, tl->x + tl->size, tl->y, dx, dy, &x1, &y1);
			toScreen(p, tl->x, tl->y + tl->size, dx, dy, &x2, &y2);
			float x3 = x1 + x2 - x0, y3 = y1 + y2 - y0;
			if (tl->size < 0) { // all black: the square the other way round
				toScreen(p, tl->x - tl->size, tl->y, dx, dy, &x1, &y1);
				toScreen(p, tl->x, tl->y - tl->size, dx, dy, &x2, &y2);
				x3 = x1 + x2 - x0;
				y3 = y1 + y2 - y0;
			}
			if (fmaxf(fmaxf(x0, x1), fmaxf(x2, x3)) < 0 || fminf(fminf(x0, x1), fminf(x2, x3)) > 400 ||
			    fmaxf(fmaxf(y0, y1), fmaxf(y2, y3)) < 0 || fminf(fminf(y0, y1), fminf(y2, y3)) > 240)
				continue;
			if (tl->size < 0) {
				u32 c = C2D_Color32(0, 0, 0, (u8)(p->alpha * 255));
				C2D_DrawTriangle(x0, y0, c, x1, y1, c, x2, y2, c, 0.5f);
				C2D_DrawTriangle(x1, y1, c, x3, y3, c, x2, y2, c, 0.5f);
				continue;
			}
			if (!images[k].tex)
				continue; // a streamed sheet not there yet
			// the size at the scale of toScreen() (MENU_K made the names' tiles 11% too
			// big: each one hid the start of the next, letters went missing)
			float ks = which == MOVIE_CREDITS_TEXT ? CREDITS_K : MENU_K;
			float w = tl->size * sx * ks, h = tl->size * sy * ks;
			C2D_DrawParams dp = {
				{ x0, y0, w, h },
				{ animFlipCenter(w), animFlipCenter(h) }, 0.5f, angle
			};
			C2D_DrawImage(images[k], &dp, t);
		}
		if (cur->ray && p->piece == (int)cur->ray[0])
			drawRay(p, dx, dy);
	}
	// the camera's colour (camColor on the Course and the backgrounds): a tint (the
	// end of Bowser 3: red), a negative brightness darkens the whole picture
	if (cur->tint && (cur->tint[frame] >> 24))
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, cur->tint[frame]);
	else if (cur->dark && cur->dark[frame])
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, cur->dark[frame]));
	if (which == MOVIE_CREDITS_END && chapter == 2 && frame < CASTLE_FADE)
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, (u8)(255 * (1 - frame / (float)CASTLE_FADE))));
	if (which == MOVIE_CREDITS_TEXT) {
		// the stage's sides
		float side = 200 - 225 * CREDITS_K;
		C2D_DrawRectSolid(0, 0, 0.5f, side, 240, C2D_Color32(0, 0, 0, 255));
		C2D_DrawRectSolid(400 - side, 0, 0.5f, side, 240, C2D_Color32(0, 0, 0, 255));
		return;
	}
	drawMessage();
	if (which == MOVIE_CREDITS_END && chapter == 3)
		drawPortCredit();
	if (which == MOVIE_KAMEK && frame < KAMEK_TRANSITION)
		worldDrawTransitionFrame("uptransition2", frame);
	if (which == MOVIE_BOWSER2 && chapter == 0 && frame < BOWSER2_STAR_IN)
		worldDrawIrisFrame("StarIn", frame);
	if ((which == MOVIE_BOWSER3 || which == MOVIE_ENDING) && frame < BOWSER_TRANSITION)
		worldDrawTransitionFrame("uptransition2", frame);
}
