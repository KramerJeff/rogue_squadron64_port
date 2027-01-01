import argparse
import hashlib
import pathlib
import re
import struct
import sys
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

from test_apk import rom_hits

ROOT = pathlib.Path(__file__).resolve().parents[2]
SDL = "build/sdl2/SDL2-2.30.12"
ANGLE = "build/angle/files"
SHA1 = "ed42eed1ee2db646ff7ef94ba8c5421d164a4f0d"
PILOTS = (
    'The pilots of the new ships are based on "Star Wars X-wing Rebel Flight Suit (rigged)"\n'
    "(https://sketchfab.com/3d-models/star-wars-x-wing-rebel-flight-suit-rigged-efa36772d0984634ac6ed8a0e95f8d14)\n"
    "by tegnemaskin (https://sketchfab.com/tegnemaskin), licensed under CC BY 4.0\n"
    "(http://creativecommons.org/licenses/by/4.0/), and changed.\n"
)
README = """Rogue Squadron 64 {version} for Windows

You need your own copy of Star Wars: Rogue Squadron for the N64 (USA, version 1.0) as a .z64 file.
Its SHA-1 is {sha1}.

1. Unpack the whole folder. Keep the two .dll files next to RogueSquadron64.exe.
2. Start RogueSquadron64.exe. Windows may warn that the publisher is unknown, because the program isn't signed.
3. Pick your ROM. The game keeps its own copy and doesn't ask again.

A second window shows the Thor's bottom screen (radar, shields, objectives). Closing it moves those to the main window.

Saves, settings and logs are in %APPDATA%\\Rogue Squadron 64. To update, replace this folder; your saves stay.
If the game closes by itself, logs\\last_run.log there says why.

This is an unofficial fan project. It is not connected to or approved by the owners of Star Wars or the game.
"""
NOTES = """You need your own copy of Star Wars: Rogue Squadron for the N64 (USA, version 1.0) as a `.z64` file, with SHA-1
`{sha1}`. The downloads contain no ROM.

### Android (made for the AYN Thor; Android 13 or newer, arm64)

1. Download `{apk}` on the device and open it. Android asks you to allow installs from that app.
2. Open "Rogue Squadron 64" and pick your ROM.

To update, install the new file over the old one; your saves stay.

### Windows (64-bit Windows 10 or 11)

1. Download `{zip}` and unpack it.
2. Start `RogueSquadron64.exe` and pick your ROM. Windows may warn that the publisher is unknown.

To update, replace the folder; your saves are in `%APPDATA%\\Rogue Squadron 64`.

### Credits

{pilots}
The other licences are in the downloads. This is an unofficial fan project. It is not connected to or approved by the
owners of Star Wars or the game.
"""


def parse_version(text):
    match = re.fullmatch(r"(0|[1-9]\d*)\.(0|[1-9]\d?)\.(0|[1-9]\d?)", text.strip())
    if not match:
        raise SystemExit(f"'{text.strip()}' is not a version like 0.6.0")
    major, minor, patch = (int(p) for p in match.groups())
    return match.group(0), major * 10000 + minor * 100 + patch


def version():
    return parse_version((ROOT / "port/version.txt").read_text())


def asset_names(name):
    return f"RogueSquadron64-{name}-android-arm64.apk", f"RogueSquadron64-{name}-windows-x64.zip"


def icon(png):
    width, height = struct.unpack_from(">II", png, 16)
    return struct.pack("<HHHBBBBHHII", 0, 1, 1, width % 256, height % 256, 0, 0, 1, 32, len(png), 22) + png


def licences(root, mingw=None):
    parts = [
        ("Pilot models", PILOTS),
        ("Settings font", (root / "port/data/ui_font_licence.txt").read_text()),
        ("SDL 2", (root / SDL / "LICENSE.txt").read_text()),
        ("HIDAPI, part of SDL 2", (root / SDL / "src/hidapi/LICENSE-bsd.txt").read_text()),
    ]
    if mingw is not None:
        parts.append(("MinGW-w64 runtime", mingw.read_text()))
        parts.append(("ANGLE (libEGL.dll and libGLESv2.dll)", "See licences-angle.html.\n"))
    return "\n".join(f"{'=' * 78}\n{title}\n{'=' * 78}\n\n{text.strip()}\n" for title, text in parts)


def zip_files(root, name, exe, mingw):
    return {
        "RogueSquadron64.exe": exe.read_bytes(),
        "libEGL.dll": (root / ANGLE / "libEGL.dll").read_bytes(),
        "libGLESv2.dll": (root / ANGLE / "libGLESv2.dll").read_bytes(),
        "README.txt": README.format(version=name, sha1=SHA1).replace("\n", "\r\n").encode(),
        "licences.txt": licences(root, mingw).replace("\n", "\r\n").encode(),
        "licences-angle.html": (root / ANGLE / "LICENSES.chromium.html").read_bytes(),
    }


ZIP_NAMES = {"RogueSquadron64.exe", "libEGL.dll", "libGLESv2.dll", "README.txt", "licences.txt", "licences-angle.html"}


def windows_zip(root, name, exe, mingw, out):
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for file, data in zip_files(root, name, exe, mingw).items():
            z.writestr(f"RogueSquadron64-{name}/{file}", data)


def check_zip(path, rom, name):
    problems = []
    data = rom.read_bytes()
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        want = {f"RogueSquadron64-{name}/{n}" for n in ZIP_NAMES}
        if set(names) != want or len(names) != len(want):
            problems.append(f"the zip holds {sorted(names)}, expected {sorted(want)}")
        for n in names:
            hits = rom_hits(z.read(n), data)
            if hits:
                problems.append(f"{n} holds ROM bytes from {', '.join(hits)}")
    return problems


def checksums(files, out):
    lines = [f"{hashlib.sha256(f.read_bytes()).hexdigest()}  {f.name}\n" for f in files]
    out.write_text("".join(lines), newline="\n")


def notes(name):
    apk, zip_name = asset_names(name)
    return NOTES.format(sha1=SHA1, apk=apk, zip=zip_name, pilots=PILOTS)


def main():
    parser = argparse.ArgumentParser()
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("version")
    p = commands.add_parser("icon")
    p.add_argument("png", type=pathlib.Path)
    p.add_argument("out", type=pathlib.Path)
    p = commands.add_parser("licences")
    p.add_argument("out", type=pathlib.Path)
    p = commands.add_parser("windows")
    p.add_argument("exe", type=pathlib.Path)
    p.add_argument("mingw", type=pathlib.Path)
    p.add_argument("rom", type=pathlib.Path)
    p.add_argument("out", type=pathlib.Path)
    p = commands.add_parser("finish")
    p.add_argument("dir", type=pathlib.Path)
    args = parser.parse_args()
    if args.command == "version":
        print(*version())
    elif args.command == "icon":
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_bytes(icon(args.png.read_bytes()))
    elif args.command == "licences":
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(licences(ROOT), newline="\n")
    elif args.command == "windows":
        name = version()[0]
        windows_zip(ROOT, name, args.exe, args.mingw, args.out)
        problems = check_zip(args.out, args.rom, name)
        for problem in problems:
            print(f"FAIL: {problem}")
        return 1 if problems else 0
    elif args.command == "finish":
        name = version()[0]
        checksums([args.dir / n for n in asset_names(name)], args.dir / "SHA256SUMS.txt")
        (args.dir / "notes.md").write_text(notes(name), newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
