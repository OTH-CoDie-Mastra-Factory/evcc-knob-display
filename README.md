# evcc-knob-display

Firmware for an ESP32-S3 rotary knob display that shows and controls [evcc](https://evcc.io).

## Goal

Firmware for an ESP32-S3 rotary knob display that shows evcc status (charge
power, mode, state of charge) and lets you change the charge mode by turning
the knob.

## Status

Porting in progress. An existing codebase is being ported to the ESP32-S3
knob display with Mastra Factory. Target board, framework and source project
are still to be decided.

Work is tracked as GitHub issues with the label `evcc-knob-display`. Every
change arrives as a pull request for human review.

## Planned structure

Logic (evcc API parsing, state, formatting) is kept separate from the
hardware layer (display, encoder, WiFi), so the logic can be unit tested on
the host without any hardware attached.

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
