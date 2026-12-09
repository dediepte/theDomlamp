# theDomlamp

*Nederlands · [English](README.md)*

De Domtoren van Utrecht als lamp voor thuis, op schaal 1:250 en uit de 3D-printer. De lamp volgt het licht
van de echte toren: warm wit na zonsondergang, gedimd na elf uur, en een kleur als de Dom een kleur heeft.

De toren zelf, live en in 3D, staat op [utrechtdom.city](https://utrechtdom.city).

## Wat hier staat

| Map | Wat | Staat | Licentie |
| --- | --- | --- | --- |
| [`firmware/`](firmware/README.nl.md) | WLED 16 met de usermod `domlamp`: haalt het lichtplan op en zet de zeven zones van de lamp. | Draait op twee ESP32-C3-borden. | EUPL 1.2 |
| [`hardware/`](hardware/README.nl.md) | Het ontwerp van de lamp. [mk1](hardware/mk1/README.nl.md): printbestanden (STL) van een ontwerp in ontwikkeling, geprint maar nooit afgebouwd zoals getekend. [mk2](hardware/mk2/README.nl.md): een concept met printbestanden en een bouwplan, getekend, met één deel als proef geprint, nog niet gebouwd. | Een concept van mk2. | CC BY-NC-SA 4.0 |

## Zelf bouwen

De firmware wordt vernieuwd: versie 0.1.4, die hier staat, werkt niet meer met utrechtdom.city en de uitgaven
zijn ingetrokken. Een nieuwe versie volgt; [`firmware/README.nl.md`](firmware/README.nl.md) beschrijft bouwen,
flashen en de instellingen van 0.1.4. Je hebt een ESP32 of ESP32-C3 nodig en een ledstrip met RGBW-leds (SK6812). De printbestanden
van mk1 staan in [`hardware/mk1/`](hardware/mk1/README.nl.md), zonder bouwplan; die van mk2 staan in [`hardware/mk2/`](hardware/mk2/README.nl.md) als concept, met een bouwplan. Van mk2 is één lamp geprint en gebouwd; wat dat heeft geleerd staat nog niet in het bouwplan.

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
