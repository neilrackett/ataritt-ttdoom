# TTDOOM

<img src="docs/titlepic.png" alt="TTDOOM title screen" width="320" />
<img src="docs/screen1.png" alt="TTDOOM screenshot" width="320" />

[STDOOM](https://github.com/indyjo/STDOOM) expanded and accelerated for Atari TT
and Falcon, by [Neil Rackett](https://neilrackett.com/atarist)

## Introduction

Welcome to TTDOOM: full screen, full colour DOOM on the Atari TT or Falcon, with an optimised 68030 rendering pipeline that enables it to run at closer to original speed at 320x240 in 256 colours.

## System requirements

- Atari TT or Falcon with at least 4MB RAM
- 5MB hard drive space

## Installation

- Download `TTDOOM.TOS` and `DOOM1.WAD` from the [releases page](https://neilrackett.com/atarist/ataritt-ttdoom).
- Copy them to your hard drive.
- Run `TTDOOM.TOS`.

## Features

- 320x240 in 256 colours
- Zoomed mode for higher performance (activate by reducing window size using = key or menu)
- Puts extra memory to work: with 8MB or more of TT-RAM (16MB for the full game's `DOOM.WAD`), or 14MB in a Falcon, the whole game is kept in memory, so there's no waiting for the disk between levels or as you play, and walls are drawn faster
- DMA sound effects
- YM-2149 music, or [MD/SideBlaster](https://neilrackett.com/atarist/md-sideblaster)'s OPL playing it as DOS Doom did on an AdLib or Sound Blaster, if your SidecarTridge Multi-device runs it
- The TT's internal speaker is switched off while you play (back on when you quit), so sound comes from the audio outputs only
- Network gameplay not supported

## Controls

| Action                | Keyboard       | Mouse                 | Joystick       | Gamepad                    |
| --------------------- | -------------- | --------------------- | -------------- | -------------------------- |
| Move forward and back | Up and down    | Move forward and back | Up and down    | D-pad or left stick        |
| Turn                  | Left and right | Move left and right   | Left and right | D-pad or right stick       |
| Strafe left and right | `,` and `.`    | Right button and move |                | Shoulders or left stick    |
| Strafe while held     | Alt            | Right button          |                | West (X)                   |
| Fire                  | Control        | Left button           | Fire           | South (A) or right trigger |
| Use, open             | Space          |                       |                | East (B)                   |
| Run                   | Shift          |                       |                | North (Y) or left trigger  |
| Weapons               | `1` to `7`     |                       |                |                            |
| Automap               | Tab            |                       |                | Select                     |
| Menu                  | Esc            |                       |                | Start                      |

The joystick goes in port 1. Gamepads work through any
[Xpad](https://github.com/neilrackett/atarist-xpad) provider, such as COMpad,
MD/SideBlaster (formerly MD/Sidepad) or a Jaguar pad in a Falcon's enhanced
port; the left stick strafes on an analogue pad. In the menus the d-pad
moves, south selects and east goes back. Pad buttons follow your key
bindings, so redefining a key in `doomrc.cfg` moves its button too. Start
TTDOOM with `-noxpad` to ignore any provider.

## Detail levels

F5 steps through six detail levels, from best-looking to fastest, and then
back to high. The Options menu shows the current level, and it's saved in
`doomrc.cfg` with your other settings.

| Level                              | What changes                                                                     | Speed   |
| ---------------------------------- | -------------------------------------------------------------------------------- | ------- |
| High detail                        | Every pixel drawn                                                                | Slowest |
| Low detail                         | The 3D view in pixels two wide                                                   | Default |
| Low detail, plain floors           | Floors and ceilings in one colour each, still darkening with distance            |         |
| Potato detail                      | Pixels four wide                                                                 |         |
| Potato detail, plain floors        | Pixels four wide, with plain floors                                              |         |
| Potato detail, flat floors and sky | Floors, ceilings and sky in one flat colour each, and distant decorations hidden | Fastest |

To skip the melt between screens, set `screen_melt` to 0 in `doomrc.cfg`.

## Options

Rename `TTDOOM.TOS` to `TTDOOM.TTP` and the desktop asks for parameters when you start it:

| Parameter | What it does                                                                         |
| --------- | ------------------------------------------------------------------------------------ |
| `-text`   | Shows Doom's start-up text while it loads, in place of the logo, to see what goes on |
| `-noxpad` | Ignores any gamepad provider                                                         |

There's no logo with `-timedemo`, `-warp`, `-skill` and the like either.

## Compiling

The easiest way to compile TTDOOM is to use [`atarist-toolkit-docker`](https://github.com/sidecartridge/atarist-toolkit-docker).

```bash
git submodule update --init src/atarist-sfp004 lib/xpad
stcmd make
```

`stcmd make ttdoom LINES=200` builds `dist/200/TTDOOM.TOS`, which draws
320x200 as DOS did instead of 320x240 and is about 12% faster.

## Benchmark

- Rename `TTDOOM.TOS` to `TTDOOM.TTP`
- On start, enter parameters: `-timedemo demo3 -nosound`
- The demo plays. When it's finished, a message says:
  Error: timed 2134 gametics in x realtics
- x is the time elapsed in 1/35th of a second. Calculate FPS: 35\*2134/x

## Atari ST

This project also includes some of my abandoned STDOOM experiments, with various optimisations to nudge it closer to being playable on an ST, including:

- Runs in the best screen mode your machine and monitor have, whatever the desktop is in: 16 colours on an ST, STE or Mega STE, 256 on a TT or Falcon, and black and white on a monochrome monitor (but not a TT's)
- Uses TT-RAM or Alt-RAM if you have any, and keeps the whole game in memory if there's room for it
- Auto switch to 16MHz+cache on Atari Mega STE
- Support for SFP-004 memory mapped FPU if you've installed a 68881 or 68882 FPU
- Fixed low detail graphics mode, and the same F5 detail levels as TTDOOM (potato detail with flat floors and sky draws a frame in two thirds of low detail's time)

They help a little, but If you really want to run DOOM on an ST, download [MD/DOOM](https://neilrackett.com/atarist/md-doom) for your SidecarT instead.

## Licences

Controller input via Xpad, Copyright (c) 2026 Neil Rackett,
BSD-2-Clause. See [its licence](https://github.com/neilrackett/atarist-xpad/blob/v1.1.12/LICENSE).

OPL music: the voices from [Chocolate Doom](https://github.com/chocolate-doom/chocolate-doom)'s
`i_oplmusic.c`, Copyright (C) 2005-2014 Simon Howard, GPL-2.0-or-later.
`adlib.h` and `blaster.h`, Copyright (c) 2026 Neil Rackett, BSD-2-Clause
(the licence is in each).
