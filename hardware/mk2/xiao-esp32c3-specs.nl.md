# Seeed Studio XIAO ESP32-C3: wat we van het bordje weten

*27 november 2026. Het bordje van de twee proeflampen (TinyTronics artikel 004627, € 6,50). Alles hieronder
komt uit de documentatie en het printontwerp van Seeed, niet van een eigen meting, tenzij het erbij staat.*

Bronnen, opgehaald op 27 november 2026:
- de pagina van Seeed: <https://wiki.seeedstudio.com/XIAO_ESP32C3_Getting_Started/>
- het printontwerp (KiCad, v1.3, januari 2026): `XIAO_ESP32C3_v1.3_KiCad_260116.zip` op files.seeedstudio.com;
  de getallen bij "uit het printontwerp" zijn daar zelf uit gelezen
- het schema (pdf, v1.3) staat daar ook; niet gelezen, het printontwerp bevat dezelfde verbindingen

## Opgave van Seeed

| | |
| --- | --- |
| Chip | ESP32-C3, één kern, tot 160 MHz |
| Geheugen | 400 kB werkgeheugen, 4 MB flash |
| Draadloos | wifi 2,4 GHz, Bluetooth LE 5 |
| Maten | 21 × 17,8 mm |
| Bestukking | onderdelen aan één kant |
| Antenne | los antennetje aan een stekkertje op het bordje, meegeleverd |
| Voeding | 5 V op de USB-aansluiting of de 5V-pen; een lithiumcel op de pads aan de onderkant kan ook |
| 3,3 V-uitgang | hoogstens 500 mA |
| Eigen verbruik | 75 mA met wifi actief |
| Temperatuur | −40 tot 85 °C |
| Pennen | 5V (= de 5 V van de USB-aansluiting, in en uit), GND, 3V3, D0 tot D10; D10 is GPIO 10 |

Seeed geeft geen getal voor de stroom die de 5V-pen mag leveren.

## Uit het printontwerp

**Vorm**
- Omtrek 20,955 × 17,78 mm, printdikte 1,6 mm, vier koperlagen.
- De USB-C-aansluiting (type UBF31-0171) zit midden op een korte zijde, is 9,0 mm breed en steekt
  1,5 mm voorbij de rand van de print. Zijn hoogte staat niet in het ontwerp.
- De antennestekker (U.FL, 2,6 × 2,6 mm, 1,0 mm hoog) zit midden op de andere korte zijde, 1,4 mm van de rand.
- In de twee hoeken naast de antennestekker zitten de knoppen BOOT en RESET (2,6 × 3,0 mm).
- Onderkant: alleen vlakke pads (voor de lithiumcel, massa en zes testpunten), geen onderdelen.

**De 5 V naar de strip**
- De 5V-pen hangt rechtstreeks aan de twee voedingscontacten van de USB-aansluiting. Er zit **geen zekering
  en geen diode** tussen: de zekering van 500 mA op het bordje beschermt alleen het bordje zelf, niet wat
  aan de 5V-pen hangt.
- De verbinding is een koperbaan van 0,41 mm breed en ongeveer 8,6 mm lang, op de bovenlaag.

**De pennen**
- Van boven gezien, met de USB-aansluiting naar boven: de rechterrij is, vanaf de USB-kant, 5V (VBUS), GND,
  3V3, D10, D9, D8, D7; de linkerrij D0 tot en met D6. Gelijk in het printontwerp en in de pentekening van
  Seeed (`XIAO_ESP32-C3_front_pinout.png`, bekeken op 27 november 2026).
- Voor de lamp: 5V, GND en D10, dus de eerste, tweede en vierde pen van de rechterrij.

**Welke tekeningen Seeed geeft**
- het volledige printontwerp (KiCad) en het schema (pdf);
- twee maattekeningen in DXF: de omtrek van boven- en onderkant, en de pads op de onderkant met maten;
- pentekeningen van voor- en achterkant (png).

Een zijaanzicht met hoogtes of een 3D-model van het bordje staat er niet bij.

## Wat dat betekent voor de lamp (berekend)

De strip trekt naar berekening 1,0 A bij warm wit en 1,9 A bij oranje; de firmware begrenst op 2 A.

Voor een koperbaan van 0,41 mm breed op een buitenlaag geeft de gangbare rekenregel (IPC-2221), bij een
koperdikte van 35 µm:

| Stroom | Opwarming van de baan |
| --- | --- |
| 1,2 A | ongeveer 10 °C |
| 1,7 A | ongeveer 20 °C |
| 2,0 A | ongeveer 30 °C |

De koperdikte staat niet betrouwbaar in het ontwerp; 35 µm is de gebruikelijke en hier aangenomen. De baan is
kort en eindigt aan twee kanten in een groot soldeervlak, dus in het echt blijft hij koeler dan de regel
zegt. De weerstand van de baan is ongeveer 0,01 Ω: bij 2 A gaat er 0,04 W in verloren en zakt de spanning
0,02 V.

**Conclusie:** bij warm wit zit de lamp ruim binnen wat de baan aankan. Bij 2 A wordt de baan warm maar niet
heet. De grens van 2 A in de firmware is verdedigbaar; hoger zou ik niet gaan zonder te meten. Omdat er geen
zekering in dit pad zit, is de begrenzing in de firmware de enige beveiliging: bij een kortsluiting in de
strip levert de lader wat hij kan.

## Niet gevonden

- De hoogte van de USB-aansluiting boven de print.
- De maten van het antennetje en de lengte van zijn kabel.
- Een opgave voor de stroom door de 5V-pen of door de USB-aansluiting op dit bordje.
- De werkelijke koperdikte.
