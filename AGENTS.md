# TTDOOM / STDOOM — project context for agents

## What this is

STDOOM is a port of Linux Doom to the Atari ST. From one source tree this repo
builds **TTDOOM** (TT and Falcon, 320x240 in 256 colours) and **STDOOM**
(68000: 320x200 on any of them, in 16 colours on an ST).

The game sources are in `src/`, built by the root `Makefile` (the only one):
`make` builds `dist/STDOOM.TOS` (68000) and `dist/TTDOOM.TOS` (TT/Falcon,
320x240x256, 68030, `-DTTDOOM -DSCREENHEIGHT=240`; see "TTDOOM" below).
Objects go in `build/`, programs in `dist/` (which also holds the WADs; `make
clean` leaves them). Run on the host, the Makefile runs the build in
atarist-toolkit-docker via `stcmd`.

## Machine set-up (both programs)

- **Mega STE:** `I_Init` switches a Mega STE to 16 MHz + cache
  (`atari_checkcpu.c`; not with `-nomste16`), and `I_Quit`/`I_Error` put
  it back. The register (`$FFFF8E21`) takes the canonical MSTE_CC values
  `$FF`/`$FE`/`$F4` (cache = bit 0): naive `$01`/`$03` writes corrupt the
  must-be-set upper bits and destabilise the machine.
- **TT speaker:** `I_Init` turns a TT's internal speaker off (PSG port A,
  register 14, bit 6 set; `atari_tt_speaker_off`), and `I_Quit`/`I_Error`
  turn it on again if it was on. Through the XBIOS (`Ongibit(0x40)`,
  `Offgibit(0xbf)`), which masks interrupts round the read-modify-write:
  TOS's floppy VBL changes the drive bits of the same register. `Ongibit`
  ORs and `Offgibit` ANDs, whatever MiNTLib calls their arguments. TOS
  3.06 boots with it on (`$A7`); under Hatari `info ym` shows `$E7` in
  the game, `$A7` after it (Hatari doesn't emulate the speaker). Other
  machines are left alone: sources disagree on what the Falcon's bit 6
  drives (its speaker, or a monitor-jack output), and it is untested.
- **Supervisor mode:** both programs run the game loop in supervisor mode
  (`I_Init` enters it and stays), so code that may run there must ask
  before calling `Super()` (`SUP_INQUIRE`): `Super(0L)` and `Super(ssp)`
  from supervisor mode crash (2 bombs).
- **Screen mode:** `atari_vmode.c` picks it, saves the desktop's mode and
  colours and puts them back, for both programs. `atari_vmode_supported()`,
  first thing in `main`, looks at the machine (`_MCH`) and its monitor, not
  at the mode the desktop is in; the picture is on ST-RAM pages of its own,
  reserved before the zone. TTDOOM's modes are under "TTDOOM" below.
  STDOOM's (since 2026-12-27; it ran in the desktop's until then, ST Medium
  in 4 colours included):

  | Machine            | Colour monitor or TV                               | Monochrome           |
  | ------------------ | -------------------------------------------------- | -------------------- |
  | ST, STE, Mega STE  | ST Low, 16 colours                                 | ST High              |
  | TT                 | TT Low, 256 colours, the 200 lines in the middle   | none: a message      |
  | Falcon             | 256 colours: VGA as the TT, RGB and TV 320x200     | ST High              |

  - It converts onto the one page on show, where TTDOOM flips two.
  - In ST High nothing but black and white is ever set: a Falcon shows
    colours 0 and 1 as they are, where an ST only looks at which way round
    they are, and Doom's own colour 1 there is a dark grey.
- **Memory:** both programs load into TT-RAM or Alt-RAM where there is any
  and take Doom's zone and screens from it (program header flags 7, the
  linker's default). Only the display pages (`atari_vmode.c`) and the DMA
  sound buffers (`i_sound.c`) ask for ST-RAM (`atari_alloc_st_ram`), through
  `Mxalloc`, which GEMDOS before 0.19 hasn't got: those machines have nothing
  but ST-RAM.
  With more than 4 MB free they use it: see "More memory" below.
- **Start-up logo:** all of the loading is under the animated nr_ logo
  (`nr_logo.c`, `.h`: the same two files in all of Neil's games, so never
  changed here), at least three seconds of it, in the game's own mode, set
  before the zone is allocated (`I_StartLogo` in `D_DoomMain`), until the
  first picture is drawn (`first_palette`, `i_video.c`).
  - Doom's start-up text goes nowhere meanwhile: `I_HideText` points `stdout`
    and `stderr` at a stream that writes nothing. So print with those, never
    with `Cconws`, which would write into the picture. The text stays hidden
    in the game; `I_Error` calls `I_ShowText` first, which gives the
    desktop's screen back to print on, once the logo has had its three
    seconds. Anything else a player must read or answer needs that too, as a
    modified game's banner does.
  - `-text` shows the text, and no logo. So do the options for testing and
    timing and those that start in a level (`D_TextWanted`), and every
    benchmark build.
  - TOS's VBL plays the logo, so the sound's handler, which replaces it, and
    the keyboard's are installed only once the logo is down
    (`I_SoundSuspendVbl` counts). Without that `nr_logo_finish()` waits for
    ever.

## Build commands

```bash
# All commands run from repo root

# The game (root Makefile; runs in atarist-toolkit-docker via stcmd)
make                  # dist/STDOOM.TOS + dist/TTDOOM.TOS
make stdoom           # dist/STDOOM.TOS
make ttdoom           # dist/TTDOOM.TOS
make ttdoom TOOLCHAIN=mintelf  # dist/mintelf/TTDOOM.TOS, built with gcc 13
make ttdoom TOOLCHAIN=mintelf LTO=1  # dist/mintelf-lto/TTDOOM.TOS
make ttdoom LINES=200 # dist/200/TTDOOM.TOS: 320x200 as DOS drew it, faster
LINES=200 tools/bench/pgo.sh --dist  # dist/mintelf-lto-pgo-200, tools/pgo/profile-200
tools/bench/pgo.sh LABEL       # gcc 13 + LTO + PGO, tmp/bench/bin/LABEL.TOS
tools/bench/pgo.sh --dist      # the same from this tree: dist/mintelf-lto-pgo/TTDOOM.TOS
make clean            # build/ and those programs (the WADs in dist/ stay)
# (after an edit only what it touches is compiled: gcc lists each object's
# headers in a .d file beside it. A change to the Makefile, or to the profile
# PROFILE= names, compiles everything.)

# TTDOOM benchmarks (Hatari, see "Testing in Hatari"): baseline vs working tree
tools/bench/mkbuild.sh base @HEAD && tools/bench/mkbuild.sh cur
tools/bench/run.sh base low; tools/bench/run.sh cur low
tools/bench/fuzz.sh base && tools/bench/fuzz.sh cur base   # game logic the same?
RCHECK=1 tools/bench/mkbuild.sh rc && tools/bench/rcheck.sh rc  # pixels the same?
```

## Release

`.github/workflows/release.yml`: every push to `main` (except prose
and `docs/` only) builds `dist/STDOOM.TOS` (`stcmd make
stdoom`, gcc 4.6.4) and TTDOOM with gcc 13, LTO and PGO (`stcmd make
ttdoom TOOLCHAIN=mintelf LTO=1 PGO=use PROFILE=tools/pgo/profile`,
`dist/mintelf-lto-pgo/TTDOOM.TOS`), moves the lightweight
`latest` tag onto the commit through the API, and replaces those two on the
hand-written `latest` release with `gh release upload --clobber`: no title
or notes change, and no other asset is added or touched. No version
tags yet.

**The profile is in git** (`tools/pgo/profile`, 62 `.gcda` files, 67K):
recording one needs Hatari, a TOS image and the WAD, which the workflow
doesn't have. `tools/bench/pgo.sh --dist` records it (demos 1 and 2 in
full, low and high, and three of F5's faster levels) and leaves it there; `PROFILE=` copies it beside the
objects, where gcc looks. A build from it is `pgo.sh --dist`'s own
program but for the two bytes of padding after the relocation table,
which differ from link to link. A function whose code has changed since
the recording is compiled without its profile (`-Wno-coverage-mismatch`),
so **record it again after changing hot code, and commit it with that
code**: PGO is worth 4-5% on a real TT, 3-4% under Hatari.
`tools/pgo/profile-200` is the same for the 200-line build
(`LINES=200 pgo.sh --dist`, `PROFILE=tools/pgo/profile-200`), which the
workflow doesn't build.

