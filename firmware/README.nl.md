# Firmware van theDomlamp

*Nederlands · [English](README.md)*

> **Let op (9 december 2026):** de firmware in deze repository is versie 0.1.4. Die werkt niet meer met
> utrechtdom.city: de adressen en het lichtplan zijn veranderd. De uitgaven 0.1.0 tot 0.1.4 zijn daarom
> ingetrokken. Een nieuwe versie volgt.

De lamp draait gewone WLED 16.0.1 met één eigen usermod: `domlamp`.
De usermod haalt elke minuut het lichtplan op (`https://utrechtdom.city/api/licht`) en zet de zeven zones van de lamp.
Al het andere is WLED zelf: wifi instellen, de webpagina, updates, de stroomgrens.

De firmware draait op twee ESP32-C3-borden (sinds 25 november 2026). Wat wel en niet is getest staat onderaan.

## Wat er in deze map staat

| Pad | Wat |
| --- | --- |
| `usermod_domlamp/usermod_domlamp.cpp` | De WLED-kant: segmenten, instellingen, infopagina. |
| `usermod_domlamp/domlamp_core.*` | De beslissingen: plan lezen, scène kiezen, overgangen, terugval. Gewoon C++, zonder Arduino. |
| `usermod_domlamp/domlamp_fetch.*` | Ophalen over HTTPS, in een eigen taak. |
| `usermod_domlamp/domlamp_link.*` | Koppelen via de server: de open verbinding naar de doorgeefdienst, in een eigen taak. |
| `usermod_domlamp/domlamp_net.h` | De TLS-bibliotheek en haar instellingen, gedeeld door ophalen en koppelen. |
| `usermod_domlamp/domlamp_certs.h` | De twee rootcertificaten van Let's Encrypt. |
| `usermod_domlamp/library.json` | Maakt van de map een WLED-usermod (zo wil WLED 16 het). |
| `platformio_override.ini` | De bouwomgevingen `domlamp_esp32` en `domlamp_esp32c3`. |
| `build.sh` | Haalt WLED op (buiten deze repo) en bouwt. |
| `release.sh` | Maakt de bestanden van een uitgave. |
| `calibrate/` | Het licht van de lamp meten met de camera van een telefoon. Staat in het werkproject, niet in de openbare repo. |
| `test/` | Test van de kern op de Mac, zonder hardware. |

## Bouwen

Nodig: git, node/npm en PlatformIO (`uv tool install platformio`).

```sh
./build.sh                    # ESP32, 4 MB
./build.sh domlamp_esp32c3    # ESP32-C3 (Seeed Studio XIAO ESP32-C3), data op GPIO 10 (pen D10)
```

Het script kloont WLED `v16.0.1` naar `~/.cache/domlamp-fw/WLED` (of naar `$DOMLAMP_WLED_DIR`).
Het legt een symlink `usermods/domlamp` naar deze map en kopieert `platformio_override.ini`.
De firmware komt in `build/<omgeving>.bin`. Die map staat in `.gitignore`.

## Flashen

### Zonder zelf te bouwen

Er staat op dit moment geen uitgave klaar: 0.1.0 tot 0.1.4 zijn ingetrokken (zie bovenaan). Wat volgt
beschrijft de bestanden van een uitgave, voor als er weer een is.

Bij elke uitgave van theDomlamp staan twee kant-en-klare bestanden voor de Seeed Studio XIAO ESP32-C3, het
bordje van de lamp (`release.sh` maakt ze):

- `theDomlamp-<versie>-xiao-esp32c3-factory.bin`: bootloader, indeling en firmware in één bestand, voor de
  eerste keer. Flashen op adres `0x0`:
  - in de browser (Chrome of Edge), met het bordje aan USB: <https://espressif.github.io/esptool-js/>,
    verbinden, adres `0x0`, het bestand kiezen, *Program*;
  - of met esptool: `esptool.py --chip esp32c3 write_flash 0x0 theDomlamp-<versie>-xiao-esp32c3-factory.bin`.

  Komt het bordje niet in beeld, houd dan de knop BOOT ingedrukt terwijl je de USB-kabel insteekt.
