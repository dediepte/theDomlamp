# mk2

*[English](README.md) · Nederlands*

De tweede versie van de lamp: de Domtoren op schaal 1:250, 96 × 96 mm aan de voet en 455 mm hoog. Binnenin
staat een mast met één ledstrip van 44 pixels; de toren is een schil in vier secties die je eroverheen
schuift. Licentie: CC BY-NC-SA 4.0 (zie [`../../LICENSE.nl.md`](../../LICENSE.nl.md)).

![Het ontwerp van mk2](beelden/mk2_toren.png)

**Dit is een concept.** Lees eerst "Staat".

## Staat

- **Geprint en gebouwd**, meer dan eens; van de eerste lamp is het licht gemeten. De lantaarn (met de
  zeshoekige traptoren), het bovenste mastdeel (met een groef die het midden van de strip aanwijst) en het
  dubbelwandige dak zijn nieuwer dan die lampen en op 21 december 2026 voor het eerst geprint. Waarmee en hoe er is geprint
  staat onder "Printen". Begin met één sectie voor je de hele toren print.
- **`tweede_vierkant.stl` heeft de lichtpoorten en goten van omloop 1, met ribjes** van 0,8 mm erin (15 per
  gevel), zodat de omloopvloer zonder support print. Het licht van de pixels 8 en 37, die daar schijnen, is
  gemeten aan een print zonder ribjes en was even sterk als elke andere; hoeveel licht de ribjes kosten is
  niet gemeten.
- **Nagekeken in de bestanden:** elk bestand is een gesloten vorm en zijn buitenmaat klopt met de tabel.
- **De controller** (een Seeed Studio XIAO ESP32-C3) zit in een losse inleg in de sokkel (`xiao_inleg.stl`),
  vastgehouden door een klem (`xiao_klem.stl`). Zo zijn de gebouwde lampen gemaakt.
- **Het dak** (`dak.stl`) is dubbelwandig, om de twee bovenste leds minder als vlekken te tonen. Op de
  eerder gebouwde lampen zit een enkelwandig dak.
- **De ledstrip:** waar elk van de 44 pixels uitkomt volgt uit het model en uit aannames over de strip
  (steek 16,67 mm). Op de gebouwde lamp werken alle 44 pixels.
- **Bekende zwakke plekken:** in de zuidgevel van het eerste vierkant staat een rib van 0,66 mm tussen twee
  nissen. Op het enkelwandige dak waren de twee bovenste leds (22 en 23) als twee lichtvlekken te zien; of het
  dubbelwandige dak dat verhelpt is niet gemeten.
- **Nog open:** hoeveel licht er door de naden lekt, wat de lamp werkelijk verbruikt, en het ijken
  van het licht.

## Bouwstappen en startkaart

