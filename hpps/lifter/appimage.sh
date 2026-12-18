#!/bin/sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/build}
EXE=$OUT/hpps
[ -x "$EXE" ] || { echo "no $EXE: build it first (lifter/build.sh)"; exit 1; }
TOOL=${APPIMAGETOOL:-$(command -v appimagetool || true)}

APPDIR=$OUT/appimage/HPPS.AppDir
rm -rf "$APPDIR"
mkdir -p "$APPDIR/payload/lib"

cp "$EXE" "$APPDIR/payload/hpps"
PROGS="$APPDIR/payload/hpps"
EDITION_PROGS=
for e in hpps_pal hpps_ntsc; do
    [ -x "$OUT/$e" ] || continue
    cp "$OUT/$e" "$APPDIR/payload/$e"
    PROGS="$PROGS $APPDIR/payload/$e"
    EDITION_PROGS="$EDITION_PROGS $OUT/$e"
done
if [ -x "$OUT/hpps_launcher" ]; then
    cp "$OUT/hpps_launcher" "$APPDIR/payload/hpps_launcher"
    PROGS="$PROGS $APPDIR/payload/hpps_launcher"
fi
for PROG in $PROGS; do strip --strip-all "$PROG"; done
for PROG in $PROGS; do
python3 -I - "$PROG" <<'EOF'
import struct, sys
path = sys.argv[1]
data = bytearray(open(path, 'rb').read())
assert data[:4] == b'\x7fELF' and data[4] == 2, 'not a 64-bit ELF'
phoff, = struct.unpack_from('<Q', data, 0x20)
phentsize, phnum = struct.unpack_from('<HH', data, 0x36)
new = b'bin/lib/ld.so\0'
for i in range(phnum):
    o = phoff + i * phentsize
    p_type, = struct.unpack_from('<I', data, o)
    if p_type == 3:
        off, = struct.unpack_from('<Q', data, o + 8)
        size, = struct.unpack_from('<Q', data, o + 32)
        assert len(new) <= size, 'interpreter path too long'
        data[off:off + size] = new + b'\0' * (size - len(new))
        struct.pack_into('<Q', data, o + 32, len(new))
        struct.pack_into('<Q', data, o + 40, len(new))
        break
else:
    sys.exit('no PT_INTERP')
open(path, 'wb').write(data)
EOF
done

LAUNCHER=
[ -x "$OUT/hpps_launcher" ] && LAUNCHER=$OUT/hpps_launcher
LIBS=$(ldd "$EXE" $EDITION_PROGS $LAUNCHER | awk '$2 == "=>" && $3 ~ /^\// {print $3}' | sort -u)
for l in $LIBS; do cp -L "$l" "$APPDIR/payload/lib/"; done
for n in libc.so.6 libm.so.6 libmvec.so.1 libdl.so.2 libpthread.so.0 librt.so.1 libresolv.so.2 libutil.so.1; do
    p=$(ldconfig -p | awk -v n="$n" '$1 == n && /x86-64/ {print $NF; exit}')
    [ -n "$p" ] && cp -L "$p" "$APPDIR/payload/lib/"
done
cp -L /lib64/ld-linux-x86-64.so.2 "$APPDIR/payload/lib/ld.so"
chmod +x "$APPDIR/payload/lib/ld.so"

SHADER_LISTS=${SHADER_LISTS:-$OUT/shadercache}
mkdir -p "$APPDIR/payload/shadercache"
for f in "$SHADER_LISTS"/xgpu_*.bin; do
    [ -f "$f" ] || continue
    n=${f##*/}
    [ "$n" = xgpu_pipeline_cache.bin ] && continue
    case $n in *_base.bin) ;; *) n=${n%.bin}_base.bin ;; esac
    cp "$f" "$APPDIR/payload/shadercache/$n"
    echo "shader list: $n"
done

