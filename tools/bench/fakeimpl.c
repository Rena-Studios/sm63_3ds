#include <stdarg.h>
// The console's side of the bench: sheets from gfx/*.t3s, quiet sound, and a small
// software renderer (SHOT=<file.ppm>: see shotBegin/shotEnd) for pictures of the game
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lang.h"
#include "movie.h"
#include "music.h"
#include "readahead.h"
#include "sfx.h"
#include "shot.h"

int fakeSheetsLive;
u32 fakeHeld;
static const char *proj(void) { const char *p = getenv("PROJ"); return p ? p : "."; }
struct FakeSheet { char name[96]; int count; Tex3DS_SubTexture sub[4000]; char *png[4000]; ShotImage *px[4000]; C3D_Tex tex; };

u32 osGetMemRegionSize(int r) { return 64 << 20; }
u32 linearSpaceFree(void) { return 20 << 20; }
void C3D_TexSetFilter(void *t, int a, int b) { }
u64 osGetTime(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000; }
void osSetSpeedupEnable(bool on) { }
__attribute__((weak)) u32 hidKeysHeld(void) { return fakeHeld; }
__attribute__((weak)) void hidCircleRead(circlePosition *p) { *p = (circlePosition){ 0, 0 }; }
__attribute__((weak)) void hidTouchRead(touchPosition *p) { *p = (touchPosition){ 0, 0 }; }
__attribute__((weak)) Result APT_CheckNew3DS(bool *n) { *n = !getenv("OLD3DS"); return 0; }
C3D_RenderTarget *C2D_CreateScreenTarget(int a, int b) { return (void *)1; }
void *consoleInit(int a, void *b) { return NULL; }
void consoleClear(void) { }
void gfxSetScreenFormat(int a, int b) { }
void gfxSetDoubleBuffering(int a, bool b) { }
void C2D_TargetClear(C3D_RenderTarget *t, u32 c) { }
void C2D_SceneBegin(C3D_RenderTarget *t) { }
void svcSleepThread(s64 n) { }
u32 __ctru_heap_size = 12 << 20, __ctru_linear_heap_size = 40 << 20;
__attribute__((weak)) void *linearAlloc(size_t n) { return n < 3 << 20 ? malloc(n) : NULL; }
void linearFree(void *p) { free(p); }
__attribute__((weak)) float C3D_GetProcessingTime(void) { return 4; }
__attribute__((weak)) float C3D_GetDrawingTime(void) { return 6; }
u64 svcGetSystemTick(void) { return osGetTime() * (SYSCLOCK_ARM11 / 1000); }

// a .png's size, from its header
static bool pngSize(const char *path, int *w, int *h)
{
	FILE *f = fopen(path, "rb");
	unsigned char b[24];
	bool ok = f && fread(b, 1, 24, f) == 24;
	if (f)
		fclose(f);
	if (ok) {
		*w = b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19];
		*h = b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23];
	}
	return ok;
}

