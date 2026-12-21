# theDomlamp

*Nederlands · [English](README.md)*

De Domtoren van Utrecht als lamp voor thuis, op schaal 1:250 en uit de 3D-printer. De lamp volgt het licht
van de echte toren: warm wit na zonsondergang, gedimd na elf uur, en een kleur als de Dom een kleur heeft.

De toren zelf, live en in 3D, staat op [utrechtdom.city](https://utrechtdom.city).

## Wat hier staat

| Map | Wat | Staat | Licentie |
| --- | --- | --- | --- |
| [`firmware/`](firmware/README.nl.md) | WLED 16 met de usermod `domlamp`: haalt het lichtplan op, zet de zeven zones van de lamp en houdt een verbinding met de site open. | Versie 0.2.1, op het bordje van de lamp (Seeed Studio XIAO ESP32-C3). | EUPL 1.2 |
| [`hardware/`](hardware/README.nl.md) | Het ontwerp van de lamp, [mk2](hardware/mk2/README.nl.md): printbestanden (STL), de bouwstappen en een startkaart. | Een concept van mk2. | CC BY-NC-SA 4.0 |

## Zelf bouwen

De firmware is versie 0.2.1; de kant-en-klare bestanden staan bij de uitgave, en
[`firmware/README.nl.md`](firmware/README.nl.md) beschrijft bouwen, flashen en de instellingen. Je hebt een Seeed
Studio XIAO ESP32-C3 nodig (of een andere ESP32) en een ledstrip met RGBW-leds (SK6812). De printbestanden van de
lamp staan in [`hardware/mk2/`](hardware/mk2/README.nl.md) als concept, met de bouwstappen in beeld.

## Licenties, kort

- **Firmware:** [EUPL 1.2](LICENSES/EUPL-1.2.txt), dezelfde licentie als WLED. Gebruiken, aanpassen en
  verkopen mag; wie een aangepaste versie verspreidt, deelt de bron onder dezelfde licentie.
- **Ontwerp van de lamp** (alles in `hardware/`): de nieuwste versie staat onder
  [CC BY-NC-SA 4.0](LICENSES/CC-BY-NC-SA-4.0.txt). Printen, aanpassen en delen mag; verkopen niet.
  Komt er een volgende versie (mk), dan komt de vorige vrij onder
  [CC BY-SA 4.0](LICENSES/CC-BY-SA-4.0.txt) en mag die ook verkocht worden.
- **De naam** theDomlamp en het beeldmerk vallen niet onder deze licenties.

De volledige regeling staat in [`LICENSE.nl.md`](LICENSE.nl.md). Meedoen: [`CONTRIBUTING.nl.md`](CONTRIBUTING.nl.md).

Made by don carrelion in dediepte.
