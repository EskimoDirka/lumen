# lumen

OLED Care and picture settings for the **MSI MPG 491CQP** QD-OLED monitor on
Linux, for [Omarchy](https://omarchy.org). MSI's own Gaming Intelligence
software is Windows-only; lumen covers the OLED Care part of it.

<img src="docs/screenshot.png" alt="lumen showing OLED Care, picture, input and status settings" width="420">

An unofficial, open-source companion. Not made by or affiliated with MSI.

## What it does

- **OLED Care**: Pixel Shift (slow, normal, fast), Static Screen, Multi-Logo,
  Taskbar and Boundary Detection, and when the Panel Protect reminder appears.
- **Picture**: brightness, contrast, game mode and colour temperature.
- **Inputs**: switch input (HDMI 1, HDMI 2, DP, USB-C) and set KVM (Auto or
  Upstream). On Auto the monitor's USB follows the picture, so lumen asks
  before switching away, since it can't switch back from there.
- **Status**: pro mode and refresh rate, read-only.
- **Bar widget**: brightness on the Omarchy bar, with the OLED Care state in
  the tooltip. Click it to open lumen.
- **Command line** for scripts and agents: `lumen status --json`,
  `lumen set <setting> <value>`.

lumen only changes settings that have been written, read back and checked on
the monitor's own menu. Everything else is shown read-only: the monitor's
firmware doesn't reject bad commands, so guessing isn't safe.

## How it talks to the monitor

- **USB**, through [msigd](https://github.com/EskimoDirka/msigd), our fork
  with MPG 491CQP support (OLED Care codes, an allowlist of verified writes,
  and an udev rule that works on Arch), for OLED Care, game mode and colour
  temperature. It needs the monitor's **USB upstream cable** connected to the
  PC.
- **DDC/CI** over the display cable, through `ddcutil`, for brightness
  and contrast. (DDC/CI's colour preset doesn't round-trip on this monitor;
  lumen sets colour temperature over USB instead.)

## Install

```sh
# 1. msigd with MPG 491CQP support
git clone -b arch-package https://github.com/EskimoDirka/msigd
cd msigd/contrib/arch && makepkg -si

# 2. lumen
git clone https://github.com/EskimoDirka/lumen
cd lumen && bin/install
```

Then plug the monitor's USB upstream cable in (or replug it, so the udev
rule applies). lumen appears in the app launcher (`Super + Space`).

To add the bar widget, copy it into your shell config and restart the shell:

```sh
cp -r /usr/share/lumen/omarchy/lumen.monitor ~/.config/omarchy/plugins/
omarchy restart shell
```

## Keyboard

| Key | Action |
|---|---|
| ↑ ↓ | Brightness up or down |
| P | Next Pixel Shift speed |
| R | Read the monitor again |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo |
| ? | Show shortcuts |
| Q | Quit |

## Command line

```text
lumen status [--json]
lumen set pixel_shift slow|normal|fast
lumen set static_screen_detection|multi_logo_detection|taskbar_detection|boundary_detection on|off
lumen set protect_notice auto|usage_24h
lumen set brightness|contrast 0-100
lumen set game_mode user|fps|racing|rts|rpg|premium_color
lumen set color_preset cool|normal|warm|custom
lumen set input hdmi1|hdmi2|dp|usbc
lumen set kvm auto|upstream
lumen set auto_scan on|off
lumen skill install
```

Each command exits 0 on success and 1 with the error on stderr. `set` is
only reported done once reading the setting back gives the new value.

## Building

```sh
bin/build    # build/lumen
bin/test     # Qt Test, offscreen
bin/install  # makepkg -fsi
```

## Licence

MIT. msigd is a separate program under the GPL-2.0; lumen runs it as a
command and doesn't include its code.
