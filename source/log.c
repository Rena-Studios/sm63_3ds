#include "log.h"

#include <malloc.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <citro2d.h>

#ifndef APP_VERSION
#define APP_VERSION "?"
#endif
#ifndef BUILD_COMMIT
#define BUILD_COMMIT "?"
#endif

#define LOG_DIR "/3ds/sm63_3ds"
#define LOG_FILE LOG_DIR "/crashlog.txt"
#define OLD_FILE LOG_DIR "/crashlog_old.txt"
// past this, the file is put aside when the game starts
#define LOG_MAX (128 * 1024)
#define MAX_ERRORS 60
#define END_LINE "closed normally\n"

static bool on;
static int errors, repeats;
static char lastError[256];

// ---- the file

// several lines in one write (a write takes some tens of ms)
static bool gather;
static char gathered[2560];

// opened and closed each time: nothing is lost if the console is switched off
static void append(const char *s)
{
	if (!on)
		return;
	if (gather) {
		size_t n = strlen(gathered);
		snprintf(gathered + n, sizeof gathered - n, "%s", s);
		return;
	}
	FILE *f = fopen("sdmc:" LOG_FILE, "a");
	if (!f)
		return;
	fputs(s, f);
	fclose(f);
}

static void endRepeats(void)
{
	if (repeats) {
		char s[64];
		snprintf(s, sizeof s, "  (%d more times)\n", repeats);
		append(s);
	}
	repeats = 0;
}

void logLine(const char *fmt, ...)
{
	char s[512];
	va_list a;
	va_start(a, fmt);
	vsnprintf(s, sizeof s - 1, fmt, a);
	va_end(a);
	strcat(s, "\n");
	endRepeats();
	lastError[0] = 0;
	append(s);
}

// ---- memory

extern u32 __ctru_heap_size, __ctru_linear_heap_size;

static float heapFree(void)
{
	struct mallinfo m = mallinfo();
	return ((float)__ctru_heap_size - (float)(size_t)m.uordblks) / 1048576.0f;
}

static float texturesFree(void)
{
	return linearSpaceFree() / 1048576.0f;
}

// the biggest texture that would still fit: the free memory can be in pieces
static float linearLargest(void)
{
	size_t lo = 0, hi = linearSpaceFree();
	for (int i = 0; i < 10 && hi - lo > 16384; i++) {
		size_t mid = lo + (hi - lo + 1) / 2;
		void *p = linearAlloc(mid);
		if (p) {
			linearFree(p);
			lo = mid;
		} else {
			hi = mid;
		}
	}
	return lo / 1048576.0f;
}

void logError(const char *fmt, ...)
{
	char s[256];
	va_list a;
	va_start(a, fmt);
	vsnprintf(s, sizeof s, fmt, a);
	va_end(a);
	size_t n = strcspn(s, "\n");
	s[n] = 0;
	if (!strcmp(s, lastError)) {
		repeats++;
		return;
	}
	if (errors >= MAX_ERRORS)
		return;
	errors++;
	char line[512];
	snprintf(line, sizeof line, "  ERROR %s [free: %.1f MB of textures, %.1f in one piece, %.1f MB of heap]%s\n", s,
	         texturesFree(), linearLargest(), heapFree(), errors == MAX_ERRORS ? " (last one written)" : "");
	endRepeats();
	append(line);
	strcpy(lastError, s);
}

// ---- a place's line

#define WORST 6
#define SLOW_FPS 50

typedef struct {
	float fps, at, x, y;           // at: seconds since the place's start
	float game, draw, gpu, longest; // ms a frame; longest: the longest frame
	int loads;
	float loadMs;
} Second;

static char place[24];
static float placeTime, lowestLinear, lowestHeap, slowestFps;
static float sumGame, sumDraw, sumGpu, longestFrame, placeLoadMs;
static int frames, placeLoads, placeLate, slowSeconds, stalls;
static Second worst[WORST];
static int worstCount;
// the second being counted
static Second now;
static int nowFrames;
static float nowTime;
static int skip; // frames left out: the one that loaded the room is in it

// the frame's own clock: the game's part ends where C3D_FrameBegin() waits
static u64 frameStart, waitStart;

static float msBetween(u64 a, u64 b)
{
	return b > a ? (float)(b - a) / (SYSCLOCK_ARM11 / 1000.0f) : 0;
}