mkdir -p "$APPDIR/payload/licenses" "$APPDIR/licenses"
cp -f "$HERE"/licenses/common/* "$HERE"/licenses/linux/* "$APPDIR/payload/licenses/"
cp -f "$HERE"/licenses/common/* "$HERE"/licenses/linux/* "$APPDIR/licenses/"

(cd "$APPDIR/payload" && find . -type f -exec sha1sum {} + | sort -k2 | sha1sum | cut -c1-40) > "$APPDIR/payload/.stamp"

cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
set -e
SELF=$(dirname "$(readlink -f "$0")")
DIR=$(dirname "${APPIMAGE:-$SELF}")
[ -n "$RECOMPLAUNCHER_DATA" ] && DIR=$RECOMPLAUNCHER_DATA
[ -n "$HPPS_DIR" ] && DIR=$HPPS_DIR
BIN=$DIR/bin
case " $* " in
*" --prepare "* | *" --game"*) ;;
*)
    if [ ! -f "$DIR/game/default.xbe" ] && [ ! -f "$DIR/default.xbe" ]; then
        msg="No game/default.xbe in $DIR. Put the game's files in a folder called game beside the AppImage."
        echo "$msg" >&2
        command -v zenity >/dev/null && zenity --error --text="$msg" 2>/dev/null || true
        exit 1
    fi
    ;;
esac
mkdir -p "$BIN"
if [ -f "$DIR/.hpps-stamp" ] && [ ! -d "$DIR/obj" ]; then
    for n in hpps.toml debug.env game_check.txt shadercache logs; do
        if [ -e "$DIR/$n" ] && [ ! -e "$BIN/$n" ]; then mv "$DIR/$n" "$BIN/$n"; fi
    done
    rm -rf "$DIR/lib"
    rm -f "$DIR/hpps" "$DIR/hpps_pal" "$DIR/hpps_ntsc" "$DIR/hpps_launcher" "$DIR/.hpps-stamp"
fi
if ! cmp -s "$SELF/payload/.stamp" "$BIN/.hpps-stamp"; then
    rm -rf "$BIN/lib"
    cp -r "$SELF/payload/lib" "$BIN/lib"
    for e in hpps hpps_pal hpps_ntsc hpps_launcher; do
        if [ -f "$SELF/payload/$e" ]; then cp -f "$SELF/payload/$e" "$BIN/$e.new" && mv -f "$BIN/$e.new" "$BIN/$e"; fi
    done
    mkdir -p "$BIN/shadercache"
    for f in "$SELF"/payload/shadercache/*; do
        if [ -f "$f" ]; then cp -f "$f" "$BIN/shadercache/"; fi
    done
    rm -rf "$BIN/licenses"
    cp -r "$SELF/payload/licenses" "$BIN/licenses"
    cp -f "$SELF/payload/.stamp" "$BIN/.hpps-stamp"
fi
cd "$DIR"
export LD_LIBRARY_PATH="$BIN/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export XBOX_LOG_DIR=${XBOX_LOG_DIR:-bin/logs}
if [ -x ./bin/hpps_launcher ]; then exec ./bin/hpps_launcher "$@"; fi
exec ./bin/hpps "$@"
EOF
chmod +x "$APPDIR/AppRun"

cat > "$APPDIR/hpps.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Harry Potter and the Philosopher's Stone (Xbox Recomp)
Exec=hpps
Icon=hpps
Categories=Game;
Terminal=false
EOF
python3 -I - "$HERE/../port/res/app.ico" "$APPDIR/hpps.png" <<'EOF'
import struct, sys, zlib
try:
    from PIL import Image
    ico = Image.open(sys.argv[1])
    ico.size = max(ico.info['sizes'])
    ico.load()
    ico.convert('RGBA').save(sys.argv[2], 'PNG', optimize=True)
    print('icon: port/res/app.ico at %dx%d' % ico.size)
    sys.exit(0)
except Exception as e:
    print('icon: app.ico not read (%s), a plain one' % e)
sys.argv[1] = sys.argv[2]
w = h = 64
rows = b''.join(b'\0' + bytes((0x74, 0x1c, 0x1c)) * w for _ in range(h))
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) \
    + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')
open(sys.argv[1], 'wb').write(png)
EOF
ln -sf hpps.png "$APPDIR/.DirIcon"

echo "AppDir: $APPDIR ($(du -sh "$APPDIR" | cut -f1))"
if [ -z "$TOOL" ]; then
    echo "appimagetool not found: install it (or set APPIMAGETOOL=...) and run this again to make the AppImage"
    exit 2
fi
rm -f "$OUT/HPPS-x86_64.AppImage" "$OUT/HPSS-Recomp.AppImage"
rm -rf "$OUT/appimage/HPPS-PAL.AppDir" "$OUT/appimage/HPPS-NTSC.AppDir"
cp -f "$HERE/recomplauncher.json" "$APPDIR/recomplauncher.json"
IMG=$OUT/HPPS-Recomp.AppImage
if [ -n "$APPIMAGE_RUNTIME" ]; then
    ARCH=x86_64 "$TOOL" --no-appstream --runtime-file "$APPIMAGE_RUNTIME" "$APPDIR" "$IMG"
else
    ARCH=x86_64 "$TOOL" --no-appstream "$APPDIR" "$IMG"
fi
echo "AppImage: $IMG (every edition built; hpps runs the edition of the disc)"
R=$OUT/appimage/release
rm -rf "$R"
mkdir -p "$R/game"
cp "$IMG" "$R/"
cp -r "$APPDIR/licenses" "$R/licenses"
cp -f "$HERE/recomplauncher.json" "$R/recomplauncher.json"
ZIP=$OUT/HPPS_${HPPS_VERSION:-0.0.0}_X86_64_LINUX_APPIMAGE.zip
( cd "$R" && rm -f "$ZIP" && python3 -c "
import os, sys, zipfile
with zipfile.ZipFile(sys.argv[1], 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for root, dirs, files in os.walk('.'):
        for d in dirs: z.write(os.path.join(root, d))
        for f in files: z.write(os.path.join(root, f))
" "$ZIP" )
echo "built $ZIP (HPPS-Recomp.AppImage, game/, licenses/)"
