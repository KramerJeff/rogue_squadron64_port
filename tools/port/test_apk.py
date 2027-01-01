import pathlib
import struct
import sys
import zipfile

LIBS = {"lib/arm64-v8a/librs64.so", "lib/arm64-v8a/libSDL2.so"}
PAGE = 16384
PROBE_OFFSETS = [0x40, 0x1000, 0x10000, 0x100000, 0x400000, 0x800000, 0xC00000, 0xFFF000]


def string_pool(axml):
    pos = 8
    while pos + 8 <= len(axml):
        kind, header, size = struct.unpack_from("<HHI", axml, pos)
        if kind == 0x0001:
            count, _, flags, strings_start, _ = struct.unpack_from("<IIIII", axml, pos + 8)
            utf8 = flags & 0x100
            out = []
            for i in range(count):
                (off,) = struct.unpack_from("<I", axml, pos + header + i * 4)
                p = pos + strings_start + off
                if utf8:
                    n = axml[p]
                    p += 2 if n & 0x80 else 1
                    n = axml[p]
                    if n & 0x80:
                        n = ((n & 0x7F) << 8) | axml[p + 1]
                        p += 1
                    p += 1
                    out.append(axml[p:p + n].decode("utf-8", "replace"))
                else:
                    (n,) = struct.unpack_from("<H", axml, p)
                    p += 2
                    if n & 0x8000:
                        (lo,) = struct.unpack_from("<H", axml, p)
                        n = ((n & 0x7FFF) << 16) | lo
                        p += 2
                    out.append(axml[p:p + n * 2].decode("utf-16-le", "replace"))
            return out
        if size == 0:
            break
        pos += size
    return []


def varied_run(rom, offset):
    for _ in range(len(rom) // 64):
        if len(set(rom[offset:offset + 64])) >= 16:
            break
        offset = (offset - 64) % (len(rom) - 64)
    return offset


def data_offset(apk_bytes, info):
    name_len, extra_len = struct.unpack_from("<HH", apk_bytes, info.header_offset + 26)
    return info.header_offset + 30 + name_len + extra_len


def rom_hits(data, rom):
    offsets = [varied_run(rom, o) for o in PROBE_OFFSETS]
    return [hex(o) for o in offsets if rom[o:o + 64] in data]


def check(apk_path, rom_path, release=False):
    problems = []
    raw = apk_path.read_bytes()
    z = zipfile.ZipFile(apk_path)
    infos = z.infolist()
    libs = {i.filename for i in infos if i.filename.startswith("lib/")}
    if libs != LIBS:
        problems.append(f"lib/ holds {sorted(libs)}, expected {sorted(LIBS)}")
    for i in infos:
        if i.filename in LIBS:
            if i.compress_type != zipfile.ZIP_STORED:
                problems.append(f"{i.filename} is compressed")
            if data_offset(raw, i) % PAGE:
                problems.append(f"{i.filename} starts at {data_offset(raw, i):#x}, not 16 KiB-aligned")
    if "AndroidManifest.xml" not in z.namelist():
        problems.append("no AndroidManifest.xml")
    else:
        strings = string_pool(z.read("AndroidManifest.xml"))
        for want in ("rs64.app", "android.permission.VIBRATE"):
            if want not in strings:
                problems.append(f"manifest lacks {want}")
        if release == ("debuggable" in strings):
            problems.append("a release must not be debuggable" if release else "manifest lacks debuggable")
        if "android.permission.INTERNET" in strings:
            problems.append("manifest asks for INTERNET")
    if "assets/licences.txt" not in z.namelist():
        problems.append("no assets/licences.txt")
    skipped = False
    if rom_path.is_file():
        rom = rom_path.read_bytes()
        for i in infos:
            hits = rom_hits(z.read(i.filename), rom)
            if hits:
                problems.append(f"{i.filename} holds ROM bytes from {', '.join(hits)}")
    else:
        skipped = True
    return problems, skipped


def main():
    apk = pathlib.Path(sys.argv[1])
    rom = pathlib.Path(sys.argv[2])
    if not apk.is_file():
        print(f"SKIP: no APK at {apk}")
        return 77
    problems, skipped = check(apk, rom, "--release" in sys.argv[3:])
    for p in problems:
        print(f"FAIL: {p}")
    if problems:
        return 1
    if skipped:
        print("SKIP: no ROM, so the ROM byte search did not run")
        return 77
    print(f"{apk.name}: libs, manifest and ROM search ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
