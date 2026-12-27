Changes since v1.2.1.

- The game keeps a log in `/3ds/sm63_3ds/crashlog.txt`: how fast each room ran and what slowed it down, what didn't load and why, and where it crashed. It stays on your SD card, nothing is sent anywhere. If you report a bug, please add it.
- The stone, brick and ice boxes that sometimes stayed invisible when a room started (issue #7) are now loaded again a moment later.

Controls (as they are at first; Options > Controls changes them): Circle Pad to move (tap twice to run), Up on it for doors and paintings, Down on a pipe to go in, A/B jump, X spin, Down dive, R FLUDD (hold to charge the Rocket), L ground pound in the air, read a sign or talk to a Toad, close a message, D-Pad Up change nozzle, ZR/ZL zoom in and out (D-Pad Right/Left on an Old 3DS or 2DS). Swinging Bowser: Left and Right, R throws him. In a cannon: Left/Right aim, R fires. On a Sling Star: X or R. On the loading screen: A or START skips. In the movies: START skips, the ground pound's button (L) goes to the next message. START pauses. In the menus and on the save screens: Circle Pad or D-Pad to choose, A to confirm, B to go back.

Install, either:
- `sm63_3ds.3dsx`: copy it to `/3ds/` on your SD card and launch it from the Homebrew Launcher;
- `sm63_3ds.cia`: install it with FBI, it then has its own icon on the HOME Menu.

Music and sounds need `/3ds/dspfirm.cdc` (run DSP1 once if you don't have it); without it the game runs silent. Saves are in `/3ds/sm63_3ds/` (fileA.bin to fileD.bin, coin records in highscores.bin, the log in crashlog.txt, Mute Music, the controls and the language in options.bin), the same for the .3dsx and the .cia; saves from earlier versions still work. If the game gets slow or pictures go missing after a long session, quit and start it again.
