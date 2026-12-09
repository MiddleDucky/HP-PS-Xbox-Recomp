#!/bin/sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
LIFTER=${LIFTER:-$(cd "$(dirname "$0")/../.." && pwd)/xbe_lifter}
TOOLKIT=${TOOLKIT:-$LIFTER/toolkit}
OUT=${1:-$HERE/build}
mkdir -p "$OUT"
PREFIX_MAP="-ffile-prefix-map=$ROOT/= -ffile-prefix-map=$(dirname "$LIFTER")/="
export CC="${CC:-gcc} $PREFIX_MAP" CXX="${CXX:-g++} $PREFIX_MAP"
xbe_title() { python3 -c 'import struct,sys
d=open(sys.argv[1],"rb").read(); b=struct.unpack_from("<I",d,0x104)[0]; c=struct.unpack_from("<I",d,0x118)[0]-b
print(d[c+0xC:c+0xC+80].decode("utf-16-le").split("\0")[0])' "$1" 2>/dev/null; }
XBE=${XBE:-$OUT/game/default.xbe}
case "$(xbe_title "$XBE")" in *": PS") ;; *) XBE=$ROOT/play/game/default.xbe ;; esac
[ -f "$XBE" ] || { echo "no default.xbe in $OUT/game or $ROOT/play/game (set XBE=...)"; exit 1; }
XBE_NTSC=${XBE_NTSC:-$ROOT/game/ntsc/default.xbe}
[ -f "$XBE_NTSC" ] || XBE_NTSC=$ROOT/play/game/ntsc/default.xbe
if [ -z "$EDITIONS" ]; then EDITIONS=pal; [ -f "$XBE_NTSC" ] && EDITIONS="pal ntsc"; fi
XGPU_SRC=$TOOLKIT/src/gpu_vk
if [ ! -f "$XGPU_SRC/CMakeLists.txt" ]; then
    mkdir -p "$OUT/xgpu/vk_include"
    cp -f "$LIFTER/lib/$([ -n "$WIN" ] && echo win64 || echo linux)/libxgpu.a" "$OUT/xgpu/libxgpu.a"
    VKI=${XGPU_VULKAN_INCLUDE:-/usr/include}
    [ -f "$VKI/vulkan/vulkan.h" ] || { echo "no vulkan/vulkan.h in $VKI: install vulkan-headers or set XGPU_VULKAN_INCLUDE"; exit 1; }
    cp -r "$VKI/vulkan" "$VKI/vk_video" "$OUT/xgpu/vk_include/"
elif [ -f "$OUT/xgpu/CMakeCache.txt" ] && ! grep -qx "CMAKE_HOME_DIRECTORY:INTERNAL=$TOOLKIT/src/gpu_vk" "$OUT/xgpu/CMakeCache.txt"; then
    rm -rf "$OUT/xgpu/CMakeCache.txt" "$OUT/xgpu/CMakeFiles" "$OUT/xgpu/libxgpu.a"
fi
if [ -f "$XGPU_SRC/CMakeLists.txt" ]; then
    if [ ! -f "$OUT/xgpu/libxgpu.a" ]; then
        cmake -S "$XGPU_SRC" -B "$OUT/xgpu" -G Ninja -DCMAKE_BUILD_TYPE=Release -DXGPU_TESTS=OFF >/dev/null
    fi
    cmake --build "$OUT/xgpu" >/dev/null
fi
if [ ! -f "$OUT/uilibs/librmlui.a" ]; then
    cmake -S "$HERE/uilibs" -B "$OUT/uilibs" -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
fi
cmake --build "$OUT/uilibs" >/dev/null
mkdir -p "$OUT/ui_spv"
for stage in vs ps; do
    if [ ! -f "$OUT/ui_spv/rml_$stage.h" ] || [ "$ROOT/port/src/ui/shaders/rml.hlsl" -nt "$OUT/ui_spv/rml_$stage.h" ]; then
        dxc -spirv -fspv-target-env=vulkan1.3 -O3 -T ${stage}_6_0 -E ${stage}_main -Fh "$OUT/ui_spv/rml_$stage.h" \
            -Vn k_rml_$stage "$ROOT/port/src/ui/shaders/rml.hlsl" >/dev/null
    fi
