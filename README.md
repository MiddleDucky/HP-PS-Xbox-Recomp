**Harry Potter and the Philosopher's Stone (PAL/NTSC) — Xbox PC Recomp**

<a href="https://recomplauncher.com/game/hp-ps-xbox-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

A native Windows/Linux recompilation port executable of the original Xbox game Harry Potter and the Philosopher's Stone PAL disc, and its NTSC-US release Harry Potter and the Sorcerer's Stone, made by me with my own tools and xbox console.

Features beyond the original: resolutions up to 4K with MSAA/SMAA and anisotropic filtering, FSR, true 16:9 (widened 3D, 2D kept in shape), windowed/borderless/fullscreen, keyboard and mouse with rebinding, controller remapping, deadzones and vibration strength, keyboard button prompts, a free camera with sliding, colour-blind correction filters, a 30/60 fps cap or unlocked frame rate, and "PC Settings" and "Quit To Desktop" in the game's menus. On top of that, a lot of QoL improvements are added and original game bugs are fixed to enhance the experience of the game.

This repository contains no game content. To play or build it you need the files from your own copy of the Xbox disc. The build regenerates the recompiled code from your default.xbe.
Building & Playing

Download the executables from the releases or download the repository, build the executables and put your disc's files or the .xiso in a game folder beside the executable and start HPPS-Recomp.exe or HPPS-Recomp.AppImage. There is one download for Windows and one for Linux, and each plays both the PAL and the NTSC-US disc. Requirements, controls and every option are in building.md.
Credits and licences

The port is my own work using my xbox and tools I've built like xbe lifter, apu_oracle and xrec, apart from:

**The game:** code translated from the original executable belongs to its rights holders. No game files included. Not affiliated with Microsoft, Warner Bros. or EA.
Libraries: Dear ImGui, RmlUi, SMAA, AMD FSR 1, Vulkan headers (MIT); FreeType (FTL); SDL 3 (zlib); OpenAL Soft and glibc (LGPL 2.1+); GCC/MinGW runtimes; Magic School One font.

Full licence texts are in each release's licenses/ folder.

**Thanks**

To my beloved Xbox, which kept me company all these years and helped me build this port from the ground up.

To the community that throughout all these years have made all the relevant information accessible that helped build this.

Harry Potter and all related names and artwork are trademarks of and © Warner Bros. Entertainment Inc. The game is © Electronic Arts. This is an unofficial fan project, not affiliated with or endorsed by Warner Bros., Electronic Arts or Microsoft.

This project has been aided by Claude Code.

**Please note: This is not by any means completed work. I'm still actively working on this and do appreciate any feedback that will make this project better. As such, while the games are playing from start to finish with no crashes (hopefully) some issues may arise (missing lighting, 4:3 buttons instead of 16:9 etc.). If you do notice something that doesn't look right, please raise it as an issue and I'll be more than happy to fix it.**
