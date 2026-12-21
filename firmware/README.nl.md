# Firmware van theDomlamp

*Nederlands · [English](README.md)*

Versie 0.2.1. De lamp draait gewone WLED 16.0.1 met één eigen usermod: `domlamp`. De usermod haalt het
lichtplan van de Domtoren op (`https://utrechtdom.city/api/light`), zet daarmee de zeven zones van de lamp en
houdt een verbinding open waarover de site de lamp kan bedienen. Al het andere is WLED zelf: wifi instellen,
de webpagina, updates, de stroomgrens.

Het bordje van de lamp is de Seeed Studio XIAO ESP32-C3. Daarop is alles gemeten wat hier staat, tenzij er
iets anders bij staat. Voor andere borden: zie *Andere borden*.

## Wat er in deze map staat

| Pad | Wat |
| --- | --- |
| `usermod_domlamp/usermod_domlamp.cpp` | De WLED-kant: segmenten, instellingen, infopagina. |
| `usermod_domlamp/domlamp_core.*` | De beslissingen: plan lezen, scène kiezen, overgangen, terugval. Gewoon C++, zonder Arduino. |
| `usermod_domlamp/domlamp_fetch.*` | Ophalen over HTTPS, in een eigen taak. |
| `usermod_domlamp/domlamp_link.*` | De open verbinding naar de doorgeefdienst van de site, in een eigen taak. |
| `usermod_domlamp/domlamp_net.h` | De TLS-bibliotheek en haar instellingen, gedeeld door ophalen en koppelen. |
| `usermod_domlamp/domlamp_certs.h` | De twee rootcertificaten van Let's Encrypt. |
| `usermod_domlamp/library.json` | Maakt van de map een WLED-usermod. |
| `platformio_override.ini` | De bouwomgevingen. |
| `build.sh` | Haalt WLED op (buiten deze repo) en bouwt. |
| `release.sh` | Maakt de bestanden van een uitgave. |
| `ui/` | Het stijlblad en de presets voor op de lamp, en het script dat ze erop zet. |
| `test/` | Test van de kern op een gewone computer, zonder hardware. |

## Flashen

De korte versie, stap voor stap: [`FLASHEN.md`](FLASHEN.md).

### Met de bestanden van de uitgave

Bij elke uitgave staan twee bestanden voor de XIAO ESP32-C3:

- `theDomlamp-<versie>-xiao-esp32c3-factory.bin`: bootloader, indeling en firmware in één bestand, voor de
  eerste keer. Flashen op adres `0x0`:
  - in de browser (Chrome of Edge), met het bordje aan USB: <https://espressif.github.io/esptool-js/>,
    verbinden, adres `0x0`, het bestand kiezen, *Program*;
  - of met esptool: `esptool.py --chip esp32c3 write_flash 0x0 theDomlamp-<versie>-xiao-esp32c3-factory.bin`.

  Komt het bordje niet in beeld, houd dan de knop BOOT ingedrukt terwijl je de USB-kabel insteekt.
- `theDomlamp-<versie>-xiao-esp32c3-update.bin`: alleen de firmware, voor een lamp die al draait. In WLED
  naar *Config → Security & Updates → Manual OTA Update* en het bestand kiezen; de instellingen blijven staan.

Er staan ook twee bestanden bij voor een gewone ESP32-devkit (`…-esp32-factory.bin` en `…-esp32-update.bin`);
lees eerst *Andere borden*.

Controleer een gedownload bestand met `shasum -a 256` tegen `SHA256SUMS.txt` uit dezelfde uitgave. De versie
van de firmware staat op de infopagina van de lamp bij *Dom firmware*.

### Uit de bron

Nodig: git, node/npm en PlatformIO (`uv tool install platformio`).

