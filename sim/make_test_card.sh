#!/bin/bash
# A disposable card for the Files tests (docs/FILE-MANAGER.md), simulator only.
#
#   sim/make_test_card.sh <simulator run directory>
#
# Recreates Documents, Pictures, Downloads and Deep on the simulator's card
# (sim_fs) and replaces the internal-storage stand-in (sim_flash). Any other
# folder of sim_fs is left alone. Never point it at a real card.
set -e
RUN=${1:?usage: make_test_card.sh <simulator run directory>}
cd "$RUN"
[ -d sim_fs ] || { echo "no sim_fs here: is this a simulator run directory?" >&2; exit 1; }
rm -rf sim_fs/Documents sim_fs/Pictures sim_fs/Downloads sim_fs/Deep sim_flash
mkdir -p sim_fs/Documents/Old sim_fs/Pictures sim_fs/Downloads/lang/en sim_fs/Deep/a/b/c sim_flash/faces
printf 'Shopping list\n- milk\n- bread\n\nCaf\xc3\xa9 at 10:00\n' > sim_fs/Documents/notes.txt
printf 'old\n' > sim_fs/Documents/Old/draft.txt
head -c 300000 /dev/urandom > sim_fs/Documents/blob.bin
python3 - <<'PY'
import zlib, struct
def png(path, w, h):
    raw = b''.join(b'\x00' + bytes(v for x in range(w) for v in (x*255//w, y*255//h, 160)) for y in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
png('sim_fs/Pictures/gradient.png', 320, 200)
png('sim_fs/Pictures/huge.png', 900, 900)
png('sim_fs/Downloads/gradient.png', 320, 200)
png('sim_fs/Downloads/huge.png', 900, 900)
open('sim_fs/Downloads/bad.png', 'wb').write(b'\x89PNG not really')
PY
printf '\x7fELF fake module for the simulator' > sim_fs/Downloads/hello.so
printf 'demo.hello\tHello\n' > sim_fs/Downloads/lang/en/demo.hello.lang
printf 'not an elf' > sim_fs/Downloads/broken.so
for d in a a/b a/b/c; do printf 'x\n' > sim_fs/Deep/$d/f.txt; done
printf 'face' > sim_flash/faces/face_x.so
printf 'state' > sim_flash/clock.cfg
rm -f sim_fs/apps/hello.so sim_fs/lang/en/demo.hello.lang     # a previous install test

# Personalization packages (docs/PACKAGES.md): one of each type, and some
# that must be refused. FONT is an LVGL binary font; the simulator's LVGL
# tree has sample ones (Montserrat, OFL) that are used only on this card.
FONT=${FONT:-$(ls /root/sim-src/sim/lvgl/demos/widgets/assets/font/montserrat-24.fnt 2>/dev/null)}
P=sim_fs/pocketos/packages
rm -rf $P; mkdir -p $P
python3 - "$P" <<'PY'
import os, struct, sys, zlib
P = sys.argv[1]
def bmp(path, w, h, fn):
    row = (w * 3 + 3) & ~3
    data = bytearray()
    for y in range(h - 1, -1, -1):
        line = bytearray()
        for x in range(w):
            r, g, b = fn(x, y)
            line += bytes((b, g, r))
        data += line + b'\0' * (row - w * 3)
    hdr = b'BM' + struct.pack('<IHHI', 54 + len(data), 0, 0, 54)
    dib = struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, len(data), 2835, 2835, 0, 0)
    open(path, 'wb').write(hdr + dib + data)
def png(path, w, h, fn):
    raw = b''.join(b'\x00' + bytes(v for x in range(w) for v in fn(x, y)) for y in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
def pkg(id, text, files=()):
    os.makedirs(f'{P}/{id}', exist_ok=True)
    open(f'{P}/{id}/package.txt', 'w').write(text)
# a wallpaper: dusk, 240x536
os.makedirs(f'{P}/dusk', exist_ok=True)
bmp(f'{P}/dusk/dusk.bmp', 240, 536, lambda x, y: (40 + y * 180 // 536, 20 + y * 60 // 536, 90 - y * 60 // 536))
pkg('dusk', 'format=1\ntype=wallpaper\nid=dusk\nname=Dusk\nversion=1.0.0\nauthor=PocketOS tests\ndescription=A violet to orange sky.\nfile=dusk.bmp\n')
# a theme: colour, 12-hour clock, its own lock picture, the font and animation below
os.makedirs(f'{P}/ocean', exist_ok=True)
bmp(f'{P}/ocean/lock.bmp', 240, 536, lambda x, y: (0, 40 + y * 100 // 536, 80 + y * 120 // 536))
pkg('ocean', '# a test theme\nformat=1\ntype=theme\nid=ocean\nname=Ocean\nversion=0.2\nclock_color=#40C8E0\nclock24=no\nwallpaper_lock=lock.bmp\nfont=round24\nanimation=pulse\nfuture_key=ignored\n')
# an animation: a pulsing dot, 4 frames of 120x120
os.makedirs(f'{P}/pulse', exist_ok=True)
for i, r in enumerate((20, 32, 44, 32)):
    png(f'{P}/pulse/f{i}.png', 120, 120, lambda x, y, r=r: (255, 120, 40) if (x - 60) ** 2 + (y - 60) ** 2 < r * r else (0, 0, 0))
pkg('pulse', 'format=1\ntype=animation\nid=pulse\nname=Pulse\nversion=1.0\nframes=f0.png, f1.png, f2.png, f3.png\nfps=4\n')
# refused: a newer format, a missing name, an id that is not the folder, a path in a name,
# an unknown type, a too-large animation frame
pkg('future', 'format=2\ntype=wallpaper\nid=future\nname=From the future\nversion=9.0\nfile=x.png\n')
pkg('noname', 'format=1\ntype=wallpaper\nid=noname\nversion=1.0\nfile=x.png\n')
pkg('wrongid', 'format=1\ntype=wallpaper\nid=other\nname=Wrong id\nversion=1.0\nfile=x.png\n')
pkg('escape', 'format=1\ntype=wallpaper\nid=escape\nname=Escape\nversion=1.0\nfile=../../prefs.txt\n')
pkg('sound', 'format=1\ntype=ringtone\nid=sound\nname=A ringtone\nversion=1.0\n')
os.makedirs(f'{P}/bigframes', exist_ok=True)
for i in range(2):
    png(f'{P}/bigframes/f{i}.png', 300, 100, lambda x, y: (0, 200, 0))
pkg('bigframes', 'format=1\ntype=animation\nid=bigframes\nname=Big frames\nversion=1.0\nframes=f0.png,f1.png\n')
PY
if [ -n "$FONT" ]; then
  mkdir -p $P/round24
  cp "$FONT" $P/round24/clock.fnt
  printf 'format=1\ntype=font\nid=round24\nname=Round 24\nversion=1.0\nauthor=Montserrat (OFL), LVGL sample\nfile=clock.fnt\n' > $P/round24/package.txt
fi
mkdir -p $P/notfont; printf 'not a font at all' > $P/notfont/x.bin
printf 'format=1\ntype=font\nid=notfont\nname=Not a font\nversion=1.0\nfile=x.bin\n' > $P/notfont/package.txt
echo "test card ready in $RUN"
