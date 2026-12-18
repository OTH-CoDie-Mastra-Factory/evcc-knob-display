# evcc-knob-display

Firmware for the [Elecrow CrowPanel 1.28"](https://www.elecrow.com/) ESP32-S3 rotary knob
display, showing and controlling an [evcc](https://evcc.io) charging loadpoint. Ported from
[flushbug/wallbox-knob-display](https://github.com/flushbug/wallbox-knob-display).

**Status:** first installable version. Connects to WiFi, polls evcc directly over its REST
API (no Home Assistant), renders the charge ring / battery / phase UI on the round 240x240
display, and changes the charge mode (Off / Smart / Fast) by turning and pressing the knob.
A small LAN-only web server lets another device (e.g. a motion sensor) wake the display with
`GET/POST /wake`, and a settings page at `/` lets you change how long the display stays
awake after a wake (default 10 minutes, persisted across reboots).

Not yet supported (tracked as follow-up issues): the CrowPanel 2.1" board, capacitive touch
input, a captive portal for WiFi/evcc setup, and OTA updates. Until then, WiFi and evcc
credentials are compiled into the firmware and changing them means re-flashing over USB.

Work is tracked as GitHub issues with the label `evcc-knob-display`. Every change arrives as
a pull request for human review.

## Hardware

[Elecrow CrowPanel 1.28" HMI](https://www.elecrow.com/) — ESP32-S3R8, 240x240 round GC9A01
display, rotary encoder + push button.

| Signal          | GPIO |
| --------------- | ---- |
| LCD SCLK        | 10   |
| LCD MOSI        | 11   |
| LCD DC          | 3    |
| LCD CS          | 9    |
| LCD RST         | 14   |
| LCD backlight   | 46   |
| LCD power enable| 1    |
| Encoder A       | 45   |
| Encoder B       | 42   |
| Encoder button  | 41   |

## Building and flashing

Requires [PlatformIO](https://platformio.org/).

```sh
cp include/secrets.example.h include/secrets.h
# edit include/secrets.h with your WiFi and evcc details
pio run -e elecrow-knob-128 -t upload
```

`include/secrets.h` is gitignored; it is never committed.

## Continuous integration

Every push and pull request runs the native unit tests and then builds the `elecrow-knob-128`
firmware in GitHub Actions (`.github/workflows/firmware.yml`); the resulting
`bootloader.bin`, `partitions.bin`, and `firmware.bin` are downloadable from the workflow run
as the `firmware-elecrow-knob-128` artifact. Pushing a `vX.Y.Z` tag additionally attaches those
same binaries to a GitHub Release.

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

After flashing to real hardware with real evcc credentials:

1. Power on; the display should boot and show "evcc offline" until WiFi/evcc connect. With
   `pio device monitor` attached, any WiFi, HTTP, or JSON parsing failure while polling evcc
   prints a `evcc: <reason>` line; the log stops once evcc is reachable again.
2. Compare the rendered charge ring, PV power, home/car battery, and active phases against
   evcc's own web UI for the same loadpoint.
3. Turn the knob: the mode box should preselect the next mode in orange. Leave it alone for
   8s and confirm it reverts to the previous mode without sending anything to evcc.
4. Turn the knob again and press it: confirm the mode change shows up in evcc's web UI.
5. Leave the display idle past the configured timeout and confirm it sleeps (backlight off),
   then confirm any knob input wakes it without changing the mode.
6. With the display asleep, `curl http://<device-ip>/wake` (or a GET in a browser) and confirm
   it wakes and stays on for the configured wake duration even with no further input, then
   goes back to sleep after that window elapses.
7. Open `http://<device-ip>/` in a browser, change the wake duration, and confirm the new
   value is rejected if out of range (1-1440) and otherwise takes effect and survives a reboot.
8. Let it run for ~15 minutes watching for crashes or stuck/incorrect readings.

## Project layout

Logic (evcc API parsing, state, formatting) is kept separate from the hardware layer
(display, encoder, WiFi), so the logic can be unit tested on the host without any hardware
attached:

- `src/config.h` / `config.cpp` — settings model, URL/loadpoint validation, `secrets.h` loading
- `src/evcc_state.h` — last-known evcc state shared by parsing, the state machine, and the UI
- `src/evcc_parse.h` / `evcc_parse.cpp` — pure evcc JSON response parsing (native-testable)
- `src/evcc_client.h` / `evcc_client.cpp` — background FreeRTOS task polling evcc over HTTP
- `src/mode_fsm.h` / `mode_fsm.cpp` — mode-select / timeout / animation state machine, plus the wake-hold timer (native-testable)
- `src/knob.h` / `knob.cpp` — rotary encoder + button driver
- `src/display.h` / `display_knob.cpp` — GC9A01 renderer (LovyanGFX)
- `src/web_server.h` / `web_server.cpp` — LAN-only `/wake` endpoint and settings page, wake duration persisted via NVS (`Preferences`)
- `src/main.cpp` — wires everything together for the real firmware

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
