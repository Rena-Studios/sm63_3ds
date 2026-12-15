// Files read ahead of time (readahead.h).
//
// Two threads below the main one: one on the other core (the syscore of the
// Old 3DS, under the time limit that music.c asks for; the fourth core of the
// New 3DS), one on the main core, which only gets the time the main thread
// leaves while it waits for the GPU. Up to BUDGET bytes are kept ready in the
// normal heap; the textures themselves are still made on the main thread
// (C2D_SpriteSheetLoadFromMem only copies them), since the linear heap isn't
// safe across threads.

#include <stdlib.h>
#include <string.h>
#include "readahead.h"
#include "lang.h" // langSheetPath: the Spanish atlas, when the game is in Spanish
#include "tinfl.c"
#define ZSTD_STATIC_LINKING_ONLY
#include "zstd/zstd.h"

#ifdef __3DS__
#include <3ds.h>
typedef LightLock Lock;
static void lockInit(Lock *l) { LightLock_Init(l); }
static void lockTake(Lock *l) { LightLock_Lock(l); }
static void lockGive(Lock *l) { LightLock_Unlock(l); }
static void nap(void) { svcSleepThread(1000 * 1000); }
#else // the test bench on a PC
#include <pthread.h>
#include <unistd.h>
typedef pthread_mutex_t Lock;
static void lockInit(Lock *l) { pthread_mutex_init(l, NULL); }
static void lockTake(Lock *l) { pthread_mutex_lock(l); }
static void lockGive(Lock *l) { pthread_mutex_unlock(l); }
static void nap(void) { usleep(1000); }
#endif

#define SLOTS 64
#define PATH_LEN 64
// what may wait in memory: 16 of the rooms' tiles (256 KB each once inflated)
#define BUDGET (4 << 20)
// frames a file stays ready without being wanted again (what is read ahead is
// wanted again every frame, or every tick of the game)
#define KEEP_FRAMES 45
#define WORKERS 2
// the largest picture the threads unpack (2 MB and its header): the bigger
// atlases are left to the main thread (tools/choose_zt3x.py keeps them in
// tex3ds's own compression, unpacked straight into the texture)
#define LARGEST ((2 << 20) + 65536)
// what a LOAD_IDLE file may take of the budget, at most, with what is held
#define IDLE_ROOM ((1 << 20) + (256 << 10) + 65536)

typedef enum { FREE, QUEUED, LOADING, READY, FAILED } State;

typedef struct {
	char path[PATH_LEN];
	State state;
	bool cancel;   // let go while a thread was reading it
	int prio;
	unsigned order; // when it was first wanted
	unsigned seen;  // the frame it was last wanted
	void *data;
	size_t size;
} Slot;

static Slot slots[SLOTS];
static Lock lock;
static volatile bool quit, started;
static size_t held; // bytes of the ready ones
static unsigned frameNo, orderNo;
static int hits, misses;

#ifdef __3DS__
static Thread threads[WORKERS];
#else
static pthread_t threads[WORKERS];
#endif

// --- reading a file ---------------------------------------------------------

static bool endsWith(const char *s, const char *end)
{
	size_t a = strlen(s), b = strlen(end);
	return a >= b && !strcmp(s + a - b, end);
}

static bool readAll(const char *path, void **data, size_t *size)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return false;
	fseek(f, 0, SEEK_END);
	long end = ftell(f);
	fseek(f, 0, SEEK_SET);
	void *d = end > 0 ? malloc(end) : NULL;
	bool ok = d && fread(d, 1, end, f) == (size_t)end;
	fclose(f);
	if (!ok) {
		free(d);
		return false;
	}
	*data = d;
	*size = end;
	return true;
}