- `theDomlamp-<versie>-xiao-esp32c3-update.bin`: alleen de firmware, voor een lamp die al draait. In WLED
  naar *Config → Security & Updates → Manual OTA Update* en het bestand kiezen; de instellingen blijven staan.

Vanaf 0.1.4 staan er ook twee bestanden bij voor een gewone ESP32-devkit (ESP-WROOM-32, data op GPIO 16,
strip begrensd op 2,5 A): `theDomlamp-<versie>-esp32-factory.bin` en `…-esp32-update.bin`. Ze werken
hetzelfde, met `--chip esp32` voor esptool; ook dit factory-bestand gaat naar adres `0x0`.

Controleer een gedownload bestand met `shasum -a 256` tegen `SHA256SUMS.txt` uit dezelfde uitgave. De versie
van de firmware staat op de infopagina van de lamp bij "Dom firmware".

### Uit de bron

- **Eerste keer, via USB:** `./build.sh domlamp_esp32 -t upload --upload-port /dev/cu.usbserial-XXXX`.
  Dat zet ook de bootloader en de partitietabel erop.
- **Daarna, of op een bord waar al WLED op staat:** in WLED naar *Config → Security & Updates → Manual OTA Update* en `build/domlamp_esp32.bin` kiezen.
  De instellingen blijven dan staan.
- De Dig2Go heeft al WLED. Of een update vanaf díe versie naar 16.0.1 zonder wissen goed gaat is niet geprobeerd.

## Eerste instellingen in WLED

1. Wifi: de lamp start als toegangspunt `theDomlamp-` plus zes tekens (wachtwoord `wled1234`, de standaard van WLED). Kies daar je netwerk.
2. *Config → LED Preferences*: type SK6812 RGBW, het aantal pixels, de datapin.
   De bouw zet als begin: SK6812 RGBW, 44 pixels (mk2: 22 per mastvlak), en een stroomgrens van 2000 mA op de C3 (waar alle stroom door het bordje zelf loopt) en 2500 mA op de ESP32-bouw. 44 pixels trekken naar berekening ongeveer 0,9 A bij warm wit en 1,6 A bij oranje (20 mA per kanaal); gemeten is dat niet.
   Datapin: GPIO 16 op de ESP32-bouw (de standaard van WLED), GPIO 10 op de C3-bouw.
   Zet *Auto-calculate W channel from RGB* (en *Auto-calculate white* bij de strip) op **None**. Het plan stuurt het wit zelf.
3. *Config → Time & Macros*: NTP staat in deze bouw al aan, tijdzone Midden-Europa. Controleer of de klok klopt.
4. Laat de overgangsstijl van WLED (blending) op *Fade* staan. De overgangen van het plan tekent de lamp sinds 0.1.4 zelf; de stijl telt nog voor de koppeling en voor wat je met de hand doet.

## Segmenten: welke pixel bij welke zone

De strip loopt aan één kant omhoog en aan de andere kant omlaag. Elke hoogte heeft dus twee pixels.
Daarom krijgt elke zone standaard **twee segmenten**:

| Zone | Segment omhoog | Segment omlaag |
| --- | --- | --- |
| voet | 0 | 13 |
| eerste_vierkant | 1 | 12 |
| omloop1 | 2 | 11 |
| tweede_vierkant | 3 | 10 |
| omloop2 | 4 | 9 |
| lantaarn | 5 | 8 |
| dak | 6 | 7 |

- De usermod zet alleen de **eerste kleur** en de **helderheid** (opacity) van die segmenten.
  Welke pixels in een segment zitten bepaal jij in WLED.
- **Vanaf 0.1.4 is dit niet meer de standaard.** Een lamp begint met zeven segmenten, één per zone met
  beide kanten erin, het dak als segment 0 (instelling `merge-sides`, zie hieronder). De tabel hierboven
  geldt als je `merge-sides` uitzet.
