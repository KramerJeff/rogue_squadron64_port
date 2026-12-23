#!/usr/bin/env python3
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import zipfile

try:
    import numpy as np
    from PIL import Image
except ImportError:
    np = None
    Image = None

DESCRIPTION = """Package upscaled HD PNGs (hd_src/) into a mipmapped KTX2 (ASTC 4x4) ZIP_STORED pack.

Reads hd_src/ (and hd_src/manifest.json), generates full mipmap chains with alpha-border color
bleeding, compresses each level to ASTC 4x4 via astcenc (or uncompressed RGBA8 with --format rgba8),
wraps each texture in a KTX 2.0 container, and writes an uncompressed ZIP_STORED archive containing
manifest.json, index.bin + <rel>.ktx2 entries for fast offset-based loading in the Android GLES3 port.

index.bin is the binary index rs64 reads. Packs made before it existed have only manifest.json;
add the index to one with --add-index PACK.zip (the pack is rewritten through a temporary copy).

--base PACK.zip starts from an existing pack of the same format: its entries are kept as they are, except those that
--src also has, which are replaced.
"""

KTX2_MAGIC = b"\xabKTX 20\xbb\r\n\x1a\n"
KTX2_HEADER_STRUCT = struct.Struct("<12s13I2Q")
KTX2_LEVEL_STRUCT = struct.Struct("<3Q")

VK_FORMAT_R8G8B8A8_UNORM = 37
VK_FORMAT_ASTC_4x4_UNORM_BLOCK = 157
GL_RGBA8 = 0x8058
GL_COMPRESSED_RGBA_ASTC_4x4_KHR = 0x93B0

INDEX_NAME = "index.bin"
INDEX_MAGIC = b"RS64HDI1"
INDEX_HEADER_STRUCT = struct.Struct("<8sII")
INDEX_ENTRY_STRUCT = struct.Struct("<QIIIIHHHH")
KTX2_MAX_DIMENSION = 16384

ASTC_FILE_MAGIC = b"\x13\xab\xa1\x5c"
ASTC_FILE_HEADER_SIZE = 16


class PackBuildError(Exception):
    pass


BACKDROP_SIZES = {"title": (512, 448), "credits": (640, 300), "music": (512, 300), "team": (512, 300)}
BACKDROP_SIZES.update({f"back{i}": (512, 448) for i in range(1, 8)})
BACKDROP_SIZES.update({f"planet_{i}": (640, 128) for i in range(4)})


def mip_count(w, h):
    return int(math.floor(math.log2(max(w, h)))) + 1


def mip_size(w, h, level):
    return max(1, w >> level), max(1, h >> level)


