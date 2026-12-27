// Stand-ins for the parts of libctru the game uses, to run its code on a PC
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef s32 Result; typedef u32 Handle;
enum { MEMREGION_APPLICATION = 1 };
u32 osGetMemRegionSize(int);
u32 linearSpaceFree(void);
void *linearAlloc(size_t); void linearFree(void *);
enum { GPU_NEAREST = 0, GPU_LINEAR = 1 };
void C3D_TexSetFilter(void *, int, int);
enum { GSP_BGR8_OES = 1, GSP_RGBA8_OES = 0, GPU_CLAMP_TO_EDGE = 0, GPU_REPEAT = 2 };
static inline void C3D_TexSetWrap(void *t, int a, int b) { }
enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_DRIGHT = 16, KEY_DLEFT = 32, KEY_DUP = 64, KEY_DDOWN = 128,
       KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048, KEY_ZL = 1 << 14, KEY_ZR = 1 << 15, KEY_TOUCH = 1 << 20,
       KEY_CPAD_RIGHT = 1 << 28, KEY_CPAD_LEFT = 1 << 29, KEY_CPAD_UP = 1 << 30, KEY_CPAD_DOWN = 1u << 31,
       KEY_LEFT = 32 | (1 << 29), KEY_RIGHT = 16 | (1 << 28), KEY_UP = 64 | (1 << 30), KEY_DOWN = 128 | (1u << 31) };
typedef enum { GPU_BLEND_ADD, GPU_BLEND_SUBTRACT, GPU_BLEND_REVERSE_SUBTRACT, GPU_BLEND_MIN, GPU_BLEND_MAX } GPU_BLENDEQUATION;
typedef enum { GPU_ZERO, GPU_ONE, GPU_SRC_COLOR, GPU_ONE_MINUS_SRC_COLOR, GPU_DST_COLOR, GPU_ONE_MINUS_DST_COLOR, GPU_SRC_ALPHA,
               GPU_ONE_MINUS_SRC_ALPHA, GPU_DST_ALPHA, GPU_ONE_MINUS_DST_ALPHA, GPU_CONSTANT_COLOR, GPU_ONE_MINUS_CONSTANT_COLOR,
               GPU_CONSTANT_ALPHA, GPU_ONE_MINUS_CONSTANT_ALPHA, GPU_SRC_ALPHA_SATURATE } GPU_BLENDFACTOR;
typedef enum { GPU_NEVER, GPU_ALWAYS, GPU_EQUAL, GPU_NOTEQUAL, GPU_LESS, GPU_LEQUAL, GPU_GREATER, GPU_GEQUAL } GPU_TESTFUNC;
typedef enum { GPU_WRITE_RED = 1, GPU_WRITE_GREEN = 2, GPU_WRITE_BLUE = 4, GPU_WRITE_ALPHA = 8, GPU_WRITE_DEPTH = 16,
               GPU_WRITE_COLOR = 15, GPU_WRITE_ALL = 31 } GPU_WRITEMASK;
static inline void C3D_AlphaBlend(int a, int b, int c, int d, int e, int f) { }
static inline void C3D_DepthTest(bool a, int b, int c) { }
u32 hidKeysHeld(void);
u64 osGetTime(void);
void osSetSpeedupEnable(bool);
typedef struct { s16 dx, dy; } circlePosition;
typedef struct { u16 px, py; } touchPosition;
void hidCircleRead(circlePosition *);
void hidTouchRead(touchPosition *);
Result APT_CheckNew3DS(bool *);
void romfsInit(void); void romfsExit(void); void gfxInitDefault(void); void gfxExit(void);
enum { GFX_TOP, GFX_BOTTOM, GFX_LEFT };
void *consoleInit(int, void *); void consoleClear(void);
void gfxSetScreenFormat(int, int); void gfxSetDoubleBuffering(int, bool);
bool aptMainLoop(void); void hidScanInput(void); u32 hidKeysDown(void);
typedef struct C3D_RenderTarget C3D_RenderTarget;
enum { C3D_DEFAULT_CMDBUF_SIZE = 1, C2D_DEFAULT_MAX_OBJECTS = 1, C3D_FRAME_SYNCDRAW = 1 };
void C3D_Init(int); void C3D_Fini(void); void C2D_Init(int); void C2D_Fini(void); void C2D_Prepare(void);
C3D_RenderTarget *C2D_CreateScreenTarget(int, int);
void C2D_TargetClear(C3D_RenderTarget *, u32); void C2D_SceneBegin(C3D_RenderTarget *);
void C3D_FrameBegin(int); void C3D_FrameEnd(int);
float C3D_GetProcessingTime(void); float C3D_GetDrawingTime(void); float C3D_GetCmdBufUsage(void);
u64 svcGetSystemTick(void); void svcSleepThread(s64);
enum { SYSCLOCK_ARM11 = 268111856 };
typedef struct { int max; } SwkbdState;
enum { SWKBD_TYPE_NORMAL = 0, SWKBD_TYPE_NUMPAD = 2, SWKBD_DEFAULT_QWERTY = 16, SWKBD_TYPE_WESTERN = 1, SWKBD_NOTEMPTY_NOTBLANK = 3 };
typedef enum { SWKBD_BUTTON_NONE, SWKBD_BUTTON_LEFT, SWKBD_BUTTON_CONFIRM = 2 } SwkbdButton;
void swkbdInit(SwkbdState *, int, int, int); void swkbdSetHintText(SwkbdState *, const char *);
void swkbdSetInitialText(SwkbdState *, const char *); void swkbdSetFeatures(SwkbdState *, u32); void swkbdSetNumpadKeys(SwkbdState *, int, int);
void swkbdSetValidation(SwkbdState *, int, int, int); SwkbdButton swkbdInputText(SwkbdState *, char *, size_t);