- Heeft WLED nog maar één segment, dan maakt de usermod bij het opstarten zijn segmenten zelf, naar de hoogte van elke kamer.
- Tel daarna op de echte strip en zet per segment *Start* en *Stop*.
  Een pixel ter hoogte van een tussenschot laat je buiten elk segment. Die blijft uit.
- **Bewaar de segmenten als preset en kies die preset bij *Apply preset at boot*.**
  WLED onthoudt segmenten alleen in presets. Zonder dat zijn ze na een herstart weg.
- Bestaat een segment niet, dan slaat de usermod het over. Er gaat niets stuk.
- Een lamp die van een oudere versie naar 0.1.4 gaat, staat na de herstart op zeven segmenten. Wil je de
  veertien houden, zet dan `merge-sides` uit en herstart.

De volgorde omhoog/omlaag is een aanname. Loopt jouw strip anders, verwissel dan de bereiken van de segmenten.

## Instellingen van de usermod

*Config → Usermods → Domlamp.* (de usermod heet in de instellingen en in de JSON-API nog `Domlamp`; hernoemen zou bestaande lampen en presets breken)

| Veld | Standaard | Betekenis |
| --- | --- | --- |
| `enabled` | aan | De Domtoren volgen. |
| `url` | `https://utrechtdom.city/api/licht` | Waar het plan staat. `http://` mag ook (voor een proef in huis). `https` alleen op poort 443. |
| `interval` | 0 | Seconden tussen twee keer ophalen. 0 = wat de server vraagt (`volgende_s`, nu 60). |
| `verify-certificate` | aan | Het certificaat van de server controleren. |
| `first-segment` | 0 | Het segment van de voet. |
| `two-segments-per-zone` | aan | Zie hierboven. |
| `merge-sides` | aan | Heen- en teruggaande kant samen in één segment per zone: 7 segmenten in plaats van 14. De firmware maakt zelf een pixelkaart (`ledmap.json`) die de twee pixels van elke hoogte naast elkaar legt, en groepeert ze per twee; een effect van WLED loopt dan over de 22 hoogtes. De segmenten tellen dan van het dak af (segment 0 is het dak), zodat de lijst in WLED staat zoals de toren. Gaat voor op `two-segments-per-zone`. Werkt na een herstart. Sinds 0.1.4. De segmenten en de kaart worden ook gemaakt als volgen uit staat. |
| `create-segments` | aan | Segmenten maken als WLED er maar één heeft. |
| `fallback-on` / `fallback-off` | 17:00 / 23:00 | Warm wit zonder plan, lokale tijd. Mag over middernacht. Gelijke tijden = altijd aan. |
| `fallback-level` | 255 | Helderheid van dat warme wit. |
| `store-plan-hours` | 6 | Hoe vaak het plan hoogstens naar flash gaat. 0 = nooit. |
| `dark-zones` | leeg | Zones die donker blijven, wat de toren ook doet: nummers vanaf de voet (1) tot het dak (7), bijvoorbeeld `3` of `3,5`. Leeg = geen. Sinds 0.1.3; daar stond het standaard op `3`. |

Een donkere zone houdt zijn segmenten, zodat de nummering van de andere niet verschuift; de usermod zet ze op
zwart. Dat geldt ook voor het warme wit zonder plan en voor licht dat via de koppelcode komt.

**Uitgave 0.1.3 zet `dark-zones` standaard op `3`, en dat was fout.** Die standaard ging ervan uit dat de
kamer bij omloop 1 in mk2 dicht is. Dat is hij niet: het tweede vierkant heeft daar lichtpoorten, en gemeten
aan de eerste lamp komt het licht van de pixels 8 en 37 gewoon naar buiten (`calibrate/`). Vanaf 0.1.4 is
de standaard leeg. Een lamp die met 0.1.3 heeft gedraaid houdt `3` in zijn instellingen, ook na bijwerken:
maak het veld leeg.

## Zelf aan de lamp zitten

- **De hoofdhelderheid en de aan/uit-knop van WLED zijn van jou.** De usermod komt daar niet aan. Dimmen kan dus altijd.
- **De usermod schrijft alleen als de scène verandert.** Niet elke minuut.
  Verander je met de hand een kleur, dan blijft die staan tot de volgende scènewissel van de toren. Dat zijn er een paar per dag.
