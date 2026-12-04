#!/bin/sh
set -e
XBE=${1:?usage: $0 default.xbe build-dir [lifter options]}; OUT=${2:?build dir}; shift 2
if [ -n "$GAME_DIR" ] && [ -f "$GAME_DIR/game.toml" ]; then set -- -c "$GAME_DIR/game.toml" "$@"; fi
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CC=${CC:-gcc}
CFLAGS_GEN=${CFLAGS_GEN:--O1}
CFLAGS_HOST=${CFLAGS_HOST:--O2 -g}
mkdir -p "$OUT/gen" "$OUT/obj"
if [ -f "$ROOT/Cargo.toml" ]; then
    cargo build --release --quiet --manifest-path "$ROOT/Cargo.toml"
    LIFTER_BIN="$ROOT/target/release/xbe_lifter"
else
    LIFTER_BIN="$ROOT/bin/xbe_lifter"
fi
RUNTIME_LIB=
if [ ! -f "$ROOT/runtime/host/main.c" ]; then
    case "$($CC -dumpmachine)" in *mingw*) RUNTIME_LIB="$ROOT/lib/win64/libxbe_runtime.a" ;; *) RUNTIME_LIB="$ROOT/lib/linux/libxbe_runtime.a" ;; esac
    [ -f "$RUNTIME_LIB" ] || { echo "no runtime sources and no $RUNTIME_LIB"; exit 1; }
    rm -f "$OUT"/obj/host_*.o "$OUT/obj/front_glue.o" "$OUT/obj/front.o" "$OUT"/obj/audio_*.o "$OUT/obj/guestabi.o" \
        "$OUT"/obj/input_*.o "$OUT/obj/game_settings.c.o"
fi
"$LIFTER_BIN" "$XBE" -o "$OUT/gen" --top 0 --kernel "$ROOT/runtime/host" "$@" | grep -E "^(title|functions|lifted|kernel|probes|  missing)"
H="$ROOT/runtime/host"
compile() {
    src=$1; obj=$2; shift 2
    forced=0 prev=
    for a in "$@"; do
        if [ "$prev" = "-include" ] && [ "$a" -nt "$obj" ]; then forced=1; fi
        prev=$a
    done
    if [ ! -f "$obj" ] || [ "$forced" = 1 ] || [ "$src" -nt "$obj" ] || [ "$ROOT/runtime/xbe_rt.h" -nt "$obj" ] || [ "$H/host.h" -nt "$obj" ] || [ "$H/xk.h" -nt "$obj" ]; then
        echo "$src"
        $CC -std=gnu11 -ffunction-sections -fdata-sections -I"$OUT/gen" -I"$H" "$@" -c "$src" -o "$obj"
    fi
}
export -f compile 2>/dev/null || true
jobs=$(nproc)
if [ -n "$XAPU_DIR" ]; then CFLAGS_GEN="$CFLAGS_GEN -DXBE_MMIO"; fi
if [ "$(cat "$OUT/obj/.gen.flags" 2>/dev/null)" != "$CFLAGS_GEN" ]; then
    rm -f "$OUT"/obj/lifted_*.o "$OUT/obj/dispatch.o" "$OUT/obj/kernel_imports.o" "$OUT/obj/front_roles.o"
    echo "$CFLAGS_GEN" > "$OUT/obj/.gen.flags"
fi
for f in "$OUT"/gen/lifted_*.c "$OUT/gen/dispatch.c" "$OUT/gen/kernel_imports.c" "$OUT/gen/front_roles.c"; do
    echo "$f $OUT/obj/$(basename "$f" .c).o $CFLAGS_GEN -w"
