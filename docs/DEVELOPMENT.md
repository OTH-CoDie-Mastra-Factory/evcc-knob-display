# Development

How this firmware is built, tested and changed. For what it does and how to install it, see the
[README](../README.md); the behaviour is specified in [`specs/evcc-knob-remote.md`](specs/evcc-knob-remote.md).

## Building from source

With [PlatformIO](https://platformio.org/):

```sh
pio run -e esp32s3-knob-1p8 -t upload     # 1.8" board
pio run -e elecrow-knob-2p1 -t upload     # 2.1" board
```

Builds from source report the version `dev` and never update themselves over the air.

## Building with your own defaults

`include/secrets.h` is optional. If present, it provides WiFi/evcc defaults that are imported into
on-device storage the first time the device boots with no settings stored yet; after that,
re-flashing with a different `include/secrets.h` has no effect, since stored settings always win.

```sh
cp include/secrets.example.h include/secrets.h   # then edit it; it is gitignored
pio run -e esp32s3-knob-1p8 -t upload
```

## Regenerating assets

- `tools/mkfonts.sh`: the LVGL fonts in `src/fonts/` (Montserrat).
- `tools/mkicons.sh`: the energy flow icons in `src/icons/` (evcc's icons).
- `tools/mkwebfonts.sh`: the web pages' font subset in `src/web_fonts.cpp`.
- `tools/mkmanifest.sh`: a release's update manifest (used by CI).

## Continuous integration

Every push and pull request runs the native unit tests, then builds both board firmwares
(`elecrow-knob-2p1`, `esp32s3-knob-1p8`) once each without `include/secrets.h` (proving it is
truly optional), then builds each again with placeholder credentials in GitHub Actions
(`.github/workflows/firmware.yml`) to prove that path compiles too. The `bootloader.bin`,
`partitions.bin`, and `firmware.bin` from the first build, without `secrets.h`, are downloadable from
the workflow run as `firmware-elecrow-knob-2p1` / `firmware-esp32s3-knob-1p8` artifacts and are
what a release publishes: a new device flashed with them starts the setup portal, and a device
with stored settings keeps them. Pushing a `vX.Y.Z` tag
builds with that version (`FW_VERSION`, e.g. `1.3.0`; other builds report `dev`) and attaches,
per board, `bootloader-<env>.bin`, `partitions-<env>.bin`, `firmware-<env>.bin` and the update
manifest `manifest-<env>.json` (`tools/mkmanifest.sh`) to a GitHub Release.

## Running the unit tests

The portable domain logic (config validation, evcc response parsing, mode-select state
machine) has no Arduino dependency and runs on the host:

```sh
pio test -e native
```

## Manual device test checklist

Note: this checklist was written for the first port of the five screens. Where it differs from the
spec's flow table (for example item 12: a short press on Home now opens the limit editor, a long
press the loadpoint picker), the [spec](specs/evcc-knob-remote.md#flow) is right.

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
- `src/haptics.h` / `haptics.cpp` — haptic feedback through a DRV2605 driver where the board has one (the 1.8"); probed at boot, a no-op elsewhere. `src/haptic_gate.h` is its native-tested tick rate limit
- `src/display.h` / `display_common.cpp` — shared pre-UI screens (setup mode, WiFi-failed) and the `displayBegin`/`backlightSet` interface each board driver implements
- `src/display_driver_2p1.cpp` — ELECROW 2.1" ST7701 RGB panel + LVGL bring-up
- `src/display_driver_1p8.cpp` — ESP32-S3 1.8" ST77916 QSPI panel + LVGL bring-up
- `src/ui_screens.h` / `ui_screens.cpp` — the 5 LVGL screens (Home / Mode / Limit / Energy flow / Plan), driven by `EvccState`/`Config` and the screen-nav FSM; touch mirrors every knob action
- `src/web_server.h` / `web_server.cpp` — LAN-only `/wake`, `/sleep` and `/screenshot` endpoints, `/update`, and the settings page, plus the captive-portal setup page served while setup mode is active; settings changes are persisted via the unified settings store
- `src/plan_ring.h` — the Plan screen's price clock: which hours are cheap or planned (native-testable)
- `src/version.h` — firmware version (`FW_VERSION`, from the release tag) and build name
- `src/ota_logic.h` / `ota_logic.cpp` — update rules: version comparison, manifest checks, schedule, rollback timing (native-testable)
- `src/ota_check.h` / `ota_check.cpp` — update check, download, install and first-boot confirmation or rollback
- `src/bmp.h` — BMP encoding for `GET /screenshot` (native-testable)
- `src/web_fonts.h` / `web_fonts.cpp` — Montserrat subset served to the web pages (generated)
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
