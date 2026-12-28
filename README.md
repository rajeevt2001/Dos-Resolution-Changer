# DOS Resolution Changer (RESCHANG)

A DOS utility for switching text and graphics video modes, with a mouse-driven
text UI, VESA detection and a safe "Keep / Revert" test for every mode.

Written in Turbo C++ 3.0. Runs on real DOS PCs (8086-class and up with VGA)
and in DOSBox / DOSBox-X.

## What's new in version 2.1

- **Six custom text modes** for 4:3, 16:10 and 16:9 screens. No BIOS has them;
  RESCHANG builds them from the standard 80x25 mode, so they need a VGA card
  but no special chipset. They are marked `(custom)` in the list:

  | Command | Text | Resolution | Letters | Screen shape | Refresh |
  | --- | --- | --- | --- | --- | --- |
  | `80x23w` | 80x23 | 640x368 | 8x16 | 16:9 | 70 Hz |
  | `80x25s` | 80x25 | 640x400 | 8x16 | 16:10 | 70 Hz |
  | `80x34s` | 80x34 | 640x476 | 8x14 | 4:3 | 60 Hz |
  | `80x30s` | 80x30 | 640x480 | 8x16 | 4:3 | 60 Hz |
  | `80x28w` | 80x28 | 720x448 | 9x16 | 16:10 | 60 Hz |
  | `80x34` | 80x34 | 720x544 | 9x16 | 4:3 | 55 Hz |

  On a screen of that shape the pixels are square, or very nearly.
- **Settings are saved in place**, without emptying or recreating
  `RESCHANG.CFG`, and only when something changed.

**These modes are experimental:** so far they are tested in DOSBox-X only. All
of them keep the normal 31.5 kHz VGA line rate. `80x34` (720x544) uses a
non-standard 55 Hz refresh rate, which some monitors may not show; try it from
the menu first, where it goes back by itself after 15 seconds. Programs that
expect 25 rows lose their last two rows in `80x23w`.

## What's new in version 2.0

Version 2.0 is a full rewrite of the original key-driven program:

- **A completely new user interface.** Version 0 was a plain menu where you
  pressed 1-9, T or G to pick a mode. Version 2.0 has a windowed text UI with a
  title bar, Graphics/Text tabs, a scrolling mode list, a live preview of the
  selected mode's shape, Try/Apply buttons, a status line and a tabbed
  Settings page, all usable with the mouse or the keyboard.

- **Mode lists built from the card's own VESA BIOS.** Modes the card can't
  show are greyed out instead of failing.
- **Safe mode testing.** Every mode change shows a test screen with a 15-second
  countdown: press Enter to keep it, or Esc (or wait) to go back.
- **Try Mode (F3):** enter any mode number in hex (0-7F, or 100-3FFF for VESA).
- **Extra text modes**, including 80x30 and 80x43. Before keeping them,
  RESCHANG measures the refresh rate and checks the CRTC registers, and
  reverts if the timing looks wrong.
- **Chipset text modes** (for example Trident 132-column modes), flagged when
  they are meant for another card.
- **System info panel:** mouse driver, current mode and font, VESA version,
  adapter name and video memory.
- **Works in 40x25 too:** the menu switches to a compact layout (no preview
  box, buttons under the list), so 40-column modes are tested in the menu
  like any other text mode.
- **Mouse support** (with wheel, if the driver supports it) and full keyboard
  control.
- **Settings (F2):** hover effects, colour on/off, box-drawing vs plain ASCII,
  and a colour theme. Settings are saved in `RESCHANG.CFG` next to the EXE.
- A warning on the test screen when the video BIOS can't print DOS text in the
  chosen mode.

## Screenshots

| | |
| --- | --- |
| ![Main menu](Screenshots/Screenshot%201.png) | ![Text modes](Screenshots/Screenshot%202.png) |
| Main menu: graphics modes with preview | Text modes, including 80x30 and 80x43 |
| ![Keep or revert](Screenshots/Screenshot%203.png) | ![Display info](Screenshots/Screenshot%204.png) |
| Every mode change asks to keep or revert | Settings: adapter and VESA info |
| ![Theme settings](Screenshots/Screenshot%205.png) | ![40x25 layout](Screenshots/Screenshot%206.png) |
| Settings: theme and display options | Compact layout in 40x25 |
| ![Custom text modes](Screenshots/Screenshot%207.png) | |
| Version 2.1: the custom text modes | |

## Controls

| Key | Action |
| --- | --- |
| Arrow keys / mouse | Move through the mode list |
| Enter / double-click | Apply (test) the selected mode |
| Tab | Switch between Graphics and Text lists |
| F2 | Settings |
| F3 | Try a mode by number |
| Esc | Quit (or revert, on the test screen) |

## Running

Copy `bin/RESCHANG.EXE` to your DOS machine and run `RESCHANG`.
A mouse driver (e.g. CuteMouse) is optional.

### Command line

Set a mode straight from the prompt or a batch file, without the menu:

```
RESCHANG 80x50      text sizes: 40x25, 80x25, 80x28, 80x30, 80x43, 80x50
RESCHANG 80x30s     custom modes: 80x23w, 80x25s, 80x28w, 80x30s, 80x34, 80x34s
RESCHANG 3          any BIOS mode number in hex (0-7F)
RESCHANG 101        VESA modes (100-3FFF), checked against the VESA BIOS
RESCHANG /?         help
```

The command line skips the 15-second Keep/Revert test, but the text sizes made
by RESCHANG (all except 40x25 and 80x25) still get the refresh-rate check and
fall back to 80x25 if it fails. Exit
code: 0 = done, 1 = the card refused the mode, 2 = bad argument.

## Building

With Turbo C++ 3.0 (small memory model, the default):

```
tcc src\reschang.cpp
```

Or open `src/RESCHANG.CPP` in the TC IDE and press F9.

## Tested on

- DOSBox-X
- Real-hardware testing (486 with ISA VGA, Pentium with PCI SVGA, Intel
  integrated VGA) is in progress.

## Notes

- Testing a mode is always reversible: if the screen stays blank, just wait
  15 seconds or press Esc.
- Hi-colour (15/16/24/32-bit) VESA modes can be tested, but DOS can't print
  text in them, so you'll return to a text mode afterwards.

## License

MIT - see [LICENSE](LICENSE).
