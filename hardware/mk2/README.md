# mk2

*English · [Nederlands](README.nl.md)*

The second version of the lamp: the Dom Tower at 1:250 scale, 96 × 96 mm at the foot and 455 mm high. Inside
stands a mast with a single LED strip of 44 pixels; the tower is a shell in four sections that slides over
it. Licence: CC BY-NC-SA 4.0 (see [`../../LICENSE.md`](../../LICENSE.md)).

![The design of mk2](beelden/mk2_toren.png)

**This is a draft.** Read "State" first.

## State

- **Printed and built**, more than once; the light of the first lamp has been measured. The lantern (with the
  hexagonal stair turret), the top mast piece (with a groove that marks the middle of the strip) and the
  double-skinned roof are newer than those lamps and were first printed on 21 December 2026. What it was printed
  with, and how, is under "Printing". Start with one section before you print the whole tower.
- **`tweede_vierkant.stl` has the light ports and gutters of gallery 1, with ribs** of 0.8 mm in them (15 per
  face), so the gallery floor prints without support. The light of pixels 8 and 37, which shine there, was
  measured on a print without ribs and was as strong as any other; what the ribs cost in light has not been
  measured.
- **Checked in the files:** every mesh is closed and its outer size matches the table below.
- **The controller** (a Seeed Studio XIAO ESP32-C3) sits in a loose inlay in the base (`xiao_inleg.stl`),
  held by a clamp (`xiao_klem.stl`). This is how the built lamps are made.
- **The roof** (`dak.stl`) is double-skinned, to make the two topmost LEDs show less as spots. The
  lamps built earlier carry a single-skin roof.
- **The LED strip:** where each of the 44 pixels ends up comes from the model and from assumptions about
  the strip (pitch 16.67 mm). On the built lamp all 44 pixels work.
- **Known weak spots:** in the south face of the first square there is a rib of 0.66 mm between two niches.
  On the single-skin roof the two topmost LEDs (22 and 23) showed as two spots of light; whether the
  double-skinned roof cures that has not been measured.
- **Still open:** how much light leaks through the seams, the power the lamp really draws, and the
  calibration of the light.

## Build steps and start card

- [`bouwstappen-mk2.en.pdf`](bouwstappen-mk2.en.pdf) (6 pages; in Dutch: [`bouwstappen-mk2.nl.pdf`](bouwstappen-mk2.nl.pdf)): the parts, the four print plates and the assembly in fourteen steps, from
  gluing the mast to the roof, with the wiring of the board.
- [`startkaart.nl.pdf`](startkaart.nl.pdf) (1 page, Dutch): the card that goes with a finished lamp. Plug it
  in, join the lamp's own wifi, choose yours.

## Firmware

These files go with firmware 0.2.1. How to put it on the board is in
[`../../firmware/FLASHING.md`](../../firmware/FLASHING.md); do that before you build the board in. The lamp asks for 44 pixels, divided
over the seven rooms of this tower, one segment per room with both sides of the strip in it. Source and
manual: [`../../firmware/`](../../firmware/).

## What you need

