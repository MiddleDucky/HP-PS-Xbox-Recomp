# Harry Potter and the Philosopher's Stone (PAL/NTSC) — Xbox PC Recomp

A native Windows recompilation port of the original Xbox game *Harry Potter and the Philosopher's Stone* (2003), the PAL disc, and its NTSC-US release *Harry Potter and the
Sorcerer's Stone*, made by me with my own tools and xbox console.

Features beyond the original: resolutions up to 4K with MSAA/SMAA and anisotropic filtering, true 16:9
(widened 3D, 2D kept in shape), windowed/borderless/fullscreen, keyboard and mouse with rebinding, controller
remapping, deadzones and vibration strength, keyboard button prompts, a free camera that tilts up and down,
colour-blind correction filters, a 30 fps cap or unlocked frame rate, and "PC Settings" and "Quit To Desktop" in
the game's menus.

**This repository contains no game content.** To play or build it you need the files from your own copy of the
Xbox disc. The build regenerates the recompiled code from your `default.xbe`.

## Building & Playing

Download the executables from the releases or download the repository, build the executables and put your disc's files or the .xiso in a `game` folder beside the executable and start
`hpps_launcher.exe` or `HPPS-***-x86_64.AppImage`. Requirements, controls and every option are in building.md.

## Credits and licences

The port is my own work, © 2026 MiddleDucky, apart from:

* **The game:** code translated from the original executable belongs to its rights holders. No game files
  included. Not affiliated with Microsoft, Warner Bros. or EA.
* **Libraries:** Dear ImGui, RmlUi, SMAA, AMD FSR 1, Vulkan headers (MIT); FreeType (FTL); SDL 3 (zlib);
  OpenAL Soft and glibc (LGPL 2.1+); GCC/MinGW runtimes; Magic School One font.

Full licence texts are in each release's `licenses/` folder.

## Thanks

To my beloved Xbox, which kept me company all these years and helped me build this tool from the ground up. 

To the community that throughout all these years have made many all the console information accessible that helped build this.

*Harry Potter* and all related names and artwork are trademarks of and © Warner Bros. Entertainment Inc. The game
is © Electronic Arts. This is an unofficial fan project, not affiliated with or endorsed by Warner Bros.,
Electronic Arts or Microsoft.

This project has been aided by Claude Code.

**Please note: This is not by any means completed work. I'm still actively working on this and do appreciate any feedback that will make this project better.
As such, while the games are playing from start to finish with no crashes (hopefully) some issues may arise (missing lighting, 4:3 buttons instead of 16:9 etc.). 
If you do notice something that doesn't look right, please raise it as an issue and I'll be more than happy to fix it.**
