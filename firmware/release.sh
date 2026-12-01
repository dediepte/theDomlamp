#!/bin/sh
# Builds the files of a release into build/release/, two per board:
#   theDomlamp-<version>-<board>-factory.bin   bootloader, partition table and firmware in one image, for a
#                                              first flash at address 0x0
#   theDomlamp-<version>-<board>-update.bin    the firmware alone, for WLED's own "Manual OTA Update"
# and SHA256SUMS.txt. The boards: xiao-esp32c3 (Seeed Studio XIAO ESP32-C3, the board of the lamp) and esp32
# (a plain ESP32 devkit). The version is DOMLAMP_VERSION in platformio_override.ini.
# Needs what build.sh needs. Publishing the files (a tag, a release) stays a step by hand.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
wled=${DOMLAMP_WLED_DIR:-$HOME/.cache/domlamp-fw/WLED}
version=$(sed -n "s/.*-D DOMLAMP_VERSION='\"\([^\"]*\)\"'.*/\1/p" "$here/platformio_override.ini")
[ -n "$version" ] || { echo "no DOMLAMP_VERSION in platformio_override.ini" >&2; exit 1; }
sh "$here/test/run.sh"
pio_home=${PLATFORMIO_CORE_DIR:-$HOME/.platformio}
out=$here/build/release
mkdir -p "$out"
names=
# environment, name in the file, chip, address of the bootloader (the C3 starts at 0x0, the ESP32 at 0x1000)
for board in "domlamp_esp32c3 xiao-esp32c3 esp32c3 0x0" "domlamp_esp32 esp32 esp32 0x1000"; do
  set -- $board
  env=$1 name=theDomlamp-$version-$2 chip=$3 boot=$4
  "$here/build.sh" "$env"
  build=$wled/.pio/build/$env
  # the layout the framework itself flashes: bootloader, partitions 0x8000, boot_app0 0xe000, firmware 0x10000
  pio pkg exec -p tool-esptoolpy -- esptool.py --chip "$chip" merge_bin -o "$out/$name-factory.bin" \
    --flash_mode keep --flash_freq keep --flash_size keep \
    "$boot" "$build/bootloader.bin" 0x8000 "$build/partitions.bin" \
    0xe000 "$pio_home/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" 0x10000 "$build/firmware.bin"
  cp "$build/firmware.bin" "$out/$name-update.bin"
  names="$names $name-factory.bin $name-update.bin"
done
(cd "$out" && shasum -a 256 $names > SHA256SUMS.txt && cat SHA256SUMS.txt)
