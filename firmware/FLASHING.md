# Putting the firmware on the board

*English · [Nederlands](FLASHEN.md)*

For a Seeed Studio XIAO ESP32-C3. A new board gets the firmware once over the USB cable; after that every
next version goes over the air. You need a USB-C cable that carries data as well (not every charging cable
does) and the files of the release:

- `theDomlamp-<version>-xiao-esp32c3-factory.bin` for the first time;
- `theDomlamp-<version>-xiao-esp32c3-update.bin` for a lamp that already runs.

Do this before the board goes into the base: you can still reach the BOOT button then.

## First time, in the browser

The easiest: nothing to install. Works in Chrome or Edge on a computer, not in Safari and not on an iPhone
or iPad.

1. Plug the board into the computer with the USB cable.
2. Open <https://espressif.github.io/esptool-js/> and click *Connect*. In the window choose the port of the
   board (*USB JTAG/serial debug unit*).
3. Enter `0x0` at *Flash Address* and choose the file `…-factory.bin`.
4. Click *Program* and wait until it is done. Pull the cable out and plug it in again.

If the board does not show up in the window, hold the BOOT button while you plug the cable in.

## First time, with esptool

For those who have Python: `pip install esptool`, and then

```sh
esptool.py --chip esp32c3 write_flash 0x0 theDomlamp-<version>-xiao-esp32c3-factory.bin
```

## Updating a lamp that already runs

No cable, and the settings stay.

1. Open the lamp in the browser (its address on your own wifi).
2. Go to *Config → Security & Updates → Manual OTA Update*.
3. Choose the file `…-update.bin` and wait until the lamp restarts.

The version is then on the info page at *Dom firmware*.

## Checking

- **The file:** `shasum -a 256 <file>` should equal the line in `SHA256SUMS.txt` of the same release.
- **The board:** after the first time it sends out its own wifi, `theDomlamp-` plus six characters (password `wled1234`). See
  "First start" in the [manual](README.md).

## From source

Those who build themselves flash with PlatformIO; see "From source" in the [manual](README.md).
