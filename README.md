# evcc knob display

A small round display with a rotary knob for your wall: it shows one [evcc](https://evcc.io) loadpoint
at a glance and lets you change the charge mode and limit without opening the evcc web UI.

<p align="center">
  <img src="docs/images/screen-home.png" width="200" alt="Home: state of charge ring, charge power and mode">
  <img src="docs/images/screen-energy.png" width="200" alt="Energy flow: sun, grid, home, car and battery">
  <img src="docs/images/screen-plan.png" width="200" alt="Plan: charging plan with a 24-hour price clock">
  <img src="docs/images/screen-mode.png" width="200" alt="Mode picker: Aus, Smart, Schnell">
</p>

Open-source firmware for two inexpensive ESP32-S3 knob displays. It talks to evcc's REST API directly
over your WiFi: no Home Assistant, no cloud, no app. The screens and controls follow
[andig/evcc-knob](https://github.com/andig/evcc-knob), the look follows evcc's own web UI, and the
on-screen text is German, using evcc's terms.

> This is a community project. It is not made or supported by the evcc team.

## Features

- **Home:** state of charge (or charged energy) as a ring with the limit marker, charge power, vehicle
  and charge mode. While charging, a light comet sweeps along the ring.
- **Energy flow:** sun, grid, home, car and battery, with evcc's icons and the same In bar evcc shows
  as a ring.
- **Plan:** departure, target and the planned charge window on a 24-hour price clock (from evcc's
  tariff forecast; also works with a flat tariff).
- **Control:** charge mode (Aus / Smart / Schnell), charge limit, and which loadpoint the knob shows.
  Every knob action also works by touch, and swiping moves between the three pages.
- **Haptics:** on the 1.8" board, a tick for every step, a bump at the end stops and a click when a
  value is taken.
- **Sleep and wake:** the display turns off after 10 minutes without use. Anything on your network,
  such as a motion sensor, can wake it with `GET /wake`.
- **Easy setup:** a new device opens its own WiFi network with a setup page; no tools needed.
- **Updates over the air:** the device installs new releases by itself, with a checksum check and
  automatic rollback if a new version doesn't work.

## Hardware

| Board | Display | Input |
|---|---|---|
| [Waveshare ESP32-S3-Knob-Touch-LCD-1.8](https://www.waveshare.com/esp32-s3-knob-touch-lcd-1.8.htm) | 1.8", 360×360, round | Knob (turn only), touch, haptic motor |
| [ELECROW CrowPanel 2.1" HMI Rotary Display](https://www.elecrow.com/crowpanel-2-1inch-hmi-esp32-rotary-display-480-480-ips-round-touch-knob-screen.html) | 2.1", 480×480, round | Knob (turn and press), touch |

Both run the same firmware; each has its own build. The 1.8" knob has no press: what a press does on
the 2.1", a tap does on the 1.8".

Development and testing happen mainly on the 1.8". The 2.1" build is compiled by CI for every change
and was last tested on hardware in December 2026.

**Mounting:** both boards are light enough for strong double-sided tape, for example on a wooden wall
next to the wallbox. Mount the 1.8" with its USB-C port at the bottom: the picture is upright
that way. For an almost invisible power supply, use a flat USB-C cable with 90° plugs at
both ends (sold as "USB-C flat cable 90°", e.g. in 75 and 150 mm), which lies flat against the wall
from the display to a USB-C power supply or wall socket.

## Install

### With PlatformIO (one command)

```sh
git clone https://github.com/mheckner/evcc-knob-display && cd evcc-knob-display
pio run -e esp32s3-knob-1p8 -t upload     # 1.8" board
pio run -e elecrow-knob-2p1 -t upload     # 2.1" board
```

Settings stored on the device are kept. More options (your own defaults in `include/secrets.h`):
[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

### Without a build setup (release files)

1. Install [esptool](https://docs.espressif.com/projects/esptool/): `brew install esptool` on macOS,
   `pipx install esptool` or `pip install esptool` on Windows and Linux.
2. Download these three files for your board from the [latest release](../../releases/latest)
   (not the `manifest-*.json` files, those are for the automatic updates):

   | Board | Files |
   |---|---|
   | 1.8" | `bootloader-esp32s3-knob-1p8.bin`, `partitions-esp32s3-knob-1p8.bin`, `firmware-esp32s3-knob-1p8.bin` |
   | 2.1" | `bootloader-elecrow-knob-2p1.bin`, `partitions-elecrow-knob-2p1.bin`, `firmware-elecrow-knob-2p1.bin` |

3. Connect the display by USB, open a terminal and go to the folder the files were downloaded
   to: `cd ~/Downloads` on macOS and Linux, `cd ~\Downloads` in Windows PowerShell.
4. Flash them. For the 1.8" board:

```sh
esptool --chip esp32s3 write-flash --erase-all \
  0x0 bootloader-esp32s3-knob-1p8.bin \
  0x8000 partitions-esp32s3-knob-1p8.bin \
  0x10000 firmware-esp32s3-knob-1p8.bin
```

For the 2.1" board, use the `elecrow-knob-2p1` files instead. On Windows, put the command on one line
without the `\`. (esptool 4.x spells it `write_flash`.)
`--erase-all` also clears the settings stored on the device.

If esptool reports "This chip is ESP32, not ESP32-S3" on the 1.8" board, turn the USB-C plug over:
one side of its socket reaches a second, helper chip. The same applies to the PlatformIO upload.

## Setup

After installing, the display shows the two setup steps:

1. Join the WiFi network `evcc-knob-XXXX` (the name is on the display) with your phone or computer.
2. The setup page usually opens by itself; otherwise open `http://192.168.4.1` in the browser.

The pages are in German. Enter:

- your WiFi network and password (the device only supports 2.4 GHz WiFi),
- the evcc address, e.g. `http://192.168.1.10:7070`,
- the loadpoint number (you can switch later on the knob),
- the evcc password or API token, if your evcc has one.

The eye button shows a password as you type it. **Verbindung testen** checks everything before
saving: the device joins your WiFi, then asks evcc, and says what's wrong (WiFi password, evcc
address, loadpoint number, evcc password). Your phone may drop off the setup network for a moment
during the test; the page continues once it's back. **Speichern** saves, and the device then joins
your WiFi and shows the energy flow. If the WiFi password was wrong, the setup
network opens again with your entries kept.

Setup opens again by itself if the device can't reach its WiFi for 3 minutes. On the 2.1" board,
holding the knob pressed for 5 seconds opens it too; holding it while powering on for 10 seconds
erases all settings.

<p align="center">
  <img src="docs/images/settings-light.png" width="300" alt="Settings page in light mode">
  <img src="docs/images/settings-dark.png" width="300" alt="Settings page in dark mode">
</p>

Once connected, the device's own address (shown in your router) has a **settings page** in evcc's
look, light or dark like your phone: how long the display stays on after a wake, the firmware
version, and "Check for updates now".

## Using it

| Where | Knob | Touch |
|---|---|---|
| Home, Energy flow, Plan | | Swipe left / right: next or previous page |
| Home | Turn: charge mode | Tap the mode: charge mode |
| Home | Press: charge limit | Tap: charge limit |
| Home | Long press: loadpoint | Long press: loadpoint |
| Mode, limit, loadpoint | Turn: choose | Tap above or below the middle: choose |
| Mode, limit, loadpoint | Press: take it | Tap the middle: take it |
| Energy flow, Plan | Press: back to Home | Tap: back to Home |

Pickers close after 3 seconds without input, without changing anything. On the 1.8" board, which has
no press, the mode picker takes the chosen mode when it closes.

## Integration

The device has a small web server on your local network, without login:

| Request | Does |
|---|---|
| `GET` or `POST /wake` | Turns the display on and keeps it on for the wake duration (default 10 minutes). Use it from a motion sensor or a home automation rule. |
| `GET` or `POST /sleep` | Turns the display off now. |
| `GET /screenshot` | The current screen as an image (BMP). |
| `POST /update` | Checks for a new release now. |

## Updates

About a minute after starting and then every 6 hours, the device asks GitHub for a newer release for
its board. If there is one, it downloads it in the background (a small notice shows the progress),
checks it against the release's SHA-256 and installs it into its second firmware slot. It restarts
once nobody has touched it for a minute. Settings are kept.

A new version has 5 minutes to reach WiFi and evcc. If it doesn't, or if it crashes, the device goes
back to the previous version and won't install that release again. A power cut during a download does
no harm: the old version keeps running.

Builds from source report the version `dev` and never update themselves.

## Privacy and security

- The device talks only to your evcc, to `pool.ntp.org` for the time (the Plan screen's clock), and,
  for updates, to GitHub (HTTPS with certificate checks).
- Settings are stored on the device. Passwords and tokens never appear in its log.
- The setup network, the settings page and the endpoints above have no password; they are meant for
  a trusted home network.

## Development

Building, tests, CI, project layout and engineering rules: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).
The full behaviour, screen by screen, is specified in
[docs/specs/evcc-knob-remote.md](docs/specs/evcc-knob-remote.md).

## Credits

- [evcc](https://github.com/evcc-io/evcc) (MIT): the energy flow icons ([@h2d2/shopicons](https://github.com/H2D2-Design/h2d2-shopicons), Apache-2.0, and evcc's battery icon), the colours, and the web pages' look.
- [andig/evcc-knob](https://github.com/andig/evcc-knob): the screens and controls this firmware follows.
- [flushbug/wallbox-knob-display](https://github.com/flushbug/wallbox-knob-display) (GPL-3.0): the project this firmware was ported from. Parts of its evcc client (login, writing mode and limit) and of its evcc state parsing are still in here.
- [tobymarks/evcc-garage-display](https://github.com/tobymarks/evcc-garage-display): the idea for the automatic updates over WiFi: check every 6 hours, install only when nobody is using the display, go back to the old version if the new one does not start properly.
- [teetotum-rs/firmware](https://github.com/teetotum-rs/firmware) (Apache-2.0): the 1.8" panel's init sequence.
- [Montserrat](https://github.com/JulietaUla/Montserrat) (SIL Open Font License 1.1).
- [LVGL](https://lvgl.io) (MIT) and [ArduinoJson](https://arduinojson.org) (MIT).

Licences of the bundled assets are in [`tools/`](tools/).

## License

Copyright (C) 2026 mheckner and contributors.

This firmware is free software under the [GNU General Public License v3.0](LICENSE), like
[flushbug/wallbox-knob-display](https://github.com/flushbug/wallbox-knob-display), which it was ported
from. You may use, change and share it; if you distribute a changed version, publish its source under
the same licence. The bundled assets keep their own licences (MIT, Apache-2.0, SIL OFL 1.1; see
[`tools/`](tools/)).
