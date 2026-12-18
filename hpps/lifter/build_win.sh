#!/bin/sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
OUT=${1:-$HERE/build-win}
OUT=$(mkdir -p "$OUT" && cd "$OUT" && pwd)
D=$OUT/deps
mkdir -p "$D/lib" "$D/include" "$D/pkgconfig"
SDL_DLL=${SDL_DLL:-$ROOT/redist/sdl3/SDL3.dll}
[ -f "$SDL_DLL" ] || { echo "no SDL3.dll ($SDL_DLL; set SDL_DLL=...)"; exit 1; }

want=$(sed -n 's/^#define SDL_\(MAJOR\|MINOR\|MICRO\)_VERSION *\([0-9]*\).*/\2/p' /usr/include/SDL3/SDL_version.h | paste -sd.)
have=$(strings "$SDL_DLL" | sed -n 's/^SDL-release-\([0-9.]*\)-.*/\1/p' | head -1)
[ "$want" = "$have" ] || { echo "SDL3 headers $want, SDL3.dll $have: they must match"; exit 1; }
if [ ! -f "$D/lib/libSDL3.a" ] || [ "$SDL_DLL" -nt "$D/lib/libSDL3.a" ]; then
    { echo "LIBRARY SDL3.dll"; echo "EXPORTS"
      x86_64-w64-mingw32-objdump -p "$SDL_DLL" | awk '/\[Ordinal\/Name Pointer\] Table/{t=1;next} t&&/^\t\[/{print $NF} t&&/^$/{t=0}'
    } > "$D/SDL3.def"
    x86_64-w64-mingw32-dlltool -d "$D/SDL3.def" -D SDL3.dll -l "$D/lib/libSDL3.a"
fi
ln -sfn /usr/include/SDL3 "$D/include/SDL3"
: > "$D/empty.c"
[ -f "$D/lib/libdl.a" ] || { x86_64-w64-mingw32-gcc -c "$D/empty.c" -o "$D/empty.o"; x86_64-w64-mingw32-ar rcs "$D/lib/libdl.a" "$D/empty.o"; }
cat > "$D/pkgconfig/sdl3.pc" <<EOF
Name: sdl3
Description: SDL3 for MinGW (import library of redist/sdl3/SDL3.dll)
Version: $have
Cflags: -I$D/include
Libs: -L$D/lib -lSDL3 -static -static-libgcc -static-libstdc++ -mwindows -lwinmm -lpsapi -lole32 -limm32 -lgdi32 -luser32 -lshell32 -ldwmapi -lxinput1_4 -lsetupapi -lversion -luuid -lsynchronization
EOF

VERSION=${VERSION:-${HPPS_VERSION:-$(sed -n 's/^set(HPPS_VERSION "\([0-9.]*\)".*/\1/p' "$ROOT/port/CMakeLists.txt" 2>/dev/null)}}
VERSION=${VERSION:-0.0.0}
V=$(echo "$VERSION.0.0.0" | cut -d. -f1-3 | tr . ,),0
rc() {
    cat > "$D/$1.rc.new" <<EOF
1 ICON "$ROOT/port/res/app.ico"
1 24 "$HERE/win/hpps.manifest"
1 VERSIONINFO
FILEVERSION $V
PRODUCTVERSION $V
FILEOS 0x40004
FILETYPE 1
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904B0"
    BEGIN
      VALUE "CompanyName", "MiddleDucky"
      VALUE "FileDescription", "Harry Potter and the Philosopher's Stone - unofficial PC port"
      VALUE "ProductName", "Harry Potter and the Philosopher's Stone - unofficial PC port"
      VALUE "FileVersion", "$VERSION"
      VALUE "ProductVersion", "$VERSION"
      VALUE "LegalCopyright", "Copyright (C) 2026 MiddleDucky"
      VALUE "OriginalFilename", "$2"
      VALUE "InternalName", "$2"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x409, 1200
  END
END
EOF
    if [ -f "$D/$1_res.o" ] && cmp -s "$D/$1.rc.new" "$D/$1.rc"; then rm -f "$D/$1.rc.new"; return; fi
    mv -f "$D/$1.rc.new" "$D/$1.rc"
    x86_64-w64-mingw32-windres "$D/$1.rc" -O coff -o "$D/$1_res.o"
}
rc hpps hpps.exe
rc launcher hpps_launcher.exe