- [`bouwstappen-mk2.nl.pdf`](bouwstappen-mk2.nl.pdf) (6 pagina's; in het Engels: [`bouwstappen-mk2.en.pdf`](bouwstappen-mk2.en.pdf)): de delen, de vier printborden en de opbouw in
  veertien stappen, van het lijmen van de mast tot het dak, met de bedrading van het bordje.
- [`startkaart.nl.pdf`](startkaart.nl.pdf) (1 pagina): het kaartje dat bij een gebouwde lamp hoort. Stekker
  erin, verbinden met het wifi van de lamp, je eigen wifi kiezen.

## Firmware

Bij deze bestanden hoort firmware 0.2.1. Hoe je die op het bordje zet staat in
[`../../firmware/FLASHEN.md`](../../firmware/FLASHEN.md); doe dat voordat je het bordje inbouwt. De lamp vraagt 44 pixels, verdeeld over
de zeven kamers van deze toren, per kamer één segment met beide kanten van de strip erin. Bron en
handleiding: [`../../firmware/`](../../firmware/README.nl.md).

## Wat je nodig hebt

| Wat | Hoeveel | Opmerking |
| --- | --- | --- |
| Seeed Studio XIAO ESP32-C3 | 1 | met het meegeleverde antennetje; dat ligt los in de sokkel of plak je tegen de binnenkant. Bij Seeed: [XIAO ESP32-C3](https://www.seeedstudio.com/Seeed-XIAO-ESP32C3-p-5431.html?sensecap_affiliate=QTvSagd&referring_service=link) (reclame: via deze link krijgen wij een commissie) |
| Ledstrip SK6812 RGBW warm wit, 5 V, 60 leds per meter, 10 mm breed | 44 leds (73,3 cm) | zonder siliconenhuls (IP30); één meter is genoeg |
| Dunne draad | 3 stukken van 15 cm | rood (5V), zwart (GND), groen (D10) |
| USB-C-kabel en een lader van 5 V | 1 | de firmware begrenst de strip op 2 A; neem een lader die 2 A levert |
| Wit PLA+ | ongeveer 430 g | zie "Printen" |
| Secondelijm | 1 | |
| Soldeerbout en tin | | drie draden aan het bordje en drie aan de strip |

## Printen

Zo zijn de gebouwde lampen geprint:

- **Filament:** wit PLA+ (Soleyin), mondstuk 205 °C, bed 60 °C. Met PLA+ schijnen de delen die niet door
  moeten schijnen ook niet door.
- **Printer en profiel:** Bambu Lab A1 mini, mondstuk 0,4 mm, laaghoogte 0,2 mm, getextureerde PEI-plaat.
- **Instellingen:** 3 wandlijnen, 15% vulling, geen support, brim 3 mm, eerste laag 30 mm/s.
- **Lijm:** secondelijm. Lijm alles, behalve het dak, de mast in de koker van de straatplaat en de
  straatplaat in de sokkel: zo kun je later nog bij de strip en het bordje.
- **Het dak** vraagt de wandgenerator Arachne (de binnenhuid is één lijn van 0,4 mm en valt anders weg) en
  een brim van 5 mm.
- **Tijd en gewicht**, volgens de slicer (OrcaSlicer): ongeveer 20 uur en 434 g voor één lamp, in vier borden.

| Bord | Delen | Tijd | Gewicht |
| --- | --- | --- | --- |
| A | eerste vierkant, zijn schot, naadplaat en tweede vierkant (8, 9, 10, 11) | 10 u 25 | 224 g |
| B | sokkel, schot van het tweede vierkant, lantaarn, schot van de lantaarn en dakvloer (1, 12, 14, 15, 16) | 6 u 46 | 139 g |
| C | straatplaat, de drie mastdelen, centreerring en dak (4, 5, 6, 7, 13, 17); brim 5 mm en Arachne | 2 u 23 | 64 g |
| D | inleg en klem (2, 3) | 29 min | 7 g |

## De delen

Zeventien delen. De maten zijn buitenmaten in millimeters; de gewichten per deel zijn
schattingen uit het model (de slicer komt voor de hele lamp op 434 g, zie "Printen"). Mondstuk 0,4 mm, laaghoogte 0,2 mm, 3 wandlijnen, 15%
vulling, **geen support**. Niet schalen. Alle delen passen op een bed van 180 × 180 mm.

| Nr | Bestand | Wat | Maat (mm) | Gewicht | Zo op het bed |
| --- | --- | --- | --- | --- | --- |
| 1 | `stl/sokkel.stl` | de sokkel | 96 × 96 × 25 | 59 g | zoals het bestand staat, open kant boven |
| 2 | `stl/xiao_inleg.stl` | de inleg in de sokkel, die een Seeed Studio XIAO ESP32-C3 draagt: het bordje schuift op de rails, met de usb-c-stekker door het venster | 85,4 × 85,7 × 19,8 | 6 g met de klem | op de vloer, frontplaat rechtop |
| 3 | `stl/xiao_klem.stl` | de klem die het bordje vasthoudt | 22,6 × 18,3 × 3 | | plat |
| 4 | `stl/sokkel_plaat.stl` | de straatplaat, met de koker voor de mast | 89,6 × 89,6 × 23 | 34 g | plat, koker boven |
| 5 | `stl/mast_onder.stl` | mast, onderste stuk | 12 × 144,1 × 12 | 13 g | zoals het bestand staat: liggend |
| 6 | `stl/mast_midden.stl` | mast, middelste stuk | 12 × 144,1 × 12 | 13 g | idem |
| 7 | `stl/mast_boven.stl` | mast, bovenste stuk met de ronde top | 12 × 132,1 × 12 | 13 g | idem |
| 8 | `stl/eerste_vierkant.stl` | het eerste vierkant: het onderste deel van de toren | 78,4 × 78,4 × 145,4 | 144 g | rechtop zoals het bestand staat |
| 9 | `stl/schot_eerste_vierkant.stl` | het schot in de voet daarvan | 70 × 70 × 2 | 12 g | plat |
| 10 | `stl/schot_omloop1.stl` | de plaat op de naad tussen de twee vierkanten | 76,4 × 76,4 × 3,2 | 14 g | plat, ring boven |
| 11 | `stl/tweede_vierkant.stl` | het tweede vierkant, met de wijzerplaten | 81,6 × 81,6 × 117,9 | niet geschat | rechtop, open onderkant op het bed |
| 12 | `stl/schot_tweede_vierkant.stl` | het schot in de kamer daarvan | 60 × 60 × 2 | niet geschat | plat |
| 13 | `stl/centreerring.stl` | de ring die de lantaarn centreert | 63,6 × 63,6 × 4 | 2 g | zoals het bestand staat: de brede vlakke kant op het bed |
| 14 | `stl/lantaarn.stl` | de achtkante lantaarn | 68,8 × 68,8 × 132,2 | 92 g | rechtop zoals het bestand staat |
| 15 | `stl/schot_lantaarn.stl` | het schot in de lantaarn | 46,4 × 46,4 × 2 | 4 g | plat |
| 16 | `stl/schot_dak.stl` | de vloer onder het dak | 48,2 × 48,2 × 3,5 | 5 g | plat, ring boven |
| 17 | `stl/dak.stl` | het dak, dubbelwandig | 42,7 × 42,7 × 51,5 | 5 g | rechtop, met Arachne en brim 5 mm |

De bestanden staan zoals ze op het bed horen.

`beelden/bed/` toont elk deel zoals het op het bed ligt, `beelden/stap1…9` de negen bouwstappen,
`beelden/sokkel_inleg_…` hoe de inleg, het bordje en de klem in de sokkel gaan en
`beelden/strip_ledkaart.png` de 44 pixels op de mast met de kamer waar elke pixel in brandt.

Wat van het bordje bekend is, uit de documentatie van Seeed: [`xiao-esp32c3-specs.nl.md`](xiao-esp32c3-specs.nl.md).

## Waar de vorm vandaan komt

De vorm is in code getekend; er is geen model of scan van anderen in verwerkt. De maten zijn afgelezen van:

- de opmetingstekeningen van de Domtoren uit 1899 (Het Utrechts Archief, publiek domein);
- de laserscan van de lantaarn door Erfgoed Utrecht, als visuele referentie;
- eigen foto's van de toren.

De bron van het model staat niet in deze repository; dit zijn de printbestanden.
