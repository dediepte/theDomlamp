# theDomlamp

*English · [Nederlands](README.nl.md)*

The Dom Tower of Utrecht as a lamp for your home, at 1:250 scale and off the 3D printer. The lamp follows
the lighting of the real tower: warm white after sunset, dimmed after eleven, and a colour when the Dom
wears one.

The tower itself, live and in 3D, is at [utrechtdom.city](https://utrechtdom.city).

## What is here

| Folder | What | State | Licence |
| --- | --- | --- | --- |
| [`firmware/`](firmware/) | WLED 16 with the `domlamp` usermod: fetches the lighting plan, sets the lamp's seven zones and keeps a link to the site open. | Version 0.2.1, on the lamp's board (Seeed Studio XIAO ESP32-C3). | EUPL 1.2 |
| [`hardware/`](hardware/) | The lamp's design, [mk2](hardware/mk2/): print files (STL), the build steps and a start card (the card in Dutch). | A draft of mk2. | CC BY-NC-SA 4.0 |

All documentation is in English, with a Dutch version beside it (`*.nl.md`).

## Build it yourself

The firmware is version 0.2.1; its ready-made files come with the release, and
[`firmware/README.md`](firmware/README.md) describes building, flashing and the settings. You need a Seeed Studio
XIAO ESP32-C3 (or another ESP32) and an RGBW LED strip (SK6812). The print files of the lamp are in
[`hardware/mk2/`](hardware/mk2/) as a draft, with the build steps in pictures.

## Licences, in short

- **Firmware:** [EUPL 1.2](LICENSES/EUPL-1.2.txt), the same licence as WLED. You may use, change and sell
  it; if you distribute a changed version, you share its source under the same licence.
- **The lamp's design** (everything in `hardware/`): the newest version is under
  [CC BY-NC-SA 4.0](LICENSES/CC-BY-NC-SA-4.0.txt). You may print it, change it and share your version;
  you may not sell it. When a next version (mk) comes out, the one before it is released under
  [CC BY-SA 4.0](LICENSES/CC-BY-SA-4.0.txt) and may be sold as well.
- **The name** theDomlamp and its logo are not covered by these licences.

The full terms are in [`LICENSE.md`](LICENSE.md). Taking part: [`CONTRIBUTING.md`](CONTRIBUTING.md).

Made by don carrelion in dediepte.
