# Xbox 360 port

A `default.xex` for a homebrew-enabled Xbox 360 (RGH/JTAG, or a softmod such as
BadUpdate), built with [xsdk](https://github.com/xenosworks/xsdk), an open
homebrew SDK for the retail kernel. It is the same translated game
(`src/game`) and portable machine (`src/portable`) as the desktop and web
builds, with a third host in `src/platform/xbox360` in place of SDL. Nothing in
`src/game` changes for it, and no ROM data is compiled in: the game reads your
own `roms/crusnusa.zip` at run time, as the desktop build does.

The pipeline follows the Daytona USA port's
([jgordon165/daytona-arcade-recomp](https://github.com/jgordon165/daytona-arcade-recomp),
`platform/xbox360`): the same xsdk pin, toolchain cache, big-endian checks
under qemu, save handling and dashboard exit.

| Piece | File | What it does |
| --- | --- | --- |
| Main loop and menu | `main.c` | ROM check, the 57 Hz interrupt clock driving `INT0`/`MAINLOOP` as `sdl_main.c` does, CMOS saves, the menu, the log |
| GPU renderer | `gpu_quads.c`, `shaders/quad.*`, `quad_model.h` | the frame's quads drawn by Xenos at 720p from the display list (below) |
| Display | `video_xenos.c`, `shaders/blit.*`, `shaders/overlay.frag` | the CPU renderer's 512x400 (or 712x400) screen as one textured quad, 4:3 or square pixels; the GPU renderer's overlay; text through `xsdk_text` |
| Sound | `audio_xenos.c` | the DCS board (ADSP-2105) on its own core, 31,250 Hz stepped to 48 kHz, as `sdl_audio.c` |
| Controls | `pad_map.c`, `input_xenos.c` | controller 1 (`XamInputGetState`) to the cabinet's switches, wheel and pedals (`src/portable/input.h`) |
| Build | `CMakeLists.txt`, `../../../scripts/setup_xsdk.py`, `../../../scripts/build_xbox360.py` | |

## The GPU renderer

The board's polygon chip fills screen-space quads: four corners, a texel per
corner in a 256x256 page of 8-bit texels in wave RAM, a palette base, and
flags (texture mapping, zero suppress, non-zero replacement, dither). The
desktop fills them on the CPU (`src/portable/output.c`) into a 512x400 page
of colour RAM indices. On the Xbox 360, by default, Xenos fills them at 720p:

- **The display list** (`src/portable/display_list.h`). With it on,
  `port_output_fpga` records each quad for the write page instead of filling
  it; the game's full-page fill (its clear, at each page flip) starts the
  page's list again, without writing the 262,144 words; any other screen
  write (the test screens' text) goes into an overlay. Off, nothing changes:
  the desktop and web builds never turn it on.
- **Textures.** Wave RAM's 4M texels are one 2048x2048 R8 texture. `DECOMPRESS`
  (`src/game/comp.c`) reports the words it writes and those rows are copied;
  a rolling check compares 32 rows a frame with what the GPU has, so anything
  else that writes wave RAM is caught within 64 frames. Colour RAM is a
  256x128 texture, converted when it changes.
- **The shader** (`shaders/quad.frag`). The V-Unit doesn't split a quad into
  triangles: each row's span runs between the quad's left and right edges,
  texel coordinates interpolated along the edges, then across the span. The
  GPU draws two triangles for coverage only; each pixel works out its span
  from all four corners (every vertex carries the whole quad), then the
  texel, zero suppress, replacement, dither (in the board's pixel grid) and
  the palette. So the picture is the board's, at the display's resolution.
- **The board's edges.** The board fills a quad's right and bottom edges too
  (`crusn_make_vertices_inclusive`): quads that abut overlap by a row or a
  column, and which one wins is part of the picture (the title screens are
  built that way). The GPU's quad is drawn so it covers the same pixels at
  any resolution: each horizontal or vertical edge half a pixel out (every
  pixel centre on it is in), slanted edges where they are (the board's
  staircase averages out on them). The span takes the board's corners,
  nudged as `output.c` nudges them.
- **Checked without a console.** `quad_model.h` is the shader in C, step for
  step. `tools/gpu_quad_test.c` draws random quads (every flag combination,
  slivers, quads past the screen) with it and with `output.c`, through the
  display list: 99.9% of 15 million pixels get the same colour index, the
  same on both byte orders. With the ROM set, `game-probe --page-at` draws
  real frames both ways at the board's resolution: title screens 100% the
  same; race frames 98.4 to 98.9%, and of the rest 96% are within a pixel of
  where two quads meet on a slant (the board's staircase against the GPU's
  line) and most of the others texel rounding. Turning the list on changes
  nothing in the game: the cars' positions and speeds are bit for bit the
  same. The shaders are compiled by xost in every build.

The menu's RENDERER switches between the GPU's (720p) and the CPU's
(512x400, through the PICTURE filter) while the game runs.

## Portability fixes in the shared code

The Xbox 360's PowerPC is 32-bit and big-endian; the desktop and web targets
are little-endian, and the PC 64-bit. The core already keeps the board's
memory as 32-bit words and builds them from the ROM's byte lanes by shifts, so
it needed little:

- `OROMDATA` (a model's header in ROM) declared its counts word as two `u16`
  fields; it is `vertex_count - 1` in the low half and `polygon_count - 1`
  in the high half, so on a big-endian host the two swapped. Collision then
  read the road's polygons from the wrong place and the cars floated. One
  `u32` now, read with shifts (`OROMDATA_VERTEX_COUNT`, `_POLYGON_COUNT`),
  as `dirq.c` already read it. No other struct in `src/game` lays sub-word
  fields over ROM or RAM words.
- `src/portable/c3x_float.c` used `__int128`, which 32-bit PowerPC doesn't
  have. Its values never exceed 2^33, so it is `int64_t` now: the same
  results (`tools/c3x_probe.c`, every operation, before and after).
- `c3x_fix` (`FIX`) converted with `(int)floor(x)`, undefined in C outside the
  integer range: x86 gave `0x80000000` either way, PowerPC saturates. The
  C3x saturates to `0x7fffffff` or `0x80000000` (as MAME's TMS3203x core
  does), so it does that explicitly now, on every host. This changes the
  desktop's result only for values out of range.
- The adsp2100 interpreter (DCS) was built `LSB_FIRST` whatever the target;
  `cmake/crusn_sources.cmake` picks `MSB_FIRST` on big-endian targets. Its
  boot loader then read the sound CPU's program with MAME's big-endian byte
  positions, meant for a ROM region in host order, not the byte stream
  `dcs_board.cpp` passes: the first console builds had no sound. It reads the
  stream the same way on every host now (`tools/dcs_boot_probe.cpp`).

## Big-endian checks

`tools/c3x_probe.c` (every C3x float operation over two million operand
pairs), `tools/rom_lane_probe.c` (the ROM loader on a synthetic 4.5 set),
`tools/dcs_boot_probe.cpp` (the sound CPU's boot loader),
`tools/gpu_quad_test.c` (the GPU renderer's shader model against the CPU's)
and `tools/x360_pad_test.c` (the controller mapping) need no ROM and print or
check the same results on every host. Build them for the PC and for 32-bit
big-endian PowerPC Linux, the console's byte order and word size, and compare:

```sh
sudo apt install ninja-build g++-powerpc-linux-gnu qemu-user-static
cmake -S . -B build/le -G Ninja -DCMAKE_BUILD_TYPE=Release -DCRUSN_DESKTOP_APP=OFF -DCRUSN_TRACE=OFF
cmake -S . -B build/be -G Ninja -DCMAKE_BUILD_TYPE=Release -DCRUSN_DESKTOP_APP=OFF -DCRUSN_TRACE=OFF \
  -DCMAKE_TOOLCHAIN_FILE=src/platform/xbox360/cmake/ppc-linux-qemu.cmake
cmake --build build/le && cmake --build build/be
diff <(build/le/c3x-probe) <(qemu-ppc-static build/be/c3x-probe)
ctest --test-dir build/le && ctest --test-dir build/be
```

`CRUSN_DESKTOP_APP=OFF` builds the core and its probes without SDL or curl.
With your ROM set in `roms/crusnusa.zip`, `game-probe` compares the game
itself: `diff <(build/le/game-probe 3420) <(qemu-ppc-static build/be/game-probe 3420)`
(a minute of attract mode, a screen hash every second; add `--widescreen`),
and `dcs-probe` the sound board: `diff <(build/le/dcs-probe) <(qemu-ppc-static build/be/dcs-probe)`.
`game-probe` can also play: `PROBE_FREE_PLAY=1`, `PROBE_START=600,900,1200,1500,1800` (Start held 6 ticks from each)
and `PROBE_GAS_FROM=1500` (`PROBE_GAS_TO`, `PROBE_GAS` 0-255) start a race at Golden Gate Park on the gas, and
`PROBE_SHOTS=dir` saves the shown page as `dir/<tick>.bmp` at each hash line. To reach what a win shows,
`PROBE_FIRST=1` holds the player in 1st with time on the clock (the trophy girl, the free race), and `PROBE_WAVE=14`
with `PROBE_WAVE_FROM=10600` (and `PROBE_WAVE_TO=16000`) makes the first race the last leg, so the White House finale
follows it. `PROBE_RACE=n` (0 Golden Gate Park to 13 Washington DC) with `PROBE_RACE_FROM=600` and `PROBE_RACE_TO=1500`
picks leg n at the track select; add `PROBE_USA=1` to race coast to coast from it (as a player buying into a game under
way), so the legs after it load at each finish line, and keep `PROBE_START` pressing Start for the screens between
legs. That reaches any leg change under qemu in under an hour.

**Race frames.** The interrupt clock holds while a game frame is due: when a frame runs long the board's game time
(the race clock counts interrupts, the cars move by `NFRAMES` a frame) slows as a whole, as on the board, instead of the
checkpoint timer running on while the cars wait (the first GPU build lost races to it at 6 fps). Two things made those
frames slow. The translation of `DISPLAY` had lost `TRIVIAL_REJECTION`'s far and screen tests (`DIRQ.ASM`, restored;
the sides widened by the widescreen margins). And races set `NOAERASE`, so `FASTCLR` skips the page clear that starts
the page's display list again: the list grew to its 16,384-quad cap, ~12,300 quads a frame, most of them older frames
drawn again under the new one. With the infinity sky on (`MINFIN`), or inside a tunnel (`MINTUNNEL`, its walls), the
frame covers the page, so the list starts again there too: 1,400 to 2,800 quads a race frame, with the GPU's frames
98-99.6% the CPU rasterizer's, as before. `PROBE_QUADS=1` adds the page's quad count and `NOAERASE` to each hash line,
which is how the tunnel's pile-up (6-8 fps on the console, 11,000-15,000 quads) was found. 

**Drawn at the board's size.** The GPU renderer draws a frame at the board's own size (512 or 712 by 400) into eDRAM
after the display's target, then scales it up into the display's game rectangle, as the CPU renderer's frame is
(the video setting's SMOOTH or SHARP). Drawn at 720p instead, the slivers between neighbouring quads that the
board's rasterizer covers (all but a few pixels a frame at its size) showed as seams, and keeping the last 720p frame
under the next to fill them showed earlier frames through. At the board's size the GPU's frames are 98-99.8% the CPU
rasterizer's (`game-probe --gpu --page-at`). That target stays in eDRAM from frame to frame, so a page the list started
again without the game's clear (`unerased`) is drawn over the last frame with no fill, and its few uncovered pixels show
it, as the board's do.

**Frames in flight.** The console keeps three front buffers and three GPU vertex buffers (`X360_FRAMES_IN_FLIGHT`).
With two, a frame that took a little over one refresh (a race frame is ~18 ms of game and ~6 ms of drawing) waited for
the next one before it could start drawing the one after: races settled at 20 fps where the board runs 28.5.

## You need

- Linux (Debian, Ubuntu, or WSL) for the toolchain: `build-essential ninja-build cmake python3 curl xz-utils bzip2
  texinfo bison flex libgmp-dev libmpfr-dev libmpc-dev glslang-tools`.

## Build

```sh
python3 scripts/setup_xsdk.py                   # once: xsdk (pinned) and its GCC 15 toolchain into ~/xsdk-gcc (~1 hour)
python3 scripts/build_xbox360.py --package
```

`build/xbox360/default.xex`, and with `--package` the folder to copy,
`build/xbox360/package/CruisnUSA/`, zipped as `crusn-<version>-xbox360.zip`.

## On the console

Copy `CruisnUSA/` to a USB drive or the hard disk, put your MAME ROM set,
version 4.5, at `CruisnUSA/roms/crusnusa.zip`, and start `default.xex` from
Aurora or any dashboard. A missing or wrong set shows why and waits (A tries
again). ZIP only.

| Controller | Cabinet |
| --- | --- |
| left stick | the wheel: its position in the race; in car and track selection, one choice per push |
| D-pad left / right | the wheel as the desktop's arrow keys |
| right / left trigger | gas / brake |
| RB / LB, D-pad up / down | shift up / down, through the four gears (as the desktop's 1-4 keys) |
| X Y B | view 1, 2, 3 |
| A | radio |
| Start | start |
| Back (tap), or Back + Start | menu: settings, and QUIT TO DASHBOARD (A twice) |

No coin door yet: the port hasn't translated the game's coin routines (`COIN1`, `SERV_COIN` in `src/game/coin.c` are
`UNIMPL`, and a coin stopped the game), so the cabinet stays on free play. The mapping for a coin (Back), the test
switch (Back + Y) and a service credit (Back + X) is kept in `pad_map.c`, built with `CRUSN_X360_COIN_DOOR`.

The menu: resume, renderer (the GPU's or the CPU's, both at the board's size), sound and volume, picture smooth or sharp, shape (the
arcade monitor's 4:3 or square pixels, as the desktop's window), widescreen
(712x400, [details](widescreen.md); from the next start), steering smooth or
direct, steering inverted, stick dead zone, boot screens, save and quit.

The cabinet's CMOS (adjustments, audits, high scores) is kept in
`save/cmos.bin` beside `default.xex` (written beside and renamed over the old
copy; on a drive that can't rename, such as a FAT32 USB stick, written in place), loaded before the boot code checks it
as a real cabinet's battery-backed RAM, and saved every 30 seconds while it
changes (its audits do every second of play), on opening the menu and on leaving. The write runs on a thread of its
own (`cmos_writer` in `main.c`): on the game's thread a USB stick's write stalled a frame at each save; the menu's settings in `save/xbox360.bin`. Each is
written beside and then moved over the old one, kept as `.bak`, since Xbox
Home can end a title without warning.

**Hang reports.** xsdk can't read another thread's registers, and a fault on the game's thread stops the console with
nothing logged, so the build leaves a trail: with `CRUSN_BREADCRUMBS` (this build only) each translated function's
`TRACE_EVENT` stores its name in a ring of 64 (`src/portable/trace.h`), and the game's and the audio thread's loops
note what they are doing. If the game's loop stops for 3 seconds outside the menu, a watchdog thread
(`hang_watchdog`, `main.c`) logs `hang:` lines: both threads' phases, the count of functions entered, and the last 64
of them, again every 10 seconds up to five times. The count still rising between reports is a loop in the game; not
rising, a wait or a fault. Without a `hang:` line, a frozen log means the whole console stopped.

For the first 20 seconds the game shows "Back: menu, settings and quit to dashboard". Back alone opens the menu only
without a coin door (`CRUSN_X360_COIN_DOOR`, where a Back tap is a coin); Back + Start always does. B, Back or Start
close it, and what is still held as it closes reaches the game as no new press (`x360_pad_hold`). QUIT TO DASHBOARD
asks for A a second time, then saves the settings and CMOS and ends the title.

QUIT TO DASHBOARD goes back to the default dashboard. With a Dashlaunch default
set to Aurora (XeUnshackle), that is Aurora. A `dashboard.txt` beside
`default.xex` holding a `.xex` path (`usb:\Aurora\Aurora.xex`) starts that
instead, but on BadUpdate an unsigned dashboard started from homebrew fails;
the default-dashboard route is the dependable one there. The Guide pauses the
game, and so does a disconnected controller.

The log, `default.log` beside the `.xex`, has a line every two seconds: game
frames and shown frames per second, interrupts per second (57 is the board's),
any dropped after a stall and any held for a slow frame, milliseconds per game frame in `MAINLOOP`, `INT0`,
the screen (the GPU's vertices, or the CPU's decoding and upload), and waiting
for the display, and silent audio frames. With the GPU renderer, a `gpu:`
line: quads a frame, the CPU's milliseconds building them, quads dropped,
overlay pixels, texel rows copied (and how many the rolling check found) and
palette uploads.

**Status.** Runs on a console. The first pass had no sound and cars that
floated off the road: both were byte-order bugs (the DCS boot loader, above;
`OROMDATA`'s counts, below), found and checked with the ROM set under qemu.
The GPU renderer is checked off the console (above); its console run is next.

The port itself is unfinished upstream (`UNIMPL()` in 266 places): attract
mode stops after about two minutes, at `CAR_FIRE` (`src/game/backgrnd.c`),
on the desktop as on the console.

## CI

`.github/workflows/xbox360.yml`, on changes to the code or this port:

- **big-endian**: the core and the ROM-free probes built for the PC and for
  big-endian PowerPC (`src/platform/xbox360/cmake/ppc-linux-qemu.cmake`,
  run by `qemu-ppc-static`); the outputs compared; every test run on both.
- **xex**: `scripts/setup_xsdk.py` (the toolchain cached per xsdk pin; the
  first run builds it, about an hour), then `build_xbox360.py --package`;
  the package is uploaded as the `crusn-xbox360` artifact.
- **rom-parity**, only when `CRUSN_ROMS_REPO` is set: `game-probe` from your
  ROM set on both byte orders, the same screens for a minute of attract mode,
  original and widescreen; and `dcs-probe`, the same sound. Set up once (Settings, Secrets and variables,
  Actions): variable `CRUSN_ROMS_REPO`, a private repository with
  `crusnusa.zip` at its root; secret `CRUSN_ROMS_TOKEN`, a fine-grained token
  with Contents: read on it. The job refuses a public ROM repository.

## Releases

`.github/workflows/xbox360-release.yml`: push a tag `xbox360-v1.2.3`, or run
it by hand with a version. It runs the checks above (with the version in the
`.xex`) and attaches `crusn-<version>-xbox360.zip` to a release of this
repository, as the desktop packages are. To publish to another repository
instead, set variable `CRUSN_RELEASE_REPO` and secret `CRUSN_RELEASE_TOKEN`
(Contents: read and write on it).

## Third-party

- **xsdk**, https://github.com/xenosworks/xsdk, commit
  `9e6de98f6b5d737bce0fecd2864edae94bdd2637` (MIT), the Daytona port's pin.
  Fetched by `scripts/setup_xsdk.py` into git-ignored `extern/xsdk` and built
  unmodified; `libxsdk.a` is linked into `default.xex`. Its `LICENSE` and
  `THIRD_PARTY_NOTICES.md` go into each package's `licenses/`, with the
  vendored adsp2100 and miniz licences.
- The toolchain (GCC 15, binutils, newlib for `powerpc-xsdk-elf`) is built by
  xsdk's `tools/toolchain/build.sh` from GNU's release archives, checked by
  SHA-256.
- Test only: Ubuntu's `g++-powerpc-linux-gnu` and `qemu-user-static`.

## Not done yet

- The GPU renderer and sound on hardware: frame rate, the quad counts, the texture copies.
- Filtered textures at 720p (the board's are point sampled; the GPU's are too, for now).
- A wheel, force feedback, link play, rebindable controls.
