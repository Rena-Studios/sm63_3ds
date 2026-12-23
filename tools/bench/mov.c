// Plays a film of movie.c: M=<Movie> ./mov <ticks> [L every n ticks] ; prints the
// frame reached; SHOTS=<tick,...> draws those ticks to /tmp/mov_<tick>.ppm; LNG=1 to 4: another language (lang.h)
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "hud.h"
#include "movie.h"
#include "lang.h"
#include "objects.h"
#include "shot.h"

int main(int argc, char **argv)
{
	int m = atoi(getenv("M")), n = atoi(argv[1]), every = argc > 2 ? atoi(argv[2]) : 0;
	gameLang = getenv("LNG") ? atoi(getenv("LNG")) : 0;
	gameInit();
	hudInit();
	if (!movieOpen(m)) {
		puts("not opened");
		return 1;
	}
	for (int t = 0; t < n; t++) {
		if (!movieUpdate(every && t % every == every - 1 ? KEY_L | KEY_A : 0)) {
			printf("over at %d\n", t);
			break;
		}
		if (movieTakeSave())
			movieSaveDone();
		if (getenv("FR"))
			printf("t%d c%d f%d\n", t, movieChapter(), movieFrame());
		char k[16], list[256];
		snprintf(k, sizeof k, ",%d,", t);
		snprintf(list, sizeof list, ",%s,", getenv("SHOTS") ? getenv("SHOTS") : "");
		bool shot = strstr(list, k);
		if (shot)
			shotBegin(400, 240, 0);
		movieDraw();
		if (shot) {
			snprintf(list, sizeof list, "/tmp/mov_%d.ppm", t);
			shotEnd(list);
		}
	}
	movieClose();
	return 0;
}
