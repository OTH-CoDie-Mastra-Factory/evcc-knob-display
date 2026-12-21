# evcc-knob-display

Firmware for round ESP32-S3 rotary knob + touch displays, showing and controlling an
[evcc](https://evcc.io) charging loadpoint. Ported from
[flushbug/wallbox-knob-display](https://github.com/flushbug/wallbox-knob-display).

**Status:** implements the full target design in
[`docs/specs/evcc-knob-remote.md`](docs/specs/evcc-knob-remote.md) — five screens (Home / Mode
picker / SoC limit editor / Energy flow / Plan) plus a loadpoint picker, built on LVGL 9 and
controlled as in [andig/evcc-knob](https://github.com/andig/evcc-knob) (swipe between pages, press
on Home for the limit, long press to switch loadpoint), shared across two round knob+touch boards
(2.1" and 1.8"). Connects to WiFi, polls evcc directly over its REST API (no Home Assistant), and
mirrors every knob action (rotate / short press / long press) with touch.
On-device text is German, matching evcc's own terminology. A small LAN-only web server lets
another device (e.g. a motion sensor) wake the display with `GET/POST /wake`, and a settings
page at `/` lets you change how long the display stays awake after a wake (default 10 minutes,
persisted across reboots). Without a wake, the display turns off after 10 minutes without knob or
touch input. A fresh (or reset) device, or one that can't reach its stored WiFi,
opens its own setup WiFi network with a captive portal for entering WiFi/evcc settings from a
phone (see "Setup mode" below).

Charge mode is limited to evcc's three real API modes (Aus / Smart / Schnell — `off` / `smart`
/ `now`); the "always charge" toggle and legacy `minpv` mode are out of scope.

Not yet supported (tracked as follow-up issues): the full settings page (WiFi/evcc fields and
the evcc "Test" button, beyond the setup page covered here), and OTA updates.

Work is tracked as GitHub issues with the label `evcc-knob-display`. Every change arrives as
a pull request for human review.

## Hardware

Two round knob+touch boards share this firmware, each with its own PlatformIO environment:

- **ELECROW CrowPanel 2.1" HMI Rotary Display** (`elecrow-knob-2p1`) — ESP32-S3R8, 480x480 round
  ST7701 RGB panel, CST8xx capacitive touch, quadrature rotary encoder + push button (the push
  button is wired through a PCF8574 I2C I/O expander, shared with touch/LCD reset/power
  control — see `src/board_io.h`).
- **Waveshare ESP32-S3-Knob-Touch-LCD-1.8** (`esp32s3-knob-1p8`) — 360x360 round ST77916 QSPI
  panel, CST816 capacitive touch. This board has **no physical push button**, only
  clockwise/counter-clockwise rotation pulses; every press action has a touch equivalent (tap,
  long press), and factory reset (which needs a held button) has no equivalent on this board.

The 2.1" board is tested on hardware (panel colours, timing and knob as in Elecrow's own example).
The 1.8" driver follows the community's verified references for that board (panel init from
[teetotum-rs/firmware](https://github.com/teetotum-rs/firmware), Apache-2.0, in
`src/panel_st77916_knob18.h`) but has not run on a unit of ours yet. Its USB-C socket sits behind
a hub: if flashing reports "This chip is ESP32, not ESP32-S3", turn the plug over.

The 1.28" CrowPanel board (GC9A01/LovyanGFX) that this firmware originally supported has been
dropped entirely, per [D-008](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md).

## Building and flashing

Requires [PlatformIO](https://platformio.org/).

```sh
pio run -e elecrow-knob-2p1 -t upload     # 2.1" board
pio run -e esp32s3-knob-1p8 -t upload     # 1.8" board
```

`include/secrets.h` is optional. If present, it provides WiFi/evcc defaults that are
imported into on-device storage the first time the device boots with no settings stored
yet (see "Configuration" below); after that, re-flashing with a different `include/secrets.h`
has no effect, since stored settings always win. A fresh device with no `include/secrets.h`
and nothing stored yet opens setup mode instead of connecting to anything (see "Setup mode"
below).

```sh
cp include/secrets.example.h include/secrets.h
# edit include/secrets.h with your WiFi and evcc details, then flash as above
```

`include/secrets.h` is gitignored; it is never committed.

## Configuration

Settings (WiFi credentials, evcc URL/loadpoint/credentials, display/wake preferences) are
stored on-device in NVS flash (via the ESP32 `Preferences` library), under a versioned
format, so they survive reboots, power loss, and firmware updates without needing
`include/secrets.h` to be present at build time.

- **First boot with stored settings** — loads them and starts normally.
- **First boot with no stored settings, but `include/secrets.h` was compiled in** — imports
  those values once, persists them, and starts normally. Re-flashing the same or a different
  `include/secrets.h` afterwards changes nothing; stored settings always take precedence.
- **First boot with no stored settings and no `include/secrets.h`** — opens setup mode (see
  below). WiFi, evcc polling, and the normal knob behaviour are not started until setup is
  completed.
- **Stored settings from a newer format than this firmware understands** — left untouched
  and the device opens setup mode, rather than risk misreading them (protects against
  firmware downgrades silently corrupting settings).
- A setting write is only considered complete once every field has been written; losing
  power mid-write leaves the previous complete settings record (or nothing, before the
  first-ever write) intact — never a half-written one.

**Factory reset:** hold the knob button down for 10 seconds while powering on the device to
erase all stored settings. The device then opens setup mode as confirmation. This is the
only way to discard stored settings and fall back to `include/secrets.h` (if present) on the
next boot.

Nothing secret is ever written to the serial log: boot logs show the WiFi SSID, evcc URL,
and loadpoint, but passwords and tokens are redacted as `***`.

## Setup mode (captive portal)

Setup mode lets you configure a device from a phone, with no computer or USB cable. The
device opens its own WiFi network named `evcc-knob-XXXX` (`XXXX` is the last two bytes of
the device's WiFi MAC, so it's stable and unique per device). Join that network and the
setup page should open automatically (a captive-portal prompt); otherwise browse to
`http://192.168.4.1`.

The setup page asks for the WiFi SSID and password to join, the evcc base URL, the evcc
loadpoint number, and (if needed) the evcc password or API token. Leaving a password/token
field blank on save keeps the value already stored — nothing is ever sent back to the
browser pre-filled, so a blank field is the only way to "leave it unchanged" rather than
accidentally clearing it. Saving validates the input, stores it, and attempts to connect to
the given WiFi; a bad password or unreachable router shows a brief "WiFi connect failed"
screen and reopens setup mode with the previous values still filled in, so a mistake never
locks you out.

Setup mode opens whenever:

- the device has no settings stored yet (and stays open indefinitely in this case — there's
  nothing else the device could usefully do), or
- the device fails to connect to its stored WiFi for 3 minutes (it keeps retrying the stored
  WiFi in the background while setup is open, and closes automatically if that retry
  succeeds), or
- the knob button is held down for 5 seconds during normal operation (useful for changing
  WiFi/evcc settings without a factory reset); in this case setup mode closes automatically
  after 10 minutes of inactivity if nobody finishes the form.

Setup mode does not require a password to join its WiFi network and the setup page itself
has no login, since it's meant for quick, no-tools setup on a trusted home network; the same
is true of the normal `/` settings page described above.

## Continuous integration

Every push and pull request runs the native unit tests, then builds both board firmwares
(`elecrow-knob-2p1`, `esp32s3-knob-1p8`) once each without `include/secrets.h` (proving it is
truly optional), then builds each again with placeholder credentials in GitHub Actions
(`.github/workflows/firmware.yml`); the resulting `bootloader.bin`, `partitions.bin`, and
`firmware.bin` from the second build of each board are downloadable from the workflow run as
`firmware-elecrow-knob-2p1` / `firmware-esp32s3-knob-1p8` artifacts. Pushing a `vX.Y.Z` tag
additionally attaches those same binaries to a GitHub Release, one per board.

The CI build compiles against the placeholder values in `include/secrets.example.h`, since
real WiFi/evcc credentials are never available to CI. This proves the firmware compiles and is
flashable, but it will not connect to any real network or evcc instance — flashing a working
device still requires a local build with a real `include/secrets.h` as described above.

## Running the unit tests

The portable domain logic (config validation, evcc response parsing, mode-select state
machine) has no Arduino dependency and runs on the host:

```sh
pio test -e native
```

## Manual device test checklist

LVGL screens, the two display/touch drivers, and the per-board knob drivers can't be
compile-time unit tested (no Arduino/LVGL toolchain in CI beyond compiling); this checklist
must be run by hand against real hardware before shipping. Items marked **(2.1")** or
**(1.8")** apply to one board only; everything else applies to both.

**Hardware bring-up / open risks first:**

1. **(2.1")** Confirm the PCF8574 expander address (0x21), touch reset/LCD power/LCD reset/
   button pin mapping in `src/board_io.cpp`, and the ST7701 RGB panel pinout/timings in
   `src/display_driver_2p1.cpp` against the real board; fix any mismatch (panel garbled/rotated,
   touch unresponsive, or button never registering are the expected symptoms of a wrong pin).
2. **(1.8")** Confirm the ST77916 QSPI pinout and CST8xx touch I2C pins/address in
   `src/display_driver_1p8.cpp` against the real board, and confirm the board truly has no
   physical button (only CW/CCW rotation pulses) as assumed in `src/knob.cpp`.
3. **(1.8")** This board has no button, so it cannot currently factory-reset (no touch
   equivalent exists for the 10s-hold reset). Confirm this is acceptable, or flag as follow-up
   work before shipping this board.
4. Confirm `touch_cst8xx.cpp`'s coordinate orientation (no swap/invert assumed) is correct on
   both panels; fix the X/Y mapping if taps land on the wrong part of the screen.

**Screen content and the 17 spec acceptance criteria (AC1–AC17 in
`docs/specs/evcc-knob-remote.md`):**

5. Boot a configured device: it should land on the **Energy flow** screen first (not Home),
   with a WiFi/evcc connection in progress (AC: boot/reconnect lands on Energy flow).
6. With the car connected and charging, confirm Home shows the charge power ("X.X kW") and
   Energy flow shows PV/grid/home/car/battery rows matching evcc's own web UI for the loadpoint.
7. With the car connected but idle, confirm Home shows SoC% (or "--" if the vehicle only
   reports kWh added) and the correct "Limit N %/kWh" line.
8. With the car disconnected, confirm Home/Energy flow/Plan all show "--" / "Nicht verbunden"
   with a dimmed ring, and no stale charge data is shown.
9. Stop evcc (or block the device from reaching it); confirm the red "evcc unreachable" banner
   appears and no screen shows stale data.
10. From Home, rotate the knob: confirm it opens the **Mode picker** showing a prev/current/next
    carousel; rotate through Aus → Smart → Schnell and confirm it wraps correctly, and that
    longer names still fit without touching the ring.
11. Confirm the Mode picker: press (or touch the center) to confirm immediately, and separately
    leave it idle for 3s to confirm it auto-confirms the previewed mode — both should write the
    new mode to evcc and return to Home.
12. From Home, press and release the knob in under 1 second: confirm it goes to the **Energy
    flow** screen. Press and hold past 1 second: confirm it opens the **SoC limit editor**
    instead.
13. Touch the Home ring directly: confirm it opens the SoC limit editor (same as a long press).
    Touch the mode chip: confirm it opens the Mode picker previewing the *current* mode. Touch
    anywhere else on Home: confirm it behaves like a short press (Energy flow).
14. In the SoC limit editor, rotate and confirm the value steps by 5 and clamps at 0 and
    100 (percent-based vehicles) or 0 and 60 (kWh-based vehicles when SoC is unknown); confirm
    press/touch and 3s-idle both confirm the value and write it to evcc.
15. From Energy flow, press/tap: confirm it advances to **Plan**. From Plan, press/tap: confirm
    it returns to **Home**, completing the Energy flow → Plan → Home cycle.
16. On the Plan screen with an active plan, confirm the departure time, target, and time window
    render correctly; with no active plan, confirm it shows "Kein Plan" instead.
17. Compare every screen's layout on **both** the 480x480 (2.1") and 360x360 (1.8") panels:
    confirm no label clips or overlaps the ring, including the longest strings ("Min+Solar" is
    no longer reachable since the mode set was reduced to 3, but "Abfahrt HH:MM" and "Schnell"
    should still be checked).
18. Confirm WiFi setup (captive portal), the `/` settings page, and OTA-adjacent behaviour are
    unchanged from before this change — repeat setup-mode checklist items 10–17 from the
    previous release (join `evcc-knob-XXXX`, fill in WiFi/evcc details, confirm connect, wrong
    password / invalid loadpoint rejection, 5s-hold re-entry, 3-minute WiFi-fail re-entry,
    factory reset via 10s hold **(2.1" only — see item 3)**).
19. Run both boards for ~15 minutes each, watching for crashes, LVGL rendering glitches, or
    stuck/incorrect readings.
20. Grep the repo for `BOARD_ELECROW_128|LovyanGFX|display_knob|elecrow-knob-128|GC9A01` and
    confirm no remaining references outside the historical spec doc, and that
    `pio run -e elecrow-knob-2p1` / `pio run -e esp32s3-knob-1p8` / `pio test -e native` all
    pass clean.

## Project layout

Logic (evcc API parsing, state, formatting) is kept separate from the hardware layer
(display, encoder, WiFi), so the logic can be unit tested on the host without any hardware
attached:

- `src/config.h` / `config.cpp` — settings model, URL/loadpoint validation, optional `secrets.h` loading
- `src/settings_codec.h` / `settings_codec.cpp` — portable `Config` ↔ key/value encoding, defaulting, format versioning, and source-decision logic (native-testable, no Arduino dependency)
- `src/settings_store.h` / `settings_store.cpp` — thin Arduino-only adapter wiring `settings_codec` to NVS (`Preferences`)
- `src/setup_mode.h` / `setup_mode.cpp` — portable setup-mode decision logic, AP SSID derivation, and setup-form validation (native-testable, no Arduino dependency)
- `src/evcc_state.h` — last-known evcc state shared by parsing, the state machine, and the UI (SoC/limits/PV/home/grid/battery/vehicle/plan fields for all 5 screens)
- `src/evcc_parse.h` / `evcc_parse.cpp` — pure evcc JSON response parsing, mode/limit request path building (native-testable)
- `src/evcc_client.h` / `evcc_client.cpp` — background FreeRTOS task polling evcc over HTTP, queuing mode and SoC/energy-limit writes
- `src/mode_fsm.h` / `mode_fsm.cpp` — mode-select / screen-navigation / limit-editor / timeout / animation state machine, plus the wake-hold timer (native-testable)
- `src/knob.h` / `knob.cpp` — per-board rotary encoder + button driver (quadrature + expander button on 2.1", dual-pulse with no button on 1.8"), the boot-time factory-reset hold check, and non-blocking button-down polling for the setup-mode long-press
- `src/board_io.h` / `board_io.cpp` — PCF8574 I2C expander wrapper for the 2.1" board's touch reset/LCD power/LCD reset/button lines
- `src/touch_cst8xx.h` / `touch_cst8xx.cpp` — shared I2C driver for the CST8xx-family touch controllers used by both boards
- `src/display.h` / `display_common.cpp` — shared pre-UI screens (setup mode, WiFi-failed) and the `displayBegin`/`backlightSet` interface each board driver implements
- `src/display_driver_2p1.cpp` — ELECROW 2.1" ST7701 RGB panel + LVGL bring-up
- `src/display_driver_1p8.cpp` — ESP32-S3 1.8" ST77916 QSPI panel + LVGL bring-up
- `src/ui_screens.h` / `ui_screens.cpp` — the 5 LVGL screens (Home / Mode / Limit / Energy flow / Plan), driven by `EvccState`/`Config` and the screen-nav FSM; touch mirrors every knob action
- `src/web_server.h` / `web_server.cpp` — LAN-only `/wake` endpoint and settings page, plus the captive-portal setup page served while setup mode is active; settings changes are persisted via the unified settings store
- `src/main.cpp` — wires everything together for the real firmware, including setup-mode entry/exit orchestration

## Engineering rules

- Every logic change (parsing, state, formatting, calculations) comes with
  new unit tests that prove it.
- Existing tests are never deleted, skipped or weakened. If behaviour
  intentionally changes such that an existing test must change too, that is
  flagged for a human decision rather than silently edited.
- Hardware-only changes (display, encoder, WiFi) come with a manual device
  test checklist instead of unit tests.
- Every change goes through a Refactor pass and is opened as a pull request
  for human review before merging.
