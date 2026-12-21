# Firmware of theDomlamp

*[Nederlands](README.nl.md) · English*

Version 0.2.1. The lamp runs plain WLED 16.0.1 with one usermod of its own: `domlamp`. The usermod fetches the
lighting plan of the Dom Tower (`https://utrechtdom.city/api/light`), sets the lamp's seven zones with it and
keeps a connection open over which the site can control the lamp. Everything else is WLED itself: setting up
wifi, the web page, updates, the current limit.

The lamp's board is the Seeed Studio XIAO ESP32-C3. Everything here was measured on that board unless it says
otherwise. For other boards, see *Other boards*.

## What is in this directory

| Path | What |
| --- | --- |
| `usermod_domlamp/usermod_domlamp.cpp` | The WLED side: segments, settings, info page. |
| `usermod_domlamp/domlamp_core.*` | The decisions: reading the plan, choosing the scene, transitions, fallback. Plain C++, without Arduino. |
| `usermod_domlamp/domlamp_fetch.*` | Fetching over HTTPS, in a task of its own. |
| `usermod_domlamp/domlamp_link.*` | The open connection to the site's relay, in a task of its own. |
| `usermod_domlamp/domlamp_net.h` | The TLS library and its settings, shared by fetching and linking. |
| `usermod_domlamp/domlamp_certs.h` | The two root certificates of Let's Encrypt. |
| `usermod_domlamp/library.json` | Turns the directory into a WLED usermod. |
| `platformio_override.ini` | The build environments. |
| `build.sh` | Fetches WLED (outside this repository) and builds. |
| `release.sh` | Makes the files of a release. |
| `ui/` | The style sheet and the presets for the lamp, and the script that puts them on it. |
| `test/` | Test of the core on an ordinary computer, without hardware. |

## Flashing

The short version, step by step: [`FLASHING.md`](FLASHING.md).

### With the files of a release

Every release carries two files for the XIAO ESP32-C3:

- `theDomlamp-<version>-xiao-esp32c3-factory.bin`: bootloader, partition table and firmware in one file, for
  the first time. Flash it at address `0x0`:
  - in the browser (Chrome or Edge), with the board on USB: <https://espressif.github.io/esptool-js/>,
    connect, address `0x0`, choose the file, *Program*;
  - or with esptool: `esptool.py --chip esp32c3 write_flash 0x0 theDomlamp-<version>-xiao-esp32c3-factory.bin`.

  If the board does not show up, hold the BOOT button while you plug in the USB cable.
- `theDomlamp-<version>-xiao-esp32c3-update.bin`: the firmware alone, for a lamp that already runs. In WLED go
  to *Config → Security & Updates → Manual OTA Update* and choose the file; the settings stay.

There are also two files for a plain ESP32 devkit (`…-esp32-factory.bin` and `…-esp32-update.bin`); read
*Other boards* first.

Check a downloaded file with `shasum -a 256` against `SHA256SUMS.txt` from the same release. The firmware's
version is on the lamp's info page at *Dom firmware*.

### From source

Required: git, node/npm and PlatformIO (`uv tool install platformio`).

```sh
./build.sh domlamp_esp32c3    # Seeed Studio XIAO ESP32-C3, data on GPIO 10 (pin D10)
./build.sh                    # plain ESP32, 4 MB
./build.sh domlamp_esp32_lean # plain ESP32 without audioreactive
./build.sh domlamp_esp32s2    # ESP32-S2 (Wemos/Lolin S2 Mini)
```

The script clones WLED `v16.0.1` into `~/.cache/domlamp-fw/WLED` (or into `$DOMLAMP_WLED_DIR`), makes a
symlink `usermods/domlamp` to this directory and copies `platformio_override.ini`. The firmware lands in
`build/<environment>.bin`.

- **First time, over USB:** `./build.sh domlamp_esp32c3 -t upload --upload-port /dev/cu.usbmodemXXXX`. That
  also writes the bootloader and the partition table.
