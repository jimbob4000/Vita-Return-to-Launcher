# PS menu timings

## The usual way: PS locked (1.1.0)

While a game your launcher started is in front, the plugin holds SceShell's PS-button lock, so SceShell ignores a short press. The kernel plugin opens the menu when PS is released (under 0.5 s held): it pauses the game, waits 20 ms for the frame it last handed over to be the one shown, and draws the menu on it (35 ms at 960 x 544; 47–52 ms at pitch 1024 or 480 x 272). So the menu shows about 60 ms after the release, with no cover and no LiveArea. Resume and PS again carry on at once; Quit takes about 0.6 s (the game is resumed before it is closed); Go to LiveArea lets go of the lock (under 1 s, usually much less), presses PS for you, and keeps the game paused until 0.6 s after LiveArea's first frame, so its zoom isn't stalled by the game drawing.

In Adrenaline games the menu opens at Adrenaline's own request for LiveArea instead (made at the release), and Go to LiveArea lets that request through once the game carries on.

## The fallback: the cover (test builds dev44–dev55, December 2026)

Used where SceShell refuses the lock. Measured on a Vita with the test builds' probe log (removed since), in FAKE-08, Mario Kart (RetroArch) and Adrenaline (PS1). Times are from the PS press unless noted.

| Step | Time |
|---|---|
| Cover (the game's picture, blurred) on screen | 64–90 ms |
| LiveArea in front, behind the cover | 250–620 ms (Adrenaline the slowest) |
| Game back after Resume is asked | 400–620 ms (556–717 ms before the plugin's fast wake) |
| Sharp menu on screen | 0.8–1.05 s |
| Menu drawn on the game's frame | 35 ms (960 x 544), 47–52 ms (pitch 1024, or 480 x 272 at half size) |
| Highlight moved | 9–10 ms |
| Cover made see-through | 6–7 ms |
| Resume: game draws again | 0–20 ms after the choice |
| Quit: game closed | about 630 ms after the choice (it is resumed first) |
| Go to LiveArea (PS pressed for you) | about 440–475 ms after the choice |

How it works, in order: at the press the kernel plugin reads the game's frame and composes a half-size, blurred, darkened copy into kernel memory, shown as SceShell's frame (the cover). LiveArea takes over behind it; once LiveArea draws, the plugin asks for the game back. When the game draws again it is paused, the menu is drawn on its own frame, and the cover is made fully transparent (SceShell's layer can't be emptied while the game is in front, but the display blends it by alpha). Choices: Resume resumes the game; Quit resumes it and closes it; Go to LiveArea presses PS for you once the keys are up.