done
mkdir -p "$OUT/inc"
for d in app ui launcher; do ln -sfn "$ROOT/port/src/$d" "$OUT/inc/$d"; done
ln -sf "$ROOT/port/src/edition.h" "$OUT/inc/edition.h"
ln -sf "$ROOT/port/src/single_instance.h" "$OUT/inc/single_instance.h"
ln -sf "$ROOT/port/src/xfront/vk_host.h" "$OUT/inc/vk_host.h"
P=$ROOT/port/src
IMGUI=$ROOT/port/third_party/imgui
build_edition() {
    ed=$1
    G=$HERE; X=$P/xfront; A=$P/app; dir=$OUT; xbe=$XBE; exe=hpps_pal; def=""
    if [ "$ed" = ntsc ]; then
        [ -f "$XBE_NTSC" ] || { echo "no NTSC-US default.xbe (set XBE_NTSC=...)"; exit 1; }
        E=$ROOT/port/tools/edition
        N=$OUT/ntsc_src
        mkdir -p "$N"
        python3 "$E/pal2ntsc.py" translate "$E/pal2ntsc_map.json" --pal "$XBE" --rules "$E/rules.txt" --strict --quiet \
            --root "$ROOT" --out-dir "$N" "$HERE/game.toml" "$HERE"/*.c "$HERE"/*.cpp \
            $(sed -n '/^\[hle\]/,/^]/s/^ *"\(\.\.\/port\/src\/[^"]*\)".*/\1/p' "$HERE/game.toml" | sed "s|^\.\.|$ROOT|") \
            "$P/trainer_shm.h" "$A/app.cpp" "$X/xfront.cpp" "$X/xfront_game.h"
        for d in . xfront app; do
            for f in "$P/$d"/*; do [ -e "$N/port/src/$d/${f##*/}" ] || ln -s "$f" "$N/port/src/$d/${f##*/}"; done
        done
        G=$N/lifter; X=$N/port/src/xfront; A=$N/port/src/app; dir=$OUT/ntsc; xbe=$XBE_NTSC; exe=../hpps_ntsc
        def="-DHPPS_NTSC=1"
    fi
    CC="${CC:-gcc}${def:+ $def}" CXX="${CXX:-g++}${def:+ $def}" \
    GAME_INCLUDES="$OUT/inc:$OUT/ui_spv" \
    GAME_INCLUDES_AFTER="$TOOLKIT/src:$IMGUI:$ROOT/port/third_party/RmlUi/Include:$ROOT/port/third_party/freetype/include:$TOOLKIT/src/gpu_vk" \
    GAME_SOURCES="$A/app.cpp:$P/app/input.cpp:$TOOLKIT/src/settings/settings.c:$P/ui/overlay.cpp:$P/ui/options.cpp:$P/ui/f10.cpp:$P/ui/rml_vk.cpp:$P/xfront/vk_host.cpp:$IMGUI/imgui.cpp:$IMGUI/imgui_draw.cpp:$IMGUI/imgui_tables.cpp:$IMGUI/imgui_widgets.cpp:$IMGUI/backends/imgui_impl_vulkan.cpp" \
    GAME_CXXFLAGS="-DVK_NO_PROTOTYPES -DIMGUI_IMPL_VULKAN_NO_PROTOTYPES -DRMLUI_STATIC_LIB -I$OUT/xgpu/vk_include" \
    GAME_LIBS="$OUT/uilibs/librmlui.a $OUT/uilibs/freetype/libfreetype.a${WIN_GAME_RES:+ $WIN_GAME_RES}" \
    CFLAGS_GEN="${CFLAGS_GEN:--O1}" \
    NO_APP_SHIM=1 \
    EXE_NAME=$exe \
    GAME_DIR="$G" \
    XFRONT_DIR="$X" \
    XGPU_BUILD="$OUT/xgpu" \
    XGPU_SRC="$XGPU_SRC" \
    XAPU_DIR="$TOOLKIT/src/xapu" \
    INPUT_DIR="$TOOLKIT/src" \
        "$LIFTER/tools/build_game.sh" "$xbe" "$dir"
}
mkdir -p "$OUT/inc"
COMMIT=$(git -C "$ROOT" rev-parse --short HEAD 2>/dev/null || echo unknown)
[ -n "$(git -C "$ROOT" status --porcelain --untracked-files=no 2>/dev/null)" ] && COMMIT="$COMMIT+"
cat > "$OUT/inc/hpps_version.h.new" <<VEOF
#define HPPS_VERSION "${HPPS_VERSION:-dev}"
#define HPPS_COMMIT "$COMMIT"
#define HPPS_BUILT "$(date -u +%Y-%m-%d\ %H:%M) UTC"
VEOF
mv -f "$OUT/inc/hpps_version.h.new" "$OUT/inc/hpps_version.h"
rm -f "$OUT/obj/game_hpps_start.c.o" "$OUT/ntsc/obj/game_hpps_start.c.o"
for ed in $EDITIONS; do build_edition "$ed"; done

