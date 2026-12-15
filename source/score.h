// The screens that ask whether to save: "Highscores Screen" (back in the castle
// with a Shine: the course, the Shine's name, the coins counted up against the
// course's record, then Save / Don't Save / Save & Exit), "Save Message" (after
// Eddie takes the first Shine) and the buttons of "Starcoin Save Message".
#ifndef SCORE_H
#define SCORE_H

#include <3ds.h>
#include <stdbool.h>

// the Save / Don't Save (/ Save & Exit) buttons, as the three screens share them
typedef struct {
	int n;          // 2 or 3
	int frame;      // the screen's frame: the buttons slide in on their keyframes
	int first, gap; // the frame Save starts sliding in; the others follow gap frames apart
	int step1, step2; // frames from one keyframe to the next
	int hl;         // _parent.hl: 0 (undefined) or 1 to n
	int chosen;     // 0, or the button pressed
	float scale[3], txt[3], rot[3], rotspeed[3], scaly[3], alpha[3];
	bool cl[3];
} Choice;

void choiceInit(Choice *c, int n, int first, int gap, int step1, int step2);
// once a frame, at the screen's stop frame: returns the button just pressed, or 0
int choiceUpdate(Choice *c, u32 down, bool active);
void choiceDraw(const Choice *c, float alpha, float dy);

typedef enum { SCORE_OPEN, SCORE_DONE, SCORE_SAVE_EXIT } ScoreResult;

// _root.attachMovie("HighscoresScreen"): level is _root.lastPlayinglevel
void scoreOpenHighscores(int level, int starnum, int coins);
// _root.attachMovie("SaveMessage")
void scoreOpenSave(void);
bool scoreActive(void);
// once a tick
ScoreResult scoreUpdate(u32 down);
void scoreDraw(void);
void scoreExit(void);
// the pictures are loaded again in the language just picked (lang.h)
void scoreReload(void);

// _root["RecordCoin" + level] (kept in highscores.bin, for every file)
int scoreRecord(int level);

#endif