#ifdef __3DS__
bool __real_C3D_FrameBegin(u8 flags);
bool __wrap_C3D_FrameBegin(u8 flags);
bool __wrap_C3D_FrameBegin(u8 flags)
{
	waitStart = svcGetSystemTick();
	return __real_C3D_FrameBegin(flags);
}
#endif

static const char *causeOf(const Second *s)
{
	// 16.7 ms a frame at 60; GPU and CPU work at the same time
	float cpu = s->game + s->draw, spread = s->fps > 0 ? s->loadMs / s->fps : 0;
	if (s->loadMs > 100 && spread * 2 > cpu)
		return "loading";
	if (s->gpu > cpu && s->gpu > 15)
		return "GPU";
	if (s->draw > s->game && cpu > 15)
		return "drawing";
	if (cpu > 15)
		return "game";
	return "other";
}

static void clearPlace(void)
{
	placeTime = sumGame = sumDraw = sumGpu = longestFrame = placeLoadMs = 0;
	frames = placeLoads = placeLate = slowSeconds = stalls = worstCount = nowFrames = 0;
	lowestLinear = lowestHeap = slowestFps = 1000;
	nowTime = 0;
	memset(&now, 0, sizeof now);
	skip = 3;
}

static void writePlace(void)
{
	if (!place[0] || placeTime < 2 || !frames) {
		clearPlace();
		return;
	}
	char s[256 + WORST * 200];
	int n = snprintf(s, sizeof s,
	                 "%s: %.0f s, %.1f fps, slowest %.0f | ms a frame: game %.1f, draw %.1f, GPU %.1f, longest %.0f | "
	                 "%d pictures (%d late, %.0f ms) | lowest free: %.1f MB of textures, %.1f MB of heap\n",
	                 place, placeTime, frames / placeTime, slowestFps < 1000 ? slowestFps : frames / placeTime,
	                 sumGame / frames, sumDraw / frames, sumGpu / frames, longestFrame, placeLoads, placeLate, placeLoadMs,
	                 lowestLinear < 1000 ? lowestLinear : texturesFree(), lowestHeap < 1000 ? lowestHeap : heapFree());
	if (slowSeconds || stalls)
		n += snprintf(s + n, sizeof s - n, "  %d seconds under %d fps, %d stops of a second or more\n", slowSeconds, SLOW_FPS, stalls);
	for (int i = 0; i < worstCount && n < (int)sizeof s; i++) {
		const Second *w = &worst[i];
		n += snprintf(s + n, sizeof s - n,
		              "  slow (%s): %.0f fps after %.0f s, at %.0f, %.0f: game %.1f, draw %.1f, GPU %.1f, longest %.0f, "
		              "%d pictures in %.0f ms\n",
		              causeOf(w), w->fps, w->at, w->x, w->y, w->game, w->draw, w->gpu, w->longest, w->loads, w->loadMs);
	}
	endRepeats();
	append(s);
	clearPlace();
}

static void endSecond(float x, float y)
{
	now.fps = nowFrames / nowTime;
	now.at = placeTime;
	now.x = x;
	now.y = y;
	now.game /= nowFrames;
	now.draw /= nowFrames;
	now.gpu /= nowFrames;
	slowestFps = fminf(slowestFps, now.fps);
	lowestLinear = fminf(lowestLinear, texturesFree());
	if (now.fps < SLOW_FPS) {
		slowSeconds++;
		lowestHeap = fminf(lowestHeap, heapFree());
		// the worst ones are kept, the slowest first
		int i = worstCount < WORST ? worstCount++ : WORST;
		for (; i > 0 && worst[i - 1].fps > now.fps; i--)
			if (i < WORST)
				worst[i] = worst[i - 1];
		if (i < WORST)
			worst[i] = now;
	}
	memset(&now, 0, sizeof now);
	nowFrames = 0;
	nowTime = 0;
}

void logFrame(float seconds, const char *where, float x, float y)
{
	float game = waitStart > frameStart ? msBetween(frameStart, waitStart) : 0;
	frameStart = svcGetSystemTick();
	if (!on)
		return;
	if (strcmp(where, place)) {
		writePlace();
		snprintf(place, sizeof place, "%s", where);
		return;
	}
	if (skip > 0) {
		skip--;
		now.loads = 0;
		now.loadMs = 0;
		return;
	}
	if (seconds >= 1) { // the HOME Menu, the keyboard, or a real stop
		stalls++;
		return;
	}
	float ms = seconds * 1000, draw = C3D_GetProcessingTime(), gpu = C3D_GetDrawingTime();
	frames++;
	nowFrames++;
	placeTime += seconds;
	nowTime += seconds;
	sumGame += game;
	sumDraw += draw;
	sumGpu += gpu;
	now.game += game;
	now.draw += draw;
	now.gpu += gpu;
	now.longest = fmaxf(now.longest, ms);
	longestFrame = fmaxf(longestFrame, ms);
	if (nowTime >= 1)
		endSecond(x, y);
}

