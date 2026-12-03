# mk2

*[English](README.md) · Nederlands*

De tweede versie van de lamp: de Domtoren op schaal 1:250, 96 × 96 mm aan de voet en 455 mm hoog. Binnenin
staat een mast met één ledstrip van 44 pixels; de toren is een schil in vier secties die je eroverheen
schuift. Licentie: CC BY-NC-SA 4.0 (zie [`../../LICENSE.nl.md`](../../LICENSE.nl.md)).

![Het ontwerp van mk2](beelden/mk2_toren.png)

**Dit is een concept.** Van deze bestanden is één lamp geprint en gebouwd; wat dat heeft geleerd staat nog niet in het bouwplan. Lees eerst "Staat".

## Staat

- **Eén lamp geprint en gebouwd** (30 november 2026); het licht daarvan is gemeten. Het bouwplan is nog
  het plan uit het model: filament, printinstellingen en lijm zijn niet ingevuld. Begin met het
  testplaatje en één sectie voor je de hele toren print.
- **`tweede_vierkant.stl` heeft de lichtpoorten en goten van omloop 1.** Van 29 tot 30 november 2026 stond
  hier een versie zonder; het weghalen was een vergissing en is teruggedraaid. Heb je het bestand in die
  twee dagen opgehaald, haal het dan opnieuw: beide passen, maar alleen deze licht omloop 1 aan. Gemeten
  aan de lamp geven de pixels 8 en 37 evenveel licht als elke andere.
- **Sinds 3 december 2026 heeft `tweede_vierkant.stl` ribjes** van 0,8 mm in de poorten en de goot van
  omloop 1 (15 per gevel), zodat de omloopvloer zonder support print; zo is hij één keer geprint en dat ging
  goed. Het bestand van 30 november past ook, maar gaf draadjes in de goot. Het licht van de pixels 8 en 37
  is gemeten aan de print zonder ribjes; hoeveel licht de ribjes kosten is niet gemeten.
- **Nagekeken in de bestanden:** elk bestand is een gesloten vorm en zijn buitenmaat klopt met de tabel.
- **De sokkel voor de controller** (`sokkel_xiao.stl`) volgt de omtrek van het bordje uit de tekeningen van
  Seeed zelf; er heeft nog geen bordje in gezeten. Meet het jouwe eerst na.
- **De ledstrip:** waar elk van de 44 pixels uitkomt volgt uit het model en uit aannames over de strip
  (steek 16,67 mm). Op de gebouwde lamp werken alle 44 pixels.
- **Bekende zwakke plek:** in de zuidgevel van het eerste vierkant staat een rib van 0,66 mm tussen twee nissen.
- **Nog open:** het filament, de printinstellingen die werken, de lijm, hoeveel licht er door de naden lekt,
  wat de lamp werkelijk verbruikt, en het ijken van het licht. Het bouwplan noemt het allemaal.

## Bouwplan

