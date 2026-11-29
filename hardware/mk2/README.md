# mk2

*English · [Nederlands](README.nl.md)*

The second version of the lamp: the Dom Tower at 1:250 scale, 96 × 96 mm at the foot and 455 mm high. Inside
stands a mast with a single LED strip of 44 pixels; the tower is a shell in four sections that slides over
it. Licence: CC BY-NC-SA 4.0 (see [`../../LICENSE.md`](../../LICENSE.md)).

![The design of mk2](beelden/mk2_toren.png)

**This is a draft: drawn and measured in the model, but not printed as a whole or built yet.** Read "State" first.

## State

- **Not built, and printed only in part.** Only the second square has been printed, as a test, in an
  earlier version. Start with the test strip and one section before you print the whole tower.
- **Changed on 29 November 2026, after that test print:** the light ports and gutters under gallery 1
  are gone from `tweede_vierkant.stl`. They could not be seen from outside and gave no light. The outer
  size is the same; the cavity under the room partition is still there and is now closed, so pixels 8
  and 37 light nothing. A second square printed from the earlier file still fits.
- **Checked in the files:** every mesh is closed and its outer size matches the table below.
- **The base for the controller** (`sokkel_xiao.stl`) follows the board outline in Seeed's own drawings; no
  board has been fitted in it. Measure yours first.
- **The LED strip:** where each of the 44 pixels ends up comes from the model and from assumptions about
  the strip (pitch 16.67 mm). The firmware ran with 44 pixels on a board, not yet on a mast in a tower.
- **Known weak spot:** in the south face of the first square there is a rib of 0.66 mm between two niches.
- **Still open:** the filament, the print settings that work, glue, how much light leaks through the seams,
  the power the lamp really draws, and the calibration of the light. The build plan lists all of it.

## Build plan

[`bouwplan-mk2.nl.pdf`](bouwplan-mk2.nl.pdf) (Dutch, 19 pages, a draft): what to buy, printing, the strip on
the mast, the wiring, the firmware and the assembly in nine steps, with the images in `beelden/`. Everything
that only a real build can settle is marked "Nog open" (still open). An English version follows once the
gaps are closed.

## Firmware

[Release 0.1.2](https://github.com/hbibi-digital/theDomlamp/releases/tag/v0.1.2) belongs to these files: it
is set up for 44 pixels and divides them over the seven rooms of this tower. Six of them give light; the
cavity at gallery 1 is closed, and release 0.1.2 still drives its two pixels. Source and manual:
[`../../firmware/`](../../firmware/).

## The parts

Fifteen parts and a test strip. Sizes are the outer dimensions in millimetres; weights are estimates from
the model (about 515 g for the whole tower). Nozzle 0.4 mm, layer height 0.2 mm, 3 wall lines, 15% infill,
**no support**. Do not scale. All parts fit a bed of 180 × 180 mm.

| No | File | What | Size (mm) | Weight | On the bed |
| --- | --- | --- | --- | --- | --- |
| 1 | `stl/sokkel_xiao.stl` | the base, with a holder for a Seeed Studio XIAO ESP32-C3 | 96 × 96 × 25 | 62 g | as the file stands, open side up |
| 2 | `stl/sokkel_plaat.stl` | the street plate, with the socket for the mast | 89.6 × 89.6 × 23 | 34 g | flat, socket up |
| 3 | `stl/mast_onder.stl` | mast, lower piece | 12 × 12 × 144 | 13 g | **lay it down** on the flat side that has the pin and the open slot |
| 4 | `stl/mast_midden.stl` | mast, middle piece | 12 × 12 × 144 | 13 g | the same |
| 5 | `stl/mast_boven.stl` | mast, top piece with the rounded top | 12 × 12 × 132 | 13 g | the same |
| 6 | `stl/eerste_vierkant.stl` | the first square: the lowest part of the tower | 78.4 × 78.4 × 145.4 | 144 g | upright as the file stands |
| 7 | `stl/schot_eerste_vierkant.stl` | the partition in its foot | 70 × 70 × 2 | 12 g | flat |
| 8 | `stl/schot_omloop1.stl` | the plate on the seam between the two squares | 76.4 × 76.4 × 3.2 | 14 g | flat, ring up |
| 9 | `stl/tweede_vierkant.stl` | the second square, with the clock dials | 81.6 × 81.6 × 117.9 | not estimated | upright, open underside on the bed |
| 10 | `stl/schot_tweede_vierkant.stl` | the partition in its room | 60 × 60 × 2 | not estimated | flat |
| 11 | `stl/centreerring.stl` | the ring that centres the lantern | 63.6 × 63.6 × 4 | 2 g | **turn it over**: the wide flat side on the bed |
| 12 | `stl/lantaarn.stl` | the octagonal lantern | 68.8 × 68.8 × 132.2 | 92 g | upright as the file stands |
| 13 | `stl/schot_lantaarn.stl` | the partition in the lantern | 46.4 × 46.4 × 2 | 4 g | flat |
| 14 | `stl/schot_dak.stl` | the floor under the roof | 48.2 × 48.2 × 3.5 | 5 g | flat, ring up |
| 15 | `stl/dak.stl` | the roof | 42.7 × 42.7 × 51.5 | 4 g | upright |
| | `stl/test_wand_wit.stl` | not part of the tower: a test strip with the wall thicknesses of the tower, to see how your filament passes light. Print it first, with 100% infill. | 118.7 × 20 × 16 | | as the file stands |
| | `stl/sokkel.stl` | the base without a board holder, for another controller. Print it instead of part 1, not as well. | 96 × 96 × 25 | 59 g | as the file stands, open side up |

In the files the mast pieces stand upright and turned 45°; a slicer shows them as 17 × 17 mm. Lay them down.

`beelden/bed/` shows each part as it lies on the bed, `beelden/stap1…9` the nine assembly steps and
`beelden/strip_ledkaart.png` the 44 pixels on the mast with the room each one lights.

What is known about the board, from Seeed's documentation (Dutch): [`xiao-esp32c3-specs.nl.md`](xiao-esp32c3-specs.nl.md).

## Where the shape comes from

The shape was drawn in code; no model or scan by others went into it. The measurements were read from:

- the survey drawings of the Dom Tower from 1899 (Het Utrechts Archief, public domain);
- the laser scan of the lantern by Erfgoed Utrecht, used as a visual reference;
- our own photographs of the tower.

The source of the model is not in this repository; these are the print files.