void logPicture(const char *path, LogLoad result, float ms, bool ahead, size_t bytes)
{
	if (!on)
		return;
	now.loads++;
	now.loadMs += ms;
	placeLoads++;
	placeLate += !ahead;
	placeLoadMs += ms;
	static const char *const why[] = { "", "no such file", "not enough heap to unpack it", "no room for the texture" };
	if (result != LOG_LOADED)
		logError("%s: %s (%.0f KB)", path, why[result], bytes / 1024.0f);
}

void logRoomLoading(const char *id)
{
	if (!on)
		return;
	gathered[0] = 0;
	gather = true;
	writePlace();
	place[0] = 0;
	logLine("> %s", id);
	gather = false;
	append(gathered);
}

void logRoomLoaded(const char *id, const int ms[4], int missingTiles)
{
	if (!on)
		return;
	logLine("  %s loaded in %d ms (tiles %d, backgrounds %d, masks %d, objects %d), %d tiles missing, free: %.1f MB of textures, %.1f MB of heap",
	        id, ms[0] + ms[1] + ms[2] + ms[3], ms[0], ms[1], ms[2], ms[3], missingTiles, texturesFree(), heapFree());
	snprintf(place, sizeof place, "%s", id);
	clearPlace();
}

// ---- a crash

#ifdef __3DS__

#define CODE_START 0x00100000
#define CODE_END 0x04000000

static u8 crashStack[0x4000] __attribute__((aligned(8)));
static ERRF_ExceptionData crashData;
static char crashText[6144];

// straight to the fs service: stdio could be what crashed, or hold a lock
static void appendRaw(const char *s, u32 n)
{
	Handle f;
	u64 size = 0;
	u32 done;
	if (R_FAILED(FSUSER_OpenFileDirectly(&f, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, LOG_FILE),
	                                     FS_OPEN_WRITE | FS_OPEN_CREATE, 0)))
		return;
	FSFILE_GetSize(f, &size);
	FSFILE_Write(f, &done, size, s, n, FS_WRITE_FLUSH | FS_WRITE_UPDATE_TIME);
	FSFILE_Close(f);
}

static bool isCode(u32 a)
{
	static MemInfo m; // the last region asked about
	if (a < CODE_START || a >= CODE_END)
		return false;
	if (a < m.base_addr || a >= m.base_addr + m.size) {
		PageInfo p;
		if (R_FAILED(svcQueryMemory(&m, &p, a))) {
			m.size = 0;
			return false;
		}
	}
	return (m.perm & MEMPERM_EXECUTE) != 0;
}

// Whole numbers only: printing a float mallocs, and the heap may be what broke
static void __attribute__((noreturn, target("arm"))) crashed(ERRF_ExceptionInfo *e, CpuRegisters *r)
{
	static volatile bool again; // a crash in here, or in two threads: Luma3DS's
	if (again)
		svcBreak(USERBREAK_PANIC);
	again = true;
	static const char *const types[] = { "prefetch abort", "data abort", "undefined instruction", "VFP" };
	char *s = crashText;
	int n = 0;
	const int max = sizeof crashText;
#define ADD(...) do { if (n < max - 1) n += snprintf(s + n, max - n, __VA_ARGS__); } while (0)
	ADD("CRASH in %s: %s, fsr %08lX, far %08lX\n", place[0] ? place : "(loading)",
	    e->type < 4 ? types[e->type] : "?", (unsigned long)e->fsr, (unsigned long)e->far);
	ADD("  version " APP_VERSION " " BUILD_COMMIT ", logInit at %08lX\n", (unsigned long)(u32)logInit);
	ADD("  pc %08lX  lr %08lX  sp %08lX  cpsr %08lX\n", (unsigned long)r->pc, (unsigned long)r->lr,
	    (unsigned long)r->sp, (unsigned long)r->cpsr);
	for (int i = 0; i < 13; i++)
		ADD("%sr%d %08lX%s", i % 7 ? "  " : "  ", i, (unsigned long)r->r[i], i == 6 || i == 12 ? "\n" : "");
	appendRaw(s, n < max ? n : max - 1);

	// the addresses of code on the stack: who called what, near enough
	n = 0;
	MemInfo m;
	PageInfo p;
	u32 sp = r->sp & ~3;
	if (sp && R_SUCCEEDED(svcQueryMemory(&m, &p, sp)) && (m.perm & MEMPERM_READ)) {
		u32 end = m.base_addr + m.size;
		if (end - sp > 0x4000)
			end = sp + 0x4000;
		ADD("  stack:");
		int found = 0;
		for (u32 a = sp; a < end && found < 48; a += 4) {
			u32 v = *(u32 *)a;
			if (isCode(v)) {
				ADD("%s%08lX", found % 8 ? " " : "\n    ", (unsigned long)v);
				found++;
			}
		}
		ADD("\n");
		appendRaw(s, n < max ? n : max - 1);
	}
	n = 0;
	ADD("  free: %lu KB of textures\n", (unsigned long)(linearSpaceFree() / 1024));
	appendRaw(s, n);
#undef ADD
	// Luma3DS's own screen and dump, as without this handler
	svcBreak(USERBREAK_PANIC);
	for (;;)
		svcExitProcess();
}