- **After that:** in WLED go to *Config → Security & Updates → Manual OTA Update* and choose
  `build/domlamp_esp32c3.bin`. The settings stay.

The test of the core runs without hardware: `sh test/run.sh`.

## First start

1. **Wifi.** The lamp starts as an access point named `theDomlamp-` plus six characters (password `wled1234`,
   WLED's default). Join it and choose your own network. 2.4 GHz only.
2. **Done.** The build sets the rest: SK6812 RGBW, 44 pixels, data on GPIO 10, a current limit of 2000 mA, the
   clock over NTP in the Central European time zone, full brightness. Within a few minutes the lamp follows
   the tower. From then on it is at `http://thedomlamp.local`.

If you build a lamp with another strip or another board, set the type, the number of pixels and the data pin
in *Config → LED Preferences*. Leave *Auto-calculate white* on **None**: the plan sets the white channel
itself. Leave WLED's transition style on *Fade*.

## What the lamp does

- **It follows the tower's plan.** The plan runs 36 hours ahead and the lamp plays it by its own clock. It
  fetches the plan again when the relay says it changed, and otherwise every half hour.
- **Seven zones**, from the foot to the roof: `foot`, `first_square`, `gallery1`, `second_square`, `gallery2`,
  `lantern`, `roof`. A scene gives a colour and a strength per zone, or per pixel (see below).
- **Transitions** are drawn by the lamp itself, pixel by pixel: `fade` (everything at once), `candle_on` (from
  the roof to the foot) and `candle_off` (from the foot to the roof). To try one, at any moment:
  `{"Domlamp":{"try":"candle_on"}}` to `/json/state`.
- **Looks per pixel.** The plan can also give a scene as 44 pixels, each with a colour and a strength
  (`looks`). The lamp then draws them itself; WLED's segments get the colours per zone, so that WLED's screen
  shows something sensible. If the strip does not fit (not 44 pixels), the lamp falls back on the zones.

## Segments

A lamp starts with seven segments, one per zone, with the roof as segment 0. The strip runs up one side of the
mast and down the other; the firmware makes a LED map (`ledmap.json`) itself that lays the two pixels of each
height side by side. An effect of WLED therefore runs over the 22 heights.

- The usermod sets only the first colour and the brightness of those segments.
- With `merge-sides` off, every zone gets two segments: 0 to 6 on the way up (foot to roof) and 7 to 13 on the
  way down (roof to foot).
- If your strip runs differently, set *Start* and *Stop* per segment in WLED, save the segments as a preset
  and choose it at *Apply preset at boot*. WLED remembers segments only in presets.
- A segment that does not exist is skipped.

## Using the lamp yourself

- **WLED's master brightness and on/off button are yours.** The usermod does not touch them.
- **A preset or a colour you choose in WLED stays** until you let the lamp follow again. Following goes on and
  off in three ways: the button at *Dom tower* on the info page, the `enabled` box in the settings (that is
  also the state after a restart), or `{"Domlamp":{"enabled":false}}` through the JSON API or in a preset.
- When you switch following on again, the lamp shows the scene of that moment at once.

## Linking with the site

The lamp keeps one connection open to the relay of utrechtdom.city (`link-url`). Whoever knows the lamp's link
code can control it from the site, also from outside its own network.

- **The code** (eight characters) is made by the lamp itself at its first start. It is on the info page at
  *Dom link code*, with the state of the connection.
- **Linking** is done on utrechtdom.city under the lamp: you enter the code, the lamp shows a pair of colours
  and you pick the matching picture on the site.
- **What the site sends:** the tower's light as the site shows it, still looks per pixel, and moving looks as
  WLED effects per zone, which the lamp plays itself.
- **Letting go:** twelve seconds after the last frame the lamp follows the tower again, unless the site asks
  it to hold a look longer.
- **A preset of your own wins.** With following off the connection stays open, but the lamp shows nothing of
  what comes in until someone takes it over on the site again.
- **Switching it off:** empty `link-url`. The lamp then follows the plan only.
- If the connection drops, the lamp tries again after 5 seconds, rising to a minute.

The connection runs over https with the same certificate check as fetching the plan.

## Settings on the lamp

The site can have the lamp do a few things that it then does by itself, also without a server:

- **Strength:** dims everything the lamp draws itself (the plan, the fixed times, the wake look and the night
  look).
- **Waking:** on the chosen days the lamp comes up over a run-up of 0 to 60 minutes, from the roof to the
  foot, to the wake look, and holds it for the set number of minutes.
- **Going to sleep:** on the chosen days the lamp dims to the night look and holds it until the set time.
  Waking wins where they overlap.
- **Notifications:** a short effect on all zones, after which the lamp returns to what it showed. At home:
  `{"Domlamp":{"notify":{"s":10,"fx":2,"sx":128,"ix":128,"bri":255,"col":[[0,80,255,60],[0,0,0,0]]}}}` to
  `/json/state` or in a preset (which is how Home Assistant can choose it).
- **Lighting software** (sACN, Art-Net, DDP, WLED's realtime UDP) allowed or shut out. A new lamp is set to
  "Multi RGBW" for sACN and Art-Net: four channels per pixel, 176 channels for 44 pixels.

Who wins when more than one plays: lighting software (if allowed), then a notification, then waking or going
to sleep, then what the site holds, then the plan, then the fixed times.

The settings are in the usermod under `settings` and survive a restart.

## Settings of the usermod

*Config → Usermods → Domlamp.* A change through `/json/cfg` may name a single field: what you leave out stays.

| Field | Default | Meaning |
| --- | --- | --- |
| `enabled` | on | Follow the Dom Tower. |
| `url` | `https://utrechtdom.city/api/light` | Where the plan is. `http://` works too (for a trial at home). `https` only on port 443. |
| `interval` | 0 | Seconds between two fetches. 0 = what the server asks. |
| `verify-certificate` | on | Check the server's certificate. |
| `first-segment` | 0 | The lamp's first segment. |
| `merge-sides` | on | One segment per zone with both sides of the strip in it. Takes effect after a restart. |
| `two-segments-per-zone` | on | Counts only with `merge-sides` off: two segments per zone. |
| `create-segments` | on | Make segments when WLED has only one. |
| `fallback-on` / `fallback-off` | 17:00 / 23:00 | Warm white without a plan, local time. May cross midnight. Equal times = always on. |
| `fallback-level` | 255 | Brightness of that warm white. |
| `store-plan-hours` | 6 | How often at most the plan goes to flash. 0 = never. |
| `link-url` | `https://utrechtdom.city/api/link` | The relay. Empty = off. |
| `link-code` | empty | This lamp's link code. Empty or invalid = the lamp makes one itself and keeps it. |
| `settings` | nothing scheduled, everything allowed, full strength | The settings on the lamp, as 170 hex characters; the site sets them. |
| `dark-zones` | empty | Zones that stay dark whatever the tower does: numbers from the foot (1) to the roof (7), for example `3` or `3,5`. |

## Without internet

- The lamp follows the last plan by its own clock, up to 36 hours ahead.
- The plan goes to flash at most once every 6 hours. After a restart the lamp uses that plan, if it knows the
  time.
- When the plan has run out, or there never was one: warm white (the white channel only) between
  `fallback-on` and `fallback-off`.
- If the lamp does not know the time, it is on in warm white. A lamp that stays dark looks broken.
- After a failed attempt the lamp waits twice as long each time, up to 15 minutes.

## The clock

The lamp uses WLED's clock (NTP) and compares it with the server's time in the plan. If the clock is more than
an hour off, the lamp sets it from the plan and asks NTP again. The line *Dom clock* on the info page says
where the clock has its time from.

## Certificate

WLED 16 is built on a framework in which TLS is switched off. That is why a TLS library of its own comes with
it: BearSSL, through `ESP_SSLClient` 3.1.3.

- **The certificate is checked**, against the two roots of Let's Encrypt (ISRG Root X1 and X2), which are in
  the firmware. They expire in 2035 and 2040.
- **The risk:** if the server moves to another issuer, the lamp refuses the plan. You then see an error on the
  info page; the lamp falls back on the old plan and then on warm white. The way out: switch
  `verify-certificate` off, or new firmware with the right root.
- With the check off the connection is still encrypted, but someone on the network can pose as the server.

## Info page

Under *Info* in WLED:

| Line | What |
| --- | --- |
| *Dom tower* | The button for following on and off. |
| *Dom scene* | The scene now, and where it comes from (plan, stored plan, fallback). |
| *Dom next* | The next change. |
| *Dom last fetch* | How long ago the plan was fetched, and how long that took. |
| *Dom error* | The last error, if there is one. |
| *Dom clock* | Where the clock has its time from, and whether it was corrected. |
| *Dom link code* | The link code and the state of the connection. Only when `link-url` is filled in. |
| *Dom settings* | Waking, going to sleep, lighting software, notifications and strength. |
| *Dom firmware* | The version of this firmware. |
| *Dom memory* | The free memory and the largest free block. |
| *Dom fetch stack* | How much stack the fetch task had left. |
| *Dom load* | How long the loop and the idle task had to wait at most, and the least free memory since the start. |
| *Dom idle* | How often the idle task ran, and its last long waits. |

`/json/state` gives the same state under `Domlamp`, and under `Domlamp.drawn` what the lamp is drawing itself
at that moment, per pixel.

## Presets and looks

`ui/install.sh <address of the lamp>` puts the style sheet with the site's colours and the presets on a
flashed lamp: Follow the Dom Tower (1), Warm white (2), Orange (3), Off (4) and the looks of the site (20 and
up). The script overwrites the presets that are on the lamp. An update over wifi leaves them.

In the build itself: brand "theDomlamp", address `thedomlamp.local` and a setup network with a name of its own
per lamp. The WLED logo, the welcome page and the menus are WLED's.

## Other boards

| Environment | Board | What works |
| --- | --- | --- |
| `domlamp_esp32c3` | Seeed Studio XIAO ESP32-C3 | Everything described here. The lamp's board. |
| `domlamp_esp32` | plain ESP32, 4 MB | Builds and runs, but memory is too tight: with the connection to the site open, every fetch of the plan failed on an ESP32-D0WD-V3. The `…-esp32-…` files of a release are this build. |
| `domlamp_esp32_lean` | the same board, without audioreactive | Fetching works, with about 2 kB to spare. WLED's microphone does not work. |
| `domlamp_esp32s2` | Wemos/Lolin S2 Mini | Too little memory for a secure connection: fetches no plan and does not link, follows the fixed times only. |

The current limit is 2000 mA on the C3 and the S2 (all current runs through the board) and 2500 mA on the
ESP32.

## Known limits

- **Open pages cost memory.** The lamp allows two websockets at most; a third closes the oldest. If memory
  still gets too fragmented to fetch the plan, the lamp closes its connection to the site, fetches the plan
  and opens the connection again.
- **One LED output.** The build uses all four RMT blocks of the C3 for the one strip, because otherwise the
  LEDs flash now and then while the connection to the site is open. A second LED output is not possible
  because of it.
- **Low brightness:** at a very low master brightness few steps are left and you see a transition move in
  steps.
- **A gradient within one room** of the lamp is hardly visible: every pixel lights the whole room.
- **The usermod is called `Domlamp`** in the settings and the JSON API, with a capital.

## Licence

EUPL 1.2, the same licence as WLED. See `LICENSE.md` in the root of the repository.
