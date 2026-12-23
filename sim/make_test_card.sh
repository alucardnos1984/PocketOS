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
echo "test card ready in $RUN"