WINDEF="-D_FILE_OFFSET_BITS=64 -D__USE_MINGW_ANSI_STDIO=1 -DXBE_LIFTER -D_WIN32_WINNT=0x0A00"
H=${LIFTER:-$(cd "$(dirname "$0")/../.." && pwd)/xbe_lifter}/runtime/host
export WIN=1
export CC="x86_64-w64-mingw32-gcc $WINDEF"
export CXX="x86_64-w64-mingw32-g++ $WINDEF"
export CFLAGS_HOST="${CFLAGS_HOST:--O2 -g} -I$H/win32 -include $H/win32/posix_win.h -Wno-format"
export CFLAGS_GEN="${CFLAGS_GEN:--O1} -mcmodel=small"
export PKG_CONFIG_LIBDIR="$D/pkgconfig"
export PKG_CONFIG_PATH=
export CMAKE_TOOLCHAIN_FILE="$HERE/win/mingw64.cmake"
export WIN_GAME_RES="$D/hpps_res.o" WIN_LAUNCHER_RES="$D/launcher_res.o"
"$HERE/build.sh" "$OUT"

OPENAL_DLL=${OPENAL_DLL:-$ROOT/redist/openal/soft_oal.dll}
[ -f "$OPENAL_DLL" ] || OPENAL_DLL=$ROOT/port/build-win-trace/bin/soft_oal.dll
[ -f "$OPENAL_DLL" ] || { echo "warning: no soft_oal.dll (OPENAL_DLL=...): the game would have no sound"; OPENAL_DLL=; }
for top in "$OUT/dist" $([ -d "$OUT/bin" ] && echo "$OUT"); do
    mkdir -p "$top/bin"
    for f in hpps.exe hpps_pal.exe hpps_ntsc.exe; do [ -f "$OUT/$f" ] && cp -f "$OUT/$f" "$top/bin/$f"; done
    cp -f "$SDL_DLL" "$top/bin/SDL3.dll"
    [ -n "$OPENAL_DLL" ] && cp -f "$OPENAL_DLL" "$top/bin/soft_oal.dll"
    [ "$top" = "$OUT" ] || cp -f "$OUT/hpps_launcher.exe" "$top/hpps_launcher.exe"
done
DIST=$OUT/dist
for f in "$DIST"/bin/hpps*.exe "$DIST/hpps_launcher.exe"; do [ -f "$f" ] && x86_64-w64-mingw32-strip --strip-all "$f"; done
SHADER_LISTS=${SHADER_LISTS:-$HERE/build/shadercache}
rm -rf "$DIST/bin/shadercache"
for f in "$SHADER_LISTS"/xgpu_*.bin; do
    [ -f "$f" ] || continue
    n=${f##*/}
    [ "$n" = xgpu_pipeline_cache.bin ] && continue
    case $n in *_base.bin) ;; *) n=${n%.bin}_base.bin ;; esac
    mkdir -p "$DIST/bin/shadercache"
    cp "$f" "$DIST/bin/shadercache/$n"
    echo "shader list: $n"
done
rm -rf "$DIST/licenses"
mkdir -p "$DIST/licenses"
cp -f "$HERE"/licenses/common/* "$HERE"/licenses/win/* "$DIST/licenses/"
rm -f "$OUT/HPPS-lifter-win64.zip"
for ed in pal ntsc; do
    [ -f "$DIST/bin/hpps_$ed.exe" ] || continue
    ED=$(echo "$ed" | tr a-z A-Z)
    R=$OUT/dist-$ed
    rm -rf "$R"
    cp -r "$DIST" "$R"
    other=pal; [ "$ed" = pal ] && other=ntsc
    rm -f "$R/bin/hpps_$other.exe"
    MAIN=HPPS-Recomp.exe; [ "$ed" = ntsc ] && MAIN=HPSS-Recomp.exe
    mv "$R/hpps_launcher.exe" "$R/$MAIN"
    cp -f "$HERE/recomplauncher-$ed.json" "$R/recomplauncher.json"
    ( cd "$R" && rm -f "$OUT/HPPS-lifter-win64-$ED.zip" && python3 -c "
import os, sys, zipfile
with zipfile.ZipFile(sys.argv[1], 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for root, _, files in os.walk('.'):
        for f in files: z.write(os.path.join(root, f))
" "$OUT/HPPS-lifter-win64-$ED.zip" )
    echo "built $OUT/HPPS-lifter-win64-$ED.zip ($ED: $MAIN, bin/: hpps.exe, hpps_$ed.exe, DLLs, shader lists)"
done