C2D_SpriteSheet C2D_SpriteSheetLoad(const char *path)
{
	path = langSheetPath(path); // as sheetload.c does
	// FAILONCE=boxfx: that one's first load fails, as without memory
	static bool failed;
	const char *once = getenv("FAILONCE");
	if (once && !failed && strstr(path, once)) {
		failed = true;
		return NULL;
	}
	const char *n = strstr(path, "gfx/");
	if (!n)
		return NULL;
	char name[96];
	snprintf(name, sizeof name, "%s", n + 4);
	char *dot = strrchr(name, '.');
	if (dot)
		*dot = 0;
	char t3s[512];
	snprintf(t3s, sizeof t3s, "%s/gfx/%s.t3s", proj(), name);
	FILE *f = fopen(t3s, "r");
	if (!f) {
		fprintf(stderr, "no sheet %s\n", path);
		return NULL;
	}
	void *d;
	size_t z;
	bool hit = aheadRunning() && aheadTake(path, &d, &z);
	if (hit)
		free(d);
	if (getenv("SHEETLOG"))
		fprintf(stderr, "load %s%s\n", name, aheadRunning() ? hit ? " HIT" : " MISS" : "");
	struct FakeSheet *s = calloc(1, sizeof *s);
	strcpy(s->name, name);
	s->tex = (C3D_Tex){ 1024, 1024, s };
	char line[256];
	if (!fgets(line, sizeof line, f))
		line[0] = 0;
	while (fgets(line, sizeof line, f) && s->count < 4000) {
		line[strcspn(line, "\r\n")] = 0;
		if (!*line || line[0] == '-')
			continue;
		int w = 32, h = 32;
		snprintf(t3s, sizeof t3s, "%s/gfx/%s", proj(), line);
		pngSize(t3s, &w, &h);
		s->sub[s->count] = (Tex3DS_SubTexture){ w, h, 0, 0, 1, 1, s->count };
		s->png[s->count++] = strdup(t3s);
	}
	if (!s->count) {
		s->sub[0] = (Tex3DS_SubTexture){ 1024, 1024, 0, 0, 1, 1, 0 };
		s->count = 1;
	}
	fclose(f);
	fakeSheetsLive++;
	aheadSheetLoaded(s, path);
	return s;
}
C2D_SpriteSheet C2D_SpriteSheetLoadFromMem(const void *d, size_t z) { return NULL; }
size_t C2D_SpriteSheetCount(C2D_SpriteSheet s) { return s ? s->count : 0; }
void C2D_SpriteSheetFree(C2D_SpriteSheet s)
{
	if (!s)
		return;
	aheadSheetFreed(s);
	if (getenv("SHEETLOG"))
		fprintf(stderr, "free %s\n", s->name);
	fakeSheetsLive--;
	for (int i = 0; i < s->count; i++) {
		free(s->png[i]);
		shotFree(s->px[i]);
	}
	free(s);
}
C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet s, unsigned i)
{
	if (!s || (int)i >= s->count) {
		fprintf(stderr, "ERROR sheet %s index %u\n", s ? s->name : "(null)", i);
		if (!getenv("NOTRAP"))
			abort();
		static C3D_Tex tx = { 1024, 1024 };
		static Tex3DS_SubTexture st = { 32, 32 };
		return (C2D_Image){ &tx, &st };
	}
	return (C2D_Image){ &s->tex, &s->sub[i] };
}

// the view's matrix, as C2D_View*: a point p is drawn at V p
static float V[6] = { 1, 0, 0, 1, 0, 0 }; // a b c d tx ty
void Mtx_Identity(C3D_Mtx *m) { memset(m, 0, sizeof *m); m->r[0].x = m->r[1].y = m->r[2].z = m->r[3].w = 1; }
void Mtx_Multiply(C3D_Mtx *o, const C3D_Mtx *a, const C3D_Mtx *b)
{
	C3D_Mtx r = { 0 };
	for (int i = 0; i < 4; i++)
		for (int j = 0; j < 4; j++) // c[3 - k] is x, y, z, w
			for (int k = 0; k < 4; k++)
				r.r[i].c[3 - j] += a->r[i].c[3 - k] * b->r[k].c[3 - j];
	*o = r;
}
void C2D_ViewReset(void) { V[0] = V[3] = 1; V[1] = V[2] = V[4] = V[5] = 0; }
void C2D_ViewSave(C3D_Mtx *m)
{
	Mtx_Identity(m);
	m->r[0].x = V[0]; m->r[0].y = V[2]; m->r[0].w = V[4];
	m->r[1].x = V[1]; m->r[1].y = V[3]; m->r[1].w = V[5];
}
void C2D_ViewRestore(const C3D_Mtx *m)
{
	V[0] = m->r[0].x; V[2] = m->r[0].y; V[4] = m->r[0].w;
	V[1] = m->r[1].x; V[3] = m->r[1].y; V[5] = m->r[1].w;
}
void C2D_ViewTranslate(float x, float y) { V[4] += V[0] * x + V[2] * y; V[5] += V[1] * x + V[3] * y; }
void C2D_ViewScale(float x, float y) { V[0] *= x; V[1] *= x; V[2] *= y; V[3] *= y; }
void C2D_ViewRotate(float r)
{
	float c = cosf(r), s = sinf(r), a = V[0], b = V[1], cc = V[2], d = V[3];
	V[0] = a * c + cc * s; V[1] = b * c + d * s; V[2] = cc * c - a * s; V[3] = d * c - b * s;
}
void C2D_ViewShear(float x, float y)
{
	float a = V[0], b = V[1], c = V[2], d = V[3];
	V[0] = a + c * y; V[1] = b + d * y; V[2] = c + a * x; V[3] = d + b * x;
}