- **Wil je dat het blijft staan, zet het volgen dan uit.** Dat kan op drie manieren:
  - de knop bij *Dom tower* op de infopagina;
  - het vinkje `enabled` in de instellingen (dat is ook de stand na een herstart);
  - in een preset of via de JSON-API: `{"Domlamp":{"enabled":false}}`, en `true` om weer te volgen.
- Zet je het volgen weer aan, dan toont de lamp meteen de scène van dat moment.
- Een preset die je bewaart onthoudt ook of het volgen aan stond.

## Koppelen via de server (proef)

Gebouwd en op de tweede lamp gemeten op 26 november 2026; de dienst draait live (zie "Niet getest" voor wat openstaat).

Met de instelling `link-url` (standaard `https://utrechtdom.city/api/koppel` sinds 0.1.2; leeg = uit) houdt de lamp één
verbinding open naar de doorgeefdienst (`web/deploy/koppel/koppel.py`). Een browser die de code van de lamp
kent, zet daar zijn zones neer; de lamp toont ze met een overgang van 120 ms en laat zijn segmenten 12 s
met rust na het laatste beeld, net als bij de directe koppeling. Daarna volgt hij weer de Domtoren.
Een nieuwe lamp maakt zijn code bij de eerste start; hij staat op de infopagina onder "Dom link code".
Een lamp die al instellingen had van voor 0.1.2 houdt wat daar stond, ook als dat leeg was.

- De code (`link-code`, acht tekens) maakt de lamp zelf bij het eerste gebruik en staat op de infopagina
  bij "Dom link code", met de toestand van de verbinding en het aantal beelden.
- De verbinding loopt in een eigen taak (`domlamp_link.cpp`), met dezelfde TLS-bibliotheek en
  certificaatcontrole als het ophalen van het plan (`domlamp_net.h`). Over https houdt hij naar schatting
  45 kB geheugen vast zolang hij open staat; hij begint er niet aan onder 70 kB vrij.
- Valt de verbinding weg, dan probeert de lamp het opnieuw na 5 s, oplopend tot 60 s.
- De lamp vraagt de stroom op met HTTP/1.0, zodat het antwoord niet in stukken (chunks) komt.

## Overgangen

- `vervagen`: alles tegelijk, in `duur_s` seconden.
- `kaars_aan`: hoogte voor hoogte, van het dak naar de voet.
- `kaars_uit`: hoogte voor hoogte, van de voet naar het dak.
- Sinds 0.1.4 tekent de lamp een overgang zelf, per pixel. De pixels van alle zones samen vormen een rij
  hoogtes (op de mk2: 22); elke hoogte doet 30% van de tijd over zijn eigen overgang en de buren lopen mee,
  zodat het licht als één front beweegt. De segmenten staan vanaf het begin op de nieuwe scène; een
  wijziging met de hand tijdens de overgang is meteen te zien.
- Waarom: zone na zone (tot en met 0.1.3) stond het licht op een lamp telkens seconden stil, omdat vier
  van de zeven zones maar één pixel per kant hebben. Gefilmd en gemeten in `calibrate/` (hoofdstuk 7 en 8).
- De overgang is gelijkmatig voor het oog. Bij een lage helderheid van de lamp blijven er weinig stappen
  over (bij helderheid 13 van 255 nog dertien); dan zie je het licht in treden gaan.
- Met `merge-sides` aan gaat het net zo: de twee pixels van een hoogte bewegen samen.
- Een preset van WLED die losse pixels van een segment zet (`i`) bevriest dat segment. Zodra de lamp de
  toren weer volgt, laat hij het los.
- Proberen, op elk moment van de dag: `{"Domlamp":{"try":"kaars_aan"}}` (of `kaars_uit`, `vervagen`) naar
  `/json/state`. Drie seconden na afloop toont de lamp weer de scène van het moment.
