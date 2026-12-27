# Super Mario 63 3DS

A native Nintendo 3DS port of Runouw's Super Mario 63, built from the game's original Flash source. Runs on all 3DS and 2DS models.

## Features

- The full story, from the intro to the end credits
- All courses, mini-courses and secret levels, and Bowser's three fights
- Luigi as a playable character
- All 64 Shine Sprites and 64 Star Coins
- Original music and sound effects
- Four save files
- Level Designer: make levels with the stylus, play levels made on the PC version, share them by code, QR code or SD card
- English, French, Spanish, Italian and German

## Planned

- Multiplayer

## Installation

Download the latest release from the [Releases](../../releases) page, then either:

- install `sm63_3ds.cia` with FBI, or
- copy `sm63_3ds.3dsx` to `/3ds/` on your SD card and launch it from the Homebrew Launcher.

To install the latest `.cia` straight from the console, scan this QR code in FBI (Remote Install > Scan QR Code):

<img src="meta/qr_cia.png" alt="QR code for the latest sm63_3ds.cia" width="200">

Audio requires a DSP firmware dump at `/3ds/dspfirm.cdc` (run DSP1 once). Saves are stored in `/3ds/sm63_3ds/`.

## Controls

| Button | Action |
| --- | --- |
| Circle Pad | Move (tap twice to run), Up to enter doors and paintings, Down to enter pipes |
| A / B | Jump |
| Down | Dive |
| X | Spin |
| L | Ground pound (in the air), read signs and talk (on the ground) |
| R | FLUDD (hold to charge the Rocket nozzle) |
| D-Pad Up | Switch nozzle |
| ZR / ZL | Zoom in and out (D-Pad Right / Left on an Old 3DS or 2DS) |
| START | Pause |

Buttons can be changed in Options > Controls.

## Level Designer

In Extras, or behind the 5 Star Coin door in the castle. It opens with 5 Star Coins on one of the save files. Levels are kept in `/3ds/sm63_3ds/levels/`; to add one from a PC, put its code in a `.txt` file in `/3ds/sm63_3ds/import/` and choose Import from SD.

## Bug reports

Found a bug, or something that doesn't play like the original? Open an issue on the [Issues](../../issues) page, with your console, the version shown on the bottom screen, where it happened and a photo if you can. Please add `/3ds/sm63_3ds/crashlog.txt` from your SD card: it says how the game ran, what didn't load and where it crashed (no personal data).

## Building

Requires devkitPro (`3ds-dev`) and Python 3. Run `make`. The assets were converted from [Runouw's source release](https://github.com/runouw/Super-Mario-63) with the scripts in `tools/`. `tools/export_hires.py` draws the rooms and backgrounds at a higher resolution, for ports to other machines.

## Credits

- Super Mario 63 by Runouw
- 3DS port by Renalee5
- HOME Menu icon by simoncadieux18
- stb_vorbis (public domain), zstd (BSD), miniz tinfl (MIT), quirc (ISC), QR Code generator by Project Nayuki (MIT)

Mario and all related characters belong to Nintendo. This is a non-commercial fan project, not affiliated with Nintendo or Runouw.