#ifdef __3DS__
// a .t3x of tex3ds's own: its texture data decompressed, behind a header that
// says "none" (libctru's decompress(), which Tex3DS_TextureImport uses too)
static bool unpackT3x(void **data, size_t *size, size_t most)
{
	u8 *in = *data;
	if (*size < 5)
		return false;
	size_t head = 5 + 12 * (in[0] | in[1] << 8);
	decompressType type;
	size_t out = 0;
	if (*size < head + 4 || decompressHeader(&type, &out, NULL, in + head, *size - head) < 0)
		return false;
	if (type == DECOMPRESS_DUMMY)
		return true;
	if (out >= 1 << 24 || out > most)
		return false;
	u8 *raw = malloc(head + 4 + out);
	if (!raw)
		return false;
	memcpy(raw, in, head);
	raw[head] = DECOMPRESS_DUMMY;
	raw[head + 1] = out;
	raw[head + 2] = out >> 8;
	raw[head + 3] = out >> 16;
	if (!decompress(raw + head + 4, out, NULL, in + head, *size - head)) {
		free(raw);
		return false;
	}
	free(in);
	*data = raw;
	*size = head + 4 + out;
	return true;
}
#else
static bool unpackT3x(void **data, size_t *size, size_t most)
{
	(void)data;
	(void)size;
	(void)most;
	return true;
}
#endif

// most: the largest picture it may unpack
static bool readFile(const char *path, void **data, size_t *size, size_t most)
{
	void *z;
	size_t zSize;
	if (!readAll(path, &z, &zSize))
		return false;
	if (!endsWith(path, ".t3x")) {
		*data = z;
		*size = zSize;
		return true;
	}
	const unsigned char *h = z;
	// tools/zt3x.py: a zstd frame
	if (zSize >= 4 && h[0] == 0x28 && h[1] == 0xB5 && h[2] == 0x2F && h[3] == 0xFD) {
		unsigned long long n = ZSTD_getFrameContentSize(z, zSize);
		void *raw = n <= most ? malloc(n ? n : 1) : NULL;
		bool ok = raw && ZSTD_decompress(raw, n, z, zSize) == n;
		free(z);
		if (!ok) {
			free(raw);
			return false;
		}
		*data = raw;
		*size = n;
		return true;
	}
	if (zSize < 8 || memcmp(h, "ZT3X", 4)) {
		if (!unpackT3x(&z, &zSize, most)) {
			free(z);
			return false;
		}
		*data = z;
		*size = zSize;
		return true;
	}
	// tools/zt3x.py without zstd: "ZT3X", the size of the .t3x, its zlib stream
	size_t rawSize = h[4] | h[5] << 8 | h[6] << 16 | (size_t)h[7] << 24;
	void *raw = rawSize <= most ? malloc(rawSize) : NULL;
	bool ok = raw && tinfl_decompress_mem_to_mem(raw, rawSize, h + 8, zSize - 8, TINFL_FLAG_PARSE_ZLIB_HEADER) == rawSize;
	free(z);
	if (!ok) {
		free(raw);
		return false;
	}
	*data = raw;
	*size = rawSize;
	return true;
}

bool aheadRead(const char *path, void **data, size_t *size)
{
	return readFile(path, data, size, 1 << 26);
}

// --- the threads ------------------------------------------------------------

// the next one to read: the soonest needed, then the first wanted
static Slot *nextJob(void)
{
	Slot *best = NULL;
	for (int i = 0; i < SLOTS; i++) {
		Slot *s = &slots[i];
		if (s->state == QUEUED && (!best || s->prio < best->prio || (s->prio == best->prio && s->order < best->order)))
			best = s;
	}
	return best;
}

static void letGo(Slot *s);

// the budget is spent: a ready one that is needed later than s (or no longer
// wanted) makes room for it
static bool makeRoom(const Slot *s)
{
	Slot *v = NULL;
	for (int i = 0; i < SLOTS; i++) {
		Slot *o = &slots[i];
		if (o->state != READY || (o->prio <= s->prio && o->seen == frameNo))
			continue;
		if (!v || o->seen < v->seen || (o->seen == v->seen && o->prio > v->prio))
			v = o;
	}
	if (!v)
		return false;
	letGo(v);
	return true;
}

