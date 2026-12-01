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
| Display | `video_xenos.c`, `shaders/blit.*` | the decoded 512x400 (or 712x400) screen as one textured quad on 720p, 4:3 or square pixels; text through `xsdk_text` |
| Sound | `audio_xenos.c` | the DCS board (ADSP-2105) on its own core, 31,250 Hz stepped to 48 kHz, as `sdl_audio.c` |
| Controls | `pad_map.c`, `input_xenos.c` | controller 1 (`XamInputGetState`) to the cabinet's switches, wheel and pedals (`src/portable/input.h`) |
| Build | `CMakeLists.txt`, `../../../scripts/setup_xsdk.py`, `../../../scripts/build_xbox360.py` | |

## Portability fixes in the shared code

The Xbox 360's PowerPC is 32-bit and big-endian; the desktop and web targets
are little-endian, and the PC 64-bit. The core already keeps the board's
memory as 32-bit words and builds them from the ROM's byte lanes by shifts, so
it needed little:

- `src/portable/c3x_float.c` used `__int128`, which 32-bit PowerPC doesn't
  have. Its values never exceed 2^33, so it is `int64_t` now: the same
  results (`tools/c3x_probe.c`, every operation, before and after).
- `c3x_fix` (`FIX`) converted with `(int)floor(x)`, undefined in C outside the
  integer range: x86 gave `0x80000000` either way, PowerPC saturates. The
  C3x saturates to `0x7fffffff` or `0x80000000` (as MAME's TMS3203x core
  does), so it does that explicitly now, on every host. This changes the
  desktop's result only for values out of range.
- The adsp2100 interpreter (DCS) was built `LSB_FIRST` whatever the target;
  `cmake/crusn_sources.cmake` picks `MSB_FIRST` on big-endian targets.

## Big-endian checks

`tools/c3x_probe.c` (every C3x float operation over two million operand
pairs), `tools/rom_lane_probe.c` (the ROM loader on a synthetic 4.5 set) and
`tools/x360_pad_test.c` (the controller mapping) need no ROM and print or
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
(a minute of attract mode, a screen hash every second; add `--widescreen`).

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
| Back (on release) | coin |
| Back + Y / Back + X | test switch / service credit |
| Back + Start | menu |

The menu: resume, sound and volume, picture smooth or sharp, shape (the
arcade monitor's 4:3 or square pixels, as the desktop's window), widescreen
(712x400, [details](widescreen.md); from the next start), free play (the
cabinet's adjustment, on by default as on the desktop), steering smooth or
direct, steering inverted, stick dead zone, boot screens, save and quit.

The cabinet's CMOS (adjustments, audits, high scores) is kept in
`save/cmos.bin` beside `default.xex`, loaded before the boot code checks it
as a real cabinet's battery-backed RAM, and saved every five seconds while it
changes and on leaving; the menu's settings in `save/xbox360.bin`. Each is
written beside and then moved over the old one, kept as `.bak`, since Xbox
Home can end a title without warning.

SAVE AND QUIT goes back to the default dashboard. With a Dashlaunch default
set to Aurora (XeUnshackle), that is Aurora. A `dashboard.txt` beside
`default.xex` holding a `.xex` path (`usb:\Aurora\Aurora.xex`) starts that
instead, but on BadUpdate an unsigned dashboard started from homebrew fails;
the default-dashboard route is the dependable one there. The Guide pauses the
game, and so does a disconnected controller.

The log, `default.log` beside the `.xex`, has a line every two seconds: game
frames and shown frames per second, interrupts per second (57 is the board's),
any dropped after a stall, milliseconds per game frame in `MAINLOOP`, `INT0`,
decoding and upload, and waiting for the display, and silent audio frames.

**Status.** Compiles for the console in CI; the core's results are checked
big-endian under qemu. Not yet run on a console: speed on the Xenon is
unmeasured, and the log is there to measure it.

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
  original and widescreen. Set up once (Settings, Secrets and variables,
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

- A console run: frame rate, sound and the controls on hardware.
- A wheel, force feedback, link play, rebindable controls.