```sh
./build.sh domlamp_esp32c3    # Seeed Studio XIAO ESP32-C3, data op GPIO 10 (pen D10)
./build.sh                    # gewone ESP32, 4 MB
./build.sh domlamp_esp32_lean # gewone ESP32 zonder audioreactive
./build.sh domlamp_esp32s2    # ESP32-S2 (Wemos/Lolin S2 Mini)
```

Het script kloont WLED `v16.0.1` naar `~/.cache/domlamp-fw/WLED` (of naar `$DOMLAMP_WLED_DIR`), legt een
symlink `usermods/domlamp` naar deze map en kopieert `platformio_override.ini`. De firmware komt in
`build/<omgeving>.bin`.

- **Eerste keer, via USB:** `./build.sh domlamp_esp32c3 -t upload --upload-port /dev/cu.usbmodemXXXX`. Dat zet
  ook de bootloader en de partitietabel erop.
- **Daarna:** in WLED naar *Config → Security & Updates → Manual OTA Update* en `build/domlamp_esp32c3.bin`
  kiezen. De instellingen blijven staan.

De test van de kern draait zonder hardware: `sh test/run.sh`.

## Eerste start

1. **Wifi.** De lamp start als toegangspunt `theDomlamp-` plus zes tekens (wachtwoord `wled1234`, de standaard
   van WLED). Verbind daarmee en kies je eigen netwerk. Alleen 2,4 GHz.
2. **Klaar.** De build zet de rest al goed: SK6812 RGBW, 44 pixels, data op GPIO 10, een stroomgrens van
   2000 mA, de klok via NTP in de tijdzone Midden-Europa, volle helderheid. Binnen een paar minuten volgt de
   lamp de toren. Daarna is hij te vinden op `http://thedomlamp.local`.

Bouw je een lamp met een andere strip of een ander bord, zet dan in *Config → LED Preferences* het type, het
aantal pixels en de datapin. Laat *Auto-calculate white* op **None**: het plan stuurt het witte kanaal zelf.
Laat de overgangsstijl van WLED op *Fade*.

## Wat de lamp doet

- **Hij volgt het plan van de toren.** Het plan loopt 36 uur vooruit en de lamp speelt het af op zijn eigen
  klok. Hij haalt het opnieuw op als de doorgeefdienst meldt dat het veranderd is, en anders elk half uur.
- **Zeven zones**, van de voet tot het dak: `foot`, `first_square`, `gallery1`, `second_square`, `gallery2`,
  `lantern`, `roof`. Een scène geeft per zone een kleur en een sterkte, of per pixel (zie hieronder).
- **Overgangen** tekent de lamp zelf, per pixel: `fade` (alles tegelijk), `candle_on` (van het dak naar de
  voet) en `candle_off` (van de voet naar het dak). Proberen, op elk moment:
  `{"Domlamp":{"try":"candle_on"}}` naar `/json/state`.
- **Standen per pixel.** Het plan kan een scène ook geven als 44 pixels met elk een kleur en een sterkte
  (`looks`). De lamp tekent die dan zelf; de segmenten van WLED krijgen de kleuren per zone, zodat het scherm
  van WLED iets zinnigs toont. Past de strip niet (geen 44 pixels), dan valt de lamp terug op de zones.

## Segmenten

Een lamp begint met zeven segmenten, één per zone, met het dak als segment 0. De strip loopt aan de ene kant
van de mast omhoog en aan de andere kant omlaag; de firmware maakt zelf een pixelkaart (`ledmap.json`) die de
twee pixels van elke hoogte naast elkaar legt. Een effect van WLED loopt daardoor over de 22 hoogtes.

- De usermod zet alleen de eerste kleur en de helderheid van die segmenten.
- Zet je `merge-sides` uit, dan krijgt elke zone twee segmenten: 0 tot 6 omhoog (voet tot dak) en 7 tot 13
  omlaag (dak tot voet).
- Loopt jouw strip anders, pas dan per segment *Start* en *Stop* aan in WLED, bewaar de segmenten als preset
  en kies die bij *Apply preset at boot*. WLED onthoudt segmenten alleen in presets.
