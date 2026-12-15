#ifndef MENU_H
#define MENU_H

#include <3ds.h>
#include <stdbool.h>

// The title screen and the menus before the game: "Title", then "Menu (Main
// Clip)" with Story (the four files), Extras and Options.

// loads the menu pictures; title: start from the title screen, else from the files
bool menuOpen(bool title);
void menuClose(void);
// one tick (32 a second); returns the file picked (0 to 3) once the screen
// has faded out, -1 to quit, else -2
int menuUpdate(u32 keysDown);
void menuDraw(void);
// "Mute Music" and the language (lang.h), kept on the SD card
void menuLoadOptions(void);
void menuSaveOptions(void);

#endif
