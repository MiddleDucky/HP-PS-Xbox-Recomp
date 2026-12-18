# Harry Potter and the Philosopher's Stone, PC port 0.11.5: source

What the 0.11.5 releases (Windows zips, Linux AppImages) are built from, and only that. No game files are included
and none of the game's code: the game's own program is translated from **your** disc's `default.xbe` at build time.

```
hpps/          the port: lifter/ (build scripts, the game's start), port/src (fixes, enhancements, launcher, F10
               pages, xfront), port/third_party (Dear ImGui, RmlUi, FreeType), port/tools/edition (PAL -> NTSC-US)
xbe_lifter/    the recompiler, prebuilt: bin/xbe_lifter (the lifter, a static Linux x86-64 program), lib/linux and
               lib/win64 (libxbe_runtime.a: its runtime with xapu, host_audio, pad, xapi_pad and settings;
               libxgpu.a: xgpu, the Vulkan renderer), the headers the port's code includes (runtime/, toolkit/),
               runtime/host/xk_list.c (the kernel functions the runtime has, read by the lifter) and
               tools/build_game.sh
```

## Licences

- `hpps/`: MIT, see `hpps/LICENSE` (and `hpps/lifter/licenses/` for everything a release ships)
- `xbe_lifter/` (the lifter, its runtime and toolkit, their libraries and headers): **all rights reserved**, see
  `xbe_lifter/LICENSE.txt`. They are here prebuilt only so this port can be built; they may not be used for anything
  else.
- third-party code keeps its own licence (its folder, and `hpps/lifter/licenses/*/NOTICE.txt`)

## Building (Linux x86-64 host)

Needs: gcc/g++ and binutils, cmake, ninja, python3, dxc (DirectX shader compiler, for SPIR-V), the Vulkan headers,
SDL3 3.4 (development files). AppImages: appimagetool. Windows: MinGW-w64 (x86_64-w64-mingw32-*), with `SDL3.dll`
(SDL 3.4.20) and `soft_oal.dll` (OpenAL Soft 1.25.2, from openal-soft.org) given as `SDL_DLL=` / `OPENAL_DLL=`.
No Rust needed: the lifter is prebuilt (it runs on Linux kernels 6.1 and newer).

From this folder, with your PAL disc's `default.xbe` (and the rest of its files beside it, for playing):

```
# Linux: hpps_pal, hpps, hpps_launcher in out-linux/; then the AppImage and its release zip from them
LIFTER=$PWD/xbe_lifter HPPS_VERSION=0.11.5 EDITIONS=pal XBE=/path/to/game/default.xbe hpps/lifter/build.sh $PWD/out-linux
HPPS_VERSION=0.11.5 hpps/lifter/appimage.sh $PWD/out-linux

# Windows (cross-built on Linux): the zip in out-win/
LIFTER=$PWD/xbe_lifter HPPS_VERSION=0.11.5 EDITIONS=pal XBE=/path/to/game/default.xbe \
    SDL_DLL=/path/to/SDL3.dll OPENAL_DLL=/path/to/soft_oal.dll hpps/lifter/build_win.sh $PWD/out-win
```

The NTSC-US edition (Sorcerer's Stone) is built from the same sources with its addresses translated:
`hpps/port/tools/edition/pal2ntsc_map.json` is made from both discs' executables (`pal2ntsc.py map`) and is not
included, as it is derived from the game. With it in place and `XBE_NTSC=/path/to/ntsc/default.xbe`, leave out
`EDITIONS=pal` to build both: the Windows zip and the AppImage then hold both, and `hpps` runs the one of the disc in
`game/`.

The prebuilt runtime was compiled against `hpps/port/src/app/app.h` as it is here: a change to the `Settings`
structure there needs a runtime built to match.
