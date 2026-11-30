#!/usr/bin/env python3
"""Cross-compile the Xbox 360 build (default.xex) with xsdk, and optionally package it for the console.

  python3 scripts/build_xbox360.py [--package] [--version 1.2.3.4] [--jobs N]

Run scripts/setup_xsdk.py once first. The .xex is the translated game and the portable machine (the desktop's
cmake/crusn_sources.cmake) with the frontend in src/platform/xbox360; it holds no ROM data. On the console the
game reads your own roms/crusnusa.zip beside default.xex, as the desktop build reads it beside crusn.

  build/xbox360/default.xex
  build/xbox360/package/CruisnUSA/...          with --package: the folder to copy to the console
  build/xbox360/package/crusn-<version>-xbox360.zip
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import setup_xsdk  # noqa: E402

FOLDER = "CruisnUSA"
NOTICES = [
    ("lib/adsp2100/LICENSE", "licenses/adsp2100-LICENSE.txt"),
    ("lib/miniz/LICENSE", "licenses/miniz-LICENSE.txt"),
]
README = """Cruis'n USA for the Xbox 360, version {version}
Built from {source}.

A port of the arcade game's original TMS320C30 code to portable C, running on the Xbox 360 through xsdk. The game
is not included: put your own MAME ROM set, version 4.5, at roms/crusnusa.zip inside this folder.

Copy this {folder} folder to a USB drive or the hard disk and start default.xex from your dashboard (Aurora,
XeXMenu, ...). Needs a console that runs unsigned code (RGH/JTAG, or a softmod such as BadUpdate).

Controls
  left stick            steer (in menus: one choice per push)
  D-pad left/right      steer, as the desktop's arrow keys
  right / left trigger  gas / brake
  RB / LB (D-pad up/down)  shift up / down
  X Y B                 view 1 2 3          A  radio
  Start                 start               Back  coin (on release)
  Back + Y              test switch         Back + X  service credit
  Back + Start          menu: sound, picture, widescreen, free play, steering, save and quit

Saves go to save/ in this folder: the cabinet's CMOS (adjustments, high scores) and the menu's settings. The log
is default.log. SAVE AND QUIT goes to the default dashboard; a file dashboard.txt here holding a .xex path (for
example usb:\\Aurora\\Aurora.xex) starts that instead.
"""


def run(command, env=None):
    print("+ " + " ".join(map(str, command)), flush=True)
    subprocess.run(list(map(str, command)), cwd=ROOT, env=env, check=True)


def source_description():
    try:
        sha = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, check=True, capture_output=True,
                             text=True).stdout.strip()
        return f"jgordon165/cruisin-usa@{sha}"
    except (OSError, subprocess.CalledProcessError):
        return "jgordon165/cruisin-usa"


def package(build, xsdk, version):
    out = build / "package"
    stage = out / FOLDER
    shutil.rmtree(out, ignore_errors=True)
    (stage / "licenses").mkdir(parents=True)
    (stage / "roms").mkdir()
    (stage / "save").mkdir()
    shutil.copy2(build / "default.xex", stage / "default.xex")
    for source, name in NOTICES:
        shutil.copy2(ROOT / source, stage / name)
    # What a game built with xsdk ships for xsdk's own notices (xsdk README.md, "Licence").
    shutil.copy2(xsdk / "LICENSE", stage / "licenses/xsdk-LICENSE.txt")
    shutil.copy2(xsdk / "THIRD_PARTY_NOTICES.md", stage / "licenses/xsdk-THIRD_PARTY_NOTICES.md")
    (stage / "README.txt").write_text(README.format(version=version, source=source_description(), folder=FOLDER),
                                      newline="\r\n")
    (stage / "roms/PUT_crusnusa.zip_HERE.txt").write_text(
        "Put your own MAME ROM set, version 4.5, here, named crusnusa.zip.\n", newline="\r\n")
    (stage / "save/.keep").write_text("")
    archive = out / f"crusn-{version}-xbox360.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                z.write(path, path.relative_to(out))
    return archive


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build-dir", type=Path, default=Path("build/xbox360"))
    ap.add_argument("--xsdk", type=Path, default=Path("extern/xsdk"), help="xsdk, as scripts/setup_xsdk.py built it")
    ap.add_argument("--toolchain", type=Path, default=setup_xsdk.default_toolchain())
    ap.add_argument("--jobs", type=int, default=min(os.cpu_count() or 2, 8))
    ap.add_argument("--package", action="store_true", help="also lay out and zip the folder for the console")
    ap.add_argument("--version", default="1.0.0.0", help="the .xex's version, four numbers")
    args = ap.parse_args(argv)
    if args.jobs < 1:
        ap.error("--jobs must be positive")
    parts = args.version.split(".")
    if len(parts) != 4 or not all(p.isdigit() for p in parts):
        ap.error("--version takes four numbers, as 1.2.3.4")
    xsdk = (ROOT / args.xsdk).resolve()
    toolchain = args.toolchain.expanduser().resolve()
    for need, fix in ((xsdk / "cmake/xsdk.cmake", "python3 scripts/setup_xsdk.py"),
                      (xsdk / "build/libxsdk.a", "python3 scripts/setup_xsdk.py"),
                      (setup_xsdk.compiler(toolchain), "python3 scripts/setup_xsdk.py (or --toolchain DIR)")):
        if not need.is_file():
            ap.error(f"missing {need}: run {fix}")

    build = (ROOT / args.build_dir).resolve()
    env = os.environ.copy()
    env["PATH"] = str(toolchain / "bin") + os.pathsep + env.get("PATH", "")
    run(["cmake", "-S", ROOT / "src/platform/xbox360", "-B", build, "-G", "Ninja",
         f"-DCMAKE_TOOLCHAIN_FILE={xsdk / 'cmake/xsdk.cmake'}", f"-DXSDK_TOOLCHAIN={toolchain}",
         "-DCMAKE_BUILD_TYPE=Release", f"-DCRUSN_X360_VERSION={args.version}"], env)
    run(["cmake", "--build", build, "--parallel", str(args.jobs)], env)
    xex = build / "default.xex"
    if not xex.is_file():
        raise RuntimeError(f"the build made no {xex}")
    print(f"\n{xex} ({xex.stat().st_size // 1024} KB)")
    if args.package:
        print(f"package: {package(build, xsdk, args.version)}")
    print("On the console: copy the CruisnUSA folder, then put your own roms/crusnusa.zip (version 4.5) in it.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.CalledProcessError, RuntimeError) as error:
        print(f"build_xbox360: {error}", file=sys.stderr)
        sys.exit(1)
