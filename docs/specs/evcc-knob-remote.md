# evcc knob remote: Home / Mode / Limit / Energy flow / Plan

**Status:** implemented. The [README](../../README.md) describes the firmware for users; this spec is the
detailed behaviour, screen by screen.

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
  **Plan** — the full [andig/evcc-knob](https://github.com/andig/evcc-knob) screen set (D-004) — plus
  andig's **Loadpoint picker** to switch which loadpoint the device shows and controls.
- Controls as in andig/evcc-knob: swipe between the pages Home, Energy flow and Plan; press on Home opens
  the limit editor, a long press the loadpoint picker; press on Energy flow or Plan returns to Home.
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
  Later additions to the setup screen and pages (German text, password eye, connection test) are
  described under "Firmware version and update check" below; the setup flow itself is unchanged.
- Any multi-loadpoint or multi-chargepoint view: the device shows and controls one loadpoint at a time
  (switchable in the loadpoint picker).
- andig's always-charge modes (Smart 1×, Smart ∞): the mode picker keeps the configured modes.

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
| Not connected | "--", "Nicht verbunden", empty gauge, mode chip visible | Energy flow unaffected (house/grid/battery still flow); Plan shows "Kein Plan" / "Auto zum Planen anschließen" |
| Connected, not charging | SoC % or "--" (if `!soc_known`), "Limit N %" or "Limit N kWh", mode chip | normal |
| Charging | car's charge power ("X.X kW"), vehicle + SoC/limit line, mode chip | car row shows live draw |
| evcc unreachable / error | "--", mode chip hidden, empty gauge, "evcc nicht erreichbar" in place of the subtitle — no stale SoC/limit/mode is shown | Plan title/target shown at reduced opacity; ring segments at reduced opacity |
| SoC unknown | "--" (no numeric SoC), "Limit N kWh" with vehicle name | normal, kWh-based limit |

| Screen | Input | Result |
|---|---|---|
| Home / Energy flow / Plan | Touch: swipe left / right | Next / previous page of Home → Energy flow → Plan, sliding in with the finger (400 ms; the rings appear once the slide is over); nothing past the first or last page |
| Any screen | Touch: swipe up / down, or left / right outside the three pages | Nothing (a swipe never counts as a tap) |
| Home | Rotate (either direction) | Open Mode picker at the current mode and move one entry that way |
| Home | Press, held < 1 s / touch: tap | Open SoC limit editor |
| Home | Press, held ≥ 1 s / touch: long press | Open Loadpoint picker |
| Home | Touch: tap the mode chip | Open Mode picker at the current mode |
| Mode picker | Rotate | Move one entry; stops at the first/last mode (no wrap) |
| Mode picker | Press | Take the chosen mode, write it to evcc (nothing if unchanged), return to Home |
| Mode picker | 3 s idle | Close without changing the mode, return to Home |
| Mode picker | Touch: tap above / below the centre row | Same as rotating one step up / down |
| Mode picker | Touch: tap the centre row | Same as pressing |
| Loadpoint picker | Rotate / tap above or below | Move one entry |
| Loadpoint picker | Press or tap the centre row | Switch to the chosen loadpoint (saved across reboots); the picker shows only it until its first data is in (at most 10 s), then Home. The current loadpoint returns to Home unchanged |
| Loadpoint picker | 3 s idle | Close without switching, return to Home |
| SoC limit editor | Rotate | Change the previewed limit by 5 % (or 5 kWh if `!soc_known`), clamped to 0–100 % / 0–60 kWh |
| SoC limit editor | Press / tap | Write the previewed limit to evcc (nothing if unchanged), return to Home |
| SoC limit editor | 3 s idle | Close without writing, return to Home |
| Energy flow / Plan | Press / tap | Go to Home |

A mode or limit set on the device shows on Home at once and is held there until evcc reports it
(issue #45): evcc's data can lag behind a write by a poll or more. The held value is dropped when evcc
reports it, when the write fails, after 30 s at most, or when the loadpoint changes.

Energy flow is the first screen shown after boot, so the person sees live power flow immediately. The page
then follows the car (issue #43): with a car plugged in the default page is Home, without one Energy flow.
- When the car connects, Energy flow switches to Home by itself; when it disconnects, Home switches to
  Energy flow. Only from that page: on Plan, in a picker or the limit editor nothing changes.
- A car already plugged in when the first data arrives after boot counts as connecting (Home).
- Switching loadpoints never counts as plugging in or out.
- On wake from sleep the display shows the page for the car state (Home or Energy flow), if one of the
  three pages was showing.

## Screens

> No screenshots are included with this spec: no headless-browser tool was available in this environment to
> capture the running prototype. The layouts below are transcribed directly from the prototype's LVGL code
> (`prototypes/1/ui_app.c`, v10) and its behaviour is testable live at the prototype link above. Missing:
> `specs/1/img/home.png`, `mode.png`, `limit.png`, `energy.png`, `plan.png`.

### Look

Colours, fonts and ring geometry follow [andig/evcc-knob](https://github.com/andig/evcc-knob)'s design
for a 240 px dial, scaled to the panel (x2 on the 480 px 2.1", x1.5 on the 360 px 1.8"):

- **Text** is only bright green (`#0FDE41`, highlighted values), white (`#FFFFFF`, primary) or grey
  (`#93949E` secondary, `#6F7080` placeholders such as "--"). No other text colours.
- **Rings** use bright green (`#0FDE41`), dark green (`#0B5C26`) and dark greys (`#2A2E40` unlit
  segments, `#1C2030` arc track) on a `#020318` background. The energy flow ring and its icons also use battery
  green (`#0BA631`), as evcc's energy bar; never for text.
- **Ring geometry:** outer edge 4 design px from the panel edge, 10 px wide. Home and the limit editor use
  andig's 270° gauge, open at the bottom (empty at 7:30, full at 4:30), with rounded ends; the pickers
  split that gauge into one rounded segment per entry; energy flow and plan rings have square ends.
- **Panel (2.1"):** this ST7701 wiring has red and blue swapped, so the firmware passes the red and blue
  pins to the RGB driver the other way round; timing as in Elecrow's own example for the board.
- **Panel (1.8", Waveshare ESP32-S3-Knob-Touch-LCD-1.8):** the board's factory ST77916 init table
  (published by teetotum-rs/firmware, Apache-2.0; the generic tables let the picture fade to black),
  mounted upside down (MADCTL 0xC0, touch mirrored to match), inversion on, QSPI at 80 MHz.
- **Knob:** one step per click on both boards. 2.1": quadrature, every change of line A. 1.8": one low
  pulse per detent on GPIO8 (clockwise) or GPIO7 (counter-clockwise), sampled every 1 ms and debounced.
  The 1.8" has no knob button, so every press action has its touch equivalent (tap, long press), and
  the mode picker takes the turned-to mode when it closes (see Mode picker).
- **Touch:** a tap counts where the finger lifted: on release the controllers report no position, so
  the last pressed point is kept (both boards).
- **Fonts:** Montserrat, generated by `tools/mkfonts.sh`. Large values use the design's number sizes:
  charge power or SoC 69 px, limit 60 px, departure time 48 px, solar power 48 px (design pixels).
  Home and the solar power are larger than in andig's design (52 and 36 px), for reading from a
  distance (issue #49).
- A value and its unit share one baseline. On Home they are centred as one line. On Energy flow and
  in the limit editor the place between value and unit is fixed and the value grows to the left, so
  a change such as "9.8" → "10.2" moves neither the unit nor the sun icon; the line is centred for
  the widest value ("00.0" kW, "100" %, "00" kWh). To make room, the loadpoint title and the mode chip on Home sit 8 design px
  higher than in the design (title baseline 58, chip centre 74).
- Text positions are the design's baselines.

### Page dots

Home, Energy flow and Plan show three small dots at the bottom, inside the ring (on Home in the
gauge's gap): the current page white, the others placeholder grey, in swipe order Home, Energy flow,
Plan. The dots stay in place while the pages slide; only the highlight moves, fading from the old dot
to the new one over the slide (400 ms). Pickers and the limit editor have none.

### Haptics

Boards with a TI DRV2605 haptic driver (the 1.8": DRV2605L at I2C 0x5A on the touch bus, driving an
LRA in open loop, LRA effect library) give touch feedback; on boards without one (the 2.1") nothing
changes. The driver is probed at boot and the log says whether it was found.

| Event | Feel (DRV2605 effect) |
| --- | --- |
| Knob step that changes something: mode or loadpoint picker (also a tap above/below), limit editor | Light tick (Sharp Tick 3, 60 %) |
| End stop: first/last picker entry, limit at its minimum or maximum, swipe past the first/last page | Soft bump (Soft Bump 100 %) |
| A mode, limit or loadpoint taken (press, tap, or the 1.8" mode picker's idle timeout) | Firm click (Strong Click 100 %) |
| Long press on Home recognised (loadpoint picker opens) | Firm click |

Ticks closer than 30 ms to the last effect are dropped, so fast turning doesn't buzz; clicks and bumps
always play. Nothing vibrates on page swipes, on steps that change nothing, or on status changes from
evcc (nobody may be holding the knob).

### Home (`home`)

**Purpose:** the default "glance" screen when returning from elsewhere: is the car connected, charging, at
what SoC, towards what limit, in what mode.

**Elements, top to bottom:**
- Loadpoint title from evcc (small, grey).
- Mode chip: a dark-green pill with the current mode name in green, for every mode; hidden on error.
- Large value with a grey unit on the same baseline: charge power ("7.4" "kW") while charging; SoC
  ("80" "%") when connected and SoC is known but not charging; "--" in placeholder grey when not
  connected, SoC unknown, or on error.
- Subtitle (white): vehicle name, plus " · N %" while charging; "Nicht verbunden" when not connected;
  "evcc nicht erreichbar" on error.
- Limit line (grey): "Limit N %" (or "Limit N kWh" when SoC is unknown). When the loadpoint itself has no
  limit (`limitSoc` 0), evcc's effective limit (`effectiveLimitSoc`, e.g. the vehicle's) is shown.
- A 270° gauge around all of the above: bright green up to the live SoC, dark grey track for the rest; a
  small white hollow dot marks the limit on the gauge. Empty on error (no fill at all, since the SoC
  shown then isn't trustworthy).
- While charging, a comet (issue #41: 45°, white over the green, 12 slices rising from a faint tail
  to a fully white head, curve exponent 0.8; round ends like the ring's, also while clipped at the
  fill's start and end; it stays within the ring line) sweeps along the fill from its start to
  the SoC, ease-in-out, 2 s per pass and a 0.2 s pause, as evcc's animated stripes on a charging SoC
  bar. With an unknown SoC it runs along the whole track; below 5 % SoC over the first 5 %. It stops
  when charging stops, when the charging power shown is 0.0 kW (below 50 W; evcc's charging flag can
  lag behind, issue #46), on error, and while the display is off.

### Mode picker (`mode`)

**Purpose:** change the loadpoint's charging mode.

**Elements:**
- A vertical list as in andig/evcc-knob: the chosen mode large and green in the centre, its neighbours
  small and grey 38 design px above and below; a name too wide for the ring stays small. Entries are
  shown only between two small grey triangles, which point up/down when there is a mode in that direction.
- Turning slides the list one row (200 ms): the incoming mode grows and turns green, the outgoing one
  shrinks and turns grey.
- The 270° gauge split into one segment per mode, the chosen one green.

No change is written to evcc until the choice is taken (press or tap the centre row); left alone for
3 s, the picker closes and nothing changes. The 1.8" has no press, so there turning is enough: left
alone for 3 s, the picker takes the chosen mode as a press would (an unchanged mode writes nothing). Rotating or tapping above/below only changes what is chosen. Taking the mode that is already set
writes nothing. A taken mode or limit shows on Home at once; the next poll from evcc confirms it.

### Loadpoint picker (`loadpoint`)

**Purpose:** choose which of evcc's loadpoints the device shows and controls.

**Elements:** the same list, arrows and segmented gauge as the mode picker, with evcc's loadpoint titles
("Ladepunkt N" when a loadpoint has none). It starts at the current loadpoint. After a switch only the new
loadpoint's title stays visible until its data arrives. The choice is saved in the settings
(`loadpoint`), like the one set on the settings page.

### SoC limit editor (`limit`)

**Purpose:** change the SoC (or energy) target the car should charge to.

**Elements:**
- A 270° gauge tracking the live-edited value: dark green from 0 up to the previewed value, bright
  green over the part already charged (the car's SoC), dark grey track for the rest, and a white dot at
  the previewed value.
- Caption above the value: "Ladelimit" (SoC-based) or "Ladeziel" (energy-based).
- Value, large, with its unit on the same baseline: "80" "%" or "20" "kWh".
- "aktuell N %" below it when the car's SoC is known, then the hint "Drücken zum Setzen".

Rotating changes the previewed value in steps of 5 (clamped 0–100 % or 0–60 kWh); a press or a tap
writes it to evcc. Left alone for 3 s, the editor closes without writing. It starts at the limit Home shows.

### Energy flow (`energy`)

**Purpose:** where the car's (or house's) power is currently coming from.

**Elements:**
- A continuous ring that is evcc's "In" bar bent into a circle: where the power comes from right now.
  Solar production (green), battery discharge (battery green) and grid import (grey), each its share
  of the ring clockwise from 12 o'clock, separated by 2° gaps; shares under 4° are left out. One grey
  ring when nothing comes in. "Out" flows (house, car, battery charging, export) are only in the rows.
  evcc's signs: grid > 0 is import, battery > 0 is discharge.
- Headline: the PV power in green ("2.4") with "kW" in grey on the same baseline (just "kW", so a
  value like "10.8" still fits inside the ring at 48 px; the green sun icon says it is solar).
- evcc's own icons, left of the headline and of each row label: sun (green) for solar, pylon (grey)
  for "Netz", battery (battery green, filled to the battery's SoC) for "Batterie": the sources, in
  their ring colour. House and car icons (grey) for "Zuhause" and the car: consumers, not on the ring.
  Icons from @h2d2/shopicons (sun, powersupply, home, car3; Apache-2.0) and evcc's BatteryIcon (MIT),
  generated by `tools/mkicons.sh`. Text colours stay green/white/grey.
- Four rows, label in grey on the left and value in white on the right: "Netz" (grid import), "Zuhause"
  (house consumption), the vehicle name (or "Auto"; "--" instead of a value when not connected),
  "Batterie" (battery, from its own side as in andig/evcc-knob: "+" means charging, "-" discharging).
- Caption below the rows: "Batterie N %" (the battery's own SoC). Battery row and caption are hidden when
  there is no home battery.
- Tapping anywhere goes to Home, like a press.

### Plan (`plan`)

**Purpose:** when and to what target the car is planned to charge.

**Elements, centered block:**
- A 24-hour clock ring, as andig/evcc-knob: one segment per hour of the day, midnight on top. From
  evcc's grid price forecast (the hours from now on, up to 24), averaged per hour: the hours evcc plans
  to charge in (overlapping `planProjectedStart`..`planProjectedEnd`) bright green, the cheapest third
  of the price range dark green (every hour when the price is flat), other hours dark grey. Hours
  without a forecast are not drawn. A white dot on the ring marks the current time. All dimmed to 50%
  opacity on error.
- The forecast comes from a separate small request, `/api/state?jq=…` that has evcc average the hours
  itself, every 5 minutes (1 minute after a failure) once network time (NTP) is set; the 2-second
  poll leaves the forecast out.
- With a plan: "Abfahrt" (grey), the departure time large in local time ("07:00"; evcc reports UTC), and
  the target "Ziel N %" or "Ziel N kWh", followed by " · HH:MM-HH:MM", evcc's projected charging window, when it is known.
- Without a plan: "Kein Plan" in placeholder grey, centred on the panel; when no car is connected it is
  followed by "Auto zum Planen anschließen" and the two lines are centred together.
- Tapping anywhere goes to Home, like a press.

**Display timeout:** the screen turns off after 10 minutes without knob or touch input; knob or touch
input wakes it. While off, the panel shows all black (backlight off too), so no still image stays on it;
on wake the picture is redrawn before the backlight comes on, and the waking touch does nothing else.
The backlight fades (issue #39): out over 1 s on sleep, with the picture visible until it is dark and
the panel then all black; in over 250 ms on wake. The fade is even to the eye (gamma 2.2, 12-bit PWM).
Input during the fade-out wakes it and fades back up from the current level.

## Acceptance criteria

1. **Given** the car is connected and charging with a known SoC, **when** Home is shown, **then** the
   headline shows the live charge power, the subtitle shows the vehicle name, current SoC and the
   configured limit, the mode chip shows the current mode, and the gauge is filled bright green up to the
   SoC with a limit marker dot at the limit.
2. **Given** the car is connected but not charging, **when** Home is shown, **then** the headline shows the
   SoC percentage (not a power value), with the gauge filled up to the SoC.
3. **Given** no vehicle is connected, **when** Home is shown, **then** the headline shows "--", the
   subtitle shows "Nicht verbunden", and the gauge shows an empty (0 %) fill.
4. **Given** the vehicle does not report SoC, **when** Home or the limit editor is shown, **then** values
   and the editable range are in kWh ("Limit N kWh" / "Ladeziel"), not percent, and the gauge shows no SoC
   fill or limit marker on Home.
5. **Given** evcc is unreachable or reports an error for this loadpoint, **when** Home is shown, **then**
   the headline shows "--", the mode chip is hidden, the gauge has no fill, and
   "evcc nicht erreichbar" replaces the subtitle — no stale SoC, limit or mode value is displayed alongside it.
6. **Given** Home is shown, **when** the knob is rotated in either direction, **then** the Mode picker opens
   and slides to the adjacent mode in that direction; taking it (press or tap the centre row)
   writes that mode to evcc and returns to Home; rotating further first changes the choice without
   writing anything.
7. **Given** Home is shown, **when** the knob is pressed and released within 1 s (or Home is tapped),
   **then** the SoC limit editor opens; **when** held 1 s or longer before release (or long-pressed on
   touch), **then** the Loadpoint picker opens instead.
8. **Given** the SoC limit editor is open, **when** the knob is rotated, **then** the previewed value
   changes by 5 (percent or kWh, matching whether SoC is known) and is clamped to 0–100 % or 0–60 kWh;
   a press writes the value to evcc and returns to Home.
9. **Given** the Mode picker, Loadpoint picker or SoC limit editor is open, **when** idle for 3 s,
   **then** it closes to Home without writing or switching anything.
10. **Given** Home, Energy flow or Plan is shown, **when** swiped left (right), **then** the next
    (previous) page of Home → Energy flow → Plan slides in, and nothing happens past either end; **given** Energy flow or Plan is shown,
    **when** pressed/tapped, **then** Home is shown.
11. **Given** the device has just booted or reconnected, **when** the UI first renders, **then** Energy
    flow is the screen shown, not Home.
12. **Given** the 2.1" or 1.8" touch screen, **when** the person taps or long-presses Home, taps the mode chip,
    taps above/below/on the centre row of a picker, or anywhere else a knob action is documented above,
    **then** the same action happens as the matching knob gesture — every knob action in this spec has a
    touch equivalent.
13. **Given** Energy flow is shown with any PV/home/car/grid/battery power values, **when** the screen
    renders, **then** the "In" ring, the icons, the "X.X kW"/"Sonne" headline and all four rows are fully
    inside the display's visible round area at both 480×480 and 360×360 — no label touches or crosses the
    ring.
14. **Given** the car is not connected, **when** Energy flow or Plan render, **then** the car row shows
    "--" instead of a power value (Energy flow) and the title/target show "Kein Plan" / "Auto zum Planen
    anschließen" (Plan), without any plan or target row contradicting "not connected".
15. **Given** all screens, **when** any of them render on either target resolution (480×480 or
    360×360), **then** every label stays within the display's visible round area, including the longest
    mode name ("Min+Solar") and the longest title ("Abfahrt HH:MM").
16. **Given** the production firmware, **when** it is built, **then** it produces one firmware image per
    target board (2.1" and 1.8") from one shared UI/business-logic codebase, and no 1.28"-board code,
    pins, or build target remains.
17. **Given** the WiFi setup mode, settings page or OTA update flow, **when** this feature ships,
    **then** their behaviour is unchanged from the current production firmware.

## Firmware version and update check

Spec: issue #8 (over-the-air updates).
- The version comes from the release tag (`v1.3.0` → `1.3.0`), set by CI; other builds report `dev`.
  The boot log and the settings page show it, with the build (`elecrow-knob-2p1`/`esp32s3-knob-1p8`).
- A release carries per board `firmware-<env>.bin` and `manifest-<env>.json`
  (`{"version", "url", "sha256", "size"}`).
- The device checks `https://github.com/<repo>/releases/latest/download/manifest-<env>.json` (redirects
  followed, certificates checked with the core's root bundle) about 1 minute after boot, then every
  6 hours, a failed check included. A check that falls due within 60 s of knob or touch input is
  postponed by 5 minutes; one that falls due offline waits for WiFi.
- The settings page's "Check for updates now" (POST `/update`) starts a check at once.
- `GET /screenshot` returns the current display (active screen with the top layer: page dots, notices,
  sleep cover) as a 24-bit BMP, for docs and bug reports.
- Settings and setup pages: evcc's web UI look without its logo: Montserrat (served by the device,
  Latin subset), grey page with white round boxes, uppercase bold section headings, green primary
  buttons; dark (evcc's dark colours) when the browser prefers dark. The pages are in German. The
  settings page has the sections Anzeige (wake duration) and Firmware (version, board, last update
  check, "Jetzt nach Updates suchen"); the setup page WLAN and evcc. Field values are HTML-escaped.
- Password fields have an eye button that shows/hides the text.
- Setup screen on the device: "Einrichtung", then "1. WLAN beitreten" with the AP name and
  "2. Im Browser öffnen" with `http://192.168.4.1`, in the app's fonts.
- Setup page "Verbindung testen" (issue #37): POST `/test` with the form (validated like saving;
  blank passwords mean the stored ones) starts a test and saves nothing; GET `/test` returns
  `{"running","ok","msg"}`. The device joins the entered WLAN (AP stays up, 15 s limit), then checks
  evcc: `GET /api/state` (reachable, has `loadpoints`, the entered loadpoint exists, its title), and
  the token (`/api/auth/status`) or password (`/api/auth/login`). The page shows one German line:
  the first problem (WLAN not found / password wrong, evcc not reachable / HTTP error / not evcc,
  loadpoint missing, password or token wrong) or "Alles ok … Ladepunkt n „title“". Afterwards STA
  goes back to the stored WLAN. Saving waits while a test runs; only "Speichern" finishes setup.
- Install decision: only a strictly newer semantic version (numeric, no downgrades), only if it fits
  the update slot, never one that was rolled back before; a `dev` build never updates. A manifest
  without a valid version, an https URL, a 64-hex sha256 and a size is a failed check.
- Install: downloaded in a background task straight into the other app slot, hashed on the way; it
  becomes the boot image only if the size and SHA-256 match the manifest. A failed or cut download
  leaves the running version in place and is retried at the next check.
- While downloading, a notice above the page dots reads "Update X: N %", then "Restarting for X". The
  restart waits until there has been no knob or touch input for 60 s.
- First boot of a new version: it must reach WiFi and evcc data within 5 minutes; then it is
  confirmed (and the notice shows "Updated to X" for 8 s). Otherwise it is rolled back, as is a
  version that crashes before that (the bootloader's rollback). The rolled-back version is
  remembered in NVS and not installed again; a newer release is. Settings live in NVS and survive.
- At boot the notice shows the version for 4 s.
- Every result is logged ("up to date", "downloading", "installed", "failed: …", "rolled back") and
  the last one shows on the settings page.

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

- **Icons:** the screens are text-only, as in andig/evcc-knob's firmware; the generated fonts carry no
  symbol glyphs. Add icons later only if the text alone proves unclear.
- **1.8" board on hardware:** the driver follows the community's verified references for the Waveshare
  board (see "Look"), but has not run on a unit of ours yet. Check picture, colours, touch direction and
  knob on first flash. Factory reset has no non-button path on this board.
