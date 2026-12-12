# PS menu timings (test builds dev44–dev55, December 2026)

Measured on a Vita with the kernel plugin's probe log (`kprobe.txt`), in FAKE-08, Mario Kart (RetroArch) and Adrenaline (PS1). Times are from the PS press unless noted.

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