- Kan de lamp de pixels niet tekenen (segmenten ontbreken, of meer dan 160 pixels), dan gaat het zoals
  voorheen: zone na zone met de overgang van WLED.
- De overgang uit het plan geldt alleen als de lamp de wissel binnen 90 seconden meemaakt.
  Start de lamp later op, dan vervaagt hij in 2 seconden naar de juiste scène.

## Zonder internet

- De lamp volgt het laatste plan op zijn eigen klok. Een plan loopt 36 uur vooruit.
- Het plan gaat hoogstens eens per 6 uur naar flash (ongeveer 0,6 kB, vier keer per dag). Dat slijt het geheugen niet merkbaar.
  Na een herstart gebruikt de lamp dat plan, **als hij de tijd weet**. Zonder internet en zonder klok kan dat niet.
- Is het plan op, of was er nooit een: warm wit (alleen het W-kanaal) tussen `fallback-on` en `fallback-off`.
- Weet de lamp de tijd niet, dan staat hij warm wit **aan**. Een lamp die donker blijft lijkt kapot.
- Na een mislukte poging wacht de lamp steeds twee keer zo lang, tot hoogstens 15 minuten.

## De klok

- De lamp gebruikt de klok van WLED (NTP).
- Bij elk plan vergelijkt hij die met `tijd` van de server. Meer dan 2 minuten verschil staat op de infopagina (*Dom clock*).
  De lamp blijft dan zijn eigen klok volgen. Een verschil kan ook betekenen dat de server het plan niet meer ververst.
- Heeft WLED geen klok, dan neemt de lamp `tijd` van de server over. Dat kan alleen als `verify-certificate` uit staat of de URL `http://` is: voor de controle van het certificaat is de datum nodig.

## Certificaat

WLED 16 wordt gebouwd op een framework waarin TLS is uitgezet. Daarom zit er een eigen TLS-bibliotheek bij: BearSSL, via `ESP_SSLClient` 3.1.3.

- **Keuze: het certificaat wordt gecontroleerd**, tegen de twee roots van Let's Encrypt (ISRG Root X1 en X2). Die zitten in de firmware (2,7 kB).
- **Het risico:** stapt de server over op een andere uitgever, dan weigert de lamp het plan. Caddy kan dat zelf doen (terugval op ZeroSSL).
  Je ziet dan een fout op de infopagina en de lamp valt terug op het oude plan en daarna op warm wit.
  Oplossing: `verify-certificate` uitzetten, of nieuwe firmware met de juiste root.
- Staat de controle uit, dan is de verbinding wel versleuteld maar kan iemand op het netwerk zich voordoen als de server.
- De roots verlopen in 2035 en 2040.
- Kosten, gemeten in de bouw: zie *Maten*. Tijdens het ophalen kost het ongeveer 45 kB werkgeheugen, een paar seconden per minuut. Dat laatste is geschat, niet gemeten.

## Infopagina

Onder *Info* in WLED:

- *Dom tower*: de knop voor volgen aan/uit.
- *Dom scene*: de scène nu, en waar die vandaan komt (plan, bewaard plan, terugval).
- *Dom next*: de volgende wissel.
- *Dom last fetch*: hoe lang geleden, en hoe lang het duurde.
- *Dom error*: de laatste fout, als die er is.
- *Dom clock*: alleen als de klok meer dan 2 minuten afwijkt.
- *Dom fetch stack*: hoeveel stack de ophaaltaak overhield. Handig bij de eerste proef op hardware.

## Maten (uit de bouw, WLED 16.0.1, 4 MB flash, app-partitie 1 572 864 bytes)

| Bouw | Flash gebruikt | Vrij | RAM (statisch) |
| --- | --- | --- | --- |
| WLED kaal, ESP32 (`esp32dev`) | 1 297 849 (82,5 %) | 275 015 | 81 552 |
| theDomlamp, ESP32 | 1 407 089 (89,5 %) | 165 775 | 85 632 |
| WLED kaal, ESP32-C3 (`esp32c3dev`) | 1 264 840 (80,4 %) | 308 024 | 71 768 |
| theDomlamp, ESP32-C3 | 1 375 494 (87,5 %) | 197 370 | 75 848 |

