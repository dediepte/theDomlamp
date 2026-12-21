#!/bin/sh
# Builds WLED with the domlamp usermod. WLED itself is not part of this repository: it is cloned at a
# fixed release next to it (default ~/.cache/domlamp-fw/WLED, or $DOMLAMP_WLED_DIR).
#
#   ./build.sh                       the ESP32 build
#   ./build.sh domlamp_esp32c3       another environment from platformio_override.ini
#   ./build.sh domlamp_esp32 -t upload --upload-port /dev/cu.usbserial-XXXX
#
# Needs: git, node/npm (WLED builds its web UI), PlatformIO (`uv tool install platformio`).
set -eu
WLED_TAG=v16.0.1
here=$(cd "$(dirname "$0")" && pwd)
wled=${DOMLAMP_WLED_DIR:-$HOME/.cache/domlamp-fw/WLED}
env=${1:-domlamp_esp32}
[ $# -gt 0 ] && shift

if [ ! -d "$wled/.git" ]; then
  mkdir -p "$(dirname "$wled")"
  git clone --depth 1 --branch "$WLED_TAG" https://github.com/wled/WLED "$wled"
fi
have=$(git -C "$wled" describe --tags --exact-match 2>/dev/null || echo unknown)
if [ "$have" != "$WLED_TAG" ]; then
  echo "WLED in $wled is at '$have', expected $WLED_TAG" >&2
  exit 1
fi
[ -d "$wled/node_modules" ] || (cd "$wled" && npm ci)

# WLED 16 takes a usermod as a PlatformIO library in usermods/<name>, chosen with custom_usermods.
ln -sfn "$here/usermod_domlamp" "$wled/usermods/domlamp"
cp "$here/platformio_override.ini" "$wled/platformio_override.ini"

# Three changes to code that is not ours, made in the clone and its libraries (each only once):
# - NeoPixelBus: the number of RMT memory blocks of an LED output as a define (NEO_RMT_MEM_BLOCKS, default 1 as it was)
# - WLED's info page: wait for the LEDs to finish sending before measuring the largest free block, as WLED does
#   itself in its loop (wled.cpp); the measurement switches interrupts off and garbles a frame on the C3
# - WLED's state: a segment whose effect changes is marked for a reset, and that reset (at the next frame) wiped the
#   pixels painted in the same request ("i"), leaving a frozen black segment: Warm wit after Kaarsen lit only the
#   galleries (15 Dec 2026). The reset now leaves the pixels of a frozen segment as they are (FX_fcn.cpp).
(cd "$wled" && pio pkg install -e "$env" >/dev/null)
for f in "$wled"/.pio/libdeps/"$env"/NeoPixelBus*/src/internal/methods/NeoEsp32RmtMethod.h; do
  [ -f "$f" ] || continue
  grep -q NEO_RMT_MEM_BLOCKS "$f" || perl -0pi -e 's/( *)config\.mem_block_num = 1;/#ifndef NEO_RMT_MEM_BLOCKS\n#define NEO_RMT_MEM_BLOCKS 1\n#endif\n$1config.mem_block_num = NEO_RMT_MEM_BLOCKS;/' "$f"
  grep -q NEO_RMT_MEM_BLOCKS "$f" || { echo "could not patch $f" >&2; exit 1; }
done
j="$wled/wled00/json.cpp"
grep -q domlamp_wait_leds "$j" || perl -pi -e 's/^(\s*)root\[F\("maxalloc"\)\] = getContiguousFreeHeap\(\);/$1\{ unsigned domlamp_wait_leds = millis(); while (strip.isUpdating() && millis() - domlamp_wait_leds < 150) delay(1); }\n$1root[F("maxalloc")] = getContiguousFreeHeap();/' "$j"
grep -q domlamp_wait_leds "$j" || { echo "could not patch $j" >&2; exit 1; }
x="$wled/wled00/FX_fcn.cpp"
grep -q domlamp_keep_painted "$x" || perl -pi -e 's/^(\s*)if \(pixels\) (for \(size_t i = 0; i < length\(\); i\+\+\) pixels\[i\] = BLACK;)/$1if (pixels && !freeze) $2 \/\/ domlamp_keep_painted: a frozen segment keeps what was painted/' "$x"
grep -q domlamp_keep_painted "$x" || { echo "could not patch $x" >&2; exit 1; }

(cd "$wled" && pio run -e "$env" "$@")

mkdir -p "$here/build"
cp "$wled/.pio/build/$env/firmware.bin" "$here/build/$env.bin"
echo "firmware: $here/build/$env.bin"
