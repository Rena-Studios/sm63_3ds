// The log (source/log.c) on a PC: run.sh plays three sessions and prints the file
#include "../../source/log.c"
#include <stdlib.h>

u32 __ctru_heap_size = 12 << 20, __ctru_linear_heap_size = 40 << 20;
static u64 ticks;
static float drawMs = 4, gpuMs = 6;
u64 svcGetSystemTick(void) { return ticks; }
u32 linearSpaceFree(void) { return 9 << 20; }
void *linearAlloc(size_t n) { return n < 3 << 20 ? malloc(n) : NULL; }
void linearFree(void *p) { free(p); }
float C3D_GetProcessingTime(void) { return drawMs; }
float C3D_GetDrawingTime(void) { return gpuMs; }

static void advance(float ms) { ticks += ms * (SYSCLOCK_ARM11 / 1000.0f); }

// n frames of ms each, of which gameMs before the frame begins
static void play(const char *where, int n, float ms, float gameMs)
{
	for (int i = 0; i < n; i++) {
		logFrame(ms / 1000, where, 100 + i, -50);
		advance(gameMs);
		waitStart = svcGetSystemTick();
		advance(ms - gameMs);
	}
}

int main(void)
{
	const int ms[4] = { 300, 120, 80, 410 };
	advance(1000);
	logInit();
	play("start", 200, 16.7f, 2);
	play("menus", 300, 16.7f, 2);
	logRoomLoading("8-10");
	logPicture("romfs:/gfx/boxfx.t3x", LOG_NO_HEAP, 12, false, 90000);
	for (int i = 0; i < 5; i++)
		logPicture("romfs:/gfx/boxfx.t3x", LOG_NO_HEAP, 12, false, 90000);
	logRoomLoaded("8-10", ms, 0);
	play("8-10", 600, 16.7f, 5);
	play("8-10", 60, 33.3f, 24); // the game's part
	drawMs = 3, gpuMs = 30;
	play("8-10", 60, 33.3f, 5); // the GPU's
	gpuMs = 6;
	for (int i = 0; i < 40; i++) { // pictures
		logPicture("romfs:/gfx/r8_10_3.t3x", LOG_LOADED, 20, false, 1);
		play("8-10", 1, 40, 5);
	}
	play("8-10", 1, 3000, 5); // the HOME Menu
	play("8-10", 120, 16.7f, 5);
	logRoomLoading("8-11");
	for (int i = 0; i < 100; i++)
		logError("thing %d", i);
	logRoomLoaded("8-11", ms, 2);
	// no logExit(): a crash
	on = false;
	errors = 0;
	logInit();
	play("menus", 150, 16.7f, 2);
	logExit();
	logInit();
	logExit();
	return 0;
}