static void worker(void *arg)
{
	(void)arg;
	while (!quit) {
		lockTake(&lock);
		Slot *s = nextJob();
		if (s && s->prio == LOAD_IDLE) {
			// nothing is let go for it, and it leaves a tile's room
			if (held + IDLE_ROOM > BUDGET)
				s = NULL;
		} else {
			while (s && held >= BUDGET && makeRoom(s))
				;
			if (held >= BUDGET)
				s = NULL;
		}
		char path[PATH_LEN];
		if (s) {
			s->state = LOADING;
			s->cancel = false;
			strcpy(path, s->path);
		}
		lockGive(&lock);
		if (!s) {
			nap();
			continue;
		}
		void *data = NULL;
		size_t size = 0;
		bool ok = readFile(path, &data, &size, LARGEST);
		lockTake(&lock);
		if (s->cancel) {
			free(data);
			s->state = FREE;
		} else if (ok) {
			s->data = data;
			s->size = size;
			s->state = READY;
			held += size;
		} else {
			s->state = FAILED;
		}
		lockGive(&lock);
	}
}

#ifndef __3DS__
static void *workerPosix(void *arg)
{
	worker(arg);
	return NULL;
}
#endif

bool aheadInit(void)
{
	if (started)
		return true;
	lockInit(&lock);
	quit = false;
	memset(slots, 0, sizeof(slots));
	held = 0;
#ifdef __3DS__
	// below the main thread (and the music's, which is above it)
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	bool isNew = false;
	APT_CheckNew3DS(&isNew);
	if (isNew)
		threads[0] = threadCreate(worker, NULL, 64 * 1024, prio + 1, 2, false);
	if (!threads[0] && R_SUCCEEDED(APT_SetAppCpuTimeLimit(50)))
		threads[0] = threadCreate(worker, NULL, 64 * 1024, prio + 1, 1, false);
	threads[1] = threadCreate(worker, NULL, 64 * 1024, prio + 2, 0, false);
	started = threads[0] || threads[1];
#else
	if (getenv("NOAHEAD"))
		return false;
	started = true;
	for (int i = 0; i < WORKERS; i++)
		pthread_create(&threads[i], NULL, workerPosix, NULL);
#endif
	return started;
}

bool aheadRunning(void)
{
	return started;
}

void aheadExit(void)
{
	if (!started)
		return;
	quit = true;
	for (int i = 0; i < WORKERS; i++) {
#ifdef __3DS__
		if (threads[i]) {
			threadJoin(threads[i], U64_MAX);
			threadFree(threads[i]);
			threads[i] = NULL;
		}
#else
		pthread_join(threads[i], NULL);
#endif
	}
	for (int i = 0; i < SLOTS; i++)
		free(slots[i].data);
	memset(slots, 0, sizeof(slots));
	held = 0;
	started = false;
}

// --- the main thread's side -------------------------------------------------

static Slot *find(const char *path)
{
	for (int i = 0; i < SLOTS; i++)
		if (slots[i].state != FREE && !strcmp(slots[i].path, path))
			return &slots[i];
	return NULL;
}

// with the lock held
static void letGo(Slot *s)
{
	if (s->state == LOADING) {
		s->cancel = true;
		return;
	}
	if (s->state == READY)
		held -= s->size;
	free(s->data);
	s->data = NULL;
	s->state = FREE;
}

void aheadWant(const char *path, int prio)
{
	path = langSheetPath(path);
	if (!started || !path || strlen(path) >= PATH_LEN)
		return;
	lockTake(&lock);
	Slot *s = find(path);
	if (!s) {
		// a free slot, or else the one that has waited longest unwanted
		for (int i = 0; i < SLOTS && !s; i++)
			if (slots[i].state == FREE)
				s = &slots[i];
		for (int i = 0; i < SLOTS && !s; i++) {
			Slot *o = &slots[i];
			if (o->state != LOADING && o->seen != frameNo && (!s || o->seen < s->seen))
				s = o;
		}
		if (s && s->state != FREE)
			letGo(s);
		if (s && s->state == FREE) {
			strcpy(s->path, path);
			s->state = QUEUED;
			s->prio = prio;
			s->order = orderNo++;
			s->data = NULL;
			s->size = 0;
		} else {
			s = NULL;
		}
	}
	if (s) {
		s->seen = frameNo;
		if (prio < s->prio)
			s->prio = prio;
	}
	lockGive(&lock);
}

