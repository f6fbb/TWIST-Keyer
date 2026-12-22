# TWIST-Keyer

**A minimal, low-power OOK beacon keyer for CW, OPERA and TWIST.**

TWIST-Keyer turns a switched output into a beacon keyer: it sends scripted
sequences in CW, OPERA and [TWIST](https://github.com/f6fbb/TWIST) by keying a
transmitter on and off. It is configured from a web browser (phone or computer)
through its own WiFi access point, and needs no time source: OPERA and TWIST
frames can start at any second.

It is a very simplified version of FbBalise, for beacons that only need on/off
keying.

<p align="center"><img src="doc/img/twist-keyer-c3.png" alt="TWIST-Keyer C3 board" width="480"></p>

## Features

- Modes: CW (1 to 200 wpm), OPERA (OPERA05 to OPERA2H), TWIST short and long frames
- Small script language (LOOP, IF/ELSE, variables such as `$_CALL`, `$_LOC`,
  `$_SPEED`, `$_VOLTAGE`), stored in flash, up to 4096 characters
- Outputs, keyed in parallel:
  - open-drain MOSFET (2N7002) for a "key to ground" input, or PTT
  - positive voltage (5 to 16 V), to key the supply or the bias of a stage
- Optional audio tone (800 Hz by default) to modulate an FM transmitter
- Web interface with captive portal; the access point stops after a delay
  to save power, and the BOOT button turns it on or off
- Light sleep during pauses, RGB status LED, supply voltage measurement
- Firmware update from the web page; first programming from Chrome or Edge,
  with no tool to install

## Hardware

| Board | Notes |
|---|---|
| **TWIST-Keyer C3** (recommended) | ESP32-C3-MINI-1, 55 × 35 mm, 5 to 18 V input, USB-C, RGB LED, both outputs, extension connector (GPS with 1PPS, etc.) |
| Waveshare ESP32-C3-Zero | Same firmware and pinout, for testing |
| ESP-01 / ESP-01S | First version (ESP8266), 30 × 30 mm board, open-drain output only |

Connectors and pin functions of the TWIST-Keyer C3 board:

![TWIST-Keyer C3 board: connectors and pin functions](doc/img/c3_board_en.png)

Schematics and board files are in [`hardware/`](hardware/).

## Getting started

1. **Program the board**
   - ESP32-C3: open the web flash page <https://f6fbb.org/twist-keyer/> in
     Chrome or Edge, plug the board into USB and follow the page.
   - Or build and upload with [PlatformIO](https://platformio.org/):
     `pio run -e esp32c3 -t upload` (ESP-01: environment `esp01`).
2. **Connect** to the WiFi network `TWIST-Keyer-XXXX` and open any web page:
   the configuration page opens (address 192.168.4.1).
3. **Set** your callsign and locator, then write or adapt the script.

Default script (loaded until a script is saved): callsign and locator twice
in CW followed by a carrier, and a long TWIST frame one loop out of four:

```
# TWIST-Keyer : default script
MODE CW 15
LOOP
  IF ($_LOOP % 4 = 0)  # TWIST after 3 x CW
    MODE TWIST L
    SEND "$_CALL"
    MODE CW 15
    SEND "  "
    TUNE 16630
  ELSE
    LOOP 2
      SEND "$_CALL $_LOC  "
    ENDLOOP
    TUNE 32000
  ENDIF
  SEND "  "
ENDLOOP
```

`MODE TWIST L` without a tone uses 1500 Hz for the audio tone, CW uses the
tone frequency of the configuration (800 Hz by default). The locator is added
automatically to the long TWIST frame.

## Documentation

User manual, in English and in French (PDF, with the Word source in
[`doc/`](doc/)):

- English: [TWIST-Keyer_0_2_4_EN.pdf](doc/TWIST-Keyer_0_2_4_EN.pdf)
- Français : [TWIST-Keyer_0_2_4_FR.pdf](doc/TWIST-Keyer_0_2_4_FR.pdf)

Both are also attached to each
[release](https://github.com/f6fbb/TWIST-Keyer/releases). The web pages of the
keyer and its messages are in French; the English manual gives their
translation.

## Building

```
pio run -e esp32c3        # ESP32-C3 (MINI-1 or C3-Zero)
pio run -e esp01          # ESP-01 / ESP-01S
```

The `esp32c3` build also copies the binaries and a `manifest.json` into
`webflash/firmware/` (see `tools/webflash.py`) for the web flash page.
Debug traces: add `-D KEYER_DEBUG` to `build_flags`.

## Repository layout

```
src/, include/      firmware (Arduino, PlatformIO)
tools/              PlatformIO build script for the web flash page
webflash/           web flash page (esptool-js)
hardware/           schematics, Eagle files, BOM and placement for JLCPCB
doc/                user manual in English and French (Word and PDF), pictures
```

## License

GNU General Public License v3.0, see [LICENSE](LICENSE).
The TWIST encoder comes from the [TWIST](https://github.com/f6fbb/TWIST)
project. The web flash page uses esptool-js (Apache 2.0, see
`webflash/lib/esptool-js-LICENSE.txt`).

Questions and bug reports: please open an
[issue](https://github.com/f6fbb/TWIST-Keyer/issues).

73 de F6FBB

---

## En bref (français)

TWIST-Keyer est un manipulateur de balise OOK minimal et économe : il émet en
CW, OPERA et TWIST des séquences programmées par script, en commutant une
sortie qui manipule l'émetteur. Il se configure depuis un navigateur via son
propre point d'accès WiFi (`TWIST-Keyer-XXXX`). La carte recommandée est la
carte ESP32-C3 (alimentation 5 à 18 V, sortie drain ouvert et sortie par
tension positive 5 à 16 V). La documentation complète en français est dans
[`doc/TWIST-Keyer_0_2_4_FR.pdf`](doc/TWIST-Keyer_0_2_4_FR.pdf) et en PDF avec chaque
version (Releases).