De usermod met TLS kost dus ongeveer 110 kB flash en 4 kB vast RAM.
"RAM" is hier wat de linker vastlegt, niet het vrije geheugen op een draaiende lamp. Dat is niet gemeten.

## Getest

**Op de Mac (`test/run.sh`, 530 controles, met AddressSanitizer en UBSan):**

- het plan lezen, ook het echte voorbeeld en een echt antwoord van de server (chunked);
- afgekapte en foute antwoorden: geweigerd, geen crash;
- welke scène wanneer geldt, en wanneer het plan op is;
- de kaars, vergeleken met `candle()` uit de web-app;
- de terugval-tijden, ook over middernacht;
- wachttijden na fouten, URL's lezen;
- het plan in- en uitpakken voor flash, met beschadigde bytes.

**Gecompileerd:** beide omgevingen bouwen zonder fouten en zonder waarschuwingen in de eigen code.

**Los gecontroleerd op de Mac:** BearSSL (de gewone versie, niet de kopie in de bibliotheek) maakt verbinding met de echte server en keurt het certificaat goed met alleen deze twee roots. Met een andere root weigert het.

**Op een lamp (ESP32-C3, 52 pixels, 25 tot 27 november 2026):**

- TLS op de chip: het plan komt elke minuut over https binnen, in 3 tot 4 seconden. Van de stack van 12 kB
  blijft ruim 6 kB ongebruikt.
- Vrij geheugen: 150 kB in rust, 111 kB met de open koppelverbinding over https (134 kB over http), en
  elke minuut een paar seconden 57 tot 62 kB terwijl het plan wordt opgehaald.
- De standaardsegmenten: op een schone lamp maakt de firmware zelf 14 segmenten voor 52 pixels aan (toen gelijk verdeeld; sinds 0.1.1 naar de hoogte van elke kamer, op 44 pixels 1-6-1-6-1-6-1 per mastvlak,).
- Instellingen en infopagina: instellingen gezet via de JSON-API; de infopagina toont scène, volgende
  wissel, laatste ophaling en koppelcode.
- Update over wifi: drie keer gedaan, de lamp kwam steeds terug met zijn instellingen.
- Het plan volgen: een gewijzigd plan stond binnen een minuut op de lamp (oranje naar warmwit), afgelezen
  op de infopagina.
- Koppelen via de server: met de dienst in het eigen netwerk over http 30 van 30 beelden, post tot zichtbaar
  mediaan 48 ms (één rondje uitlezen is 47 ms, de echte vertraging ligt daaronder). Met de live dienst over
  https (Caddy, nginx): 40 van 40 beelden, mediaan 78 ms, traagste 151 ms, bij een uitleesrondje van 53 ms;
  rechtstreeks naar de lamp op dezelfde manier 81 ms. Het plan kwam er in vijf minuten elke keer door.

**Op een gewist bordje (XIAO ESP32-C3, 44 pixels, 29 november 2026):**

- De uitgavebestanden: `factory.bin` van 0.1.1 op adres `0x0` na het wissen van het hele geheugen; het
  bordje startte, bood zijn eigen netwerk aan en kwam op wifi. Daarna `update.bin` van 0.1.2 over wifi:
  terug met instellingen en koppelcode. De `factory.bin` van 0.1.2 zelf is niet geflasht.
- De standaarden op een schone lamp: 44 pixels, grens 2000 mA, naam theDomlamp, en 14 segmenten naar de
  hoogte van elke kamer (1-6-1-6-1-6-1 per mastvlak). Alle pixels brandden wit bij een proef.
- `update.bin` van 0.1.3 over wifi: terug met instellingen en koppelcode, `dark-zones` kwam op `3`, en de
  segmenten 2 en 11 (omloop 1) stonden op zwart terwijl de andere het plan volgden. Afgelezen uit de
  toestand van WLED, niet aan de strip gezien. De `factory.bin` van 0.1.3 is niet geflasht.
