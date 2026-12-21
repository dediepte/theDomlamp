# De firmware op het bordje zetten

*[English](FLASHING.md) · Nederlands*

Voor een Seeed Studio XIAO ESP32-C3. Een nieuw bordje krijgt de firmware één keer via de usb-kabel; daarna
gaat elke volgende versie draadloos. Je hebt een usb-c-kabel nodig die ook data doorgeeft (niet elke
laadkabel doet dat) en de bestanden van de uitgave:

- `theDomlamp-<versie>-xiao-esp32c3-factory.bin` voor de eerste keer;
- `theDomlamp-<versie>-xiao-esp32c3-update.bin` voor een lamp die al draait.

Doe dit voordat het bordje in de sokkel gaat: dan kun je nog bij de knop BOOT.

## Eerste keer, in de browser

Het makkelijkst: er hoeft niets geïnstalleerd te worden. Werkt in Chrome of Edge op een computer, niet in
Safari en niet op een iPhone of iPad.

1. Steek het bordje met de usb-kabel in de computer.
2. Open <https://espressif.github.io/esptool-js/> en klik *Connect*. Kies in het venster de poort van het
   bordje (*USB JTAG/serial debug unit*).
3. Vul bij *Flash Address* `0x0` in en kies het bestand `…-factory.bin`.
4. Klik *Program* en wacht tot het klaar is. Trek de kabel eruit en steek hem er weer in.

Verschijnt het bordje niet in het venster, houd dan de knop BOOT ingedrukt terwijl je de kabel insteekt.

## Eerste keer, met esptool

Voor wie Python heeft: `pip install esptool`, en dan

```sh
esptool.py --chip esp32c3 write_flash 0x0 theDomlamp-<versie>-xiao-esp32c3-factory.bin
```

## Een lamp die al draait bijwerken

Zonder kabel, en de instellingen blijven staan.

1. Open de lamp in de browser (zijn adres op je eigen wifi).
2. Ga naar *Config → Security & Updates → Manual OTA Update*.
3. Kies het bestand `…-update.bin` en wacht tot de lamp opnieuw start.

De versie staat daarna op de infopagina bij *Dom firmware*.

## Nakijken

- **Het bestand:** `shasum -a 256 <bestand>` hoort gelijk te zijn aan de regel in `SHA256SUMS.txt` van dezelfde
  uitgave.
- **Het bordje:** na de eerste keer zendt het een eigen wifi uit, `theDomlamp-` plus zes tekens (wachtwoord `wled1234`). Zie
  "Eerste start" in de [handleiding](README.md).

## Uit de bron

Wie zelf bouwt, flasht met PlatformIO; zie "Uit de bron" in de [handleiding](README.md).