| What | How many | Note |
| --- | --- | --- |
| Seeed Studio XIAO ESP32-C3 | 1 | with the antenna that comes with it; it lies loose in the base or sticks to the inside. At Seeed: [XIAO ESP32-C3](https://www.seeedstudio.com/Seeed-XIAO-ESP32C3-p-5431.html?sensecap_affiliate=QTvSagd&referring_service=link) (advertising: we earn a commission through this link) |
| LED strip SK6812 RGBW warm white, 5 V, 60 LEDs per metre, 10 mm wide | 44 LEDs (73.3 cm) | without a silicone sleeve (IP30); one metre is enough |
| Thin wire | 3 pieces of 15 cm | red (5V), black (GND), green (D10) |
| USB-C cable and a 5 V charger | 1 | the firmware limits the strip to 2 A; take a charger that delivers 2 A |
| White PLA+ | about 430 g | see "Printing" |
| Superglue | 1 | |
| Soldering iron and solder | | three wires on the board and three on the strip |

## Printing

This is how the lamps that were built have been printed:

- **Filament:** white PLA+ (Soleyin), nozzle 205 °C, bed 60 °C. With PLA+ the parts that should not let light
  through do not.
- **Printer and profile:** Bambu Lab A1 mini, nozzle 0.4 mm, layer height 0.2 mm, textured PEI plate.
- **Settings:** 3 wall lines, 15% infill, no support, brim 3 mm, first layer 30 mm/s.
- **Glue:** superglue. Glue everything except the roof, the mast in the socket of the street plate and the
  street plate in the base: that way you can still reach the strip and the board later.
- **The roof** needs the Arachne wall generator (the inner skin is a single 0.4 mm line and is dropped
  otherwise) and a 5 mm brim.
- **Time and weight**, according to the slicer (OrcaSlicer): about 20 hours and 434 g for one lamp, on four plates.

| Plate | Parts | Time | Weight |
| --- | --- | --- | --- |
| A | first square, its partition, seam plate and second square (8, 9, 10, 11) | 10 h 25 | 224 g |
| B | base, partition of the second square, lantern, partition of the lantern and roof floor (1, 12, 14, 15, 16) | 6 h 46 | 139 g |
| C | street plate, the three mast pieces, centring ring and roof (4, 5, 6, 7, 13, 17); 5 mm brim and Arachne | 2 h 23 | 64 g |
| D | inlay and clamp (2, 3) | 29 min | 7 g |

## The parts

Seventeen parts. Sizes are the outer dimensions in millimetres; weights per part are estimates
from the model (the slicer gives 434 g for the whole lamp, see "Printing"). Nozzle 0.4 mm, layer height 0.2 mm, 3 wall lines, 15% infill,
**no support**. Do not scale. All parts fit a bed of 180 × 180 mm.

| No | File | What | Size (mm) | Weight | On the bed |
| --- | --- | --- | --- | --- | --- |
| 1 | `stl/sokkel.stl` | the base | 96 × 96 × 25 | 59 g | as the file stands, open side up |
| 2 | `stl/xiao_inleg.stl` | the inlay in the base that carries a Seeed Studio XIAO ESP32-C3: the board slides onto the rails, with the USB-C plug through the window | 85.4 × 85.7 × 19.8 | 6 g with the clamp | on its floor, front plate upright |
| 3 | `stl/xiao_klem.stl` | the clamp that holds the board | 22.6 × 18.3 × 3 | | flat |
| 4 | `stl/sokkel_plaat.stl` | the street plate, with the socket for the mast | 89.6 × 89.6 × 23 | 34 g | flat, socket up |
| 5 | `stl/mast_onder.stl` | mast, lower piece | 12 × 144.1 × 12 | 13 g | as the file stands: lying down |
| 6 | `stl/mast_midden.stl` | mast, middle piece | 12 × 144.1 × 12 | 13 g | the same |
| 7 | `stl/mast_boven.stl` | mast, top piece with the rounded top | 12 × 132.1 × 12 | 13 g | the same |
| 8 | `stl/eerste_vierkant.stl` | the first square: the lowest part of the tower | 78.4 × 78.4 × 145.4 | 144 g | upright as the file stands |
| 9 | `stl/schot_eerste_vierkant.stl` | the partition in its foot | 70 × 70 × 2 | 12 g | flat |
| 10 | `stl/schot_omloop1.stl` | the plate on the seam between the two squares | 76.4 × 76.4 × 3.2 | 14 g | flat, ring up |
| 11 | `stl/tweede_vierkant.stl` | the second square, with the clock dials | 81.6 × 81.6 × 117.9 | not estimated | upright, open underside on the bed |
| 12 | `stl/schot_tweede_vierkant.stl` | the partition in its room | 60 × 60 × 2 | not estimated | flat |
| 13 | `stl/centreerring.stl` | the ring that centres the lantern | 63.6 × 63.6 × 4 | 2 g | as the file stands: the wide flat side on the bed |
| 14 | `stl/lantaarn.stl` | the octagonal lantern | 68.8 × 68.8 × 132.2 | 92 g | upright as the file stands |
| 15 | `stl/schot_lantaarn.stl` | the partition in the lantern | 46.4 × 46.4 × 2 | 4 g | flat |
| 16 | `stl/schot_dak.stl` | the floor under the roof | 48.2 × 48.2 × 3.5 | 5 g | flat, ring up |
| 17 | `stl/dak.stl` | the roof, double-skinned | 42.7 × 42.7 × 51.5 | 5 g | upright, with Arachne and a 5 mm brim |

The files stand the way they go on the bed.

`beelden/bed/` shows each part as it lies on the bed, `beelden/stap1…9` the nine assembly steps,
`beelden/sokkel_inleg_…` how the inlay, the board and the clamp go into the base and
`beelden/strip_ledkaart.png` the 44 pixels on the mast with the room each one lights.

What is known about the board, from Seeed's documentation (Dutch): [`xiao-esp32c3-specs.nl.md`](xiao-esp32c3-specs.nl.md).

## Where the shape comes from

The shape was drawn in code; no model or scan by others went into it. The measurements were read from:

- the survey drawings of the Dom Tower from 1899 (Het Utrechts Archief, public domain);
- the laser scan of the lantern by Erfgoed Utrecht, used as a visual reference;
- our own photographs of the tower.

The source of the model is not in this repository; these are the print files.