def astc_4x4_bytes(w, h):
    return ((w + 3) // 4) * ((h + 3) // 4) * 16


def _shift(a, dy, dx):
    out = np.zeros_like(a)
    h, w = a.shape[:2]
    ys, yd = (slice(0, h - dy), slice(dy, h)) if dy >= 0 else (slice(-dy, h), slice(0, h + dy))
    xs, xd = (slice(0, w - dx), slice(dx, w)) if dx >= 0 else (slice(-dx, w), slice(0, w + dx))
    out[yd, xd] = a[ys, xs]
    return out


def bleed_rgba(rgba, max_iter=16):
    a = rgba[..., 3]
    if (a > 0).all() or not (a > 0).any():
        return rgba
    rgb = rgba[..., :3].astype(np.float32)
    known = a > 0
    for _ in range(max_iter):
        if known.all():
            break
        k = known[..., None].astype(np.float32)
        acc = np.zeros_like(rgb)
        cnt = np.zeros(known.shape + (1,), np.float32)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dy == 0 and dx == 0:
                    continue
                acc += _shift(rgb * k, dy, dx)
                cnt += _shift(k, dy, dx)
        fill = (~known) & (cnt[..., 0] > 0)
        rgb[fill] = acc[fill] / cnt[fill]
        known |= fill
    out = rgba.copy()
    out[..., :3] = np.clip(np.rint(rgb), 0, 255).astype(np.uint8)
    return out


def generate_mips(rgba):
    h0, w0 = rgba.shape[:2]
    levels = mip_count(w0, h0)
    out = [(w0, h0, bleed_rgba(rgba))]
    base_img = Image.fromarray(out[0][2], "RGBA")
    for lvl in range(1, levels):
        w, h = mip_size(w0, h0, lvl)
        mip_arr = np.asarray(base_img.resize((w, h), Image.LANCZOS), dtype=np.uint8)
        out.append((w, h, bleed_rgba(mip_arr, max_iter=8)))
    return out


KHR_DF_TRANSFER_LINEAR = 1


def _pack_dfd_astc_4x4():
    total_size = 44
    basic = struct.pack(
        "<IHHBBBBBBBB8B",
        0,
        2,
        40,
        162, 1, KHR_DF_TRANSFER_LINEAR, 0,
        3, 3, 0, 0,
        16, 0, 0, 0, 0, 0, 0, 0,
    )
    sample = struct.pack("<HBBBBBBII", 0, 127, 0, 0, 0, 0, 0, 0, 0xFFFFFFFF)
    return struct.pack("<I", total_size) + basic + sample


def build_dfd_astc_4x4():
    return _pack_dfd_astc_4x4()


def _pack_dfd_rgba8():
    total_size = 92
    basic = struct.pack(
        "<IHHBBBBBBBB8B",
        0,
        2,
        88,
        1, 1, KHR_DF_TRANSFER_LINEAR, 0,
        0, 0, 0, 0,
        4, 0, 0, 0, 0, 0, 0, 0,
    )
    samples = bytearray()
    for ch_id, bit_off in ((0, 0), (1, 8), (2, 16), (15, 24)):
        samples += struct.pack("<HBBBBBBII", bit_off, 7, ch_id, 0, 0, 0, 0, 0, 255)
    return struct.pack("<I", total_size) + basic + bytes(samples)


def pack_ktx2(w, h, vk_format, level_blobs):
    n_levels = len(level_blobs)
    if n_levels == 0:
        raise PackBuildError("KTX2 requires at least 1 mip level")
    dfd = _pack_dfd_astc_4x4() if vk_format == VK_FORMAT_ASTC_4x4_UNORM_BLOCK else _pack_dfd_rgba8()
    dfd_off = KTX2_HEADER_STRUCT.size + n_levels * KTX2_LEVEL_STRUCT.size
    cursor = dfd_off + len(dfd)

    level_entries = [None] * n_levels
    body = bytearray()
    for lvl in range(n_levels - 1, -1, -1):
        pad = (-cursor) & 15
        if pad:
            body += bytes(pad)
            cursor += pad
        blob = level_blobs[lvl]
        level_entries[lvl] = (cursor, len(blob), len(blob))
        body += blob
        cursor += len(blob)

    header = KTX2_HEADER_STRUCT.pack(
        KTX2_MAGIC,
        vk_format,
        1,
        w,
        h,
        0,
        0,
        1,
        n_levels,
        0,
        dfd_off,
        len(dfd),
        0, 0,
        0, 0,
    )
    idx_bytes = b"".join(KTX2_LEVEL_STRUCT.pack(*e) for e in level_entries)
    return header + idx_bytes + dfd + bytes(body)


def verify_ktx2(data):
    if len(data) < KTX2_HEADER_STRUCT.size:
        raise PackBuildError("KTX2 truncated header")
    fields = KTX2_HEADER_STRUCT.unpack_from(data, 0)
    magic, vk_format, _ts, w, h, depth, layers, faces, n_levels, supercomp, dfd_off, dfd_len = fields[:12]
    if magic != KTX2_MAGIC:
        raise PackBuildError("bad KTX2 magic")
    if depth != 0 or layers != 0 or faces != 1 or supercomp != 0:
        raise PackBuildError("unsupported KTX2 dimensions/supercompression")
    if n_levels < 1 or len(data) < KTX2_HEADER_STRUCT.size + n_levels * KTX2_LEVEL_STRUCT.size:
        raise PackBuildError("KTX2 truncated level index")
    if dfd_len < 28 or dfd_off + dfd_len > len(data):
        raise PackBuildError("KTX2 invalid DFD range")
    dfd_transfer = data[dfd_off + 14]
    if vk_format in (VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_ASTC_4x4_UNORM_BLOCK) and dfd_transfer != KHR_DF_TRANSFER_LINEAR:
        raise PackBuildError(f"KTX2 UNORM format {vk_format} has non-linear DFD transferFunction {dfd_transfer}")
    levels = []
    for lvl in range(n_levels):
        off, blen, ulen = KTX2_LEVEL_STRUCT.unpack_from(data, KTX2_HEADER_STRUCT.size + lvl * KTX2_LEVEL_STRUCT.size)
        if off + blen > len(data) or blen != ulen:
            raise PackBuildError(f"KTX2 level {lvl} out of bounds")
        mw, mh = mip_size(w, h, lvl)
        expected = astc_4x4_bytes(mw, mh) if vk_format == VK_FORMAT_ASTC_4x4_UNORM_BLOCK else mw * mh * 4
        if blen != expected:
            raise PackBuildError(f"KTX2 level {lvl} ({mw}x{mh}) size {blen} != expected {expected}")
        levels.append((mw, mh, off, blen))
    return vk_format, w, h, levels


def find_astcenc(explicit=None):
    if explicit:
        return explicit
    for cand in (os.path.expanduser("~/bin/astcenc"), shutil.which("astcenc")):
        if cand and os.path.isfile(cand):
            return cand
    return None


def compress_astc_4x4_level(rgba, astcenc_bin, quality, tmp_dir, tag):
    h, w = rgba.shape[:2]
    in_png = os.path.join(tmp_dir, f"{tag}.png")
    out_astc = os.path.join(tmp_dir, f"{tag}.astc")
    Image.fromarray(rgba, "RGBA").save(in_png, compress_level=1)
    cmd = [astcenc_bin, "-cl", in_png, out_astc, "4x4", f"-{quality}", "-silent"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise PackBuildError(f"astcenc failed: {r.stderr or r.stdout}")
    with open(out_astc, "rb") as f:
        raw = f.read()
    os.remove(in_png)
    os.remove(out_astc)
    if len(raw) < ASTC_FILE_HEADER_SIZE or raw[:4] != ASTC_FILE_MAGIC:
        raise PackBuildError("invalid .astc output header")
    blocks = raw[ASTC_FILE_HEADER_SIZE:]
    expected = astc_4x4_bytes(w, h)
    if len(blocks) != expected:
        raise PackBuildError(f"ASTC block size {len(blocks)} != expected {expected} for {w}x{h}")
    return blocks


def encode_ktx2_from_rgba(rgba, fmt, astcenc_bin=None, quality="medium"):
    h0, w0 = rgba.shape[:2]
    mips = generate_mips(rgba)
    if fmt == "rgba8":
        blobs = [m[2].tobytes() for m in mips]
        return pack_ktx2(w0, h0, VK_FORMAT_R8G8B8A8_UNORM, blobs), len(blobs)
    if fmt == "astc4x4":
        if not astcenc_bin:
            raise PackBuildError("astcenc binary not found; install astcenc or use --format rgba8")
        with tempfile.TemporaryDirectory() as td:
            blobs = [compress_astc_4x4_level(m[2], astcenc_bin, quality, td, f"m{i}") for i, m in enumerate(mips)]
        return pack_ktx2(w0, h0, VK_FORMAT_ASTC_4x4_UNORM_BLOCK, blobs), len(blobs)
    raise PackBuildError(f"unknown format {fmt}")


def collect_hd_sources(src_dir):
    mpath = os.path.join(src_dir, "manifest.json")
    manifest = {}
    if os.path.isfile(mpath):
        with open(mpath) as f:
            manifest = json.load(f)
    items = []
    for dirpath, dirnames, filenames in os.walk(src_dir):
        dirnames.sort()
        for fn in sorted(filenames):
            if not fn.endswith(".png"):
                continue
            rel = os.path.relpath(os.path.join(dirpath, fn), src_dir).replace(os.sep, "/")
            items.append((rel, manifest.get(rel, {})))
    return items


def ktx2_rel(png_rel):
    return png_rel[:-4] + ".ktx2"


def asset_key(png_rel):
    return png_rel[:-4]


def check_backdrop(key, src_size, w, h):
    original = BACKDROP_SIZES.get(key[len("data/backdrop/"):]) if key.startswith("data/backdrop/") else None
    if original is None:
        return
    valid = isinstance(src_size, (list, tuple)) and len(src_size) == 2 and all(type(n) is int and n > 0 for n in src_size)
    if not valid:
        raise PackBuildError(f"{key}: manifest.json must give its src_size in N64 pixels, such as {list(original)}")
    if src_size[1] != original[1]:
        raise PackBuildError(f"{key}: src_size height {src_size[1]} must be {original[1]}, the original's")
    if src_size[0] < original[0]:
        raise PackBuildError(f"{key}: src_size width {src_size[0]} is narrower than the original's {original[0]}")
    if abs(w * src_size[1] / h - src_size[0]) > 1:
        raise PackBuildError(f"{key}: src_size {src_size[0]}x{src_size[1]} does not have the shape of its {w}x{h} pixels")


def cache_key(src_bytes, fmt, quality):
    h = hashlib.sha1(src_bytes)
    h.update(f"|{fmt}|{quality if fmt == 'astc4x4' else '-'}|v2".encode())
    return h.hexdigest()


def copy_base_entries(base, zf, entries, fmt):
    with zipfile.ZipFile(base, "r") as old:
        meta = json.loads(old.read(manifest_name(old.namelist())).decode("utf-8"))
        if meta.get("format") != fmt:
            raise PackBuildError(f"{base} is {meta.get('format')}, not {fmt}")
        for key, entry in meta["entries"].items():
            if key not in entries:
                check_backdrop(key, [entry["n64_width"], entry["n64_height"]], entry["gpu_width"], entry["gpu_height"])
                zf.writestr(entry["ktx2"], old.read(entry["ktx2"]))
                entries[key] = entry


def build_pack(src_dir, out_zip, fmt="astc4x4", quality="medium", astcenc_bin=None,
               cache_dir=None, workers=None, only=None, base=None):
    if not os.path.isdir(src_dir):
        raise PackBuildError(f"source directory not found: {src_dir}")
    if fmt == "astc4x4":
        astcenc_bin = find_astcenc(astcenc_bin)
        if not astcenc_bin:
            raise PackBuildError("astcenc binary not found; pass --astcenc or use --format rgba8")
    items = collect_hd_sources(src_dir)
    if only:
        items = [(r, m) for r, m in items if any(o in r for o in only)]
    if not items:
        raise PackBuildError(f"no PNG files found in {src_dir}")

    if cache_dir:
        os.makedirs(cache_dir, exist_ok=True)

    def process_one(item):
        rel, meta = item
        png_path = os.path.join(src_dir, *rel.split("/"))
        with open(png_path, "rb") as f:
            src_bytes = f.read()
        with Image.open(png_path) as im:
            check_backdrop(asset_key(rel), meta.get("src_size"), *im.size)
        ck = cache_key(src_bytes, fmt, quality)
        cpath = os.path.join(cache_dir, ck + ".ktx2") if cache_dir else None
        if cpath and os.path.isfile(cpath):
            with open(cpath, "rb") as f:
                ktx = f.read()
            _vk, w, h, levels = verify_ktx2(ktx)
            n_levels = len(levels)
        else:
            with Image.open(png_path) as im:
                rgba = np.asarray(im.convert("RGBA"), dtype=np.uint8)
            h, w = rgba.shape[:2]
            ktx, n_levels = encode_ktx2_from_rgba(rgba, fmt, astcenc_bin, quality)
            if cpath:
                tmp_c = cpath + f".tmp.{os.getpid()}.{threading.get_ident()}"
                with open(tmp_c, "wb") as f:
                    f.write(ktx)
                os.replace(tmp_c, cpath)
        src_size = meta.get("src_size") or [w, h]
        entry = {
            "ktx2": ktx2_rel(rel),
            "n64_width": int(src_size[0]),
            "n64_height": int(src_size[1]),
            "gpu_width": int(w),
            "gpu_height": int(h),
            "scale": int(meta.get("scale", max(1, w // max(1, src_size[0])))),
            "levels": int(n_levels),
            "category": meta.get("category", "unknown"),
            "mode_s": meta.get("mode_s", "clamp"),
            "mode_t": meta.get("mode_t", "clamp"),
        }
        return rel, ktx, entry

    n_workers = workers or min(os.cpu_count() or 4, 8)
    entries = {}
    os.makedirs(os.path.dirname(os.path.abspath(out_zip)), exist_ok=True)
    tmp_zip = out_zip + ".tmp"
    done_count = 0
    try:
        with zipfile.ZipFile(tmp_zip, "w", compression=zipfile.ZIP_STORED) as zf:
            with ThreadPoolExecutor(max_workers=n_workers) as pool:
                for rel, ktx, entry in pool.map(process_one, items):
                    zf.writestr(entry["ktx2"], ktx)
                    entries[asset_key(rel)] = entry
                    done_count += 1
                    if done_count % 200 == 0:
                        print(f"[{done_count}/{len(items)}] packed", flush=True)
            if base:
                copy_base_entries(base, zf, entries, fmt)
            pack_meta = {
                "version": 1,
                "format": fmt,
                "gl_internalformat": GL_COMPRESSED_RGBA_ASTC_4x4_KHR if fmt == "astc4x4" else GL_RGBA8,
                "vk_format": VK_FORMAT_ASTC_4x4_UNORM_BLOCK if fmt == "astc4x4" else VK_FORMAT_R8G8B8A8_UNORM,
                "count": len(entries),
                "entries": entries,
            }
            zf.writestr("manifest.json", json.dumps(pack_meta, indent=0, sort_keys=True) + "\n")
        add_index(tmp_zip, in_place=True)
        os.replace(tmp_zip, out_zip)
    except BaseException:
        if os.path.exists(tmp_zip):
            os.remove(tmp_zip)
        raise
    return pack_meta


def manifest_name(names):
    if "manifest.json" in names:
        return "manifest.json"
    return "pack.json" if "pack.json" in names else None


def member_data_offset(f, info):
    f.seek(info.header_offset)
    lfh = f.read(30)
    if len(lfh) != 30 or lfh[:4] != b"PK\x03\x04":
        raise PackBuildError(f"{info.filename}: bad local header")
    name_len, extra_len = struct.unpack_from("<HH", lfh, 26)
    return info.header_offset + 30 + name_len + extra_len


def ktx2_header_info(data):
    if len(data) < KTX2_HEADER_STRUCT.size:
        return None
    fields = KTX2_HEADER_STRUCT.unpack_from(data, 0)
    magic, vk_format, _ts, w, h, depth, layers, faces, n_levels, supercomp = fields[:10]
    if magic != KTX2_MAGIC or vk_format not in (VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_ASTC_4x4_UNORM_BLOCK):
        return None
    if not (0 < w <= KTX2_MAX_DIMENSION and 0 < h <= KTX2_MAX_DIMENSION):
        return None
    if depth != 0 or layers != 0 or faces != 1 or supercomp != 0 or not 0 < n_levels <= 16:
        return None
    return vk_format, w, h


def build_index(pack_zip):
    rows = []
    skipped = []
    with zipfile.ZipFile(pack_zip, "r") as zf, open(pack_zip, "rb") as f:
        infos = {i.filename: i for i in zf.infolist()}
        mname = manifest_name(infos)
        if mname is None:
            raise PackBuildError(f"{pack_zip}: missing manifest.json")
        meta = json.loads(zf.read(mname).decode("utf-8"))
        for key in sorted(meta.get("entries", {})):
            entry = meta["entries"][key]
            info = infos.get(entry.get("ktx2"))
            if info is None or info.compress_type != zipfile.ZIP_STORED:
                skipped.append(f"{key}: no stored ktx2 member")
                continue
            head = zf.read(info)[:KTX2_HEADER_STRUCT.size]
            ktx = ktx2_header_info(head)
            if ktx is None:
                skipped.append(f"{key}: unsupported KTX2 header")
                continue
            n64_w = min(int(entry.get("n64_width", 0)), 0xFFFF)
            n64_h = min(int(entry.get("n64_height", 0)), 0xFFFF)
            rows.append((key, member_data_offset(f, info), info.file_size, ktx[0], ktx[1], ktx[2], n64_w, n64_h))
    strings = bytearray()
    body = bytearray()
    for key, off, size, vk, w, h, n64_w, n64_h in rows:
        kb = key.encode("utf-8")
        body += INDEX_ENTRY_STRUCT.pack(off, size, len(strings), len(kb), vk, w, h, n64_w, n64_h)
        strings += kb + b"\0"
    blob = INDEX_HEADER_STRUCT.pack(INDEX_MAGIC, len(rows), len(strings)) + bytes(body) + bytes(strings)
    return blob, len(rows), skipped


def read_index(pack_zip):
    with zipfile.ZipFile(pack_zip, "r") as zf:
        blob = zf.read(INDEX_NAME)
    magic, count, strings_len = INDEX_HEADER_STRUCT.unpack_from(blob, 0)
    if magic != INDEX_MAGIC:
        raise PackBuildError("bad index.bin magic")
    strings = blob[INDEX_HEADER_STRUCT.size + count * INDEX_ENTRY_STRUCT.size:]
    rows = {}
    for i in range(count):
        off, size, koff, klen, vk, w, h, n64_w, n64_h = INDEX_ENTRY_STRUCT.unpack_from(
            blob, INDEX_HEADER_STRUCT.size + i * INDEX_ENTRY_STRUCT.size)
        rows[strings[koff:koff + klen].decode("utf-8")] = (off, size, vk, w, h, n64_w, n64_h)
    return rows


def add_index(pack_zip, in_place=False):
    with zipfile.ZipFile(pack_zip, "r") as zf:
        if INDEX_NAME in zf.namelist():
            return None, []
    blob, count, skipped = build_index(pack_zip)
    target = pack_zip if in_place else pack_zip + ".tmp"
    if not in_place:
        shutil.copyfile(pack_zip, target)
    try:
        with zipfile.ZipFile(target, "a", compression=zipfile.ZIP_STORED) as zf:
            zf.writestr(INDEX_NAME, blob)
        if not in_place:
            os.replace(target, pack_zip)
    except BaseException:
        if not in_place and os.path.exists(target):
            os.remove(target)
        raise
    return count, skipped


def verify_pack(pack_zip):
    problems = []
    with zipfile.ZipFile(pack_zip, "r") as zf:
        for info in zf.infolist():
            if info.compress_type != zipfile.ZIP_STORED:
                problems.append(f"{info.filename}: compressed (expected ZIP_STORED)")
        names = set(zf.namelist())
        mname = manifest_name(names)
        if mname is None:
            return ["missing manifest.json"]
        if INDEX_NAME not in names:
            problems.append(f"missing {INDEX_NAME} (add it with --add-index)")
        meta = json.loads(zf.read(mname).decode("utf-8"))
        expected_vk = meta.get("vk_format")
        for key, entry in meta.get("entries", {}).items():
            kpath = entry["ktx2"]
            try:
                data = zf.read(kpath)
                vk, w, h, levels = verify_ktx2(data)
                if vk != expected_vk:
                    problems.append(f"{kpath}: vk_format {vk} != {expected_vk}")
                if (w, h) != (entry["gpu_width"], entry["gpu_height"]):
                    problems.append(f"{kpath}: size {w}x{h} != manifest {entry['gpu_width']}x{entry['gpu_height']}")
                if len(levels) != entry["levels"]:
                    problems.append(f"{kpath}: levels {len(levels)} != manifest {entry['levels']}")
            except (KeyError, PackBuildError) as e:
                problems.append(f"{key}: {e}")
    return problems


def main(argv):
    ap = argparse.ArgumentParser(description=DESCRIPTION, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", default="hd_src", help="input HD PNG directory (default: hd_src)")
    ap.add_argument("--out", default="build/rogue_hd_astc.zip", help="output ZIP_STORED pack path")
    ap.add_argument("--format", choices=("astc4x4", "rgba8"), default="astc4x4", help="texture pixel format")
    ap.add_argument("--quality", choices=("fastest", "fast", "medium", "thorough"), default="medium",
                    help="astcenc quality preset (default: medium)")
    ap.add_argument("--astcenc", help="path to astcenc binary")
    ap.add_argument("--cache", default="build/ktx2_cache", help="directory to cache compiled .ktx2 files")
    ap.add_argument("--workers", type=int, help="parallel compression workers")
    ap.add_argument("--only", action="append", help="only pack files matching substring (repeatable)")
    ap.add_argument("--base", metavar="PACK", help="keep this pack's entries that --src does not replace")
    ap.add_argument("--verify", action="store_true", help="verify an existing --out pack archive and exit")
    ap.add_argument("--add-index", metavar="PACK", help="add index.bin to a pack built before it existed and exit")
    args = ap.parse_args(argv[1:])

    try:
        if args.add_index:
            count, skipped = add_index(args.add_index)
            for s in skipped[:25]:
                print(f"skipped {s}", file=sys.stderr)
            if count is None:
                print(f"{args.add_index} already has {INDEX_NAME}")
            else:
                print(f"added {INDEX_NAME} with {count} entries to {args.add_index}")
            return 0
        if args.verify:
            problems = verify_pack(args.out)
            for p in problems[:25]:
                print(p, file=sys.stderr)
            print(f"{len(problems)} problem(s)")
            return 1 if problems else 0
        meta = build_pack(args.src, args.out, fmt=args.format, quality=args.quality,
                          astcenc_bin=args.astcenc, cache_dir=args.cache,
                          workers=args.workers, only=args.only, base=args.base)
    except PackBuildError as e:
        print(f"build_hd_pack: {e}", file=sys.stderr)
        return 1
    size_mb = os.path.getsize(args.out) / (1024.0 * 1024.0)
    print(f"packed {meta['count']} textures ({args.format}) to {args.out} ({size_mb:.2f} MiB)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