[`bouwplan-mk2.nl.pdf`](bouwplan-mk2.nl.pdf) (19 pagina's, een concept): wat je koopt, het printen, de strip
op de mast, de bedrading, de firmware en de opbouw in negen stappen, met de beelden uit `beelden/`. Alles wat
alleen een echte bouw kan uitwijzen staat in een vak "Nog open". Een Engelse versie volgt als de gaten dicht zijn.

## Firmware

[Uitgave 0.1.4](https://github.com/hbibi-digital/theDomlamp/releases/tag/v0.1.4) hoort bij deze bestanden:
ze staat op 44 pixels en verdeelt die over de zeven kamers van deze toren, per kamer één segment met beide
kanten van de strip erin. Een lamp waar nog 0.1.3 op staat houdt de kamer bij omloop 1 standaard donker, en
dat klopt niet voor deze toren: werk hem bij, of maak het veld `dark-zones` leeg (*Config → Usermods →
Domlamp*). Bron en handleiding:
[`../../firmware/`](../../firmware/README.nl.md).

## De delen

Vijftien delen en een testplaatje. De maten zijn buitenmaten in millimeters; de gewichten zijn schattingen
uit het model (ongeveer 515 g voor de hele toren). Mondstuk 0,4 mm, laaghoogte 0,2 mm, 3 wandlijnen, 15%
vulling, **geen support**. Niet schalen. Alle delen passen op een bed van 180 × 180 mm.

| Nr | Bestand | Wat | Maat (mm) | Gewicht | Zo op het bed |
| --- | --- | --- | --- | --- | --- |
| 1 | `stl/sokkel_xiao.stl` | de sokkel, met een houder voor een Seeed Studio XIAO ESP32-C3 | 96 × 96 × 25 | 62 g | zoals het bestand staat, open kant boven |
| 2 | `stl/sokkel_plaat.stl` | de straatplaat, met de koker voor de mast | 89,6 × 89,6 × 23 | 34 g | plat, koker boven |
| 3 | `stl/mast_onder.stl` | mast, onderste stuk | 12 × 12 × 144 | 13 g | **neerleggen** op de vlakke zijde waar de pen en de open gleuf aan liggen |
| 4 | `stl/mast_midden.stl` | mast, middelste stuk | 12 × 12 × 144 | 13 g | idem |
| 5 | `stl/mast_boven.stl` | mast, bovenste stuk met de ronde top | 12 × 12 × 132 | 13 g | idem |
| 6 | `stl/eerste_vierkant.stl` | het eerste vierkant: het onderste deel van de toren | 78,4 × 78,4 × 145,4 | 144 g | rechtop zoals het bestand staat |
| 7 | `stl/schot_eerste_vierkant.stl` | het schot in de voet daarvan | 70 × 70 × 2 | 12 g | plat |
| 8 | `stl/schot_omloop1.stl` | de plaat op de naad tussen de twee vierkanten | 76,4 × 76,4 × 3,2 | 14 g | plat, ring boven |
| 9 | `stl/tweede_vierkant.stl` | het tweede vierkant, met de wijzerplaten | 81,6 × 81,6 × 117,9 | niet geschat | rechtop, open onderkant op het bed |
| 10 | `stl/schot_tweede_vierkant.stl` | het schot in de kamer daarvan | 60 × 60 × 2 | niet geschat | plat |
| 11 | `stl/centreerring.stl` | de ring die de lantaarn centreert | 63,6 × 63,6 × 4 | 2 g | **omkeren**: de brede vlakke kant op het bed |
| 12 | `stl/lantaarn.stl` | de achtkante lantaarn | 68,8 × 68,8 × 132,2 | 92 g | rechtop zoals het bestand staat |
| 13 | `stl/schot_lantaarn.stl` | het schot in de lantaarn | 46,4 × 46,4 × 2 | 4 g | plat |
| 14 | `stl/schot_dak.stl` | de vloer onder het dak | 48,2 × 48,2 × 3,5 | 5 g | plat, ring boven |
| 15 | `stl/dak.stl` | het dak | 42,7 × 42,7 × 51,5 | 4 g | rechtop |
| | `stl/test_wand_wit.stl` | geen deel van de toren: een testplaatje met de wanddiktes van de toren, om te zien hoe jouw filament licht doorlaat. Print het eerst, met 100% vulling. | 118,7 × 20 × 16 | | zoals het bestand staat |
| | `stl/sokkel.stl` | de sokkel zonder houder voor een bordje, voor een andere controller. Print hem in plaats van deel 1, niet erbij. | 96 × 96 × 25 | 59 g | zoals het bestand staat, open kant boven |

De mastdelen staan in het bestand rechtop en 45° gedraaid; een slicer toont ze als 17 × 17 mm. Leg ze neer.

`beelden/bed/` toont elk deel zoals het op het bed ligt, `beelden/stap1…9` de negen bouwstappen en
`beelden/strip_ledkaart.png` de 44 pixels op de mast met de kamer waar elke pixel in brandt.

Wat van het bordje bekend is, uit de documentatie van Seeed: [`xiao-esp32c3-specs.nl.md`](xiao-esp32c3-specs.nl.md).

## Waar de vorm vandaan komt

De vorm is in code getekend; er is geen model of scan van anderen in verwerkt. De maten zijn afgelezen van:

- de opmetingstekeningen van de Domtoren uit 1899 (Het Utrechts Archief, publiek domein);
- de laserscan van de lantaarn door Erfgoed Utrecht, als visuele referentie;
- eigen foto's van de toren.

De bron van het model staat niet in deze repository; dit zijn de printbestanden.
