# evcc knob remote: Home / Mode / Limit / Energy flow / Plan

**Status:** approved spec, not yet implemented — see the [README](../../README.md) for current
firmware capability.

**Prototype:** https://oth-codie-mastra-factory.github.io/evcc-knob-display-concept/prototypes/1-touch/ (v10) · **Concept issue:** [evcc-knob-display-concept#1](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/issues/1)

## Problem

evcc chargepoints have no local display: checking or changing charging status means opening the evcc web UI on
another device. This feature gives a chargepoint a local, glanceable, physical remote: a round knob+touch
display mounted at the chargepoint that shows the current charge status and lets the person change mode, adjust
the SoC limit, and see the energy-flow and charging-plan detail evcc already knows about — without a phone or
laptop.

## Users and situation

Whoever is plugging in or checking on the car at the chargepoint, glancing at or touching a small round display
mounted at eye/hand height next to the charging socket. One loadpoint per device; no account switching, no
fleet view.

## Scope

- Two round, knob+touch boards, each running its own firmware build from one shared codebase (see "UI
  framework note"):
  - **ELECROW ESP32 Rotary Display 2.1"** — 480×480, capacitive touch.
  - **ESP32-S3 1.8" Knob Display** (Waveshare ESP32-S3-Knob-Touch-LCD-1.8 class hardware) — 360×360,
    capacitive touch, WiFi 802.11 b/g/n + Bluetooth 5 (LE/Classic).
- Five screens for one evcc loadpoint: **Home**, **Mode picker**, **SoC limit editor**, **Energy flow**,
  **Plan** — the full [andig/evcc-knob](https://github.com/andig/evcc-knob) screen set (D-004).
- Both the knob (rotate + press) and touch drive every screen identically (D-006): touch is not an
  additional feature, it mirrors what the knob does.
- Reading evcc's state for this loadpoint (mode, connection/charging, SoC, limit, mode, phase count, PV/
  home/car/grid/battery power, battery SoC, vehicle name, departure time, planned charging window, target)
  and writing mode and SoC-limit changes back to evcc.
- All on-device text is German, matching [demo.evcc.io](https://demo.evcc.io/) terminology (mode names,
  "Netz"/"Zuhause"/"Auto"/"Batterie", "Ladelimit"/"Ladeziel", "Abfahrt"/"Ziel"/"Zeitfenster"). No language
  toggle, no English fallback.

## Out of scope

- The 1.28" knob-only board and its current GC9A01/LovyanGFX firmware: dropped entirely (D-008), including
  its source files, not kept as a legacy build target.
- Vehicle picker and RFID tag assignment: this hardware has no RFID reader and only one vehicle is
  configured per loadpoint (D-005).
- WiFi setup mode, the settings page, and OTA updates: unchanged, as they are today (D-009).
- Any multi-loadpoint or multi-chargepoint view: one device controls one loadpoint.
- A literal swipe gesture on touch; see "Open questions".

## Target devices

| Board | Size / shape | Input | Notes |
|---|---|---|---|
| ELECROW ESP32 Rotary Display 2.1" | 480×480, round | Rotary knob (turn + press) + capacitive touch | |
| ESP32-S3 1.8" Knob Display | 360×360, round | Rotary knob (turn + press) + capacitive touch | WiFi 802.11 b/g/n, Bluetooth 5 LE/Classic |

Both are round and knob+touch, so they share one UI and one interaction model; only the pixel size (`SZ`)
differs, and every layout in this spec is defined relative to it so it fits both.

## Flow

State is per loadpoint, polled or pushed from evcc. `connected` = a vehicle is plugged in; `charging` = evcc
is actively delivering power; `error` = evcc is unreachable or reports a fault; `soc_known` = the vehicle
reports SoC (some vehicles only report energy added, in kWh).

| State | Home shows | Energy flow / Plan show |
|---|---|---|
| Not connected | "--", "Nicht verbunden", dim ring, mode chip visible | Energy flow unaffected (house/grid/battery still flow); Plan shows "Kein Plan" / "Auto zum Planen anschliessen" |
| Connected, not charging | SoC % or "--" (if `!soc_known`), "Limit N %" or "Limit N kWh", mode chip | normal |
| Charging | car's charge power ("X.X kW"), vehicle + SoC/limit line, mode chip | car row shows live draw |
| evcc unreachable / error | "--", empty subtitle, mode chip hidden, dim ring, red "evcc unreachable" banner — no stale SoC/limit/mode is shown | Plan title/target shown at reduced opacity; ring segments at reduced opacity |
| SoC unknown | "--" (no numeric SoC), "Limit N kWh" with vehicle name | normal, kWh-based limit |

| Screen | Input | Result |
|---|---|---|
| Home | Rotate (either direction) | Open Mode picker, previewing the next/previous mode |
| Home | Press, held < 1 s | Go to Energy flow |
| Home | Press, held ≥ 1 s | Open SoC limit editor |
| Home | Touch: tap the ring | Open SoC limit editor |
| Home | Touch: tap the mode chip | Open Mode picker, previewing the current mode |
| Home | Touch: tap elsewhere | Go to Energy flow |
| Mode picker | Rotate | Change the previewed mode (wraps Aus→Smart→Min+Solar→Smart max→Schnell→Aus) |
| Mode picker | Press, or 3 s idle | Confirm the previewed mode, write it to evcc, return to Home |
| Mode picker | Touch: tap previous/next label | Same as rotating one step that direction |
| Mode picker | Touch: tap the current (center) label | Same as pressing: confirm |
| SoC limit editor | Rotate | Change the previewed limit by 5 % (or 5 kWh if `!soc_known`), clamped to 0–100 % / 0–60 kWh |
| SoC limit editor | Press, release, or 3 s idle | Confirm the previewed limit, write it to evcc, return to Home |
| Energy flow | Press / tap anywhere | Go to Plan |
| Plan | Press / tap anywhere | Go to Home |

Energy flow is the first screen shown after boot/reconnect (not Home), so the person sees live power flow
immediately; Home remains reachable via the cycle above.

## Screens

> No screenshots are included with this spec: no headless-browser tool was available in this environment to
> capture the running prototype. The layouts below are transcribed directly from the prototype's LVGL code
> (`prototypes/1/ui_app.c`, v10) and its behaviour is testable live at the prototype link above. Missing:
> `specs/1/img/home.png`, `mode.png`, `limit.png`, `energy.png`, `plan.png`.

### Home (`home`)

**Purpose:** the default "glance" screen when returning from elsewhere: is the car connected, charging, at
what SoC, towards what limit, in what mode.

**Elements, top to bottom, centered as one block:**
- Loadpoint name ("⌂ Garage" — a fixed, configured label, not evcc data as such).
- Large headline: charge power ("X.X kW") while charging; SoC percentage ("N %") when connected and SoC is
  known but not charging; "--" when not connected, SoC unknown, or on error.
- Subtitle, two lines: vehicle name + current SoC ("🚗 Model Y - N %"), then "Limit N %" (or "Limit N kWh"
  when SoC is unknown); "Nicht verbunden" alone when not connected; empty on error.
- Mode chip: a pill showing the current mode name, coloured by mode (grey = Aus, green = the three Smart
  variants, orange = Schnell); hidden on error.
- Ring around all of the above: a 16-segment dashed ring, bright green lit up to the live SoC fraction
  (dimmer green while not charging, brighter while charging), dark-grey for the rest; a small white hollow
  dot marks the configured limit position on the ring. Dimmed to all-dark on error (no fill at all, since the
  SoC shown then isn't trustworthy).
- Error banner ("evcc unreachable", red), shown instead of the subtitle/chip only when `error` is set; no
  other element claims to show a current value in that state.

### Mode picker (`mode`)

**Purpose:** change the loadpoint's charging mode.

**Elements:**
- Title "Modus" near the top.
- The previewed mode name, large and centered, coloured by mode, prefixed with a charge-bolt icon; the
  previous and next modes in the cycle shown small and grey directly above/below it (a one-item-visible
  carousel, not a list of five rows). Mode names longer than 6 characters ("Min+Solar", "Smart max",
  "Schnell") render a size smaller than short ones ("Aus", "Smart") so they don't run into the ring.
- Same dashed ring as Home, shown dim/unfilled (decorative background, not a value here).

No change is written to evcc until the preview is confirmed (press, tap the center label, or 3 s idle);
rotating or tapping prev/next only changes what is previewed.

### SoC limit editor (`limit`)

**Purpose:** change the SoC (or energy) target the car should charge to.

**Elements:**
- A full-circle two-tone arc: the segment from 0 up to the previewed value in green, the rest in dark grey —
  not the dashed ring used elsewhere, since this one tracks a live-edited value.
- Centered value, large: "N %" (SoC-based) or "N kWh" (energy-based, when the vehicle doesn't report SoC).
- Caption below it, "⚡ Ladelimit" (SoC-based) or "⚡ Ladeziel" (energy-based).

Rotating changes the previewed value in steps of 5 (clamped 0–100 % or 0–60 kWh); release, press, or 3 s idle
confirms and writes it to evcc.

### Energy flow (`energy`)

**Purpose:** where the car's (or house's) power is currently coming from.

**Elements, centered block:**
- A dashed ring showing the self-sufficiency share: PV power as a fraction of total demand (home + car),
  bright green lit, dark grey for the grid-covered remainder.
- Two-line headline above the rows: the PV power value ("X.X kW") on its own line, "Sonne" on the line below
  it — kept as two separate, width-constrained, centered labels (not one "X.X kW Sonne" string) so neither
  line can run into the ring regardless of digit count.
- Four rows, icon + label on the left and a value on the right: "⚡ Netz" (grid import), "⌂ Zuhause" (house
  consumption), "🚗 <vehicle name>" (or "Auto" when no vehicle is configured; "--" instead of a value when
  not connected), "🔋 Batterie" (battery, sign flipped so "+" means discharging, "-" charging).
- Caption below the rows: "Batterie N %" (the battery's own SoC, separate from the car's).

### Plan (`plan`)

**Purpose:** when and to what target the car is planned to charge.

**Elements, centered block:**
- A 24-segment ring, one segment per hour: dark grey by default, dark green for the cheapest third of the
  day's grid price, bright green for the hours evcc has actually planned to charge in (a subset of the cheap
  hours); a small white dot marks the current hour. All dimmed to 50% opacity on error.
- Title: "Abfahrt HH:MM" (the car's configured departure time) when connected; "Kein Plan" when not
  connected.
- Target line, prefixed with a charge-bolt icon: "Ziel N %" or "Ziel N kWh" (whichever the vehicle reports);
  "Auto zum Planen anschliessen" when not connected — center-aligned and width-constrained so it cannot
  overflow into the ring regardless of length.
- Window line: "Zeitfenster HH:MM-HH:MM" (the planned charging window); empty when not connected.

## Acceptance criteria

1. **Given** the car is connected and charging with a known SoC, **when** Home is shown, **then** the
   headline shows the live charge power, the subtitle shows the vehicle name, current SoC and the
   configured limit, the mode chip shows the current mode, and the ring is filled bright green up to the
   SoC fraction with a limit marker dot at the limit fraction.
2. **Given** the car is connected but not charging, **when** Home is shown, **then** the headline shows the
   SoC percentage (not a power value) and the ring fill uses the dimmer "not charging" green.
3. **Given** no vehicle is connected, **when** Home is shown, **then** the headline shows "--", the
   subtitle shows "Nicht verbunden", and the ring shows an empty (0 %) fill.
4. **Given** the vehicle does not report SoC, **when** Home or the limit editor is shown, **then** values
   and the editable range are in kWh ("Limit N kWh" / "Ladeziel"), not percent, and the ring shows no SoC
   fill or limit marker on Home.
5. **Given** evcc is unreachable or reports an error for this loadpoint, **when** Home is shown, **then**
   the headline shows "--", the subtitle and mode chip are hidden, the ring is shown dim with no fill, and
   the "evcc unreachable" banner is shown — no stale SoC, limit or mode value is displayed alongside it.
6. **Given** Home is shown, **when** the knob is rotated in either direction, **then** the Mode picker opens
   previewing the adjacent mode in that direction; confirming (press, tap-center, or 3 s idle) writes that
   mode to evcc and returns to Home; rotating further before confirming changes the previewed mode without
   writing anything.
7. **Given** Home is shown, **when** the knob is pressed and released within 1 s, **then** Energy flow is
   shown; **when** held 1 s or longer before release, **then** the SoC limit editor opens instead.
8. **Given** the SoC limit editor is open, **when** the knob is rotated, **then** the previewed value
   changes by 5 (percent or kWh, matching whether SoC is known) and is clamped to 0–100 % or 0–60 kWh;
   confirming (release, press, or 3 s idle) writes the value to evcc and returns to Home.
9. **Given** any screen, **when** idle for 3 s while the Mode picker or SoC limit editor is open with an
   unconfirmed preview, **then** the preview is auto-confirmed and written to evcc as if pressed.
10. **Given** Energy flow is shown, **when** pressed/tapped, **then** Plan is shown; **given** Plan is
    shown, **when** pressed/tapped, **then** Home is shown — completing the Home → Energy flow → Plan →
    Home cycle.
11. **Given** the device has just booted or reconnected, **when** the UI first renders, **then** Energy
    flow is the screen shown, not Home.
12. **Given** the 2.1" or 1.8" touch screen, **when** the person taps the Home ring, the mode chip, the
    Mode picker's previous/next/current labels, or anywhere else a knob action is documented above,
    **then** the same action happens as the matching knob gesture — every knob action in this spec has a
    touch equivalent.
13. **Given** Energy flow is shown with any PV/home/car/grid/battery power values, **when** the screen
    renders, **then** the self-sufficiency ring, the "X.X kW"/"Sonne" headline and all four rows are fully
    inside the display's visible round area at both 480×480 and 360×360 — no label touches or crosses the
    ring.
14. **Given** the car is not connected, **when** Energy flow or Plan render, **then** the car row shows
    "--" instead of a power value (Energy flow) and the title/target show "Kein Plan" / "Auto zum Planen
    anschliessen" (Plan), without any plan or target row contradicting "not connected".
15. **Given** all five screens, **when** any of them render on either target resolution (480×480 or
    360×360), **then** every label stays within the display's visible round area, including the longest
    mode name ("Min+Solar") and the longest title ("Abfahrt HH:MM").
16. **Given** the production firmware, **when** it is built, **then** it produces one firmware image per
    target board (2.1" and 1.8") from one shared UI/business-logic codebase, and no 1.28"-board code,
    pins, or build target remains.
17. **Given** the WiFi setup mode, settings page or OTA update flow, **when** this feature ships,
    **then** their behaviour is unchanged from the current production firmware.

## UI framework note

The firmware moves to LVGL 9 (D-001); the prototype's `prototypes/1/ui_app.c` and `prototypes/_shell/proto.c`
(the latter only for the browser-glue parts that don't apply on-device, like SDL input) are meant to be
**taken over**, not just used as reference: they already build every screen with plain LVGL widgets, no
browser-only APIs beyond `proto_screen()`/`proto_set_state()` (which the device doesn't need). Carrying them
over needs:
- A device-side LVGL display driver + input driver per board (QSPI panel + capacitive touch via I2C, and the
  rotary knob as an LVGL encoder input device) — both target boards have existing LVGL driver support.
- Replacing the mock `app_state_t`/`load_scenario()` with evcc's real state for this loadpoint (polled or via
  evcc's websocket) and wiring `S.mode`/`S.limit_pct`/`S.limit_kwh` writes to evcc's mode/limit endpoints
  instead of just updating the local mock.
- One PlatformIO (or equivalent) build environment per board, each with its own pin/display/touch config,
  sharing the same UI and evcc-client code — the same multi-environment pattern already used in
  `evcc-knob-display`'s `platformio.ini`.

## Decisions

- [D-001](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md) — firmware moves to LVGL, LovyanGFX dropped.
- [D-003](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md) — both the 1.28" and 2.1" devices were prototyped together; this spec narrows to
  the two boards in D-008.
- [D-004](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md) — full andig/evcc-knob screen set (Home, Mode, Limit, Energy flow, Plan).
- [D-005](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md) — no vehicle picker, no RFID.
- [D-006](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md) — touch mirrors every knob action.
- [D-007](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md) — Home ring shows SoC + limit marker, not charge power.
- [D-008](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md) — spec targets the 2.1" and 1.8" round knob+touch boards; the 1.28" board is
  dropped entirely.
- [D-009](https://github.com/OTH-CoDie-Mastra-Factory/evcc-knob-display-concept/blob/main/DECISIONS.md) — WiFi setup, settings page and OTA stay as they are.

## Open questions

- **Touch "swipe":** the brief called for swipe-to-navigate on touch; the prototype approximates this as
  tap-anywhere-to-advance (plus the direct ring/mode-chip taps) because a literal swipe gesture wasn't
  built. Decide during implementation whether a real swipe gesture is worth adding, or whether tap-to-advance
  is good enough — functionally both reach every screen and action.
- **Icon glyph set:** the prototype uses LVGL's built-in FontAwesome-derived symbols (home, drive/car,
  charge/bolt, battery) baked into the Montserrat fonts; confirm the production LVGL font build includes the
  same glyph set, or substitute equivalents.
- **1.8" board driver specifics:** the exact panel/touch controller part numbers for the 1.8" board should be
  confirmed against the actual hardware on hand before wiring its LVGL driver, since "ESP32-S3 1.8" Knob
  Display" covers more than one vendor's board.