The toolkit image is `neilrackett/atarist-toolkit-docker-x86_64:mintelf`
(`DOCKER_ACCOUNT` and the installer's tag argument), until upstream's has
gcc 13: upstream's published image plus gcc 13 as the toolkit's `mintelf`
branch installs it (`tools/toolkit/Dockerfile`, which says how to rebuild
and push it). Not built from the toolkit's own Dockerfile, which no longer
builds (vasm and vlink have left `sun.hasenbraten.de`). Checked when made:
its gcc 4.6.4 builds of both programs are byte-identical to upstream's
image's, and its gcc 13 + LTO TTDOOM to the arm64 image's.

## Xpad (gamepads)

Anything that reads or publishes Xpad: read
`lib/xpad/.claude/skills/xpad/SKILL.md` first.

- `lib/xpad` is the atarist-xpad submodule, pinned to a release tag; only
  its consumer half (`xpad.c`) is built, into both programs. The README
  carries the licence line, linking to the licence at the pinned tag: keep
  that link's tag in step when the submodule moves.
- `src/i_xpad.c` finds the provider in `I_Init` (user mode, before
  `Super`; `-noxpad` skips it) and polls the first connected pad from
  `I_StartTic`. Button changes become key events through Doom's own
  bindings (`key_fire` etc.), the reverse of Xpad's keyboard driver; in the
  menus the d-pad is the arrows, south Enter (`y` to a question), east
  Backspace (`n`). A button releases the key it pressed even if the menu
  changed meanwhile, and a button held across a menu change presses
  nothing. `I_XpadMove` (called from `G_BuildTiccmd`) adds analogue
  movement; in play the d-pad bits a provider folds from a deflected left
  stick are ignored, so the stick strafes rather than turns.
- STDOOM reads the IKBD itself (the `$118` handler), so providers' joyvec /
  mouse injection, XPADEMU and the joystick/keyboard example drivers can't
  reach it; joystick 1 packets (`$FF`) go to `I_XpadJoystick` and merge in
  as a one-button pad.
- Doom doesn't run `I_StartTic` during a screen melt, so a pad tap shorter
  than a melt is missed (keyboard presses are buffered and aren't).
- Testing: a throwaway provider that publishes one analogue pad and prints
  its buffers' addresses, then Hatari's `w l <addr> <buttons>` (and `w` for
  the stick bytes at +4..+7) through the command FIFO drives it.

## OPL music (MD/SideBlaster)

With MD/SideBlaster on the cartridge port, both programs play the
music as DOS Doom did on an AdLib or Sound Blaster: the MUS lumps on an
OPL2, with the instruments in the WAD's `GENMIDI` lump. Without it,
the YM player (`atari_ym.c`) plays, as before.

- `src/atari_opl.c` is Chocolate Doom's `i_oplmusic.c` (GPL-2.0-or-later),
  driven by the MUS events themselves rather than through MIDI. It
  keeps DMX's behaviour as Doom 1.9 used it: nine voices, double-voice
  instruments taking two, and the voice of the highest channel playing
  taken when none is free. Pausing keys off all but the drums. Dropped:
  the OPL3, which would be stereo that this mono mix can't carry, and
  the crash emulation of older versions.
- `src/adlib.h` and `src/blaster.h` are md-sidepad's
  (`target/atarist/blaster/src`), BSD-2-Clause, copied unchanged. Change
  them there and copy them again, never here.
- **Found** in `I_Init` (`oplmusic_detect`), before `Super`: `adlib_init`
  reads the cookie jar through `Supexec`. **Opened** in `I_InitMusic` only
  if the DMA's effects are running (`sndbuffers`) and the WAD has
  `GENMIDI`. Its sound comes back through the effects' DMA, so without the
  DMA the YM plays.
- **Output:** `ADLIB_OUT_MIX` at 12,517 Hz, mono signed bytes.
  `I_UpdateSound` takes a buffer's 256 frames with `adlib_read` and writes
  them into the mix first, and the effects add to that. The music counts
  as an active channel, so the zero-buffer shortcut is never taken while
  the OPL is open.
  - **Volume:** a byte times `volume/16` (`music_word`), twice the
    effects' `volume/32`, because the OPL's mix leaves itself headroom:
    Doom's music peaked at about 82 of 128 in EmuMD. With both at 8, the
    music is about 6 dB under a fight's effects (12 dB at `volume/32`).
    At 15 it peaks near 77. Nothing limits the mix: as before, loud
    effects together can wrap a byte.
- **Timing:** the sound VBL calls `oplmusic_update`. Time is counted in
  1/1400 s: `_hz_200` gives 7 a tick, a MUS tick (140 Hz) is 10. The
  events due since the last VBL go out with `adlib_delay_us` between
  them, and every unit is passed on whether a song plays or not, so the
  OPL's clock stays with the ST's. MD/SideBlaster plays each write about
  143 ms after the VBL that queued it, at its exact time.
- **Commands from the game** are the YM player's: `I_PlaySong` and the
  rest write `ymmusic_*_cmd` (`atari_ym.h`) whichever plays, and the
  OPL's VBL takes them through the same begin/end counter pair. PLAY
  clear is a pause (all but the drums keyed off, the place kept) unless
  STOP is set or the song changed.
- **Needs MD/SideBlaster's ETV hook mode, the default.** The sound VBL
  replaces `$70` without chaining, so in VBL mode (`H` in its terminal)
  the resident's hook never runs: no music, and no pad either.
- **Closing:** `I_ShutdownSound` closes it, because `I_Error` doesn't
  call `I_ShutdownMusic`. A program that ends without closing is closed
  by the resident anyway.
- **CPU cost, counted, not measured:** `oplmusic_mix`'s asm loop is 44
  cycles a frame on a 68000, about 11,300 a VBL (7% of an 8 MHz ST; gcc
  4.6's C loop was 74 a frame), plus the resident's copy into RAM (about
  1.2%, per md-sidepad). `Delay` and `FrequencyForVoice` divide unsigned,
  so the 68000 makes one library call rather than libgcc's signed divide
  and modulo.
- **Tested** on 2026-12-16, in EmuMD:
  - TTDOOM (gcc 13 + LTO) on a TT with TOS 3.06, its title music and
    demo 1's E1M5;
  - STDOOM on an STE with TOS 1.62, its title music.

  In plain Hatari, TTDOOM still plays the YM. Not yet run on hardware.
- **Testing in EmuMD:** from md-sidepad, put the program and the WAD in a
  folder and run:

  ```bash
  emu/emumd/tools/mdfw run --headless --no-user-config --frames 3000 \
      --tos $TOS/tos306uk.img --machine tt --harddrive DIR --record X.avi \
      -O pads=$PWD/emu/pads.txt -- --mmu off --monitor vga --memsize 2 \
      --ttram 4 --addr24 off --fast-forward off --conout 2 \
      --auto 'C:\TTDOOM.TOS' --alert-level fatal
  ```

  The pads let the terminal's countdown go to the desktop. Keep
  fast-forward off: the OPL renders on a host thread that a
  fast-forwarded ST outruns. A `DOOMRC.CFG` in DIR with `sfx_volume 0`
  records the music alone. The title holds for about 12 s with D_INTRO
  played once, so silence before demo 1 is Doom's, not a fault.

## TTDOOM (TT / Falcon) — notes

- **Target:** a TT030 with 2 MB ST-RAM and 16 MB TT-RAM (Neil's, which had
  4 MB until December 2026: the figures from before then are for that).
  Program (~850K), `screens[0..3]`, the zone and the WAD all land in TT-RAM
  there (the start-up line says `Fast RAM allocated`); ST-RAM holds the
  display pages and the DMA sound buffers. TTDOOM also runs on a Falcon and
  a 4 MB TT.
- **Exactness:** the renderer may differ from id's by sub-texel amounts (a
  visual check: `tools/bench/shots.py`); never fewer pixels or features.
  Game logic must stay exact: demos 1-3 must give the same BENCH STATE hash
  (`tools/bench`). C2P and mixer changes are checked bit for bit.
- **Build:** the `ttdoom` target in the root `Makefile` (`build/*.tt.o`,
  `-m68020-60 -msoft-float -fomit-frame-pointer -DTTDOOM -DSCREENHEIGHT=240`;
  no `-mtune=68030`, whose 64-bit multiplies for constant divides a 68060
  traps, and which timed no faster on a 68030), linked with the 68000
  C library and libgcc (see "TTDOOM links the 68000 C library" below).
- **Mode:** `atari_vmode.c` (after atarist-stdl's `responsive.c`): TT Low via
  `Setscreen(..,7)` (C2P writes each line to two scanlines); Falcon
  `VsetScreen(..,3,BPS8|COL40|VGA|VERTFLAG)` on VGA, or `BPS8|COL40|PAL|OVERSCAN`
  (384 wide, picture 32 in) on RGB/TV. Restores the desktop mode + palette.
  The palette is blacked out after the mode change (the desktop's colour 0
  would show the cleared screen white until Doom's first frame), and the
  C2P's palette grid diagnostic is drawn only with `-devparm`.
- **STDOOM's 16 colours** (2027-01-01) are PLAYPAL entries (`subset_lorez`),
  so the damage, pickup and suit palettes change them as they do Doom's 256.
  `mix_weights_lorez` has a table for an ST and one for an STE (chosen by
  `atari_vmode_ste()`): both cut a colour's low bits off, so the same entry
  is another colour on each. 238 (55,35,19) is a dark brown on an STE and
  olive (36,36,0) on an ST. Upstream's set leaned on 79, which turns olive
  on both, and 159, which does on an STE: one or both were in 48 of the 82
  dark colours, hence the green tint.
  `palette-opt/mix16.c` prints the tables; its own readme says how to change
  a colour. Judge a change by eye as well as by numbers: a mix of red and
  green dots averages to a perfect brown, and looks like red and green dots.
- **Memory (4 MB):** `I_ZoneBase` (both programs) reserves the ST-RAM display
  pages first (`atari_vmode_reserve`) and then caps the zone at what is free
  less `ZONE_SPARE` (128K for the WAD directory and stdio); with more than
  2.5 MB free see "More memory". Under `ZONE_MIN` (1536K, where the
  first level no longer loads; demo1 and demo3 play in 1664K) it says there
  isn't enough memory. STDOOM's zone is the full 2.5 MB on a 4 MB ST, STE or
  Mega STE and 2.33 MB on a 4 MB TT. A zone of ~2.1 MB runs the shareware
  E1 tour and timedemo once the sounds missing from the WAD share one
  pistol copy (`I_InitSound`: they used to cost 53 copies, 300K, for good).
  Measured under Hatari on 4 MB TT (ST-RAM only) and Falcon (VGA, RGB).
- **240 lines, DOS proportions:** `SCREENHEIGHT` is compile-time. 320x200
  was shown on 4:3 (DOS, ST), so TTDOOM's square-pixel 240 lines stand for
  those 200: 320x200 art (pages, menus, WI, finale) is drawn with `v_page` set
  and stretched (screen row d = page row d*200/240, `v_video.c`), and the 3D
  view's vertical scale is `YASPECT()` (x6/5, `doomdef.h`) of the horizontal -
  walls, plane row distances, sprites, weapon, sky - with lighting on the
  unstretched scale (`LIGHT_INDEX` in `r_segs.c` divides the wall scale
  back down, exact for the scales Doom produces). `BASEYCENTER` and
  `skytexturemid` are id's 100 again.
  Status-bar Y positions use `ST_YOFS()`. At 200 all of this reduces to the
  original code (ST renderer verified identical by disassembly).
- **200 lines (`make ttdoom LINES=200`):** the same program with
  `SCREENHEIGHT=200` draws 320x200 as DOS did (id's renderer, art and
  status bar, nothing stretched) on the same 240-line picture, as DOS's
  200 lines filled a 4:3 screen. The C2P spreads the rows in fives: 12 TT
  Low scanlines a five (2, 3, 2, 3, 2), or 6 Falcon lines (1, 1, 2, 1, 1)
  (`c2p8_rows`, `C2P8_FIVES`). A box goes as five boxes, one for each row
  of a five, their rows five apart in the source and a five's scanlines
  apart on the page: `c2p8_box1`/`c2p8_pairbox1` with that as the pitch
  for one line a row, `c2p8_box2s`/`c2p8_pairbox2s` and
  `c2p8_box3s`/`c2p8_pairbox3s` (the row step a seventh argument) for two
  and three. A third line is stored 316 bytes past `a2` (TT Low's 320-byte
  lines), so their frame is 336 bytes (the first group's stores of
  nothing); `c2p8_pairbox3s` spreads its 12 stores a few instructions apart
  (15.2 -> 13.9 ms at 16 MHz), and `c2p8_box3s`'s row end spills past 240
  bytes, so only its group loop is checked. A sixth fewer rows to draw and
  convert: under Hatari at 16 MHz (`CLOCK=16`), gcc 13 + LTO + PGO, moved
  onto a long, size 10, low detail, whole demos, `-timedemo demo3
  -nosound` (the README's benchmark) 7.16 -> 8.08 fps, with sound 7.02 ->
  7.91, demo1 7.09 -> 8.00, demo2 7.25 -> 8.22 (with the `$1111` caches
  6.53 -> 7.35); a 600-tic frame (demo3, `$1111`) 172.8 -> 152.5 ms, its
  C2P 42.5 -> 36.2; real play at full speed (`$1111`) 3.18 -> 3.62 fps
  (demo3), 4.11 -> 4.73 (demo1). The look is DOS's: rows 2 or 3 scanlines tall
  (at 240 the 3D view's are 2 and the art's 2 or 4) and the status bar
  DOS's 32/200 of the height. Its own folders (`build/200`, `dist/200`)
  and profile (`tools/pgo/profile-200`). Demo hashes and fuzz streams are
  the 240-line build's; `-c2ptest` checks the new boxes against
  `c2p8_box1`, and `pagecheck.py` every scanline. On a Falcon (2026-12-08,
  TOS 4.04, VGA, gcc 13 + LTO + PGO) demo3 ran 180.2 ms a frame in low
  detail and 142.3 in potato, every line of its pages the right row.
- **Double buffering:** `atari_vmode.c` allocates two ST-RAM pages;
  `I_FinishUpdate` draws into `atari_vmode_draw_page()` and flips with
  `atari_vmode_show_page()` (writes `$FF8201/03`, latched at the next frame).
  Drawing into a page waits until 2 VBLs (`_frclock`) after the flip that hid
  it. The status bar's dirty box is the union of this frame's and the last
  (each page last took the bar two frames ago).
- **C2P:** a merge C2P (`C2P8_MERGE_FN` in `atari_c2p.c`): five register
  exchange passes per 16 pixels and long writes, instantiated per scanline
  stride (320/384) and copy count (lines doubled on TT, zoom repeats), so a
  zoomed line is converted once. ~2.5x (TT) / ~4x (Falcon) faster than the
  old `movep` version under Hatari; bit-identical output.
- **Box C2P (unzoomed):** `c2p8_box1`/`c2p8_box2` (one or two scanlines a
  row, top-level asm after STDL's SDL2 add-on): a box of rows is one call.
  The 68030 holds one write to ST-RAM while it works on and a second waits,
  so each group's planes are parked in a3-a6 and stored among the next
  group's merges; a row's last group is stored during the next row's
  first. Each loop must fit the 256-byte instruction cache at any
  alignment, at most 240 bytes: the TTDOOM link checks it with `nm`
  (`CACHE_CHECK`). Under Hatari +3-5% on the TT, +2-3% on the Falcon;
  every page of a timedemo identical to the per-row loops' (TT, Falcon VGA
  and RGB, sizes 9 and 10).
- **Pair C2P (low detail):** in low detail the 3D view is in pixel pairs,
  so `c2p8_pairbox1/2` gather a group's 8 distinct pixels into two
  registers (a with c's odd bytes, b with d's), transpose them with four
  exchanges and double each bit by exchanging a register with a copy of
  itself: 56 instructions a group against 74. Used for the view's rows
  outside the dirty box (`c2p8_view_rows`, `c2p_view_8bpp`) when
  `c2p8_pairs()` (low detail, in play, no menu or automap). The
  exchanges' roles were found by simulating the instructions against a
  reference conversion; checked with `-c2ptest` and by decoding pages of
  timedemos (`pagecheck.py`). TT low 25 -> 20 ms (+2 ms for HUD rows).
- **Column loop (68020+, `__M68020__`, the ISA macro; a `-mtune` changes
  which `__mc680x0__` are defined):** vanilla's 16.16 step in four
  instructions a pixel. `pos` keeps the fraction in the high word and the
  7-bit texel row in the low word, which indexes the column directly;
  `addx.l` steps both, the fraction's carry reaching the row through X on
  the next pixel. X starts as the first step's carry (set with `move.w
  ..,ccr`, which also sets Z for an even count) with the fraction a step
  on, so every row is exactly vanilla's `(frac>>16)&127` (the 68000 loop
  keeps 8.8). The row step is taken mod 128 so the low word never carries.
- **Span loop:** after Aki Laukkanen's span for ADoom: u and v in two
  registers with the fractions crossed over (u = v fraction : u texel, v =
  u fraction : v texel*64), so two `addx.l` chain one X flag; `or.w`/`and.w`
  with `$ffc0`/`$f03f` build the index as `$f000 + v*64 + u` (the flat
  + `$1000`). 7.5 instructions a pixel against 10.5, 16 fraction bits
  against 9; a texel wrap carries into the other fraction's lowest bit
  (1/65536 of a texel). Spans 20.5 -> 15 ms low, 36 -> 28 high.
  STDOOM's 68000 runs the same loop (2026-12-08), storing the byte
  colormap's colour once, twice or four times (it has no scaled index).
  It replaced upstream STDOOM's packed 6.9 loop in high detail (about 194
  cycles a pixel: gcc made its rotate a shift by 26) and id's in low and
  potato (172 a texel in low), against about 65 and 77 now. demo3 on an 8 MHz
  STE at size 5: high 1066 -> 962 ms a frame, low 800 -> 766, potato 673
  -> 656. Against id's exact loop: 0-4 pixels a frame differ (the wrap
  carry), none in low detail; the packed loop differed in 175-501.
- **Batched walls and flats (`colrec_t`, `spanrec_t`, `r_draw.h`):** the
  seg loop only notes each wall tier (`segtiers`); `R_DrawSegTiers` then
  fetches the columns and sets up column records (`R_SetupColumn`), and
  `R_DrawColumns` draws them. `R_MakeSpans` notes spans (`R_StageSpan`) and
  `R_MapStagedSpans` sets up and draws a visplane's. Each of those loops
  mostly fits the 68030's 256-byte instruction cache, where the seg loop,
  `R_GetColumn` chain and drawer in turn missed a third of the time.
  Sprites are batched the same way; the sky and masked segs still draw a
  column at a time (`R_DrawColumn` = set-up + draw of one record). In a big
  zone walls are drawn from strips instead (`R_DrawStripTiersAt`): see
  "More memory".
- **Texture columns:** `R_GetColumn` is inline (`r_data.h`): a cached lump
  or composite is returned directly; `W_CacheLumpNum`/`Z_ChangeTag2` only
  on a miss. That was 3.4 ms a frame of call chains.
- **Fuzz:** asm on a 68020+, five instructions a pixel (seven low), from
  `fuzzoffsetx`, `fuzzoffset` repeated so a column never wraps the table.
  Same pixels as the C loops.
- **FixedMul:** on a 68020 to 68040 (`_CPU` cookie, `M_InitFixed` in
  `main`) it is one 64-bit `muls.l`, bit-identical to the 68000's split
  multiply (checked for 50 million products on the host and a million on
  an emulated 68030). The 68060 lacks the 64-bit form and keeps the split.
  TTDOOM is also built with `-fomit-frame-pointer`. Together +6-8% under
  Hatari.
- **The other fixed-point helpers (`m_fixed.h`, `FIXEDMUL_MULS64`):**
  `FixedDiv` is an inline 64/32 `divs.l` behind the 68000 version's guard.
  It equals the 68000's bit-by-bit division wherever that one works (|a| <
  2^29, |b| < 2^30; 181 million pairs on the host); above that the old
  shifts overflow (and can loop for ever) and `divs.l` agrees with id's
  DOS `idiv`. `FixedScale32` is `FixedMul` (identical for |b| < 65536: all
  callers pass sines, cosines or `FRICTION`; 200 million products), and
  `FixedMulShort` a plain product. `FixedScale` is `FixedMul(a, b<<1)`: the
  68000 version drops a's fraction (`+ neg ? 0xffff : 0` precedence), so
  sprites move by up to a unit. `SlopeDiv` and the byte swaps (`m_swap.h`)
  are inline too. 5.6 ms a frame of calls.
- **Low detail (F5):** works in both binaries. `R_DrawColumnLow` shares
  `R_DrawColumn`'s asm (each pixel written twice); id's versions doubled the
  global `dc_x` (breaking the sprite loop) and `R_DrawSpanLow` counted after
  doubling (drew twice the span). Fuzz/translated columns have `Low`
  versions; `R_DrawVisSprite` takes `transcolfunc` (id's hard-coded
  `R_DrawTranslatedColumn` drew player colours at an undoubled x, which also
  broke the pair C2P's pairs). Width checks outside the renderer use
  `scaledviewwidth`. F5 now steps on past low, to potato detail and
  untextured floors: see "Detail levels" below.
- **Word colormaps (TTDOOM, `WORD_COLORMAPS`):** on a 68020+ the low-detail
  column and span loops store each pixel pair with one `move.w` from
  `colormaps_w` (`R_InitColormaps`: every light table with each colour in
  both bytes, 17K), found from the byte table's offset in `colormaps`.
  Bit-identical: every low column and span of a timedemo checked against
  the high-detail loop. +3-4% in low detail under Hatari. The 68000 keeps
  its byte stores (it has no scaled index).
- **Shrunk views (sizes 6-9, TTDOOM):** `c2p_view_8bpp` converts the view
  rect and what `playdirtybox` says changed, not the static border. Anything
  drawn above the status bar outside the view must reach `V_MarkRect`: the
  HUD message's erase (`HUlib_eraseTextLine`) marks its rows for this.
- **Sound mixer (68020+):** each channel in asm (seven instructions a
  sample, the position stepped by `add.w`/`addx.l`, a sound's last sample
  worked out up front), mixed into `mixacc` in TT-RAM and copied to the
  ST-RAM DMA buffer with long stores: no read-modify-write of ST-RAM per
  channel and sample. Same samples as the C mixer (`-mixtest`). The DMA
  runaway check's bound was `sizeof(sndbuffers)`, a pointer's 4 bytes, so
  every VBL restarted the DMA and mixed a buffer: 60 a second on a TT for
  49 played, a fifth of every sound cut. 2.9 -> 1.5 ms a frame.
- **Caches:** `I_Init` (supervisor) sets CACR to `$0111` on a 68030
  (TOS 3.06 boots with `$3111`): both caches, instruction burst fills, no
  data burst fills (a real TT runs the same without them, Hatari 9%
  faster: see Hatari's burst timing below) and no write allocate, which
  only matters for user mode, and the game runs in supervisor mode; both
  caches are cleared at each change and the old value is restored at
  exit. `-cacr <hex>` overrides it. Until 2026-11-25 it was `$1111`, data
  bursts and all: every Hatari figure here from before then is with them.
- **Line of sight (game logic, exact):** `P_LookForPlayers` tests the
  player's angle and distance before `P_CheckSight` (id did it after:
  either failing skips the player, and the sight check only bumps
  `validcount`), and doesn't repeat a failed one in the same call (see
  "Doom8088 and repeated sight checks"). `P_DivlineSide` is inline and
  the sight check's BSP walk a loop with its own stack (TTDOOM), visiting
  nodes in the same order.
  Sight checks were 58% of the game logic: 9.2 -> 7.3 ms a tic (demo1).
- **Sight traversal in asm (68020+, exact):** `P_SightTrace`
  (`p_sight.c`) is `P_CrossBSPNode` and `P_CrossSubsector`'s loop as one
  routine of 282 bytes, laid out for the 256-byte instruction cache: the
  walk, the subsector's lines and the side test took turns pushing each
  other out of it as C (6 cycles an instruction). It reads compact
  records: `node_t` is 16 bytes of shorts (the WAD's whole map units;
  bounding boxes apart in `nodebbox[]`), a seg's `sightseg_t` 16 bytes
  (its linedef as a divline in shorts, laid out as a node, so one side
  routine serves both), `sightsubs[]` each subsector's records, and
  `linevalid[]` the lines' `validcount`. A line the sight line really
  crosses goes to C (`P_SightCrossedLineAt`, id's code). Sight lines
  exactly along x or y, and 68000 builds, take the C versions, which read
  the same records. Sight checks 3.9 -> 2.0 ms a tic (demo3).
- **Thinkers (exact):** `P_RunThinkers` runs `P_MobjThinkerInline`
  (`p_local.h`) for things: id's tests in id's order, with a thing that
  moves or is off the floor going to `P_MobjThinkerMoving` (id's whole
  function) and the nightmare respawn count to `P_MobjRespawnCheck`.
- **Point in subsector (68020 to 68040, exact):** `R_PointNodeWalk`
  (`r_main.c`), `R_PointInSubsector`'s walk with `R_PointOnSide` inline,
  in asm on the compact nodes: 95 -> about 40 cycles a node. A 68060
  (`fixedmul_muls64` clear) keeps the C.
  With these three the game logic is 9.2 -> 6.3 ms a tic (demo3, gcc
  4.6.4; 8.5 -> 6.0 with gcc 13 + LTO), and STDOOM's 101 -> 94 ms.
- **Wall loop in passes (68020+, same pixels):** `R_RenderSegLoop` was
  one loop of 380 bytes a textured column that reloaded a dozen globals
  each time round. Now `R_SegMarkSolid`/`R_SegMarkTwoSided` clip, mark the
  planes and note the tiers; `R_SegTierColumns` works out texture column,
  light (a table for `LIGHT_INDEX`'s multiply) and scale once for each
  column that has a tier (clipped columns skip two multiplies and the
  divide); `R_DrawSegTiers` as before. A column's scale is the seg's
  first plus the step times the columns since, in unsigned arithmetic,
  which is what id's adding came to. Walls 14.3 -> 10.0 ms a frame
  (demo3 low).
- **Span set-up (68020+, same pixels):** `R_MapStagedSpans` first brings
  the rows' cache up to date (`planerows[]`: id's four `cached` arrays as
  one 16-byte record a row), then sets the spans up from locals: nothing
  through the `ds_` globals, and `FixedMul64` (`m_fixed.h`: `FixedMul`
  without its test of `fixedmul_muls64`, made once outside). 5.7 -> 3.6
  ms.
- **Sprites as column records (68020+, same pixels):** a sprite drawn by
  `R_DrawColumn` has its posts set up as records
  (`R_SetupMaskedColumn`) and drawn by `R_DrawColumns`, as walls are. Each
  post used to go through `colfunc` and the `dc_` globals to set up and
  draw one record. Fuzz and translated sprites, and masked walls, still do.

### Hard-won fixes (do not regress)

- **STDOOM's sound VBL replaces `$70` without chaining**, so TOS's VBL work
  stops. `Setscreen`/`VsetScreen` with a resolution change waits for a VBL and
  hangs: wrap such XBIOS calls in `I_SoundSuspendVbl()`/`I_SoundResumeVbl()`.
  Under `TTDOOM` the sound VBL increments `_frclock` itself, which the page
  flip waits on.
- **Don't union dirty boxes with `M_AddToBox`**: its `else if` misreads an
  empty (cleared) box. `I_FinishUpdate` takes min/max by hand.
- **`D_Display` rewinds `dirtybox`** to its value before the 3D view, HUD,
  border and menu are drawn, so at `I_FinishUpdate` it covers the status bar
  only. Under `TTDOOM`, `V_MarkRect` also feeds `playdirtybox` (everything
  above the status bar), which `I_FinishUpdate` takes and clears each frame.
- **TT GPIP bit 7 (mono detect) is XORed with the DMA-sound play line**, so it
  reads inverted once sound is playing. Read it at startup
  (`atari_vmode_supported()` in `main`, before `I_InitSound`).
- **The pair C2P trusts the dirty box:** in low detail, anything drawn into
  the 3D view at full resolution (text, patches, wipes, a new effect) must
  reach `V_MarkRect`, or its rows are converted as pairs and lose every
  other pixel. Drawers in the view must keep pixel pairs.
- **X flag loops:** between the `move.w ..,ccr` that primes a column or
  span loop and each `addx`, nothing may set X: no `add`, `sub`, `neg`,
  shifts or rotates. `and`, `or`, `move`, `tst`, `btst`, `lea`, `dbra`
  leave it.
- **Batched columns point into cached lumps:** fetching an uncached column
  can `Z_Malloc` and purge a lump an earlier record points into, so
  `R_DrawSegTiers` draws what it has set up before `R_GetColumnSlow`
  (`R_GetCachedColumn` never allocates). Checked by forcing a miss every
  7th column: identical frames.
- **gcc 4.6 for m68k:** inline asm can't take more data registers than are
  free (8 less the clobbers); fold flags into a CCR value rather than add
  an operand. A register variable (`register long x asm("d5")`) pins one.
- **`sprnames` ends in a NULL.** id's list had none, and `R_InitSpriteDefs`
  counts the names up to a NULL: it read past the array into whatever the
  linker put next. With LTO that wasn't a NULL, and TTDOOM crashed in
  `R_InitSprites` reading through `$FFFFFFFF`. A layout change can expose
  any such overrun: suspect one first when only a new layout crashes.
- **`I_Error` gives the VBL back** (`I_ShutdownSound`, which only restores
  `$70` if the sound VBL is installed and only touches the DMA register if
  DMA sound was started: `I_Error` can run before `I_InitSound`, and an ST
  has no such register). Every timedemo ends in `I_Error`, which used to
  leave the sound VBL running in the freed program: the machine hung once
  the next program loaded over it.
- **Load alignment.** GEMDOS keeps blocks only even, so a block can start
  2 bytes off a long, and then every long the 68030 reads from it takes two
  bus cycles. `I_AllocAligned` puts the zone and `screens` on 16 bytes, but
  the program itself loads wherever the free memory starts: 2 bytes off,
  demo3 low ran 4.4% slower (gcc 4.6.4) or 1.4% (LTO + PGO) under Hatari,
  and 8.1% or 2.6% on a real TT. (4, 8 and 12 bytes off a 16-byte boundary
  time the same as on one.) Compare timings only at the same load
  alignment: the start-up line prints where the zone and the program are.
- **TTDOOM moves itself up 2 bytes when it is 2 bytes off**
  (`atari_align.c`, all asm). The program's entry is `atari_align_entry`
  (the link's `-e`), ahead of MiNTLib's `_start`: on a long it jumps
  straight there. Off one, on a 68020 or 68030, it reads the relocation
  table again from its file (`TTDOOM.TOS` or `.TTP` in the current
  folder, the header's sizes its own; 16K, into the free memory above the
  BSS), adds 2 to every relocated address that points past itself, moves
  the rest of the text and the data up 2 bytes and tells the basepage
  (the text 2 longer, data and BSS 2 on). No file, another CPU, or
  `-noalign`: it runs where it is. 80 ms under Hatari. (An earlier
  version loaded the whole program again with `Pexec`: 650K more to
  read, and three `Pexec` modes to trust through a hard disk driver.)
  Do not regress:
  - Only that code stays put, and it must be the first thing in the
    text, ahead of `crt0.o`. Code calls code relative to the PC (MiNTLib's
    `exit` reaches `crt0.o`'s `_mcleanup` with a `bsr.l`), so anything
    left in front of the gap with it is called 2 bytes out: with
    `crt0.o` there the program ran and then crashed on exit. The driver
    links its start files first, so a specs file puts the object at
    their head (`ALIGN_SPECS`), and gcc 13's linker script puts the text
    of files named `*crt0.o` first: the object is `atari_align-crt0.o`.
    The link fails if `atari_align_front` isn't the text's first symbol
    (`ALIGN_FRONT_CHECK`). The code's only relocated address is its `jmp`
    to `_start`.
  - It must run before anything that moves has run (the instruction
    cache) or taken an address.
  - The stack is a separate matter: MiNTLib puts it a multiple of 4
    above the basepage, which doesn't move. `main` is `atari_align.c`'s
    (in the object that moves), which takes 2 off a stack that is 2 off
    and calls the game's, `atari_main` (`i_main.c`). The stack is half
    of the cost: demo3 low, gcc 13 + LTO + PGO, 1833 realtics 2 bytes
    off, 1820 with the stack on a long, 1801 moved, 1799-1807 loaded on
    a long (gcc 4.6.4: 1909, 1877, 1857, 1852).
  - Under Hatari: TOS 3.06 starts an autostarted `TTDOOM.TOS` at
    `$01007B2E`, 2 bytes off, so the release moves there, and the
    start-up line says `program at 01007b30, moved up`. Checked on a TT
    with and without TT-RAM, from `.TOS` and `.TTP`, 2 and 6 bytes off,
    quitting back to the desktop, demos 1-3's hashes, all 27 fuzz
    streams, `-mixtest` and `-c2ptest`. TOS 4.04 and EmuTOS keep blocks
    on longs: on a Falcon it never runs. Not run on a real TT.
  - Hatari's debugger won't load a moved program's symbols (the text's
    size no longer the file's). Benchmark builds look for `TTALIGN.TOS`
    instead (`benchpatch.py`), so `run.sh` and `BENCH.TOS` runs stay
    where they were loaded: every `run.sh` figure here is for a program
    2 bytes off (those from before 2026-11-13 with its stack 2 off as
    well, about 1% slower), every `runkit.sh` or TT kit figure for one
    on a long unless `+2`. `ALIGN=1` (`run.sh`, `fuzz.sh`) or
    `ALIGN=LABEL` (`runkit.sh`) adds that file, to test the move.
- **The quit messages' table had two commas missing** (`dstrings.c`,
  id's own): two pairs of messages ran together, a line of 51 or 47
  characters into `M_DrawMenuLayer`'s `string[40]`, over its return
  address, and the last of the 20 was a NULL. Three quits in twenty
  crashed in the menu (English), before `I_Quit` saved the config or
  gave the VBL back. A message line must stay under 40 characters.
- **TTDOOM links the 68000 C library and libgcc** (gcc 13: libm too;
  gcc 4.6.4 keeps its vendored soft-float libm), by `LIBS68000`'s `-L`
  ahead of the driver's folders. Neither toolchain has soft-float
  68020-60 builds of them, so `-msoft-float` linked the 68020-60 ones,
  which are 68882 code: printf's and scanf's floating point
  (`__printf_fp`, `strtold`), libgcc's long doubles, all of libm. TTDOOM
  never reached any of it (no `%f`, `%e` or `%g` anywhere), but one such
  format would have crashed a Falcon without an FPU. The 68000 ones run on
  any 68020-60 and time the same (demo3, TT and Falcon, both toolchains);
  the program is 27K bigger (soft-float printf, still never run). The
  start files still come from the 68020-60 folder (`-L` doesn't reach
  them), and hold no 68882 code. The link must keep `-m68020-60`: without
  it, gcc 13's LTO hands its assembler `-m68040` and `-mcpu=68000`
  together and fails. `FPU_CHECK` reads the link's map
  (`build/.../TTDOOM.map`) and fails the link if a library member came
  from a `m68020-60` folder: disassembling the program can't tell, since
  switch tables and data in the text decode as F-line instructions; a
  failed check removes the program (`.DELETE_ON_ERROR`). Checked
  2026-12-08: demo3 at levels 0-5 on Hatari's Falcon with `--fpu none`
  (`run.sh`'s), TOS 4.04 and EmuTOS 512K, VGA and RGB, every page
  decoding to its frame. Not built with `FASTCALL=1`, where `LIBS68000`
  asks the driver for the fastcall folders.

- **Lines' `validcount` is `linevalid[]`**, shared by the sight checks
  and `P_BlockLinesIterator`, as the field in `line_t` was: a sight check
  inside a blockmap walk (an action function run from a collision) bumps
  `validcount` under it, and id's game depends on which lines each then
  skips. Don't give either its own array.
- **`P_SightTrace` is laid out for the cache:** 282 bytes where the cache
  holds 256, so its first and last 26 bytes (to a line) share lines.
  First comes what runs least (the second crossing test, the on-the-line
  return, the general side test), last the pop loop. Moving a block
  changes which code evicts which: the link checks only the size (288,
  `CACHE_CHECK` in the Makefile), so profile after any change there
  (`i-miss%`, 3% as it is).
- **Game logic changes are checked by `fuzz.sh`, renderer changes by
  `rcheck.sh`** (below), not by the demos' 600 tics alone.

### Testing in Hatari

TOS images live in `tmp/tos/` (gitignored; `tos306uk.img` for TT; use EmuTOS
512k or TOS 4.04 for Falcon: `ETOS512=` takes either). Run headless with `SDL_VIDEODRIVER=dummy`, pass
`--addr24 off` (after `--machine`) whenever TT-RAM is enabled and
`--alert-level fatal`, so no dialogs pop up. `--tos-res stlow|stmed|sthigh|ttlow|ttmed`
is the mode the desktop starts in, which neither program should care about and
both must put back. A Falcon under TOS 4.04 loses the first key pressed in the
game, in both programs, so press one that does nothing first. Over the command FIFO,
`hatari-event keypress 1` is the "1" key: give single-digit scancodes in hex
(`0x01` is Esc). Frame checksums differ by a few sprite-edge pixels between
any two builds (layout-dependent reads), so compare renderer changes within
one binary, not across builds. The same goes for C2P changes: convert each
frame with both versions in one binary (onto a copy of the page) and
compare. Run at most 6 Hatari instances at a time, with
`--confirm-quit false`.

**Benchmarks:** `tools/bench` (work folder `tmp/bench`). `mkbuild.sh LABEL
[SRC | @REF] [stdoom]` builds a patched copy of the working tree (or a
commit: `@HEAD` is the baseline without your changes); `run.sh LABEL MODE
[prof]` runs a 600-tic timedemo headless and prints realtics, ms a frame
(N x 1000 / 35 / 600) and the BENCH STATE game-state hash. MODE is `low`
or `high` (size 10), or `levelN` (F5's level N, 0-5), optionally with `nodraw` (game logic a tic), `nosfx`
or `nosound`; `DEMO=demo2`, `MACHINE=falcon` (EmuTOS 512k in `$ETOS512`,
VGA) or `ste` (STDOOM), `EXTRAARGS` (`-benchshot N`, `-mixtest`,
`-c2ptest`, `-cacr X`, `-benchzone KB`, `-noblit`: no C2P or page flip,
so a run without it less one with it is the C2P) and `TAG` (to tell
parallel runs apart). The patch
(`benchpatch.py`) reads arguments from `ARGS.TXT` (Hatari can't pass them
to an autostarted program), ends demos at tic 600 and adds the dumps and
self-tests. The TT is the target: TOS 3.06, `--machine tt --mmu off
--monitor vga --memsize 2 --ttram 16 --addr24 off --cpu-exact on
--data-cache on`. `TTRAM=4` gives it what Neil's had before, and what most
do: the WAD read from disk and walls drawn without strips, so check a
change to either with both. `WAD=DOOM.WAD` plays the registered game's. Emulated time ignores host load, so `--fast-forward on`
and up to six parallel runs are fine.
`CLOCK=16` runs the TT at 16 MHz (`--cpuclock 16`): Hatari counts the
same cycles, so every time doubles, which comes close to a real TT
(demo3 low 172.8 ms against 175.8 on Neil's TT, both with data bursts).
`HATARIOPTS` adds Hatari options and `DBGIN` gives its debugger commands,
e.g. to stop and dump the registers and stack at a bus error.

- **Profiles:** `run.sh LABEL MODE prof` breaks on the first demo tic to
  start Hatari's profiler and on `I_Error` (the result) to save it and
  quit; `profagg.py <run>/log tmp/bench/nm_LABEL.txt 40` lists functions
  by cycles, with instruction-cache misses and data-cache hits. (Profile
  through the FIFO alone and the host's reaction time cuts off the first
  few hundred tics.)
- **Renderer checks:** `-benchshot N` writes `screens[0]` (`SN.RAW`) and
  the converted page (`PN.RAW`, all 480 scanlines); `shots.py WAD runA
  runB out` compares two builds' frames (PNG and a difference image),
  `pagecheck.py DIR [WAD]` decodes every scanline of the pages against the
  rows of the frames they show (C2P, 240 or 200 lines), and with the WAD
  writes each page as `PN.png`. Not for zoomed sizes (3-5), whose page is
  a magnified part of the frame.
- **Frames, cheaply:** `-framehash` prints a hash of `screens[0]` for each
  frame, and `framecmp.py LOG LOG` compares two runs' last frame of each
  tic. With `-benchfuzz` that covers any level. One build at 4 MB and at 16
  MB of TT-RAM draws walls the old way and from strips: the same frames,
  but for the row above a short texture's top (see "More memory").
- **Game logic:** demos 1-3, low or `nodraw`, must print the same BENCH
  STATE hash as the baseline (demo1 `81c05110`, demo2 `a689a893`, demo3
  `c3d20ea1` with DOOM1.WAD 1.9). `-benchtics N` ends a demo at tic N
  instead of 600.
- **`fuzz.sh LABEL [BASE]`** is the wider check: `-benchfuzz SEED` plays
  generated ticcmds (a private generator: move, turn, fire, use, change
  weapon; god mode, the shareware weapons) one tic a loop, and prints a
  hash of the game state in depth every 35 tics. The script runs 3000
  tics on each of E1M1-E1M9, plain, `-respawn` and `-fast`, and compares
  the 27 streams with BASE's (`mkbuild.sh base @HEAD`). gcc 4.6.4 and gcc
  13 + LTO give the same streams; STDOOM (`MACHINE=ste`, a subset of
  maps) its own baseline's.
- **`rcheck.sh LABEL`** checks a renderer change pixel for pixel. While
  the change is made its old code stays in the source under `R_CHECK`,
  chosen by `r_oldpath`; `RCHECK=1 mkbuild.sh LABEL` defines it, and
  `-rcheck` draws every 3D view both ways and compares `screens[0]`
  (`RCHECK frames N, M differ`). The script runs demos 1-3 in low and
  high detail at sizes 10, 9 and 5 and the fuzz player on nine maps: 27
  runs, about 24,000 frames. Delete the old code once it passes. (A
  deliberate one-step lighting error showed in 107 frames of 120.)
- **Real play** (`run.sh LABEL lowplay`): `-playdemo` at a real TT's pace
  (`-benchpace 190`: the tic clock 1.9 times as fast, as Hatari's TT is)
  gives frames a second and the game's speed (`PACE=100` on an STE or
  Mega STE, whose Hatari timing is a real one's). `TryRunTics` runs what
  `NetUpdate` built, at most `BACKUPTICS/2-1` tics ahead: in TTDOOM 35
  since 2026-11-15 (`BACKUPTICS` 72, `d_net.h`), so the game keeps its
  speed down to 1 fps; a frame of n tics is R + nT, R the timedemo frame
  less a tic (T, from `nodraw`), so at full speed R / (1 - 35T). id's 12
  gave 5 tics a frame: below 7 fps the game slowed down instead.
- **STDOOM keeps id's 5 tics a frame** (2026-12-08). Where 35T >= 1 (its
  game logic on a 68000) full speed is out of reach, and a bigger cap
  only trades frames for game speed: each frame runs all of them. Real
  play, demo3, low detail, STDOOM's own view size, at a real pace:

  | Tics a frame | 8 MHz STE             | Mega STE (16 MHz + cache) |
  | ------------ | --------------------- | ------------------------- |
  | 35           | 0.22 fps, 21.8% speed | 0.38 fps, 37.9% speed     |
  | 12           | 0.49 fps, 17.0%       | 0.85 fps, 29.8%           |
  | 5            | 0.82 fps, 11.8%       | 1.43 fps, 20.6%           |

  At 35 each picture was a second of game apart, too far to aim or dodge
  by; at 5, 0.14 s. (Mega STE demo1 at 5: 1.83 fps, 26.3%.) Neil to judge
  on a real Mega STE whether 5 is too slow; 12 is the fallback.
- **`runkit.sh NAME`** runs `BENCH.TXT` lines (stdin) through `BENCH.TOS`
  under Hatari: builds at the same load alignment, `+2`, `-cacr 0111`.
- **Real hardware:** `tools/bench/ttkit.sh` builds a kit in `tmp/ttkit`:
  benchmark builds (600 tics, `BENCH STATE`) with gcc 4.6.4, gcc 13 + LTO
  and + PGO as `GCC4.TTP`, `LTO.TTP` and `PGO.TTP`, the WAD,
  `LOW.CFG`/`HIGH.CFG` (size 10, for `-config`) and `BENCH.TOS`
  (`ttbench.c`), which runs `BENCH.TXT`'s timedemos unattended (6 runs,
  about 12 minutes on a TT) and writes `RESULTS.TXT`. Each run's output
  goes to `RUNn.LOG`: `BENCH.TOS` passes `-benchlog RUNn.LOG` and the
  benchmark build sends its stdout and stderr there itself, and its
  `I_Error` doesn't wait for a key. Redirecting the handles in `BENCH.TOS`
  before `Pexec` (`Fforce`) works under Hatari, whose drive emulation
  handles it, but not on Neil's TT (TOS 3.06, the kit on an ACSI2STM
  drive, whose GemDrive mode also hooks the GEMDOS calls itself): the
  program wrote to the screen and read the keyboard, and the logs stayed
  empty. Each program loads with its
  text on 16 bytes (`+N` in `BENCH.TXT` for N past): a pad block in front
  of the largest free block, corrected after a trial load (`Pexec` mode
  3), since TOS puts the copy of the environment there first. `BENCH.TOS`
  loads and allocates in ST-RAM (`ttkit.sh` sets its program flags), so
  the zone is what it would be from the desktop: in TT-RAM it took 350K
  there, and on Neil's TT the zone came out at 1.83 MB. The benchmark
  builds print `BENCH READS`, the lumps read while the demo was timed, those
  copied from a held WAD and the strips made (Doom doesn't precache a level
  for a demo, so a timedemo reads each texture, flat and sprite as it comes
  into view, and again once the zone has purged it): demo3, 600 tics, read
  50 lumps (303K) with a 2.5 MB zone and 296 (979K) with 1.83 MB. That costs
  nothing under Hatari's drive emulation and real time on a TT.
  (`-benchzone KB` caps the memory Doom finds free, so a WAD that no longer
  fits beside the zone isn't held.)
  `ttkit.sh` runs the finished kit once under Hatari (the TT setup above)
  and notes each run's realtics there in `BENCH.TXT`, which `RESULTS.TXT`
  gives the ratio to.

### Where the time goes (Hatari, size 10, 600-tic timedemo)

TT is the target (2 MB + 4 MB TT-RAM), demo1, ms a frame:

|                                      | TT low       | TT high       | Falcon VGA low | Falcon VGA high |
| ------------------------------------ | ------------ | ------------- | -------------- | --------------- |
| Frame                                | 111 -> 86    | 159 -> 127    | 259 -> 195     | 369 -> 284      |
| C2P                                  | 27 -> 22     | 27 -> 27      |                |                 |
| Column drawing (walls, sprites, sky) | 24 -> 19     | 45 -> 35      |                |                 |
| Seg loop, texture fetch              | 10 -> 8      | 18 -> 15      |                |                 |
| Span drawing                         | 21 -> 15     | 36 -> 28      |                |                 |
| Span set-up                          | 6 -> 7       | 7 -> 7        |                |                 |
| Fixed-point helpers (calls)          | 6 -> 0       | 7 -> 0        |                |                 |
| Sound mixing                         | 3.2 -> 1.6   | 3.4 -> 1.9    |                |                 |
| Line of sight                        | 5.4 -> 3.4   | 5.4 -> 3.4    |                |                 |
| Everything else                      | 9 -> 9       | 9 -> 10       |                |                 |

Before: `00774e6`. After: the optimisations above, 2026-11-09. Demos 2 and
3: TT low 118 -> 92 and 130 -> 101, high 168 -> 135 and 186 -> 150. Game
logic a tic (`nodraw`): 9.2 -> 7.3, 8.8 -> 7.9, 10.9 -> 9.2. (The
real-play figures once given here took Hatari's times for a TT's and
every due tic as run: see "On a real TT" and "Real play".)

**2026-11-12, game logic and the renderer's set-up** (the sight
traversal, thinkers, point walk, wall loop, span set-up and sprite
records above), demo3, before -> after:

|                                  | gcc 4.6.4       | gcc 13 + LTO   |
| -------------------------------- | --------------- | -------------- |
| Game logic a tic                 | 9.1 -> 6.3 ms   | 8.5 -> 6.0     |
| Timedemo frame, low              | 100.8 -> 90.8   | 96.3 -> 89.7   |
| Timedemo frame, high             | 149.8 -> 133.1  | 141.8 -> 133.0 |
| Real play at a TT's pace, low    | 3.73 -> 4.44 fps | 3.92 -> 4.52  |
| Real play at a TT's pace, high   | 2.76 -> 3.24    | 2.92 -> 3.28   |
| Game speed in that play, low     | 54% -> 63%      | 56% -> 65%     |
| Game speed in that play, high    | 40% -> 47%      | 42% -> 47%     |

Demo hashes and all 27 fuzz streams unchanged; `rcheck.sh` no pixel in
24,291 frames; `-mixtest` and `-c2ptest` pass. The gcc 13 gain holds
loaded 2 bytes off (96.1 -> 90.3) and with `-cacr 0111` (87.0 -> 80.6).
Falcon VGA low (demo1): 194.9 -> 169.7 ms. STDOOM: game logic 101 -> 94
ms a tic, a frame 877 -> 871. Built as the release is, from the
profile in git: demo3 low 87.6, high 128.0, the game logic 5.7, real play
4.68 fps at 67% speed. In low detail the frame is now C2P 22 ms, span
drawing 12, column drawing 14, walls 10, span set-up and planes 6.6,
sprites 4.5, game logic 6.3.

- **The drawers are now memory-bound** under Hatari: low-detail spans hit
  the data cache 58% of the time (the 512-byte word colormaps can't fit
  the 256-byte cache), high-detail 68%, columns 84%. Fewer instructions
  bought less than their count suggests.
- **Hatari's TT memory timing is not the TT's.** It treats TT ST-RAM as a
  16-bit bus shared with the video; a real TT gives the CPU a 32-bit slot
  every 500 ns (about 8 MB/s), so a 320x480 page (153,600 bytes) takes at
  least 19 ms of stores there. It charges 2 clocks for each of a burst
  fill's three extra longs, where a 68030 can take 1: with data bursts off
  (`-cacr 0111`) TTDOOM runs 9-10% faster under Hatari and no faster on a
  real TT (below). Compare builds in Hatari, but take absolute times,
  anything bound by ST-RAM and gains of a few percent to a real TT: LTO's
  2.3% didn't show there.
- **Write allocate** off (`-cacr 1111` against TOS's `3111`): 0.5% under
  Hatari.
- **-O2 times the same as -O3; -Os is 7% slower.**

### gcc 13: LTO and PGO (TTDOOM)

- **Toolchain.** `make ttdoom TOOLCHAIN=mintelf` builds with gcc 13.3
  (`m68k-atari-mintelf`, in atarist-toolkit-docker from its `mintelf`
  branch: until that image is published, build it and pass
  `STCMD_IMAGE_TAG`). Each variant has its own `build/` and `dist/` folder
  (`mintelf`, `mintelf-lto`, `mintelf-lto-pgo`); the default stays gcc
  4.6.4, byte for byte. It links fdlibm (`-lm`: the vendored `src/deps`
  libm.a are a.out), and ELF C symbols have no leading underscore, so asm
  names them through `__USER_LABEL_PREFIX__` (`C2P8B_SYM`). It defines
  `_GNU_SOURCE`: MiNTLib's headers hide `usleep`, `strcasecmp` and
  `strupr` under `-std=c99`, and gcc 14 on rejects implicit declarations.
- **LTO=1** inlines across files. `atari_c2p.c` is compiled without it:
  an LTO object holds its top-level asm only as intermediate code, where
  `CACHE_CHECK` can't measure the loops (`p_sight.c` likewise, for
  `P_SightTrace`).
- **PGO:** `tools/bench/pgo.sh` builds with `PGO=gen`, runs the training
  timedemos (demo1 and demo2, low and high, F5's levels 3, 4 and 5: see
  "Detail levels", and two with 4 MB of TT-RAM, as code no run reaches is
  compiled as cold: a TT with 4 MB ran 1-2% slower with a profile recorded
  at 16 MB alone; demo3 stays unseen), merges
  the profiles and rebuilds with `PGO=use`: `pgo.sh LABEL` for a benchmark
  build (demos end at tic 600), `pgo.sh --dist` for this tree as it is,
  the demos played in full, into `dist/mintelf-lto-pgo/TTDOOM.TOS`. The
  profiling build runs the same code as the release: the game source has
  two hooks (`src/pgo.h`), null unless `src/pgo.c`, which only `PGO=gen`
  links, sets them. `main` takes its arguments from `ARGS.TXT` (Hatari
  can't pass them to an autostarted program), and `G_CheckDemoStatus`
  writes the profile when a timedemo ends. How the profile gets out of
  TOS: gcc's exit-time writer wants one long-named file per object (TOS
  has 8.3 names), and `I_Error` waits for a key before exiting, so the
  objects register their counters in a `gcov_info` section
  (`-fprofile-info-section`) and `pgo.c` writes them as one stream,
  `PGO.DAT`.
  `gcov-tool merge-stream` turns the streams into `.gcda` files beside the
  objects, and `gcdasum.py` writes in the whole-program summary the stream
  leaves out (with `runs=0` gcc ignores a profile, and with LTO crashes).
  No value profiling (its counters are thread-local, which a TOS program
  can't link), and `-fprofile-correction` (the sound VBL's counters run on
  while the profile is written).
- **Results** (Hatari, ms a frame; demo hashes unchanged, `-mixtest` and
  `-c2ptest` pass):

  |                    | gcc 4.6.4 | gcc 13 | + LTO | + LTO + PGO |
  | ------------------ | --------- | ------ | ----- | ----------- |
  | TT low, demo1      | 86.6      | 85.3   | 83.7  | 81.8        |
  | TT low, demo2      | 92.3      | 91.3   | 88.5  | 86.6        |
  | TT low, demo3      | 101.8     | 100.5  | 96.4  | 94.4        |
  | TT high, demo1     | 127.7     | 126.0  | 123.4 | 120.9       |
  | Falcon VGA low     | 194.7     | 196.5  | 193.4 | 184.9       |
  | Game logic a tic   | 7.3       | 6.7    | 6.9   | 6.4         |

  LTO + PGO: 5-7% a timedemo frame (demo3, which PGO didn't train on,
  gains the most), about 9% in real play (TT low ~106 -> ~97 ms). Only the
  C side gains: the drawers, C2P and mixer are asm.

  The `dist` builds over whole demos (TT, size 10; `pgo.sh --dist` trained
  on demos 1 and 2), gcc 4.6.4 -> + LTO -> + LTO + PGO: demo1 low 86.9 ->
  85.2 -> 82.9 ms, high 131.9 -> 128.6 -> 124.5; demo3 low 87.7 -> 85.9
  -> 83.5. Every demo plays to its last tic.

### On a real TT (2026-11-12)

Neil's TT030 (TOS 3.06, 2 MB + 4 MB TT-RAM, VGA, the kit on an ACSI2STM
drive in GemDrive mode), `ttkit.sh`'s benchmark builds: demo3, 600 tics,
size 10, the program on 16 bytes unless `+2`. Every run gave demo3's hash,
`c3d20ea1`, and identical runs differed by at most 0.08%.

The second round, BENCH.TOS in ST-RAM. The TT's own drivers and
accessories hold 515K of TT-RAM, so the zone was 2.15 MB, against
Hatari's full 2.5 MB:

|                                 | TT, ms | Hatari | TT / Hatari |
| ------------------------------- | ------ | ------ | ----------- |
| gcc 4.6.4, low                  | 183.7  | 97.2   | 1.89        |
| gcc 13 + LTO, low               | 184.1  | 95.5   | 1.93        |
| + PGO, low                      | 175.8  | 93.0   | 1.89        |
| + PGO, high                     | 253.6  | 138.6  | 1.83        |
| + PGO, low, 1.83 MB zone        | 182.1  | 93.0   | 1.96        |
| + PGO, game logic a tic         | 14.8   | 7.3    | 2.03        |

The third round, the C2P (a run less its `-noblit` run) and demo1:

|                                | TT, ms | Hatari | TT / Hatari |
| ------------------------------ | ------ | ------ | ----------- |
| demo3 low: frame               | 176.9  | 93.2   | 1.90        |
| demo3 low: C2P                 | 33.5   | 21.2   | 1.58        |
| demo3 high: frame              | 254.7  | 138.9  | 1.83        |
| demo3 high: C2P                | 37.7   | 25.7   | 1.47        |
| demo1 low: frame               | 147.8  | 80.9   | 1.83        |
| demo1: game logic a tic        | 12.0   | 5.9    | 2.04        |

The first round, BENCH.TOS in TT-RAM, so the zone was 1.83 MB:

|                          | TT, ms | Hatari | TT / Hatari |
| ------------------------ | ------ | ------ | ----------- |
| gcc 4.6.4, low           | 191.6  | 97.5   | 1.97        |
| gcc 13 + LTO, low        | 191.4  | 95.2   | 2.01        |
| + PGO, low               | 182.1  | 93.0   | 1.96        |
| + PGO, high              | 259.8  | 138.5  | 1.88        |
| + PGO, low, `+2`         | 186.9  | 93.9   | 1.99        |
| gcc 4.6.4, low, `+2`     | 207.0  | 100.7  | 2.06        |
| + PGO, low, `-cacr 0111` | 182.2  | 84.5   | 2.16        |

- **A TT takes about twice Hatari's time:** 1.9 for a frame and 2.0 for
  the game logic. Another project measured 2.2 for compiled code and 1.5
  for a loop that stays in the instruction cache. High detail's extra
  time, mostly the drawers' inner loops, is 1.7 times Hatari's.
- **Real play on a TT was in slow motion at size 10** while `TryRunTics`
  ran at most 5 tics a frame (see "Real play"): with those builds a frame
  was R + 5T: 157 + 74 = 231 ms in low detail (demo3), 4.3 fps with the
  game at 62% of its speed, and 309 ms, 3.2 fps and 46%, in high detail.
  With up to 35 a frame (2026-11-15) the game runs at full speed: at a
  TT's pace under Hatari (gcc 4.6.4, demo3), low 4.50 fps at 64% speed
  became 3.37 fps at full speed, high 3.28 fps at 47% 2.20 at full.
  Drawing is 54% of that frame, the game logic 32% and the C2P 14%.
  (Hatari at a TT's pace, `lowplay`, agrees: 3.7 fps and 54% for the gcc
  4.6.4 build.)
- **The C2P is a fifth of a timedemo frame on a TT:** 33.5 ms in low
  detail (19%), 37.7 ms in high (15%). It takes 1.5-1.6 times Hatari's
  time, as a loop in the instruction cache does, against 1.9-2.0 for the
  rest of the frame: not bound by ST-RAM's stores (a page is at least 19
  ms of them).
- **PGO is what pays on a TT:** 4-5% over gcc 4.6.4. LTO alone is no
  faster there (0.2% slower in the second round, though 2.3% faster under
  Hatari), so the release (gcc 13 + LTO, no PGO) runs at gcc 4.6.4's speed.
- **Lump reads:** demo3 read 126 lumps (439K) with the 2.15 MB zone and
  296 (979K) with 1.83 MB. The extra 170 took 3.6% of the run, about 22 ms
  a lump from ACSI2STM in GemDrive mode. Hatari's full zone reads 50
  lumps, and its reads take no emulated time. In real play the level is
  precached, but a zone that can't hold it re-reads lumps mid-level.
- **Load alignment costs 2.5 times what Hatari shows**: 2.6% (PGO) and
  8.1% (gcc 4.6.4) against 1.0% and 3.3%.
- **Data bursts:** `-cacr 0111` changes nothing on a TT, where Hatari runs
  9% faster. The default was `1111` then, and is `0111` since 2026-11-25
  (see "Towards 7 fps").

### Towards 7 fps on a TT (2026-11-25)

The goal: over 7 fps under Hatari at 16 MHz (`CLOCK=16`, a real TT's
speed), size 10, the README's benchmark (`-timedemo demo3 -nosound`, the
whole demo), as little change to the picture as possible. gcc 13 + LTO +
PGO, low detail, moved onto a long; 6.53 fps to begin with (153.1 ms a
frame), 6.39 with sound.

- **Data bursts off, now the default (`$0111`, `I_InitCaches`):** the
  picture is untouched and a real TT runs the same (182.2 and 182.1 ms),
  but Hatari charges for burst fills: the README's benchmark 6.53 -> 7.16
  fps, and every whole demo over 7 with sound too (demo1 7.09, demo2 7.25,
  demo3 7.02). Hatari only charges them with its data cache emulated
  (`--data-cache on`, as `run.sh` runs): with it off both values give 7.05
  fps. (`--cpu-exact off` gives 1.31 fps either way: no use for timing.)
  Instruction bursts off as well (`-cacr 0101`) are worth another 4%
  under Hatari (a 600-tic demo3: 172.8 ms, 157.5 for `0111`, 151.1 for
  `0101`), but no real TT has been timed without them, and with 17-29%
  i-cache misses in the BSP code they might cost one: not adopted.
- **200 lines (`LINES=200`, above):** another 12-13% (8.08 fps), for DOS's
  vertical resolution: an option, not the default.
- **Sound:** 4 ms a frame (168.8 ms without). It is mixed at 12.5 kHz
  already, and the mixer packs left and right into one word: mono would
  save little.
- **The C2P** was 42.5 ms (`-noblit`: 130.3). The 200-line build's 480
  scanlines cost more stores than its 400-line trial (153.2 ms showing 400
  of 480 lines), most of it won back by spreading the stores.
- **Real play at 7 fps is out of reach:** at 7 fps a frame takes 5 tics
  of game logic (11.2 ms each), leaving about 87 ms to draw, half what it
  takes; at 200 lines real play is 3.6-4.7 fps.
- **Vertical pairs for magnified wall columns** (a texel two rows or
  more: sub-texel): the low-detail column loop would go from 10
  instructions a pair to 8, for perhaps 2 ms. Not built.
- **Sizes 3-5 (zoomed)** are no faster than size 10 in either build: the
  zoom path converts its lines at full resolution (C2P8_MERGE_FN).
- **An unexplained crash:** one whole run of demo3 on a 200-line build
  (of about 40 across the builds above) stopped with a bus error in
  `P_CheckSight` (the reject matrix read through a garbage `subsector`);
  the same program and arguments ran the demo to the end every other
  time, with identical realtics, and nothing has happened in the 18 whole
  demos run since with Hatari's debugger set to stop at a bus or address
  error (`HATARIOPTS="--debug-except bus,address,autostart"`,
  `DBGIN=<file>` of debugger commands, e.g. `r`, `d pc-64`, `m sp 512`,
  `q`). Hatari is otherwise deterministic here, so suspect something
  outside the program, but catch it that way if it recurs.

### 12.5 fps: not without changing the look (2026-12-04)

The same benchmark, with 12.5 fps as the goal: 80 ms a frame against
139.6 (7.16 fps). Stopped there: what reaches it no longer looks like
Doom, Neil's call. The frame (demo3 low, 16 MHz) is the C2P 41 ms, the
game logic 10, the drawers' inner loops 46 (columns 24, spans 21) and
about 40 of set-up a seg, column and sprite and the BSP walk. The game
logic and that set-up don't shrink with fewer rows. Built as prototypes
and timed (whole demo3, `-nosound`, size 10, low detail, gcc 13 + LTO +
PGO; demo hashes unchanged in each), then taken out. The code is on
branch `prototype-half-height` (`VHALF`, `FLATS`):

|                                      | fps   | `-cacr 0101` |
| ------------------------------------ | ----- | ------------ |
| As it is                             | 7.16  | 7.46         |
| Untextured floors and ceilings       | 7.99  |              |
| Half-height view                     | 9.84  | 10.37        |
| Half-height view + untextured floors | 10.59 | 11.24        |

- **Half-height view:** the renderer drew every other row of the 3D view
  (`ylookup` and the drawers' row step 640 bytes, so 104 rows), with the
  vertical scale 3/5 of the horizontal (`YASPECT`) and `LIGHT_INDEX` to
  match. A pair C2P wrote each row to four TT Low scanlines (16 stores a
  group), so in low detail a view pixel was a 2x2 block. Writing only two
  of the four was 6 ms a frame cheaper and left gaps.
- **Untextured floors and ceilings:** each span filled with its flat's
  middle texel, lit by distance as id's are.
- **What was left** with both, at 16 MHz: the C2P 23 ms; walls and the BSP
  walk 30 (`R_StoreWallRange` 12.2, `R_SegMarkTwoSided` 5.5, `R_Subsector`
  4.7, `R_SegMarkSolid` 2.7, `R_SegTierColumns` 2.5, `R_RenderBSPNode`
  1.9); column drawing 13, sprites 7.7, the game logic 10.
- **Estimated, not built:** both with the 200-line layout about 12.4 fps,
  borderline. A sure 12.5 would need quarter-width columns (80 across)
  as well.

### More memory (2026-12-27)

What `I_ZoneBase` (both programs) does with the largest free block of either
kind of RAM, less the 128K it leaves. Up to 2.5 MB it is the zone, as before.
With more:

- **The WAD files are held in memory** (`W_HoldFiles`) if they fit beside a
  zone of at least 2.2 MB (`ZONE_HELD`): each is read whole at the start, and
  a lump is copied from there, or read where it is if it is only wanted for a
  moment (`W_LumpToRead`: a strip's or a composite's patches, the sprites'
  sizes at the start). That takes 6.3 MB free for `DOOM1.WAD` and
  13 MB for the registered `DOOM.WAD`. Doom read 824 lumps (1.8 MB) to E1M1's
  first tic with the shareware WAD and 1,669 (6.6 MB) to E2M2's with the
  registered one, and 29 to 98 more in 600 tics of a demo; at the 22 ms a
  lump measured on Neil's TT ("On a real TT") that is 18 and 37 seconds of
  seeking. Hatari's drive takes no time, so look at `BENCH LOADS` and `BENCH
  READS`, not at the clock. A WAD to be reloaded (`~`) is never held.
- **The zone grows,** to 8 MB (`ZONE_MAX`), plus the WAD files' length where
  they aren't held, so that nothing drawn is purged and read again.
- **Walls and the sky are drawn from strips** (68020+, `TEXTURESTRIPS` in
  `r_data.h`) with 4 MB or more free (`I_FreeMemory`, `STRIPS_MEMORY`). A
  strip is a texture's columns one after the other, 256
  bytes each: the texture's 128 rows twice, from eight above its first. So a
  column's address is one sum, where the lump, its offset, its cache pointer
  and the composite's were a table each and a cache line each; and a wall no
  more than 240 rows of texture high is drawn without wrapping its rows, an
  instruction a pixel less (`R_DrawLongColumns`). `R_DrawStripTiersAt` fetches
  and sets up a tier in 40 instructions, all in the instruction cache, where
  it took 89. `R_PrecacheLevel` makes the strips of a level's walls and sky.
  They are PU_CACHE: one that is purged is made again when it is next drawn.
  That is still quicker than no strips in the smallest zone beside a held WAD:
  timedemos of `DOOM.WAD` in 2.30 MB took 1,651 realtics with 38 strips made
  again, and 1,694 with none.
- **A strip's columns are copied by `movem.l`** (`R_CopyStripColumn`), a load
  and two stores of eight longs at a time. With three calls of `memcpy` a level
  took a quarter longer to load, and with a C loop of longs longer still: a
  column can be at an odd address, and gcc, told so (`aligned(1)`), puts each
  long together from its four bytes, where a 68020 loads it as it is.

The rest of that round helps with any memory:

- A sprite's posts are long columns too, from the pad byte above the post. A
  post's first row can round to one above it, which wrapped to row 127, some
  100 bytes past the post: a stray pixel here and there, one of them red,
  beside the pistol. It is the pad byte now, a copy of the post's first.
- `R_SetupMaskedColumn` in assembler, 55 instructions a post for 97.
- A vertex's angle is worked out once a frame (`R_VertexAngle`): over half
  come up again. `R_MakePlaneSpans` skips the columns that are as the last.
- Textures and lumps are found by a hash of the name, which took a second off
  E2M2's load.

Hatari, TT, 600-tic timedemos, the release's build:

|                                 | Before      | After       |        |
| ------------------------------- | ----------- | ----------- | ------ |
| 16 MB TT-RAM, low, demos 1-3    | 72.7 ms     | 68.7        | -5.5%  |
| 16 MB, high, demos 1-3          | 108.3       | 101.2       | -6.6%  |
| 4 MB, demo3 low                 | 78.0        | 76.5        | -1.9%  |
| 4 MB, demo2 high                | 107.7       | 105.8       | -1.8%  |
| Real play, demo3 low (16 MB)    | 5.04 fps    | 5.39        | +7%    |
| Real play, demo3 high (16 MB)   | 3.31 fps    | 3.56        | +8%    |
| STDOOM, STE, demo1, 100 tics    | 611 ms      | 600         | -1.7%  |
| STDOOM, Mega STE, demo3         | 326 ms      | 323         | -1.1%  |

- **Checked:** demo hashes, and the game state of 27 fuzzed runs of 1,500
  tics (E1M1-E1M9, plain, `-respawn`, `-fast`), as before. Frames with strips
  (16 MB) against without (4 MB): 10,372 of 10,376 the same, over E1M1-E1M9,
  seven of episodes 2 and 3, sizes 10, 9 and 5 and every F5 level. The four
  differ by a pixel each: the row above the top of a texture 16 rows high,
  which is row 127 and past the end of its memory either way.
- **A real TT's share is a guess:** the loops got shorter and stay in the
  instruction cache, so expect the same few percent of a longer frame.
- **Tried and left out:** flats kept already lit, per light level (nothing in
  low detail, 2% in high, and less at a real TT's frame rate, where each is
  used fewer times before its light changes); strips drawn by the old C loop
  (nothing: it was gcc's set-up that cost, not the fetch alone); the span
  set-up in asm; the C2P's merges from tables.
- **Profile both ways** when anything here changes: see PGO.

### Loading a level (2026-12-27)

Disk aside, in Hatari: a TT with 16 MB of TT-RAM and the release's build, and
a 4 MB STE.

|                                    | Before   | After  |
| ---------------------------------- | -------- | ------ |
| TT, E1M1                           | 325 ms   | 195    |
| TT, E1M3                           | 815      | 405    |
| TT, E2M2 (registered)              | 1,390    | 520    |
| TT, the registered WAD, on average | 690      | 310    |
| STDOOM, STE, E1M1                  | 1,745    | 1,240  |
| STDOOM, STE, E1M3                  | 4,880    | 2,605  |

- **`P_GroupLines` goes through the lines once.** id's went through all of them
  for every sector: 330 of E1M3's 815 ms and 715 of E2M2's 1,390, and 2.4 of
  E1M3's 4.9 seconds on an STE; 10 ms, 15 ms and 0.2 seconds now. PGO doubled
  it, a loop the training demos run once and so compiled for size; no other
  part of a load is slower with PGO than without.
- The strips (`R_CopyStripColumn`, "More memory"), and a line's `slopetype`
  from two signs, not a `FixedDiv`.
- **Checked:** a hash of every sector's lines, box and sound origin, every
  subsector's sector and every line's `slopetype`, the same as before on all 27
  levels of the registered WAD.
- **What is left** on a TT is mostly strips (300 of E2M2's 520 ms). On an STE
  no part is over a third: things 0.7 seconds, side lists 0.4, segs 0.4.

### Possible follow-ups (TTDOOM)

- **Time on a real Falcon.** A TT is timed above. A real Falcon refills its
  instruction cache from ST-RAM over a 16-bit bus, so the loops' cache fit
  may count for more there.
- **The rest of the 2026-11-12 plan** (exact, to be checked the same
  way): masked walls as column records (flushing before an uncached
  column, as `R_DrawSegTiers` does); `R_SortVisSprites` as ADoom's
  insertion sort; `R_MakeSpans` with trip counts worked out up front
  (ADoom); `R_PointToAngle` as octant selection plus one `SlopeDiv`. (The
  wall tiers' column fetch is done where there is memory for strips; the
  span set-up in asm isn't worth it, its six multiplies being most of it.)
  Each is under 1 ms of a 91 ms frame now: what is left of the frame is the
  C2P (22 ms), the drawers' inner loops (25) and thirty-odd ms spread over a
  dozen functions.
- **ADoom's drawer loops: built, pixel-exact, and no faster under
  Hatari.** High-detail spans stored four pixels to a `move.l`
  (`R_DrawSpan_040`: packed by `move.w`/`move.b`/`swap`, which leave X
  to the `addx` chain, the loops ending on address compares to free the
  counter's register): 23.0 -> 23.2 ms, 8 instructions a pixel for 7.5.
  Columns four pixels a loop with a computed entry (`R_DrawColumn_040`):
  133.1 -> 132.1 ms in high detail, nothing in low. Hatari charges a
  bus write little; a real TT may charge more, so the span loop is the
  one worth a real-TT run if one is ever made (`rcheck` passed for
  both).
- **Game logic, what's left:** the thinker loop (1.2 ms a tic: it reads
  six cache lines a thing; `mobj_t` reordered would read three, but
  savegames store the struct raw, so they would have to be written
  through the old layout), then collision (`P_CheckPosition` and the
  blockmap iterators, 1 ms in 100 bytes here and there). Skipping the two
  multiplies of a sight side test when the signs decide it was worked
  out and left: about 1% of a tic for 40 bytes of the cached routine.
- **ADoom** (1.4, `mheyer32/ADoom`) has nothing else to take: its
  renderer asm is id's code by hand (a divide a column, no batching,
  `FixedMul` through a pointer), its game logic id's, its FPU fixed point
  for the 68060 only, and its compare-buffer C2P costs 13 ms a frame on
  a 25 MHz 68030 before it saves anything.
- **Load alignment: not the record buffers.** The program loads where
  GEMDOS puts it, and 2 bytes off a long costs 2.6% on a TT (1.4% under
  Hatari with gcc 13 + LTO). Moving the renderer's record buffers
  (`segcols`, `segtiers`, `planespans`, `planerows`, `maskedcols`) into
  aligned allocations changed nothing (1.4% -> 1.7%): the cost is spread
  over every static long and the stack. Only loading the program aligned
  cures it, or moving it once loaded, which TTDOOM now does
  (`atari_align.c`, above).
- **Spread the zoomed views' stores.** `C2P8_MERGE_FN` (sizes 3-5) still
  stores 2, 4 or 8 copies of each group in one burst. With more stores than
  merges, measure whether spreading still pays.
- **On a real TT:** the mixer's ST-RAM saving, which Hatari understates.
  (The C2P there scales like an in-cache loop, 1.5-1.6 times Hatari, so
  ST-RAM's stores don't bound it.)
- **TT line doubling in hardware (rejected).** Rewriting the TT's video
  counter from Timer B each line would display each line twice for free,
  but costs about 14,400 interrupts a second (about 7% of the CPU) to
  save the second line's stores (1.4 ms in Hatari). Only worth it if the
  C2P were bound by ST-RAM, which a real TT shows it isn't.
- **Scrambled chunky layout (rejected).** Pixels stored in the order the
  C2P's 8-bit pass produces would drop that pass (19% of a group's
  instructions) and cost columns nothing (`columnofs`), but spans,
  patches, wipes, the automap and screenshots would all need the order,
  and a span loop absorbing it doesn't fit the instruction cache.
- **The toolchain, what's left** (gcc 13, LTO and PGO: see above):
  value profiling (needs thread-local
  storage in a TOS program); tuning flags for gcc 13; vasm modules for the
  drawers and C2P.
- **`-mfastcall`: measured, not adopted.** Vincent Rivière's gcc 4.6.4 and
  13.3 (the toolkit's) don't have it; Thorsten Otto's Crossmint gcc does,
  with fastcall builds of libgcc, MiNTLib and fdlibm (what upstream STDOOM
  uses). With his gcc 15.2 + LTO under Hatari, `FASTCALL=1` gained 1-1.5%
  (TT low demo1 83.9 -> 83.3 ms, demo3 97.1 -> 95.6, high 125.0 -> 123.0),
  and gcc 15 was a little slower than gcc 13, so the net gain over gcc 13
  + LTO was under 1%. Against it: his toolchain installs where Vincent's
  gcc 13 does (one or the other in the toolkit), is prebuilt for x86_64
  only, and his `m68020-60` MiNTLib runs FPU instructions in `sscanf`
  (TTDOOM's config), crashing a Falcon without an FPU. Kept, so a fastcall
  toolchain still builds: `FASTCALL=1` gives its own build folders, and the
  C2P box loops are `cdecl` under `__FASTCALL__` (their asm reads the
  stack; gcc's fastcall passes pointers in a0/a1 and integers in d0-d2).
- **A 68882 build (`-m68881`): measured, not adopted** (2026-11-15).
  The game's only floating point was `m_fixed.c`'s `__HAVE_68881__` code
  (upstream STDOOM's, since removed): `FixedMul` as a `long long`
  product and `FixedDiv` as a `double` divide. Built that way (gcc 4.6.4, TT under
  Hatari) it ran 25% slower: demo1 low 78.7 -> 96.5 ms, high 115.9 ->
  140.2, demo3 low 89.9 -> 112.3, the game logic 6.1 -> 7.7 ms a tic.
  `-m68881` turns off `FIXEDMUL_MULS64`, and under `-m68020-60` gcc
  makes the 64-bit product a call to libgcc's `__muldi3` (15 ms a frame);
  the `(int)` of a `double` is a call to `__fixxfsi` too, since gcc won't
  emit `fintrz` for a 68040/060. The FPU's best case kept the inline
  `muls.l` and only divided on it (`fmove.l`, `fdiv.l`, `fscale.w #16`,
  `fintrz`, `fmove.l`, exact for the guarded quotients in extended
  precision: same hashes): 0.5% faster under Hatari, but **Hatari charges
  4-7 cycles a 68882 instruction**, `fdiv` included, where a real 68882's
  `fdiv` alone is about 100 clocks, more than the 68030's whole `divs.l`.
  With about 175 divides a frame there is nothing for an FPU to win on a
  TT, and Hatari can't time FPU code. Built again with that code gone
  (2026-12-07: `-m68881` for `-msoft-float`, gcc 4.6.4), the game has
  no floating point for gcc to put on the FPU: the only 68882
  instructions run are the sound VBL saving and restoring `fp0`-`fp1`
  (an interrupt handler that calls out). demo3 low 80.8 -> 81.0 ms,
  high 119.5 -> 120.2, the game logic 4.3 either way, same hash.
- **Smaller wins left:** the `divu.l` for `iscale`, now only for
  columns that draw (an approximation would be sub-texel: not adopted
  without Neil seeing frame differences); `R_StoreWallRange` (2.2 ms, 3K
  of straight-line code).
- **Falcon true colour (unexplored).** The 16-bit mode needs no C2P but
  doubles the bytes on a bus the video also reads. The cheap first test is
  to keep the 8-bit renderer and replace the Falcon C2P with an 8-to-16-bit
  table copy. If that isn't faster than the 53 ms C2P, the idea is dead. If
  it is, render straight into the page: `colormaps_w` shows the drawers
  barely change. Fuzz darkens by colour index, and palette flashes would
  need the table rebuilt. Confirm on a real Falcon, since Hatari may not
  model the video's share of the bus. The DSP is also unexplored.
- **Planar rendering (no C2P): rejected.** Walls and sprites are
  one-pixel-wide columns, so each pixel would be 8 bit read-modify-writes
  in ST-RAM, where the C2P costs a fraction of a store. It would also mean
  rewriting every drawer, fuzz, patches and wipes, to save at most the C2P.
  The TT has no chunky mode, so Falcon true colour is the only C2P-free
  route.

## Detail levels (F5, both programs, 2026-12-07)

ST and TT players launch from the desktop: speed options belong on F5, the
menus and `doomrc.cfg`, not on the command line, and in the programs there
are, not in more builds. F5 steps through `detaillevels[]` (`r_main.c`),
back to high after the last:

| N | F5 message                         | `detailshift` | Floors, ceilings | Sky        | Far decorations |
| - | ---------------------------------- | ------------- | ---------------- | ---------- | --------------- |
| 0 | High detail                        | 0             | textured         | textured   | drawn           |
| 1 | Low detail (the default)           | 1             | textured         | textured   | drawn           |
| 2 | Low detail, plain floors           | 1             | shaded           | textured   | drawn           |
| 3 | Potato detail                      | 2             | textured         | textured   | drawn           |
| 4 | Potato detail, plain floors        | 2             | shaded           | textured   | drawn           |
| 5 | Potato detail, flat floors and sky | 2             | flat             | one colour | hidden          |

- **Config:** `detaillevel` is still 0 (high) or 1 (low), so an older
  build reads the file; `fastdetail` (0-3) picks among the levels past
  high: level = `detaillevel ? 1 + fastdetail : 0` (`M_DetailLevel`,
  `M_SetDetailLevel`). `screen_melt 0` skips the melt between screens.
  From the command line: `-detail N` (saved on quitting, as F5's
  choice is) and `-nomelt` (this run only). Benchmarks:
  `run.sh LABEL levelN`.
- **Keep in step:** `detaillevels[]` and `NUMDETAILLEVELS`, the messages
  (`d_englsh.h`, `d_french.h`) and `m_menu.c`'s `detailmenu[]`, each
  level's picture (id's HIGH and LOW) or name in the menu font, and F5's
  message.
- **Potato (`detailshift` 2):** a view column is four screen columns, the
  view 80 across. On a 68020 the column and span loops store a pixel's
  four bytes with one `move.l` from `colormaps_l` (each colour in all four
  bytes, 34K, made by `R_InitLongColormaps` the first time potato is
  chosen); the 68000 stores four bytes. Fuzz and translated columns have
  `Potato` versions (the 68000's C drawers one body each with the shift a
  constant, `...At(shift)`, as the asm ones). Everything that tested
  `detailshift` now goes three ways (`R_DrawColumnsShift`, `R_FlushSpans`,
  `R_MapStagedSpans`, `R_FillPlaneColumns`, `R_RenderSegLoop`,
  `R_DrawVisSprite`).
- **The C2P:** potato's quads are pairs too, so `c2p8_pairs()` (any
  nonzero `detailshift`) converts the view with the pair C2P
  (`pagecheck.py`: no pixel wrong, 240 and 200 lines). A quad C2P was
  worked out and not built: a group still makes four plane longs, and
  spreading one register's bits to four costs what the pair C2P's
  doubling does (about 55 instructions a group against 56).
- **Plain floors (`PLANES_SHADED`):** each flat in its most common colour
  (`R_FlatColor`: counted the first time, then cached), lit by each span's
  distance as id's: the spans are made and staged as before, but only the
  rows' distances are worked out (`R_MapStagedPlainSpans`; the 68000's
  `R_MapPlainSpan`) and `R_FillSpan` fills them with long stores (no
  multiplies: gcc's for the counts cost 44 cycles each on a 68030, which
  Hatari charges 4). Under a powerup's fixed colormap there is no distance
  to light by, so the plane is filled by column as a flat one. A level
  loads only its flats' colours (`R_PrecacheLevel`), not the flats.
- **Flat floors (`PLANES_FLAT`):** one light for the whole plane (its
  sector's at distance `FLATLIGHTZ`, 128 units), so no spans:
  `R_FillPlaneColumns` fills the visplane's columns (the shift chosen
  once a plane). At
  low detail it was no faster than plain floors (73.4 against 72.8 ms),
  so only potato has it.
- **Flat sky (`flatsky`):** the sky texture's most common colour
  (`R_TextureColor`), full bright, filled as flat floors are. None of the
  demos shows the sky in its first 600 tics, so it is untimed.
- **Near sprites (`nearsprites`):** things that can't be shot
  (decorations, items, corpses) aren't drawn past 768 units
  (`R_ProjectSprite`). Worth 0-1%.
- **Game logic untouched:** demos 1-3 give their hashes at every level,
  and the fuzz streams are the same at every level.
- **Timings** (Hatari, 600 tics, size 10, gcc 4.6.4, ms a frame; TT at 32
  MHz, STDOOM on an 8 MHz STE at its default size 5, demo3):

  | Level                        | TT demo3 | TT demo1 | TT demo2 | STDOOM |
  | ---------------------------- | -------- | -------- | -------- | ------ |
  | High                         | 121.4    |          |          |        |
  | Low                          | 82.3     | 70.4     | 75.4     | 871    |
  | Low, plain floors            | 72.8     | 59.8     | 67.1     | 720    |
  | Potato                       | 65.2     | 55.9     | 60.1     | 706    |
  | Potato, plain floors         | 60.9     | 53.3     | 57.3     | 624    |
  | Potato, flat floors and sky  | 59.1     | 52.9     | 55.6     | 601    |

  The 200-line build: potato 59.6, flat 55.6 (demo3).

  A Falcon (16 MHz, VGA, no FPU; gcc 13 + LTO + PGO, 2026-12-08), demo3:
  levels 0-5 278.3, 196.2, 176.0, 154.9, 144.1, 135.6 ms (TOS 4.04 and
  EmuTOS within 0.1%; RGB the same as VGA).

  The release build (gcc 13 + LTO + PGO, `pgo.sh` trained as it now is),
  demo3, TT at 32 MHz: high 118.0, low 79.0, low with plain floors 69.7,
  potato 62.4, potato with plain floors 58.5, flat 55.7. HEAD before
  these levels, its profile recorded afresh: high 117.5, low 78.6 (with
  the profile then in git 116.6 and 78.9: PGO's own spread is about 1%).
  Trained on low and high alone, levels 2-4 ran 2-3.5% slower (72.2,
  64.0, 59.9) and high and low 0.4% faster.
- **The README's benchmark** (whole demo3, `-nosound`, size 10, 16 MHz,
  the release build moved onto a long: `ALIGN=1 CLOCK=16`, `-benchtics
  100000`), levels 0-5: 4.76, 7.13, 7.95, 9.28, 9.96, 10.66 fps; HEAD
  before them 7.16 in low detail. The flat level matches the 12.5 fps
  study's half-height view with untextured floors (10.59) without
  halving the rows. With repeated sight checks skipped (below) and the
  profiles recorded again: 4.75, 7.19, 8.00, 9.39, 10.04, 10.80 (a
  timedemo runs one tic a frame, so the game logic's saving is 1% of it).
  After a clean-up (plain floors' fills without multiplies, the fixed
  colormap filled by column) and the profiles recorded again: 4.73, 7.19,
  8.09, 9.39, 10.19, 10.77.
- **Profiling an LTO + PGO build:** a copy of `G_ReadDemoTiccmd` can be
  left that the demo doesn't run (the one it runs inlined in
  `G_Ticker`), so `run.sh`'s profile never starts ("no CPU profiling
  data available"): `PROFSTART=G_Ticker`. And comparing two LTO builds
  function by function misleads, since what is inlined where differs
  (here the wall drawer in `R_StoreWallRange` in one build, out of line
  in the other): compare a group's sum, or the hot loops' counts in
  `profile.txt`.

Do not regress:

- **The new paths stay out of the old loops.** `R_MapStagedPlainSpans`,
  `R_FillPlaneColumns`, `R_DrawUntexturedPlane`, `R_RenderSegLoopPotato`
  and `R_DrawVisSpriteColumnsPotato` are `noinline`, and `R_StageSpan`
  calls the plane's mapper with `plain` a constant, so the textured
  `R_MakeSpans` calls `R_MapStagedSpans` as before. Inlined, a dispatch
  between the two mappers added a million instructions to `R_DrawPlanes`
  over demo3 (in `R_MakeSpans`' loop), and potato's seg loop and sprite
  drawer pushed low detail's out of the instruction cache. High and low detail
  run the same instructions as before (the drawers checked by
  disassembly); what is left is layout, 0.3-0.5% with gcc 4.6.4.
- **The plain path shares the row caches** (`planerows[]`, the 68000's
  `cachedheight[]`) and leaves their steps stale. That holds because a
  frame's planes are all textured or all not (the level changes between
  frames) and `R_ClearPlanes` clears the caches every frame.
- **ARGS.TXT** (benchmark builds) is one line read into 256 bytes, at most
  31 arguments: a long list of `-benchshot`s pushes what follows off the
  end, so put `-detail` first.

## Doom8088 and repeated sight checks (2026-12-07)

Doom8088 (Frenkel Smeijers: GBADoom, itself PrBoom for the Game Boy
Advance, cut down for 8088 and 286 PCs) has a 68000 version,
`FrenkelS/Doom8088ST`, for any ST with 1 MB. What makes it fast:

- **Much less drawn:** a 3D view of 60x128 (pixels four wide, a 240x128
  window; 120 or 30 wide in other builds, a `.TOS` each), floors and
  ceilings untextured, no light diminishing, the WAD converted to 16
  colours beforehand (jWadUtil), and a C2P of a table lookup and a
  `movep.l` for 8 pixels (none in the 30-wide build, which draws into the
  planes). Episode 1 only, no music, no saves.
- **Game logic that isn't id's:** `FixedApproxDiv` (a times `0xffffffff /
  b`, which a long b leaves a few bits: 1.6% out at 1024 units, 3.1% at
  2048) for the aim and shot slopes and `P_PathTraverse`'s steps; in sight
  checks a 16-bit crossing fraction and the slopes as whole-unit heights
  times a reciprocal; and `P_CheckSight` keeps its last pair and answer,
  which nothing clears. Only demo3 is supported.
- **At most 4 tics a frame** (`maketic - gametic > 3`): below about 9 fps
  the game slows down.

Its game logic changes, timed in STDOOM (8 MHz STE, `-nodraw`, 600
tics, ms a tic; every build counting sight checks, so like for like):

|                                     | demo1 | demo2 | demo3 |
| ----------------------------------- | ----- | ----- | ----- |
| Exact                               | 71.9  | 76.6  | 94.7  |
| Doom8088's sight divisions          | 70.5  | 74.4  | 91.2  |
| Its sight cache                     | 55.8  | 58.8  | 75.9  |
| Both                                | 55.2  | 57.7  | 74.0  |
| Repeats skipped (exact, adopted)    | 57.9  | 59.0  | 76.7  |

The aim, shot and path divisions are 0.13% of STDOOM's game logic
(Hatari's call graph), so weren't built. Each build gave the demos'
hashes, but neither the divisions nor a cached answer carried across tics
is exact: not adopted. Sight checks were 41% of STDOOM's game logic.

- **Repeated sight checks (exact, both programs):** half the sight checks
  were one question asked twice. `P_LookForPlayers`' loop, written for four
  players, comes round to a lone player twice, so a monster that couldn't
  see them traced the same line again at once, with nothing moved. In the
  counting build the cache's hits (49-52% of calls) never differed from a
  fresh trace. `P_LookForPlayers` now notes who is out of sight
  (`outofsight`, a bit by `lastlook`) and skips the repeat: the same answer
  and the same lines marked (see "Line of sight" on `validcount`).
  STDOOM's game logic 19-23% less on an STE, a Mega STE's 56.0 -> 46.1
  ms a tic (demo3); TTDOOM (gcc 4.6.4, 32 MHz) demos 1-3 4.3, 4.4, 5.3 -> 3.5, 3.5,
  4.4 ms; real play at a TT's pace 5.40 -> 5.86 fps (demo1), 4.11 -> 4.61
  (demo3). Demo hashes and all 27 fuzz streams unchanged, and STDOOM's
  nine (E1M1-E1M9 plain) its own baseline's.
- **STDOOM is still not playable:** on a Mega STE (16 MHz + cache) 46 ms a
  tic is 1.6 s of game logic for a second of game: 62% speed at most with
  nothing drawn (51% before). Before this, real play there (demo3) was
  0.32 fps at 32% speed in low detail and 0.33 at 34% with flat floors and
  sky; on an 8 MHz STE 0.19 fps at 19-20%.