static void tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c)
{
	if (!shotOn)
		return;
	float p[6] = { x0, y0, x1, y1, x2, y2 };
	for (int i = 0; i < 6; i += 2) {
		float x = p[i], y = p[i + 1];
		p[i] = V[0] * x + V[2] * y + V[4];
		p[i + 1] = V[1] * x + V[3] * y + V[5];
	}
	shotTriangle(p, c);
}
static void ellipse(float cx, float cy, float rx, float ry, u32 c)
{
	for (int i = 0; i < 32; i++) {
		float a = i * (float)M_PI / 16, b = (i + 1) * (float)M_PI / 16;
		tri(cx, cy, cx + rx * cosf(a), cy + ry * sinf(a), cx + rx * cosf(b), cy + ry * sinf(b), c);
	}
}
bool C2D_DrawImage(C2D_Image im, const C2D_DrawParams *p, const C2D_ImageTint *t)
{
	if (!shotOn || !im.tex || !im.tex->sheet)
		return true;
	struct FakeSheet *s = im.tex->sheet;
	int k = im.subtex >= s->sub && im.subtex < s->sub + s->count ? im.subtex - s->sub : 0;
	if (!s->px[k] && s->png[k])
		s->px[k] = shotLoad(s->png[k]);
	if (!s->px[k])
		return true;
	// a corner (0..1) of the picture to the screen, as citro2d: around the centre, turned
	float w = fabsf(p->pos.w), h = fabsf(p->pos.h), c = cosf(p->angle), n = sinf(p->angle);
	float fx = p->pos.w < 0, fy = p->pos.h < 0, q[6];
	for (int i = 0; i < 3; i++) {
		float u = i == 1, v = i == 2, lx = u * w - p->center.x, ly = v * h - p->center.y;
		float x = p->pos.x + lx * c - ly * n, y = p->pos.y + lx * n + ly * c;
		q[i * 2] = V[0] * x + V[2] * y + V[4];
		q[i * 2 + 1] = V[1] * x + V[3] * y + V[5];
	}
	const Tex3DS_SubTexture *st = im.subtex;
	float u0 = st->left, v0 = st->top, u1 = st->right, v1 = st->bottom;
	shotImage(s->px[k], q, fx ? u1 : u0, fy ? v1 : v0, fx ? u0 : u1, fy ? v0 : v1, t ? t->alpha : 1, t ? t->color : 0, t ? t->blend : 0);
	return true;
}
bool C2D_DrawImageAt(C2D_Image i, float x, float y, float d, const C2D_ImageTint *t, float sx, float sy)
{
	C2D_DrawParams p = { { x, y, sx * i.subtex->width, sy * i.subtex->height }, { 0, 0 }, d, 0 };
	return C2D_DrawImage(i, &p, t);
}
bool C2D_DrawTriangle(float a, float b, u32 c, float d, float e, u32 f, float g, float h, u32 i, float j) { tri(a, b, d, e, g, h, c); return true; }
bool C2D_DrawRectangle(float x, float y, float z, float w, float h, u32 a, u32 b, u32 c, u32 d)
{
	tri(x, y, x + w, y, x, y + h, a);
	tri(x + w, y, x + w, y + h, x, y + h, d);
	return true;
}
bool C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 c) { return C2D_DrawRectangle(x, y, z, w, h, c, c, c, c); }
bool C2D_DrawCircleSolid(float x, float y, float z, float r, u32 c) { ellipse(x, y, r, r, c); return true; }
bool C2D_DrawEllipseSolid(float x, float y, float z, float w, float h, u32 c) { ellipse(x + w / 2, y + h / 2, w / 2, h / 2, c); return true; }
bool C2D_DrawEllipse(float x, float y, float z, float w, float h, u32 c, u32 b, u32 e, u32 f) { return C2D_DrawEllipseSolid(x, y, z, w, h, c); }
bool C2D_DrawLine(float x0, float y0, u32 c, float x1, float y1, u32 d, float th, float z)
{
	float l = hypotf(x1 - x0, y1 - y0), nx = l ? -(y1 - y0) / l * th / 2 : 0, ny = l ? (x1 - x0) / l * th / 2 : 0;
	tri(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x0 - nx, y0 - ny, c);
	tri(x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
	return true;
}
void C2D_AlphaImageTint(C2D_ImageTint *t, float a) { memset(t, 0, sizeof *t); t->alpha = a; }
void C2D_PlainImageTint(C2D_ImageTint *t, u32 c, float b) { memset(t, 0, sizeof *t); t->alpha = (c >> 24) / 255.0f; t->color = c; t->blend = b; }

// text: only its size (12 px a letter at scale 1) and, with TEXTLOG, its words
C2D_TextBuf C2D_TextBufNew(int n) { return (void *)1; }
void C2D_TextBufDelete(C2D_TextBuf b) { }
void C2D_TextBufClear(C2D_TextBuf b) { }
const char *C2D_TextParse(C2D_Text *t, C2D_TextBuf b, const char *s) { snprintf(t->s, sizeof t->s, "%s", s); return s + strlen(s); }
const char *C2D_TextFontParse(C2D_Text *t, C2D_Font f, C2D_TextBuf b, const char *s) { return C2D_TextParse(t, b, s); }
void C2D_TextOptimize(const C2D_Text *t) { }
// texts in Liberation Sans, about as large as the system font (30 pixels a line at scale 1)
#include <ft2build.h>
#include FT_FREETYPE_H
static FT_Face fontFace(void)
{
	static FT_Face face;
	static bool tried;
	FT_Library lib;
	if (!tried && !FT_Init_FreeType(&lib) && FT_New_Face(lib, "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", 0, &face))
		face = NULL;
	tried = true;
	return face;
}
static unsigned nextChar(const char **s)
{
	unsigned c = (unsigned char)*(*s)++;
	int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
	if (more)
		c &= 63 >> more;
	while (more-- && (**s & 0xC0) == 0x80)
		c = c << 6 | (*(*s)++ & 63);
	return c;
}
// width of the text; draws it too unless `measure`
static float textRun(const char *s, float x, float y, float sx, float sy, u32 color, bool measure)
{
	FT_Face f = fontFace();
	if (!f)
		return strlen(s) * sx * 12;
	FT_Set_Pixel_Sizes(f, 0, 24 * sy + 0.5f);
	float at = 0, k = sx / sy, line = 0, wide = 0;
	while (*s) {
		unsigned c = nextChar(&s);
		if (c == '\n') {
			wide = fmaxf(wide, at);
			at = 0;
			line += 30 * sy;
			continue;
		}
		if (FT_Load_Char(f, c, FT_LOAD_RENDER))
			continue;
		FT_GlyphSlot g = f->glyph;
		for (int v = 0; !measure && v < (int)g->bitmap.rows; v++)
			for (int u = 0; u < (int)g->bitmap.width; u++) {
				unsigned a = g->bitmap.buffer[v * g->bitmap.pitch + u] * (color >> 24) / 255;
				if (a > 8)
					C2D_DrawRectSolid(x + at + (g->bitmap_left + u) * k, roundf(y + line + 23 * sy) - g->bitmap_top + v, 0.5f, k, 1, (color & 0xFFFFFF) | a << 24);
			}
		at += g->advance.x / 64.0f * k;
	}
	return fmaxf(wide, at);
}
void C2D_DrawText(const C2D_Text *t, u32 f, float x, float y, float z, float sx, float sy, ...)
{
	if (getenv("TEXTLOG"))
		fprintf(stderr, "text %s\n", t->s);
	if (!shotOn)
		return;
	va_list v;
	va_start(v, sy);
	u32 color = f & C2D_WithColor ? va_arg(v, u32) : 0xFF000000;
	va_end(v);
	if (f & (C2D_AlignCenter | C2D_AlignRight))
		x -= textRun(t->s, 0, 0, sx, sy, 0, true) / (f & C2D_AlignCenter ? 2 : 1);
	textRun(t->s, x, y, sx, sy, color, false);
}
void C2D_TextGetDimensions(const C2D_Text *t, float a, float b, float *w, float *h)
{
	if (w)
		*w = textRun(t->s, 0, 0, a, b, 0, true);
	if (h)
		*h = 30 * b;
}
u32 C2D_Color32(u8 r, u8 g, u8 b, u8 a) { return r | g << 8 | b << 16 | (u32)a << 24; }

#define ML(...) do { if (getenv("MUSICLOG")) fprintf(stderr, __VA_ARGS__); } while (0)
bool musicInit(void) { return true; }
void musicExit(void) { }
void musicPlayRoom(const char *r) { ML("music room %s\n", r); }
void musicStop(void) { ML("music stop\n"); }
void musicKeepRoom(const char *r) { ML("music keep %s\n", r); }
void musicSetSong(const char *a, const char *b) { ML("music set %s %s\n", a, b); }
void musicReplay(const char *r) { ML("music replay %s\n", r); }
void musicPlay(const char *a, const char *b) { ML("music play %s %s\n", a, b); }
void musicPlayAt(const char *a, const char *b, float s) { ML("music playat %s\n", b); }
void musicSwitchLoop(const char *r) { ML("music loop %s\n", r); }
void musicVolume(float v) { }
float musicGetVolume(void) { return 1; }
bool musicPlaying(void) { return getenv("MUSICON") != NULL; }
void musicMute(bool on) { }
bool musicMuted(void) { return false; }
#define SL(...) do { if (getenv("SFXLOG")) fprintf(stderr, __VA_ARGS__); } while (0)
bool sfxInit(void) { return true; }
void sfxExit(void) { }
void sfxPlay(Sfx s) { SL("sfx %d\n", (int)s); }
void sfxPlayAt(Sfx s, float v, float p) { SL("sfx %d at %.2f %.2f\n", (int)s, v, p); }
void sfxQuiet(bool on) { }
void sfxLoop(Sfx s, bool on) { }
void sfxLoopVolume(float v) { }
bool sfxPlaying(Sfx s) { return false; }
void sfxAmbient(int a, int s, float v, float p) { }
void sfxLoadLuigi(void) { }
void sfxPrefetch(int s, int prio) { }
#ifndef ALL_SOURCES
const char *selectStarName(int s) { return "star"; }
void moviePrefetch(Movie m) { }
void menuSaveOptions(void) { }
const char *selectCourseName(int n) { return "course"; }
#endif

// the keyboard: KBD's text
void swkbdInit(SwkbdState *s, int type, int buttons, int max) { s->max = max; }
void swkbdSetHintText(SwkbdState *s, const char *t) { }
void swkbdSetInitialText(SwkbdState *s, const char *t) { }
void swkbdSetFeatures(SwkbdState *s, u32 f) { }
void swkbdSetNumpadKeys(SwkbdState *s, int l, int r) { }
void swkbdSetValidation(SwkbdState *s, int a, int b, int c) { }
SwkbdButton swkbdInputText(SwkbdState *s, char *out, size_t size)
{
	if (!getenv("KBD"))
		return SWKBD_BUTTON_LEFT;
	snprintf(out, size, "%s", getenv("KBD"));
	return SWKBD_BUTTON_CONFIRM;
}
// menubench.c has its own camera
__attribute__((weak)) bool ldcamOpen(void) { return false; }
__attribute__((weak)) void ldcamClose(void) { }
__attribute__((weak)) size_t ldcamTake(unsigned char *out, size_t size) { return 0; }
__attribute__((weak)) void ldcamDraw(float x, float y) { }
