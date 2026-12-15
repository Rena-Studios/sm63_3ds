// The atlases of romfs:/gfx: most are packed with zstd (tools/zt3x.py; "ZT3X",
// the size of the .t3x and a zlib stream where zstd wasn't there), a third of
// the size of tex3ds's own compression and quicker to unpack.
// Every C2D_SpriteSheetLoad() of the game comes here (linked with
// --wrap=C2D_SpriteSheetLoad): a picture that readahead.c has read ahead only has
// to be copied into its texture; otherwise the file is unpacked into memory and
// handed to C2D_SpriteSheetLoadFromMem(), and a plain .t3x goes to citro2d's
// own loader. C2D_SpriteSheetFree() comes here too, so that readahead.c knows
// which ones the game still has.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "readahead.h"
#include "lang.h"

C2D_SpriteSheet __real_C2D_SpriteSheetLoad(const char *path);
C2D_SpriteSheet __wrap_C2D_SpriteSheetLoad(const char *path);
void __real_C2D_SpriteSheetFree(C2D_SpriteSheet sheet);
void __wrap_C2D_SpriteSheetFree(C2D_SpriteSheet sheet);

// packed by tools/zt3x.py (a zstd frame, or "ZT3X"), not by tex3ds
static bool packed(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return false;
	unsigned char head[4];
	bool z = fread(head, 1, 4, f) == 4 &&
	         (!memcmp(head, "ZT3X", 4) || (head[0] == 0x28 && head[1] == 0xB5 && head[2] == 0x2F && head[3] == 0xFD));
	fclose(f);
	return z;
}

C2D_SpriteSheet __wrap_C2D_SpriteSheetLoad(const char *path)
{
	path = langSheetPath(path); // the Spanish atlas, if it has one (lang.h)
	void *data;
	size_t size;
	C2D_SpriteSheet s = NULL;
	if (aheadTake(path, &data, &size) || (packed(path) && aheadRead(path, &data, &size))) {
		s = C2D_SpriteSheetLoadFromMem(data, size);
		free(data);
	} else {
		s = __real_C2D_SpriteSheetLoad(path);
	}
	aheadSheetLoaded(s, path);
	return s;
}

void __wrap_C2D_SpriteSheetFree(C2D_SpriteSheet sheet)
{
	aheadSheetFreed(sheet);
	__real_C2D_SpriteSheetFree(sheet);
}