- Een segment dat niet bestaat slaat de usermod over.

## Zelf aan de lamp zitten

- **De hoofdhelderheid en de aan/uit-knop van WLED zijn van jou.** De usermod komt daar niet aan.
- **Een preset of een kleur die je in WLED kiest blijft staan** tot je de lamp weer laat volgen. Volgen
  aan en uit kan op drie manieren: de knop bij *Dom tower* op de infopagina, het vinkje `enabled` in de
  instellingen (dat is ook de stand na een herstart), of `{"Domlamp":{"enabled":false}}` via de JSON-API of in
  een preset.
- Zet je het volgen weer aan, dan toont de lamp meteen de scène van dat moment.

## Koppelen met de site

De lamp houdt één verbinding open naar de doorgeefdienst van utrechtdom.city (`link-url`). Wie de koppelcode
van de lamp kent, kan hem vanaf de site bedienen, ook van buiten het eigen netwerk.

- **De code** (acht tekens) maakt de lamp zelf bij de eerste start. Hij staat op de infopagina bij
  *Dom link code*, met de toestand van de verbinding.
- **Koppelen** doe je op utrechtdom.city onder de lamp: je vult de code in, de lamp toont een kleurpaar en je
  kiest op de site het plaatje dat erbij hoort.
- **Wat de site stuurt:** het licht van de toren zoals de site het toont, stilstaande standen per pixel, en
  bewegende standen als effecten van WLED per zone, die de lamp zelf afspeelt.
- **Loslaten:** twaalf seconden na het laatste beeld volgt de lamp weer de toren, tenzij de site vraagt een
  stand langer vast te houden.
- **Een eigen preset wint.** Staat het volgen uit, dan blijft de verbinding open maar toont de lamp niets van
  wat binnenkomt, tot iemand hem op de site weer overneemt.
- **Uitzetten:** maak `link-url` leeg. De lamp volgt dan alleen het plan.
- Valt de verbinding weg, dan probeert de lamp het opnieuw na 5 seconden, oplopend tot een minuut.

De verbinding loopt over https met dezelfde certificaatcontrole als het ophalen van het plan.

## Instellingen op de lamp

De site kan de lamp een paar dingen laten doen die hij daarna zelf doet, ook zonder server:

- **Sterkte:** dimt alles wat de lamp zelf tekent (het plan, de vaste tijden, de wekstand en de nachtstand).
- **Wekken:** op de gekozen dagen komt de lamp in een aanloop van 0 tot 60 minuten op, van het dak naar de
  voet, tot de wekstand, en houdt die het ingestelde aantal minuten.
- **Slapengaan:** op de gekozen dagen dimt de lamp naar de nachtstand en houdt die tot het ingestelde
  tijdstip. Wekken wint als ze overlappen.
- **Meldingen:** een kort effect op alle zones, daarna keert de lamp terug naar wat hij toonde. In huis:
  `{"Domlamp":{"notify":{"s":10,"fx":2,"sx":128,"ix":128,"bri":255,"col":[[0,80,255,60],[0,0,0,0]]}}}` naar
  `/json/state` of in een preset (zo kan Home Assistant hem kiezen).
- **Lichtsoftware** (sACN, Art-Net, DDP, de realtime-UDP van WLED) toelaten of buitensluiten. Een nieuwe lamp
  staat voor sACN en Art-Net op "Multi RGBW": vier kanalen per pixel, 176 kanalen voor 44 pixels.

Wie wint als er meer tegelijk speelt: lichtsoftware (als toegelaten), dan een melding, dan wekken of
slapengaan, dan wat de site vasthoudt, dan het plan, dan de vaste tijden.

De instellingen staan in de usermod onder `settings` en overleven een herstart.

## Instellingen van de usermod

*Config → Usermods → Domlamp.* Een wijziging via `/json/cfg` mag één veld noemen: wat je niet meestuurt
blijft staan.