static aptHookCookie aptCookie;

static void aptEvent(APT_HookType type, void *param)
{
	(void)param;
	// the console is often switched off from there
	if (type == APTHOOK_ONSUSPEND)
		writePlace();
}

static void consoleLine(char *s, size_t n)
{
	static const char *const models[] = { "Old 3DS", "Old 3DS XL", "New 3DS", "Old 2DS", "New 3DS XL", "New 2DS XL" };
	u8 model = 255;
	if (R_SUCCEEDED(cfguInit())) {
		CFGU_GetSystemModel(&model);
		cfguExit();
	}
	s64 luma = 0;
	svcGetSystemInfo(&luma, 0x10000, 0);
	snprintf(s, n, "%s, %s, Luma3DS %d.%d.%d, %.0f MB for the game: %.1f MB of textures, %.1f MB of heap",
	         model < 6 ? models[model] : "?", envIsHomebrew() ? ".3dsx" : ".cia", (int)(luma >> 24 & 0xFF),
	         (int)(luma >> 16 & 0xFF), (int)(luma >> 8 & 0xFF), osGetMemRegionSize(MEMREGION_APPLICATION) / 1048576.0f,
	         __ctru_linear_heap_size / 1048576.0f, __ctru_heap_size / 1048576.0f);
}

#else // the test bench on a PC
static void consoleLine(char *s, size_t n) { snprintf(s, n, "PC"); }
#endif

// ---- a session

// the last session's last line, unless the file was just started
static bool endedNormally(FILE *f, long size)
{
	char end[sizeof END_LINE] = "";
	long n = sizeof END_LINE - 1;
	if (size < n)
		return size == 0;
	fseek(f, -n, SEEK_END);
	return fread(end, 1, n, f) == (size_t)n && !strcmp(end, END_LINE);
}

void logInit(void)
{
	mkdir("sdmc:/3ds", 0777);
	mkdir("sdmc:" LOG_DIR, 0777);
	bool normal = true;
	FILE *f = fopen("sdmc:" LOG_FILE, "rb");
	if (f) {
		fseek(f, 0, SEEK_END);
		long size = ftell(f);
		normal = endedNormally(f, size);
		fclose(f);
		if (size > LOG_MAX) {
			remove("sdmc:" OLD_FILE);
			rename("sdmc:" LOG_FILE, "sdmc:" OLD_FILE);
		}
	}
	on = true;
	clearPlace();
	if (!normal)
		append("(not closed normally: a crash, a freeze, or the console switched off)\n");
	char date[32] = "", console[160];
	time_t t = time(NULL);
	struct tm *tm = localtime(&t);
	if (tm)
		strftime(date, sizeof date, "%Y-%m-%d %H:%M", tm);
	consoleLine(console, sizeof console);
	logLine("\n=== Super Mario 63 3DS " APP_VERSION " " BUILD_COMMIT ", %s\n%s", date, console);
#ifdef __3DS__
	// from the main thread: the other threads too
	threadOnException(crashed, crashStack + sizeof crashStack - 8, &crashData);
	aptHook(&aptCookie, aptEvent, NULL);
#endif
}

void logExit(void)
{
	if (!on)
		return;
	writePlace();
	endRepeats();
	append(END_LINE);
	on = false;
#ifdef __3DS__
	aptUnhook(&aptCookie);
	threadOnException(NULL, NULL, NULL);
#endif
}