- 0.1.4 over wifi op de lamp (30 november 2026): terug met instellingen en koppelcode en volgt het plan.
  `try` met `kaars_uit`: de stroom die WLED uit de pixels zelf berekent daalde in 28 s gelijkmatig van 233
  naar 164 mA, zonder herstart, 49 beelden per seconde. De overgang zelf is op de lamp nog niet gefilmd.
- De `update.bin` van uitgave 0.1.4 zelf over wifi op de lamp (1 december 2026): terug met instellingen en
  koppelcode, 7 segmenten en de pixelkaart als ervoor, versie 0.1.4, en hij volgde het bewaarde plan.
- `merge-sides` op de lamp (30 november 2026): na de herstart 7 segmenten (dak eerst, per twee
  gegroepeerd) en de pixelkaart 0, 43, 1, 42, …; de lamp volgt het plan, en `try` met `kaars_uit` liet de
  stroom in 28 s gelijkmatig dalen van 577 naar 164 mA. Omschakelen: `calibrate/layout.py <ip> merged` of
  `split`. Of de pixels op de lamp goed liggen is niet met het oog of de camera nagegaan.
- De ESP32-build van 0.1.4 (`domlamp_esp32`) werkt op een gewone ESP32-devkit met ESP-WROOM-32 (gemeld
  op 1 december 2026, op een andere plek; wat er precies is aangesloten en ingesteld is niet vastgelegd).
- Tijdens het ophalen van het plan (3,2 s) hapert het licht niet: gefilmd op 30 beelden per seconde, geen
  stilstand langer dan één beeld (`calibrate/`, hoofdstuk 7).
- Het plan over https in 3 tot 4 seconden; de koppelverbinding meldt "online" (er is geen beeld gestuurd).
- Op een netwerk dat verkeer naar buiten tegenhoudt meldt de lamp "cannot connect to the server" en volgt
  hij de noodregeling.

## Niet getest

- de standaard datapin op een schone lamp: het bordje van 29 november stond na het instellen op GPIO 2;
  niet vastgesteld of dat met de hand is gezet;

- de overgang van 0.1.4 gefilmd op de lamp (wel: dezelfde beweging vanuit het proefscherm, en de stroom
  tijdens `try`);
- een overgang die door de volgende wordt afgebroken, en een lamp met één segment per zone;
- de aan/uit-knop in de webpagina van de lamp;
- het plan bewaren en teruglezen op het bestandssysteem, na een stroomonderbreking;
- de samenloop met een opstartpreset;
- een gewone ESP32 (niet de C3): alleen de melding hierboven; er is niets aan gemeten, en welk van de twee
  bestanden erop is gezet is niet vastgelegd;
- de `factory.bin`-bestanden van 0.1.4, en de standaard van zeven segmenten op een leeg bordje (de eerste
  lamp kreeg `merge-sides` via de instellingen);
- koppelen via de server: uren achter elkaar, een wegvallende verbinding, meer lampen tegelijk. Eén herstart
  gezien, direct na het opslaan van een instelling via `/json/cfg` terwijl het geheugen op 58 kB stond;
  oorzaak niet vastgesteld.

## Eigen naam en uiterlijk

- **In de build** (`platformio_override.ini`): merk "theDomlamp", product "Domtoren", adres `thedomlamp.local`, en
  een instelnetwerk met eigen naam per lamp (`theDomlamp-` plus de laatste zes tekens van het serienummer).
- **Op de lamp** (`ui/install.sh <adres>`): `skin.css` met de kleuren van de site voor WLED's eigen pagina's,
  en vier presets: Volg de Domtoren, Warm wit, Oranje, Uit. Het script overschrijft de presets op de lamp.
- Niet aangepast: het WLED-logo, de welkomstpagina en de menu's. Dat vraagt wijzigingen in WLED zelf.
- Gezien op de lamp (25 nov 2026): naam, merk, stijlblad en presets staan erop; de presets schakelen het
  volgen aan en uit. De kleuren van de presets en het uiterlijk in de browser zijn niet beoordeeld.