done > "$OUT/obj/.gen.list"
for f in $([ -z "$RUNTIME_LIB" ] && echo "$H"/*.c); do
    echo "$f $OUT/obj/host_$(basename "$f" .c).o $CFLAGS_HOST -Wall"
done > "$OUT/obj/.host.list"
cat "$OUT/obj/.gen.list" "$OUT/obj/.host.list" | {
    n=0; fail=0
    while read -r src obj flags; do
        ( compile "$src" "$obj" $flags ) &
        n=$((n + 1)); if [ $n -ge "$jobs" ]; then wait || fail=1; n=0; fi
    done
    wait || fail=1
    exit $fail
}
LIBS="-lpthread -lm"
LINK="$CC"
GAME_INC=""
for d in $(echo "${GAME_INCLUDES:-}" | tr ':' ' '); do GAME_INC="$GAME_INC -I$d"; done
for d in $(echo "${GAME_INCLUDES_AFTER:-}" | tr ':' ' '); do GAME_INC_AFTER="$GAME_INC_AFTER -I$d"; done
COMPAT="$GAME_INC -I$ROOT/runtime/front/compat -I$ROOT/runtime/front -I$H -I$ROOT/runtime $GAME_INC_AFTER"
if [ -n "$XAPU_DIR" ]; then
    HOST_AUDIO_DIR=${HOST_AUDIO_DIR:-$XAPU_DIR/../host_audio}
    for src in "$XAPU_DIR"/xapu.c "$XAPU_DIR"/xapu_mix.c "$XAPU_DIR"/xapu_out.c "$XAPU_DIR"/xapu_gp.c \
               "$XAPU_DIR"/xapu_ep_rom.c "$XAPU_DIR"/xapu_spdif.c "$XAPU_DIR"/dsp56k.c "$HOST_AUDIO_DIR"/host_audio.c \
               "$ROOT/runtime/audio/xapu_glue.c" "$ROOT/runtime/front/guestabi.c"; do
        [ -f "$src" ] || continue
        obj="$OUT/obj/audio_$(basename "$src" .c).o"
        if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
            echo "$src"
            $CC -std=gnu11 -O2 -g -w $COMPAT -I"$XAPU_DIR" -I"$HOST_AUDIO_DIR" -c "$src" -o "$obj"
        fi
    done
    LIBS="-ldl $LIBS"
else
    rm -f "$OUT"/obj/audio_*.o
fi
if [ -n "$XFRONT_DIR" ]; then
    : "${XGPU_BUILD:?XGPU_BUILD: the folder of a built xgpu (cmake -S <xboxrecomp>/src/gpu_vk -B <dir>)}"
    XGPU_SRC=${XGPU_SRC:-$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$XGPU_BUILD/CMakeCache.txt")}
    FR="$ROOT/runtime/front"
    CXX=${CXX:-g++}
    FRONT_INC="$COMPAT -I$XGPU_SRC -I$XGPU_BUILD/vk_include"
    PAIRS="$FR/front_glue.c:front_glue.o:c $FR/front.cpp:front.o:cpp $XFRONT_DIR/xfront.cpp:xfront.o:cpp"
    rm -f "$OUT/obj/compat_app.o"
    [ -z "$NO_APP_SHIM" ] && PAIRS="$PAIRS $FR/compat_app.cpp:compat_app.o:cpp"
    [ -z "$XAPU_DIR" ] && PAIRS="$PAIRS $FR/guestabi.c:guestabi.o:c"
    for pair in $PAIRS; do
        src=${pair%%:*}; rest=${pair#*:}; obj="$OUT/obj/${rest%%:*}"; lang=${rest#*:}
        [ -f "$src" ] || continue
        if true; then
            echo "$src"
            if [ "$lang" = c ]; then $CC -std=gnu11 -O2 -g -Wall $FRONT_INC -c "$src" -o "$obj"
            else $CXX -std=gnu++20 -O2 -g $FRONT_INC $(pkg-config --cflags sdl3) -c "$src" -o "$obj"; fi
        fi
    done
    LIBS="$XGPU_BUILD/libxgpu.a $(pkg-config --libs sdl3) -ldl -lstdc++ $LIBS"
    LINK="$CXX"
else
    rm -f "$OUT/obj/front_glue.o" "$OUT/obj/front.o" "$OUT/obj/xfront.o" "$OUT/obj/guestabi.o"
fi
rm -f "$OUT"/obj/hle_*.o "$OUT"/obj/input_*.o
if [ -s "$OUT/gen/hle_sources.txt" ]; then
    $CC -std=gnu11 -O2 -g -Wall $COMPAT -c "$OUT/gen/hle_glue.c" -o "$OUT/obj/hle_glue.o"
    while read -r src; do
        echo "$src"
        $CC -std=gnu11 -O2 -g -w $COMPAT ${INPUT_DIR:+-I"$INPUT_DIR"} -include "$OUT/gen/hle_names.h" -c "$src" -o "$OUT/obj/hle_$(basename "$src" .c).o"
    done < "$OUT/gen/hle_sources.txt"
fi
if [ -n "$INPUT_DIR" ]; then
    for src in "$INPUT_DIR"/pad/pad.c "$INPUT_DIR"/pad/pad_keys.c "$INPUT_DIR"/pad/pad_map.c "$INPUT_DIR"/xapi_pad/xapi_pad.c; do
        [ -f "$src" ] || continue
        $CC -std=gnu11 -O2 -g -w $COMPAT -I"$INPUT_DIR" -c "$src" -o "$OUT/obj/input_$(basename "$src" .c).o"
    done
    LIBS="-ldl $LIBS"
fi
rm -f "$OUT"/obj/game_*.o
if [ -n "$GAME_DIR$GAME_SOURCES" ]; then
    for src in ${GAME_DIR:+"$GAME_DIR"/*.c "$GAME_DIR"/*.cpp} $(echo "${GAME_SOURCES:-}" | tr ':' ' '); do
        [ -f "$src" ] || continue
        obj="$OUT/obj/game_$(basename "$src").o"
        echo "$src"
        case "$src" in
            *.c) $CC -std=gnu11 -O2 -g -Wall $COMPAT -c "$src" -o "$obj" ;;
            *) ${CXX:-g++} -std=gnu++20 -O2 -g $COMPAT ${GAME_CXXFLAGS:-} -c "$src" -o "$obj"; LINK=${CXX:-g++} ;;
        esac
    done
fi
$LINK -o "$OUT/${EXE_NAME:-game}" "$OUT"/obj/*.o ${RUNTIME_LIB:+-Wl,--whole-archive "$RUNTIME_LIB" -Wl,--no-whole-archive} \
    -Wl,--gc-sections ${GAME_LIBS:-} $LIBS
echo "built $OUT/${EXE_NAME:-game}"
