---
name: lumen
description: Read and change settings on an MSI MPG 491CQP QD-OLED monitor on Linux with the lumen CLI. Use for OLED Care (pixel shift, static screen, logo, taskbar and boundary detection, panel protect reminder), brightness, contrast, game mode or colour temperature questions and changes.
---

# lumen

`lumen` talks to the MSI MPG 491CQP through msigd (the monitor's USB control
channel) and ddcutil (DDC/CI). Every command below needs no display, exits 0
on success and 1 with the error on stderr, and prints JSON with `--json`.

- `lumen status --json`: `state` (`online`, `unplugged`, `permission`,
  `missing`, `error`), `picture` (whether DDC/CI answers), `values` (every
  setting by name), and `writable` (the ones lumen may change).
- `lumen set <setting> <value> --json`, confirmed by reading it back:
  `pixel_shift slow|normal|fast`, `static_screen_detection on|off`,
  `multi_logo_detection on|off`, `taskbar_detection on|off`,
  `boundary_detection on|off`, `protect_notice auto|usage_24h`,
  `brightness 0-100`, `contrast 0-100`,
  `game_mode user|fps|racing|rts|rpg|premium_color` (each mode brings its own
  brightness), `color_preset cool|normal|warm|custom` (colour temperature).

  `input hdmi1|hdmi2|dp|usbc`, `kvm auto|upstream`, `auto_scan on|off`
  (on: when the input goes dark the monitor moves to another input with a
  signal, and wakes for it).

With `kvm` on `auto`, switching `input` hands the monitor's USB (lumen's
channel included) to the device on that input: lumen can't switch back, and
`set` reports failure because the read-back can't reach the monitor. Ask the
user before switching input on auto. `pro_mode` and `frequency` are
read-only; never set `kvm` to `type_c`.

Don't send msigd write commands for anything else by hand: the monitor's
firmware doesn't reject bad commands, and the `00;4x` codes are probably
Panel Protect, which starts a refresh cycle.