S=$OUT/stub
mkdir -p "$S"
if [ -n "$WIN" ]; then
    $CC -std=gnu11 -O2 -DHPPS_LAUNCHER -c "$P/launcher/gamefiles.c" -o "$S/gamefiles.o"
    $CC -std=gnu11 -O2 -c "$HERE/stub/hpps_stub.c" -o "$S/hpps_stub.o"
    $CC -o "$OUT/hpps.exe" "$S"/*.o ${WIN_GAME_RES:-} -static -static-libgcc -mwindows
else
    ${CC:-gcc} -std=gnu11 -O2 -DHPPS_LAUNCHER -c "$P/launcher/gamefiles.c" -o "$S/gamefiles.o"
    ${CC:-gcc} -std=gnu11 -O2 -c "$HERE/stub/hpps_stub.c" -o "$S/hpps_stub.o"
    ${CC:-gcc} -o "$OUT/hpps" "$S"/*.o -lpthread
fi
echo "built $OUT/hpps (runs hpps_pal or hpps_ntsc by game/default.xbe)"

if [ -n "$WIN" ]; then
    L=$OUT/launcher
    mkdir -p "$L"
    for f in imgui imgui_draw imgui_tables imgui_widgets backends/imgui_impl_win32 backends/imgui_impl_dx11; do
        o="$L/$(basename "$f").o"
        [ -f "$o" ] || $CXX -std=gnu++20 -O2 -c "$IMGUI/$f.cpp" -I"$IMGUI" -o "$o"
    done
    if [ ! -f "$OUT/hpps_launcher.exe" ] || [ -n "$(find "$P/launcher" "$P/single_instance.h" "$P/edition.h" ${WIN_LAUNCHER_RES:+"$WIN_LAUNCHER_RES"} -newer "$OUT/hpps_launcher.exe" -type f | head -1)" ]; then
        $CC -std=gnu11 -O2 -DHPPS_LAUNCHER -c "$P/launcher/gamefiles.c" -o "$L/gamefiles.o"
        $CC -std=gnu11 -O2 -DHPPS_LAUNCHER -c "$P/launcher/xiso.c" -o "$L/xiso.o"
        $CXX -std=gnu++20 -O2 -DHPPS_LAUNCHER -I"$IMGUI" -c "$P/launcher/launcher.cpp" -o "$L/launcher.o"
        $CXX -o "$OUT/hpps_launcher.exe" "$L"/*.o ${WIN_LAUNCHER_RES:-} -static -static-libgcc -static-libstdc++ -mwindows \
            -ld3d11 -ldxgi -ld3dcompiler -lole32 -limm32 -ldwmapi -lgdi32 -lxinput1_4
        echo "built $OUT/hpps_launcher.exe"
    fi
    exit 0
fi
L=$OUT/launcher
mkdir -p "$L"
for f in imgui imgui_draw imgui_tables imgui_widgets; do
    [ -f "$L/$f.o" ] || ${CXX:-g++} -std=gnu++20 -O2 -c "$IMGUI/$f.cpp" -I"$IMGUI" -o "$L/$f.o"
done
if [ ! -x "$OUT/hpps_launcher" ] || [ -n "$(find "$P/launcher" "$P/single_instance.h" "$P/edition.h" -newer "$OUT/hpps_launcher" -type f | head -1)" ]; then
    ${CC:-gcc} -std=gnu11 -O2 -DHPPS_LAUNCHER -c "$P/launcher/gamefiles.c" -o "$L/gamefiles.o"
    ${CC:-gcc} -std=gnu11 -O2 -DHPPS_LAUNCHER -c "$P/launcher/xiso.c" -o "$L/xiso.o"
    ${CXX:-g++} -std=gnu++20 -O2 -DHPPS_LAUNCHER -I"$IMGUI" $(pkg-config --cflags sdl3) -c "$P/launcher/launcher.cpp" \
        -o "$L/launcher.o"
    ${CXX:-g++} -o "$OUT/hpps_launcher" "$L"/*.o $(pkg-config --libs sdl3) -lpthread
    echo "built $OUT/hpps_launcher"
fi
