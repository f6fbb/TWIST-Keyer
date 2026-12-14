# TWIST-Keyer

**A minimal, low-power OOK beacon keyer for CW, OPERA and TWIST.**

Version 0.2.1 – December 2026

TWIST-Keyer is a minimal OOK (on/off keying) beacon keyer. It is a very
simplified version of FbBalise, for beacons that only need on/off keying. It
sends sequences programmed by a script and stored in flash, in CW, OPERA and
[TWIST](https://github.com/f6fbb/TWIST), by switching an output that keys the
transmitter. A web interface is used to edit the script and configure the
keyer. A script can be up to 4096 characters long.

It runs on two boards:

- **ESP32-C3**: ESP32-C3-MINI-1 module on the TWIST-Keyer C3 board (5 to 18 V
  supply, USB-C, RGB LED, supply voltage measurement), or a Waveshare
  ESP32-C3-Zero board for testing. This is the recommended version.
- **ESP-01 or ESP-01S** (ESP8266): the first version, on a 3 cm × 3 cm board.

Access is from a computer or a smartphone, through the WiFi network
`TWIST-Keyer-XXXX` (XXXX is specific to each module), open by default. The
access point is active at power-up, then stops to reduce the power consumption;
a button restarts it.

![TWIST-Keyer C3 board: connectors and pin functions](doc/img/c3_board_en.png)

### Main features

- Configuration from a web browser (Chrome, Opera, Firefox, Safari) over WiFi,
  with a captive portal
- Modes: CW (1 to 200 wpm), OPERA (OPERA05 to OPERA2H), TWIST short and long frames
- No time source needed: OPERA and TWIST frames start at any second
- OOK output on an open-drain MOSFET, or PTT control
- Optional audio tone (800 Hz by default) to modulate an FM transmitter
- ESP32-C3: positive voltage OOK output (5 to 16 V), RGB status LED, supply
  voltage measurement (`$_VOLTAGE`), light sleep during pauses
- ESP32-C3: first programming from the web browser, with no tool to install
- Firmware update from the web page

> The web interface and the firmware messages are in French. In this manual,
> the labels are given in French, followed by their translation.
> The complete manual in French is in [`doc/`](doc/) and published as a PDF
> with each [release](https://github.com/f6fbb/TWIST-Keyer/releases).

## Contents

1. [Getting started](#1-getting-started)
2. [Hardware and wiring](#2-hardware-and-wiring)
3. [Home page](#3-home-page)
4. [Configuration page](#4-configuration-page)
5. [Script page](#5-script-page)
6. [Script language](#6-script-language)
7. [LEDs, button and WiFi access point](#7-leds-button-and-wifi-access-point)
8. [Firmware update](#8-firmware-update)
9. [Error messages and troubleshooting](#9-error-messages-and-troubleshooting)
10. [Schematics](#10-schematics)
11. [Specifications](#11-specifications)
12. [Building, repository and license](#12-building-repository-and-license)

---

## 1. Getting started

### 1.1 ESP32-C3 board

The board is programmed through its USB-C socket, with no adapter: the
ESP32-C3 has a built-in USB port. Two methods:

- **Web flash page** (Chrome or Edge on a computer), at
  <https://f6fbb.org/twist-keyer/>: the page writes the firmware and can store
  the callsign, the locator and other parameters at the same time. Nothing to
  install.
- **PlatformIO**: environment `esp32c3`, Upload command.

With the web flash page:

1. **Enter the beacon parameters**: callsign, locator and, if needed, other
   parameters as name=value, one per line (the names are those of the
   `/config.txt` file: `key_invert`, `autorun`, `tone`, `tone_freq`,
   `ptt_mode`, `sleep`, `ap_ssid`, `ap_pass`, `ap_minutes`…). An empty field
   keeps the value already stored in the board.
2. **Erase the whole board** (check box) for a new board or a return to
   factory settings: the configuration and the script are then lost.
   Otherwise they are kept, and only the parameters entered are replaced.
3. **Plug the board** into a USB port of the computer, click « Programmer la
   carte » (program the board), then choose « USB JTAG/serial debug unit » in
   the Chrome window and click Connect.
4. **Wait for the end of the programming** without unplugging the board or
   closing the page. At the next start, the board applies the parameters
   entered, once only: the settings made later from the web pages are not
   overwritten.

If the board does not answer: hold the BOOT button, press RESET (or unplug and
replug the board), release BOOT, then try again. After programming this way,
press RESET or unplug and replug the board without touching BOOT: otherwise it
stays in programming mode and does not start.

> ⚠️ **Use a good quality USB cable**: with a cable that is too thin, the
> voltage drops when the WiFi starts and the board restarts in a loop.

### 1.2 ESP-01 board

The first programming is done through the serial port, with the ESP-01 removed
from its socket and mounted on a USB adapter: GPIO0 to ground at power-up
(programming mode), then write the firmware at address 0, for example
`esptool.py --port COM5 write_flash 0x0 firmware.bin` (replace COM5 with the
port of the adapter). The next updates are done from the web page.

> ⚠️ **Program the ESP-01 out of the beacon**: GPIO3 (RX) drives the OOK output.

### 1.3 Commissioning

1. **Power the beacon.** ESP32-C3: the RGB LED gives an orange flash then a
   blue flash every 2 seconds. ESP-01: the LED gives two flashes every
   2 seconds. The access point is active and the script is stopped (or in
   error until the callsign is entered).
2. **Connect to the access point** `TWIST-Keyer-XXXX`. On an iPhone, the home
   page opens by itself; on Windows, click the notification « Ouvrir le
   navigateur et se connecter » (open the browser and connect); otherwise, go
   to <http://192.168.4.1>.
3. **Configuration page**: enter the callsign and the locator, then
   « Enregistrer » (save). Choose a password for the access point if the beacon
   can be reached by others.
4. **Script page**: adapt the example script, « Vérifier » (check), then
   « Enregistrer et lancer » (save and run). The LED then follows the keying.
5. **Let the access point stop**: 10 minutes after the last activity
   (adjustable), never while a client is connected.

At the next start, the script runs automatically if the option « Lancer le
script au démarrage » (run the script at start-up) is checked (default).

---

## 2. Hardware and wiring

### 2.1 ESP32-C3 board

The TWIST-Keyer C3 board holds the ESP32-C3-MINI-1 module, a 5 to 18 V
switching supply, a USB-C socket for programming, two OOK outputs (open drain
and positive voltage), the filtered tone, an RGB LED, the supply voltage
measurement and an extension connector. The same firmware runs on the Waveshare
ESP32-C3-Zero board, whose RGB LED is also on GPIO10. The full schematic is in
[section 10](#10-schematics).

| Pin | Function | Notes |
|---|---|---|
| GPIO4 | OOK or PTT output, to the gate of the 2N7002 | 100 kΩ pull-down: no keying at power-up |
| GPIO5 | Audio tone (square wave) | 10 kΩ / 22 nF filter, then 1 µF in series to the output |
| GPIO3 | External keying LED | Active high, 220 Ω in series |
| GPIO10 | RGB LED WS2812B-2020-V6 | Always powered from 3.3 V, 100 nF as close as possible |
| GPIO0 | Supply voltage measurement | 1 MΩ / 150 kΩ divider taken before the diode, 100 nF |
| GPIO9 | BOOT button: restarts the access point | Do not press at power-up (programming mode) |
| EN | RESET button | 10 kΩ to 3.3 V and 1 µF to ground |
| GPIO2, GPIO8 | Read at start-up | 10 kΩ to 3.3 V each |
| GPIO1 | Positive voltage OOK output (X1), same signal as GPIO4 | 200 kΩ pull-down: output off at power-up |
| GPIO21 (TX), GPIO20 (RX) | SPARE1, SPARE2: UART0 | X2-3, X2-4 (GPS data…) |
| GPIO6 | SPARE3: free | X2-5, intended for the 1PPS of a GPS |
| GPIO7 | SPARE4: free | X2-6 |
| GPIO18, GPIO19 | USB D-, D+ | 22 Ω in series; 5.1 kΩ on CC1 and CC2 |

#### Connectors

| Connector | Pins | Function |
|---|---|---|
| X3 (2 pins) | 1 GND, 2 + supply | Board supply, 5 to 18 V |
| X4 (4 pins) | 1 GND, 2 KEY, 3 Tone, 4 LED | To the transmitter: OOK or PTT output (drain of the 2N7002), filtered tone, external keying LED (220 Ω in series) |
| X1 (3 pins) | 1 GND, 2 positive OOK output, 3 input 5 to 16 V | Positive voltage OOK: supply or bias of a stage (see below) |
| X2 (6 pins) | 1 GND, 2 3.3 V, 3 SPARE1 (TX), 4 SPARE2 (RX), 5 SPARE3 (GPIO6), 6 SPARE4 (GPIO7) | Extension and spares, for example a GPS: data on SPARE1/2 (UART0), 1PPS on SPARE3. Assignment can be changed as needed |
| J4 | USB-C | Programming, debug traces, supply for development |

#### Positive voltage OOK output

X1 switches a positive voltage of 5 to 16 V, to key the transmitter through the
supply or the bias of a stage. A P-channel MOSFET (Q3), driven by GPIO1 through
a 2N7002 (Q2), connects the input X1-3 to the output X1-2 through a resettable
fuse F1 (0.5 A). At rest, the 200 kΩ resistor keeps Q3 off; the 10 V Zener
diode limits its gate-source voltage.

GPIO1 receives exactly the same signal as GPIO4: both outputs, open drain
(X4-2) and positive voltage (X1-2), are keyed in parallel, including in PTT
mode and with the « Sortie inversée » (inverted output) option.

> ⚠️ **Voltage on X1-3 limited to 16 V** (rated voltage of the fuse F1).

#### Power supply

The board accepts 5 to 18 V on its supply connector, or the 5 V of the USB-C
socket for programming. Two SS14 Schottky diodes in an OR arrangement prevent
any reverse current: USB and the external supply can be connected at the same
time. The TP6841S6 step-down converter (4.5 to 40 V, 800 mA) draws about 40 µA
with no load thanks to its light-load mode.

| Function | Part | Notes |
|---|---|---|
| Input diodes | 2 × SS14 | USB and 5–18 V input, OR-ed |
| Step-down converter | TP6841S6 (LCSC C2844736) | EN tied to the input |
| Inductor | YNR4030-100M, 10 µH (C340393) | Shielded, 4 × 4 mm, Isat 1.95 A |
| Feedback divider | 316 kΩ / 100 kΩ 1 % | 3.33 V output |
| Input capacitor | 22 µF 50 V X7R | Ceramic, no tantalum at the input |
| Output capacitors | 2 × 22 µF 10 V X7R | Plus 10 µF and 100 nF close to the module |
| Bootstrap | 100 nF | Between BST and SW |
| Positive OOK output | Q3 (P-channel MOSFET), Q2 2N7002, D4 Zener 10 V, F1 16 V 0.5 A | Output X1, driven by GPIO1 |

Starting the WiFi radio draws current peaks of several hundred mA: the supply
and the USB cable must deliver them without a voltage drop, otherwise the
brown-out detector of the ESP32-C3 restarts the board.

#### Voltage measurement

The 1 MΩ / 150 kΩ divider brings the input voltage, taken before the diode,
into the ADC range: 18 V gives 2.35 V on GPIO0, for a consumption of 13 µA.
The voltage is shown on the home page and can be used in scripts
(`$_VOLTAGE`). With 1 % resistors and the ADC accuracy, expect an error of
about 2 to 3 %. Powered from USB only, the board measures 0 V.

### 2.2 ESP-01 board

The board is just the ESP-01, its 3.3 V supply and an open-drain 2N7002 MOSFET
on GPIO3. Both models are suitable; the ESP-01S is preferable because it
already has the pull-up resistors and an LED on GPIO2. The schematic of the
TWIST-Keyer ESP-01 board is in [section 10](#10-schematics).

| Pin | Function | Notes |
|---|---|---|
| GPIO3 (RX) | OOK or PTT output, to the gate of the 2N7002 | Input at start-up: no spurious keying |
| TX (GPIO1) | Debug traces (115200 baud) or audio tone | Tone: option « Tonalité » (tone) |
| GPIO0 | Button to ground: restarts the access point | Do not press at power-up (programming mode) |
| GPIO2 | LED, active low | Blue LED built into the ESP-01S |
| EN (CH_PD), RST | Pull-up to +3.3 V | Resistors already on the ESP-01S |
| VCC, GND | 3.3 V supply | Decoupling as close as possible to VCC |

| Ref. | Value | Notes |
|---|---|---|
| Q1 | 2N7002 (or AO3400A) | N-channel MOSFET, SOT-23 |
| R1, R2, R3 | 10 kΩ | EN, RST, GPIO2: ESP-01 only |
| R4 | 100 Ω | Gate of Q1 |
| R5 | 100 kΩ | Gate of Q1 to ground |
| C1 | 100 µF | 3.3 V decoupling |
| C2 | 100 nF | 3.3 V decoupling |
| BP1 | Push button | GPIO0 to ground |
| Audio filter | 2 × 4.7 kΩ, 2 × 47 nF, 1 µF, potentiometer | Tone option |

The 3.3 V regulator must deliver peaks of about 300 mA during the WiFi
transmit bursts. A linear regulator fed from 12 V dissipates about 0.6 W while
the WiFi is on, and about 0.13 W once the WiFi is off. All grounds are common:
supply, ESP and transmitter.

### 2.3 OOK output

The output (GPIO4 on the ESP32-C3, GPIO3 on the ESP-01), when high, turns the
2N7002 on and pulls the output to ground: this is the usual "key to ground"
keying input. With this circuit, leave the « Sortie inversée » (inverted
output) option unchecked. On the C3 board, the positive voltage output (X1) is
keyed at the same time.

- **The 100 kΩ gate-to-ground resistor** keeps the transistor off while the pin
  is an input: no carrier at power-up or during a restart.
- **2N7002**: 60 V, about 115 mA, more than enough for a keying input. To
  switch a relay, prefer an AO3400A (same SOT-23 package, same pinout) and add
  a diode across the coil.

### 2.4 PTT mode

With the « Sortie en PTT » (PTT output) option, the output no longer follows
the keying: it is active during the whole SEND or TUNE, and the tone carries
the keying. This mode is used to drive an FM transmitter: PTT on one side, keyed
tone on the microphone input on the other.

- **Delay before transmission** (100 ms by default): time left to the
  transmitter to switch to transmit before the first element.
- **Hold after transmission** (50 ms by default): the PTT is released after
  the last element.
- The PTT drops at the end of each SEND or TUNE, so during the DELAYs.
- Also check the tone option: without it, the transmitter stays in transmit
  with no modulation.

### 2.5 Audio output

With the tone option, the tone pin (GPIO5 on the ESP32-C3, TX on the ESP-01)
outputs a square wave at the chosen frequency (800 Hz by default) during each
keyed element: CW, OPERA and TWIST chips, TUNE carrier. The signal is generated
by a hardware peripheral (LEDC on the ESP32-C3, timer on the ESP8266) and stays
low between elements. On the ESP-01, the serial traces are then off.

- **ESP32-C3**: the board filters the square wave (10 kΩ and 22 nF, cut-off
  around 720 Hz) and blocks the DC with a 1 µF capacitor.
- **ESP-01**: a two-stage RC filter (4.7 kΩ and 47 nF per stage) gives a
  pseudo-sine, the 3rd harmonic about 24 dB below the fundamental, for about
  1.9 V peak-to-peak with no load.
- A microphone input expects a few tens of mV: add a potentiometer or a
  voltage divider on the transmitter side.

---

## 3. Home page

The home page (« État », status) shows the beacon status, updated every
2 seconds, and two buttons « Lancer » (run) and « Arrêter » (stop). A menu at
the top of each page gives access to the pages « État » (status),
« Configuration », « Script » and « Mise à jour » (update). The bottom of each
page shows the firmware version and the board.

| Line | Content |
|---|---|
| Script | Running (« En cours »), stopped (« Arrêté »), or the error message (in red) |
| Ligne (line) | Number of the script line being executed |
| Dernière émission (last transmission) | Mode and text, for example « TWIST F6FBB » |
| Émissions (transmissions) | Number of transmissions since start-up |
| Coupure du WiFi (WiFi off) | Time left before the access point stops, or « jamais » (never) |
| Alimentation (supply) | Supply voltage in volts (ESP32-C3 only) |
| Fonctionne depuis (uptime) | Time since start-up |
| Mémoire libre (free memory) | Available memory, in bytes |

---

## 4. Configuration page

All the parameters are on a single page, saved with the « Enregistrer » (save)
button in the file `/config.txt` (one key=value line per parameter).

| Parameter | Default | Function |
|---|---|---|
| Indicatif (callsign) | empty | `$_CALL`; in OPERA format for OPERA and TWIST (6 characters max., digit in 2nd or 3rd position, no /P) |
| Locator | empty | `$_LOC` and long TWIST frame |
| Sortie inversée (inverted output) | no | Checked: output active low |
| Lancer le script au démarrage (run at start-up) | yes | Automatic start of the beacon |
| LED de manipulation (keying LED) | yes | ESP32-C3: external LED on GPIO3. ESP-01: ESP-01S LED, which also flashes when stopped |
| LED RGB | yes | ESP32-C3: status flash every 2 seconds; unchecked, RGB LED always off |
| LED RGB : suit la manipulation (RGB LED follows the keying) | yes | ESP32-C3: the RGB LED lights on each element while the script runs, green if the access point is on, blue if it is off |
| Tonalité (tone) | no | Audio tone during keying (GPIO5 on the ESP32-C3, TXD on the ESP-01) |
| Économie d'énergie (power saving) | yes | ESP32-C3: light sleep during DELAYs and when stopped, while the WiFi is off |
| Fréquence de la tonalité (tone frequency) | 800 Hz | 100 to 5000 Hz |
| Sortie en PTT (PTT output) | no | Checked: output active during the whole transmission (see [PTT mode](#24-ptt-mode)) |
| PTT : délai avant émission (delay before) | 100 ms | 0 to 5000 ms |
| PTT : maintien après émission (hold after) | 50 ms | 0 to 5000 ms |
| Nom du point d'accès (access point name) | TWIST-Keyer-XXXX | WiFi network name |
| Mot de passe (password) | empty | Open access if empty, otherwise 8 characters minimum |
| Durée du point d'accès (access point duration) | 10 min | 0 = always on |

The access point name and password apply at its next start (button or
power-up). The other parameters apply immediately; a change of PTT mode
restarts the script if it was running.

---

## 5. Script page

The Script page has an edit area (4096 characters maximum) and two buttons:

- « Vérifier » (check) checks the script without saving it.
- « Enregistrer et lancer » (save and run) checks it, saves it in
  `/script.txt` and restarts it.

A script with an error is never saved: the message gives the faulty line. A
syntax reminder is shown below the edit area. As long as no script has been
saved, the default script of the firmware is loaded (see the
[examples](#67-examples)).

---

## 6. Script language

The script describes what the beacon sends, one command per line; when it
reaches the end, it starts again from the beginning. It is a subset of the
FbBalise language, with a few additions specific to TWIST-Keyer: `$_LOC`
(FbBalise needs `$_LOCATOR`), the OPERA speed without prefix (`05` for
`OPERA05`), `$_SPEED` and `$_VOLTAGE`. By avoiding these forms, a TWIST-Keyer
script also runs on FbBalise.

### 6.1 General rules

- One command per line; `#` starts a comment, except between quotes.
- Keywords are recognised by their first 4 letters, case-insensitive
  (`DELAY`, `Dela`, `ENDLOOP`…).
- The text of a SEND is between double quotes.
- An expression that contains spaces must be in parentheses:
  `IF ($_LOOP % 3 = 0)`.
- SEND, DELAY and TUNE wait for the end of the transmission or of the delay
  before going to the next line.

### 6.2 Commands

| Command | Effect |
|---|---|
| `MODE CW speed [tone]` | CW, speed in wpm (1 to 200, PARIS standard). The tone is accepted for FbBalise compatibility, and ignored |
| `MODE OPERA speed [tone]` | OPERA: OPERA05, OPERA1, 2, 4, 8, 32, 65 or 2H (the OPERA prefix is optional) |
| `MODE TWIST S\|L [tone]` | TWIST short (S, SHORT) or long (L, LONG) frame; TWIST-S and TWIST-L are also accepted |
| `SEND "text"` | Sends the text in the current mode: text in CW, callsign in OPERA and TWIST S, callsign and optional locator in TWIST L |
| `DELAY ms` | Silence for the given time |
| `TUNE ms` | Continuous carrier for the given time |
| `LOOP [n]` … `ENDLOOP` | Repeats the block n times; without n, forever |
| `BREAK` | Leaves the current LOOP |
| `IF` / `ELSIF` / `ELSE` / `ENDIF` | Conditional execution; blocks nest with LOOPs (12 levels in total) |

In TWIST L, if the SEND contains only the callsign, the locator of the
configuration is added (6 characters).

### 6.3 Variables

The following variables are replaced in the text of a SEND; `$_LOOP`,
`$_SPEED` and `$_VOLTAGE` can also be used in expressions:

| Variable | Value |
|---|---|
| `$_CALL` | Callsign from the configuration |
| `$_LOC` or `$_LOCATOR` | Locator from the configuration, 6 characters |
| `$_LOC:n` | Locator limited to n characters, for example `$_LOC:4` |
| `$_LOOP` | Iteration number of the innermost loop, starting at 1 |
| `$_SPEED` | Current CW speed, in wpm: `SEND "QRS $_SPEED"`, `MODE CW ($_SPEED - 5)` |
| `$_VOLTAGE` | Supply voltage in volts, with one decimal in a SEND (12.3): `IF ($_VOLTAGE < 11)`. ESP32-C3 only: rejected by the check on the ESP-01 |

In CW, the decimal point of `$_VOLTAGE` (12.3) is sent as is (`.-.-.-`).

### 6.4 Expressions

Expressions are used in IF, ELSIF, DELAY, TUNE, LOOP n and the CW speed. They
follow the FbBalise grammar.

| Element | Syntax |
|---|---|
| Numbers | `1500`, `2.5` or `2,5` |
| Variables | `$_LOOP`, `$_SPEED`, `$_VOLTAGE` |
| Arithmetic | `+ - * /` and `%` (modulo) |
| Comparisons | `=` or `==`, `!=` or `<>`, `<`, `<=`, `>`, `>=` (result 1 or 0) |
| Logic | `&` (and), `\|` (or), `^` (exclusive or) |
| Functions | `RND(n)` random in [0, n[, `INT(x)`, `ROUND(x)`, `ABS(x)`, `MIN(a; b)`, `MAX(a; b)` |

The arguments of MIN and MAX are separated by a semicolon, since the comma is
used as a decimal separator.

### 6.5 CW spacing

CW timings are counted in units (one unit = one dot, 1200 / speed ms): 1 unit
between the elements of a character, 3 between characters, 7 between words.
Each space in the text is a word separation:

- After a letter, a space completes the 3 units at the end of the character:
  7 units in total.
- A space that follows another space, a TUNE, a DELAY, an OPERA or TWIST
  frame, or the start of the script is worth 7 full units.
- So `SEND "$_CALL $_LOC  "` leaves 14 units after the locator, and so does
  `SEND "  "` after a TUNE: two spaces always make 14 units.

### 6.6 Differences from FbBalise

TWIST-Keyer has no clock and no sensor other than the supply voltage: SET and
user variables, DELAY UNTIL and TUNE UNTIL, TIME, ECHO, DEBUG, RESTART, and
system variables other than `$_LOOP`, `$_SPEED` and `$_VOLTAGE` are rejected by
the check, with a clear message.

### 6.7 Examples

Default script: callsign and locator twice in CW followed by a carrier, and a
long TWIST frame one loop out of four:

```
MODE CW 15
LOOP
  IF ($_LOOP % 4 = 0)          # TWIST after 3 x CW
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

Numbered CW identification, carrier, and variable pause:

```
MODE CW 18
LOOP 3
  SEND "$_CALL NR $_LOOP"
  TUNE 5000
  DELAY (1000 * $_LOOP)
ENDLOOP
DELAY (10000 + RND(5000))
```

Supply voltage in CW, with an alert when it is low (ESP32-C3):

```
MODE CW 20
LOOP
  SEND "$_CALL $_LOC PWR $_VOLTAGE V"
  IF ($_VOLTAGE < 11)
    SEND " LOW"
  ENDIF
  DELAY 60000
ENDLOOP
```

CW identification followed by a long TWIST frame every 30 seconds:

```
LOOP
  MODE CW 15
  SEND "VVV DE $_CALL $_LOC"
  DELAY 2000
  MODE TWIST L          # long frame: callsign + locator from the configuration
  SEND "$_CALL"
  DELAY 30000
ENDLOOP
```

---

## 7. LEDs, button and WiFi access point

The LEDs show the beacon status at a glance; the button turns the WiFi back on
without removing power.

### 7.1 RGB LED (ESP32-C3)

| State | RGB LED |
|---|---|
| Script running, option "follows the keying" | On during each element (CW, OPERA/TWIST chips, TUNE carrier): green if the access point is on, blue if it is off |
| Script running, option unchecked | One green flash every 2 seconds |
| Script stopped | One orange flash every 2 seconds |
| Script stopped on an error | One red flash every 2 seconds |
| Access point on, keying not shown | A second blue flash after the status flash |

The keying LED (GPIO3) follows the OOK output. The flashes last 40 ms at low
brightness: the RGB LED draws little current, and less than 1 µA when off.

### 7.2 ESP-01 LED

| State | LED (GPIO2) |
|---|---|
| Script running | Follows the keying exactly (CW, OPERA/TWIST chips, TUNE carrier) |
| Script stopped or in error, WiFi off | One 50 ms flash every 2 seconds |
| Script stopped or in error, access point on | Two close flashes every 2 seconds |

When on, the ESP-01S LED draws a few mA. For minimum consumption, uncheck the
LED option: it then stays always off.

### 7.3 WiFi access point

- It starts at each power-up, at address 192.168.4.1, with a captive portal:
  on an iPhone, the home page opens by itself on connection; on Windows, an
  "Action needed" notification offers to open the browser; any address typed
  in the browser also leads to the home page.
- It stops after the configured time (10 minutes by default), counted from the
  last activity; it is never stopped while a client is connected.
- Once stopped, the radio is off.
- Duration 0: access point always on.
- ESP32-C3: the transmit power of the access point is reduced to 8.5 dBm,
  enough for a few metres, to limit the current peaks.

### 7.4 Power saving (ESP32-C3)

With the « Économie d'énergie » (power saving) option (checked by default), the
ESP32-C3 goes into light sleep as soon as it has nothing to do: during DELAYs,
between two flashes of the RGB LED, and when the script is stopped. The outputs
keep their state during sleep. Sleep is never used while the access point is on
or during a transmission; pressing the BOOT button (GPIO9) wakes the board up.

The USB port is off during sleep: to follow the debug traces on USB, uncheck
the option.

### 7.5 Button

Pressing the button for at least 100 ms (BOOT, GPIO9 on the ESP32-C3; GPIO0 on
the ESP-01) restarts the access point for the configured time; the beacon keeps
transmitting meanwhile. Do not press it at power-up: the ESP would start in
programming mode.

---

## 8. Firmware update

The new firmware is downloaded from update.f6fbb.org (`keyer/esp32` for the
ESP32-C3), then sent to the beacon from the « Mise à jour » (update) page; the
configuration and the script are kept. As the beacon has no Internet access,
the file must be downloaded before connecting to its access point.

1. Download the TWIST-Keyer firmware for the board from update.f6fbb.org to
   the phone or the PC.
2. If the access point is stopped, press the button, then connect to
   `TWIST-Keyer-XXXX`.
3. Open the « Mise à jour » page, choose the file and click « Envoyer » (send).
   A progress bar follows the upload; the script is stopped and the outputs are
   at rest meanwhile.
4. « Mise à jour réussie : redémarrage… » (update successful: restarting): the
   beacon restarts after one second and the page returns to the home page
   15 seconds later. Reconnect if the phone has left the access point.

The file must contain the TWIST-Keyer signature of the board, otherwise it is
rejected (« Ce fichier n'est pas un firmware TWIST-Keyer », this file is not a
TWIST-Keyer firmware). The ESP-01 and ESP32-C3 signatures are different: each
board rejects the firmware of the other one, as well as the firmware of another
project (FbBeacon, GPSDO…).

If the update fails (file rejected, upload interrupted, write error), nothing
is changed: the old firmware stays in place and the script restarts if it was
running.

On the ESP32-C3, the web flash page can also be used for updates, with the
board connected by USB; without the « Effacer toute la carte » (erase the
whole board) box, the configuration and the script are kept.

---

## 9. Error messages and troubleshooting

Script errors are shown in red on the Status and Script pages, preceded by
« Ligne n : » (line n). They are detected by the check, before anything is
saved, except those that depend on a value computed at run time: the script
then stops and the LED shows the error.

### 9.1 Script errors

| Message | Cause and remedy |
|---|---|
| indicatif invalide pour OPERA (…) — *invalid callsign for OPERA* | Callsign not in OPERA format: 6 characters max., digit in 2nd or 3rd position, no /P. Often: callsign not yet entered in the configuration |
| indicatif ou locator invalide pour TWIST (…) — *invalid callsign or locator for TWIST* | Same, or locator missing or wrong in TWIST L (4 or 6 characters) |
| TWIST S : indicatif seul (locator : MODE TWIST L) — *callsign only* | A locator was given in a short frame |
| SEND sans MODE avant — *SEND without MODE* | Add a MODE line before the first SEND |
| ENDIF manquant avant ENDLOOP, ENDLOOP manquant avant ENDIF — *missing ENDIF / ENDLOOP* | IF and LOOP blocks badly nested |
| LOOP sans ENDLOOP, IF sans ENDIF — *LOOP without ENDLOOP, IF without ENDIF* | Block not closed at the end of the script |
| $_LOOP hors d'une boucle LOOP — *$_LOOP outside a loop* | `$_LOOP` used outside any loop |
| $_VOLTAGE : pas de mesure de tension sur cette carte — *no voltage measurement on this board* | `$_VOLTAGE` used on the ESP-01 |
| ')' manquante, expression incorrecte : … — *missing ')', incorrect expression* | Malformed expression; an expression with spaces must be in parentheses |
| division par 0, modulo par 0 — *division by 0, modulo by 0* | Zero divisor in an expression |
| … non disponible sur TWIST-Keyer — *not available on TWIST-Keyer* | FbBalise command not supported (SET, DELAY UNTIL, TIME, ECHO…) |
| vitesse OPERA inconnue (…), trame TWIST inconnue (…) — *unknown OPERA speed, unknown TWIST frame* | Value not in the list (OPERA05 to OPERA2H; S or L) |
| le script n'émet rien — *the script sends nothing* | The script has no SEND, DELAY or TUNE |
| Le script tourne sans rien émettre : arrêté — *the script runs without sending anything: stopped* | 5000 lines executed in a row with no transmission or delay, for example a loop where all IFs are false |

### 9.2 Hardware problems

| Symptom | Things to check |
|---|---|
| Carrier at power-up | 100 kΩ resistor missing: the gate of the 2N7002 floats while the pin is an input |
| Inverted keying | « Sortie inversée » (inverted output) option checked by mistake (uncheck it with the 2N7002 circuit) |
| Transmitter in transmit with no modulation | PTT mode without the tone option |
| The board restarts when the WiFi starts | Voltage drop: USB cable too thin, supply too weak or missing decoupling. ESP32-C3: the diagnostic firmware (environment `esp32c3_diag`) shows the restart cause |
| ESP32-C3 silent after programming, COM port present | The board stayed in programming mode: press RESET or unplug and replug it, without touching BOOT |
| ESP32-C3: no COM port or no more USB traces | Power saving on: light sleep turns USB off; uncheck the option |
| The page does not open by itself on connection | Open the browser at <http://192.168.4.1> (or any http address); on Windows, click the notification |
| Access point not found | Stopped after the configured time: press the button |
| The board stays silent at start-up | BOOT (ESP32-C3) or GPIO0 (ESP-01) button pressed at power-up: the ESP is in programming mode |
| ESP-01: no more serial traces | Tone option on: TX is used for the audio output |

---

## 10. Schematics

### ESP32-C3 board

![TWIST-Keyer C3 schematic](doc/img/c3_schematic.png)

PDF version: [`hardware/TWIST-Keyer_C3_schema.pdf`](hardware/TWIST-Keyer_C3_schema.pdf).

### ESP-01 board

![TWIST-Keyer ESP-01 schematic](doc/img/esp01_schematic.png)

- X1-1: GND, X1-2: +7 to 18 V
- KEY-1: GND, KEY-2: OOK or PTT, KEY-3: tone
- X2-1: GND, X2-2: WiFi restart button (to GND)

---

## 11. Specifications

Current consumption figures are orders of magnitude, to be confirmed by a
measurement on the board.

| Item | ESP32-C3 | ESP-01 |
|---|---|---|
| Module | ESP32-C3-MINI-1 (or C3-Zero), 4 MB flash | ESP-01 or ESP-01S (ESP8266), 1 MB flash |
| Firmware | Arduino ESP32, about 650 kB; 2 slots of 1.25 MB (update) and LittleFS | Arduino ESP8266, about 370 kB; 128 kB LittleFS |
| Time base | esp_timer, 1 ms resolution | os_timer, 1 ms resolution |
| OOK / PTT output | GPIO4 to 2N7002 (open drain) and GPIO1 to P-channel MOSFET (positive voltage 5 to 16 V), in parallel | GPIO3 to 2N7002 |
| Tone | GPIO5 (LEDC), 100 to 5000 Hz, filtered on the board | TXD, 100 to 5000 Hz |
| LED | RGB LED WS2812B-2020-V6 on GPIO10; keying LED on GPIO3 | ESP-01S LED on GPIO2 |
| Supply | 5 to 18 V (TP6841S6 step-down) or USB-C | 3.3 V (external supply module) |
| Positive output | X1: 5 to 16 V, 0.5 A resettable fuse | — |
| Voltage measurement | GPIO0, 1 MΩ / 150 kΩ divider, error about 2 to 3 % | — |
| Power saving | WiFi off, light sleep during pauses (130 µA for the chip alone according to Espressif) | WiFi off (about 15 mA) |
| Access point | 192.168.4.1, captive portal, 8.5 dBm | 192.168.4.1, captive portal |
| Programming | Native USB-C: web browser (Chrome, Edge) or PlatformIO | Serial adapter, off the board |
| Debug | USB, build option `KEYER_DEBUG` | TX, 115200 baud, option `KEYER_DEBUG` |

| Common | Value |
|---|---|
| CW | 1 to 200 wpm; dot = 1200 / speed ms (80 ms at 15 wpm); 3 units between characters, 7 between words |
| OPERA | 239 chips; chip from 128 ms (OPERA05) to 32 768 ms (OPERA2H); 30.6 s frame in OPERA05 |
| TWIST S | 239 chips of 128 ms, 30.6 s: callsign |
| TWIST L | 321 chips of 128 ms, 41.1 s: callsign and locator (4 or 6 characters) |
| Script | 4096 characters, 200-character lines, 12 levels of nested LOOP/IF |
| Output | 2N7002 open drain, 60 V, about 115 mA; PTT delays 0 to 5000 ms |
| Access point duration | 0 to 1440 min (0 = always on) |

---

## 12. Building, repository and license

```
pio run -e esp32c3        # ESP32-C3 (MINI-1 or C3-Zero)
pio run -e esp01          # ESP-01 / ESP-01S
```

The `esp32c3` build also copies the binaries and a `manifest.json` into
`webflash/firmware/` (see `tools/webflash.py`) for the web flash page. Debug
traces: add `-D KEYER_DEBUG` to `build_flags`.

```
src/, include/      firmware (Arduino, PlatformIO)
tools/              PlatformIO build script for the web flash page
webflash/           web flash page (esptool-js)
hardware/           schematics, Eagle files, BOM and placement for JLCPCB
doc/                user manual in French (Word and PDF) and pictures
```

**License**: GNU General Public License v3.0, see [LICENSE](LICENSE). The TWIST
encoder comes from the [TWIST](https://github.com/f6fbb/TWIST) project. The web
flash page uses esptool-js (Apache 2.0, see
`webflash/lib/esptool-js-LICENSE.txt`).

Questions and bug reports: please open an
[issue](https://github.com/f6fbb/TWIST-Keyer/issues).

73 de F6FBB

---

### En bref (français)

TWIST-Keyer est un manipulateur de balise OOK minimal et économe : il émet en
CW, OPERA et TWIST des séquences programmées par script, en commutant une
sortie qui manipule l'émetteur. Il se configure depuis un navigateur via son
propre point d'accès WiFi (`TWIST-Keyer-XXXX`). La documentation complète en
français est dans le dossier [`doc/`](doc/) et en PDF avec chaque version
(Releases). Page de programmation : <https://f6fbb.org/twist-keyer/>.