| Veld | Standaard | Betekenis |
| --- | --- | --- |
| `enabled` | aan | De Domtoren volgen. |
| `url` | `https://utrechtdom.city/api/light` | Waar het plan staat. `http://` mag ook (voor een proef in huis). `https` alleen op poort 443. |
| `interval` | 0 | Seconden tussen twee keer ophalen. 0 = wat de server vraagt. |
| `verify-certificate` | aan | Het certificaat van de server controleren. |
| `first-segment` | 0 | Het eerste segment van de lamp. |
| `merge-sides` | aan | Eén segment per zone met beide kanten van de strip erin. Werkt na een herstart. |
| `two-segments-per-zone` | aan | Telt alleen als `merge-sides` uit staat: twee segmenten per zone. |
| `create-segments` | aan | Segmenten maken als WLED er maar één heeft. |
| `fallback-on` / `fallback-off` | 17:00 / 23:00 | Warm wit zonder plan, lokale tijd. Mag over middernacht. Gelijke tijden = altijd aan. |
| `fallback-level` | 255 | Helderheid van dat warme wit. |
| `store-plan-hours` | 6 | Hoe vaak het plan hoogstens naar flash gaat. 0 = nooit. |
| `link-url` | `https://utrechtdom.city/api/link` | De doorgeefdienst. Leeg = uit. |
| `link-code` | leeg | De koppelcode van deze lamp. Leeg of ongeldig = de lamp maakt er zelf een en bewaart hem. |
| `settings` | niets ingepland, alles toegelaten, volle sterkte | De instellingen op de lamp, als 170 hex-tekens; de site zet ze. |
| `dark-zones` | leeg | Zones die donker blijven, wat de toren ook doet: nummers vanaf de voet (1) tot het dak (7), bijvoorbeeld `3` of `3,5`. |

## Zonder internet

- De lamp volgt het laatste plan op zijn eigen klok, tot 36 uur vooruit.
- Het plan gaat hoogstens eens per 6 uur naar flash. Na een herstart gebruikt de lamp dat plan, als hij de
  tijd weet.
- Is het plan op, of was er nooit een: warm wit (alleen het witte kanaal) tussen `fallback-on` en
  `fallback-off`.
- Weet de lamp de tijd niet, dan staat hij warm wit aan. Een lamp die donker blijft lijkt kapot.
- Na een mislukte poging wacht de lamp steeds twee keer zo lang, tot hoogstens 15 minuten.

## De klok

De lamp gebruikt de klok van WLED (NTP) en vergelijkt die met de tijd van de server in het plan. Wijkt de
klok meer dan een uur af, dan zet de lamp hem goed uit het plan en vraagt NTP opnieuw. De regel *Dom clock* op
de infopagina zegt waar de klok zijn tijd vandaan heeft.

## Certificaat

WLED 16 wordt gebouwd op een framework waarin TLS is uitgezet. Daarom zit er een eigen TLS-bibliotheek bij:
BearSSL, via `ESP_SSLClient` 3.1.3.

- **Het certificaat wordt gecontroleerd**, tegen de twee roots van Let's Encrypt (ISRG Root X1 en X2), die in
  de firmware zitten. Ze verlopen in 2035 en 2040.
- **Het risico:** stapt de server over op een andere uitgever, dan weigert de lamp het plan. Je ziet dan een
  fout op de infopagina; de lamp valt terug op het oude plan en daarna op warm wit. Oplossing:
  `verify-certificate` uitzetten, of nieuwe firmware met de juiste root.
- Staat de controle uit, dan is de verbinding wel versleuteld, maar kan iemand op het netwerk zich voordoen
  als de server.

## Infopagina

Onder *Info* in WLED:

| Regel | Wat |
| --- | --- |
| *Dom tower* | De knop voor volgen aan en uit. |
| *Dom scene* | De scène nu, en waar die vandaan komt (plan, bewaard plan, terugval). |
| *Dom next* | De volgende wissel. |
| *Dom last fetch* | Hoe lang geleden het plan is opgehaald, en hoe lang dat duurde. |
| *Dom error* | De laatste fout, als die er is. |
| *Dom clock* | Waar de klok zijn tijd vandaan heeft, en of hij is bijgesteld. |
| *Dom link code* | De koppelcode en de toestand van de verbinding. Alleen als `link-url` is ingevuld. |
| *Dom settings* | Wekker, slapengaan, lichtsoftware, meldingen en sterkte. |
| *Dom firmware* | De versie van deze firmware. |
| *Dom memory* | Het vrije geheugen en het grootste vrije blok. |
| *Dom fetch stack* | Hoeveel stack de ophaaltaak overhield. |
| *Dom load* | Hoe lang de lus en de idle-taak op hun langst moesten wachten, en het minste vrije geheugen sinds de start. |
| *Dom idle* | Hoe vaak de idle-taak liep, en zijn laatste lange wachttijden. |

`/json/state` geeft onder `Domlamp` dezelfde toestand, en onder `Domlamp.drawn` wat de lamp op dat moment
zelf tekent, per pixel.

## Presets en uiterlijk

`ui/install.sh <adres van de lamp>` zet op een geflashte lamp het stijlblad met de kleuren van de site en de
presets: Volg de Domtoren (1), Warm wit (2), Oranje (3), Uit (4) en de standen van de site (20 en hoger). Het
script overschrijft de presets die op de lamp staan. Een update over wifi laat ze staan.

In de build zelf: merk "theDomlamp", adres `thedomlamp.local` en een instelnetwerk met een eigen naam per
lamp. Het WLED-logo, de welkomstpagina en de menu's zijn die van WLED.

## Andere borden

| Omgeving | Bord | Wat werkt |
| --- | --- | --- |
| `domlamp_esp32c3` | Seeed Studio XIAO ESP32-C3 | Alles wat hier staat. Het bordje van de lamp. |
| `domlamp_esp32` | gewone ESP32, 4 MB | Bouwt en draait, maar het geheugen is te krap: met de verbinding naar de site open mislukte op een ESP32-D0WD-V3 elk ophalen van het plan. De bestanden `…-esp32-…` van een uitgave zijn deze build. |
| `domlamp_esp32_lean` | hetzelfde bord, zonder audioreactive | Het ophalen lukt, met ongeveer 2 kB marge. De microfoon van WLED werkt niet. |
| `domlamp_esp32s2` | Wemos/Lolin S2 Mini | Te weinig geheugen voor een beveiligde verbinding: haalt geen plan op en koppelt niet, volgt alleen de vaste tijden. |

De stroomgrens is 2000 mA op de C3 en de S2 (alle stroom loopt door het bordje) en 2500 mA op de ESP32.

## Bekende grenzen

- **Open pagina's kosten geheugen.** De lamp laat hooguit twee websockets toe; een derde sluit de oudste.
  Raakt het geheugen toch te versnipperd om het plan op te halen, dan sluit de lamp zijn verbinding naar de
  site, haalt het plan op en opent de verbinding weer.
- **Eén led-uitgang.** De build gebruikt alle vier de RMT-blokken van de C3 voor de ene strip, omdat de leds
  anders af en toe flitsen terwijl de verbinding naar de site open staat. Een tweede led-uitgang kan daardoor
  niet.
- **Lage helderheid:** bij een heel lage hoofdhelderheid blijven er weinig stappen over en zie je een
  overgang in treden gaan.
- **Een verloop binnen één kamer** van de lamp is maar zwak te zien: elke pixel licht de hele kamer aan.
- **De usermod heet in de instellingen en de JSON-API `Domlamp`**, met een hoofdletter.

## Licentie

EUPL 1.2, dezelfde licentie als WLED. Zie `LICENSE.md` in de hoofdmap van de repository.