bool aheadReady(const char *path)
{
	path = langSheetPath(path);
	if (!started)
		return false;
	lockTake(&lock);
	Slot *s = find(path);
	bool ready = s && s->state == READY;
	lockGive(&lock);
	return ready;
}

bool aheadTake(const char *path, void **data, size_t *size)
{
	path = langSheetPath(path);
	if (!started)
		return false;
	for (;;) {
		lockTake(&lock);
		Slot *s = find(path);
		if (s && s->state == LOADING && !s->cancel) {
			lockGive(&lock);
			nap();
			continue;
		}
		bool ok = s && s->state == READY;
		if (ok) {
			*data = s->data;
			*size = s->size;
			held -= s->size;
			s->data = NULL;
			s->state = FREE;
			hits++;
		} else {
			if (s)
				letGo(s); // still queued: read right now instead
			misses++;
		}
		lockGive(&lock);
		return ok;
	}
}

void aheadTick(void)
{
	if (!started)
		return;
	lockTake(&lock);
	frameNo++;
	for (int i = 0; i < SLOTS; i++) {
		Slot *s = &slots[i];
		if (s->state != FREE && frameNo - s->seen > KEEP_FRAMES)
			letGo(s);
	}
	lockGive(&lock);
}

void aheadForget(void)
{
	if (!started)
		return;
	lockTake(&lock);
	for (int i = 0; i < SLOTS; i++)
		if (slots[i].state != FREE && slots[i].seen != frameNo)
			letGo(&slots[i]);
	lockGive(&lock);
}

void aheadStats(int *h, int *m, size_t *b)
{
	*h = hits;
	*m = misses;
	*b = held;
}

// --- a file in memory, as a FILE ----------------------------------------------

#define OPEN 8
static struct {
	FILE *f;
	void *data;
} open_[OPEN];

FILE *aheadOpen(const char *path)
{
	void *data;
	size_t size;
	if (!aheadTake(path, &data, &size))
		return fopen(path, "rb");
	FILE *f = NULL;
	for (int i = 0; i < OPEN && !f; i++)
		if (!open_[i].f && (f = fmemopen(data, size, "rb"))) {
			open_[i].f = f;
			open_[i].data = data;
		}
	if (!f) {
		free(data);
		return fopen(path, "rb");
	}
	return f;
}

void aheadClose(FILE *f)
{
	if (!f)
		return;
	fclose(f);
	for (int i = 0; i < OPEN; i++)
		if (open_[i].f == f) {
			free(open_[i].data);
			open_[i].f = NULL;
			open_[i].data = NULL;
		}
}

// --- the sheets the game has --------------------------------------------------

#define LIVE 768
static struct {
	const void *sheet;
	char path[PATH_LEN];
} live[LIVE];

void aheadSheetLoaded(const void *sheet, const char *path)
{
	if (!sheet || strlen(path) >= PATH_LEN)
		return;
	for (int i = 0; i < LIVE; i++)
		if (!live[i].sheet) {
			live[i].sheet = sheet;
			strcpy(live[i].path, path);
			return;
		}
}

void aheadSheetFreed(const void *sheet)
{
	for (int i = 0; i < LIVE && sheet; i++)
		if (live[i].sheet == sheet) {
			live[i].sheet = NULL;
			return;
		}
}

bool aheadLive(const char *path)
{
	path = langSheetPath(path);
	for (int i = 0; i < LIVE; i++)
		if (live[i].sheet && !strcmp(live[i].path, path))
			return true;
	return false;
}
