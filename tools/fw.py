"""Unpack / repack the BONROAD (Sunplus Gemini 8368) GEMINI_PACK.BIN update image.

Layout (v3.0.7):
  0x000  "GEMINI" header, ISP_UPDT.BIN entry, MD5SUM = md5(file[0x400:])
  0x400  image header; uImage "Gemini_ISP_image" (init script) at 0x420
  0xc80  partition table, 0x80 per entry: name[32] md5hex[32] u32 0, u32 offset,
         u32 padded_size, u32 flash_size, ...   (offsets relative to 0x400)
  data   partitions (squashfs LZO for spapp/spsdk/rootfs), zero padded
  uImage "main update script": writes each partition in 2 MiB chunks, then
         reads them back and compares `md5sum` of each chunk.

Repacking a partition therefore means: rebuild squashfs (must fit in the
padded size), re-pad with zeros, recompute the chunk md5s in the main script,
the whole-region md5 in the table, the script uImage CRCs and the header md5.

Usage:
  fw.py unpack <zip|GEMINI_PACK.BIN> <outdir>
  fw.py repack <outdir> <new GEMINI_PACK.BIN>     (rebuilds changed parts from outdir/parts/*)
  fw.py verify <GEMINI_PACK.BIN>
"""
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import zipfile
import zlib

BASE = 0x400
TABLE = 0xC80
ENTRY = 0x80
SQUASH_PARTS = ("spapp.", "spsdk.", "rootfs.")
CHUNK = 0x200000


def table(d):
    parts = []
    o = TABLE
    while o + ENTRY <= len(d):
        name = d[o:o + 32].split(b"\0")[0].decode("latin-1")
        if not name:
            break
        md5 = d[o + 32:o + 64].decode("latin-1")
        _, off, padded, flash = struct.unpack("<4I", d[o + 64:o + 80])
        parts.append(dict(name=name, md5=md5, entry=o, off=off, padded=padded, flash=flash))
        o += ENTRY
    return parts


def find_script(d):
    for m in re.finditer(rb"\x27\x05\x19\x56", d):
        o = m.start()
        if d[o + 32:o + 64].split(b"\0")[0] == b"main update script":
            return o
    raise SystemExit("main update script not found")


def script_text(d, so):
    size = struct.unpack(">I", d[so + 12:so + 16])[0]
    return size, d[so + 64:so + 64 + size]


def fix_uimage(buf, o):
    size = struct.unpack(">I", buf[o + 12:o + 16])[0]
    struct.pack_into(">I", buf, o + 24, zlib.crc32(bytes(buf[o + 64:o + 64 + size])) & 0xFFFFFFFF)
    struct.pack_into(">I", buf, o + 4, 0)
    struct.pack_into(">I", buf, o + 4, zlib.crc32(bytes(buf[o:o + 64])) & 0xFFFFFFFF)


def chunk_md5s(region):
    return [hashlib.md5(region[i:i + CHUNK]).hexdigest() for i in range(0, len(region), CHUNK)]


def load(src):
    if src.endswith(".zip"):
        with zipfile.ZipFile(src) as z:
            name = next(n for n in z.namelist() if n.endswith("GEMINI_PACK.BIN"))
            return z.read(name)
    return open(src, "rb").read()


def squash_info(blob):
    if blob[:4] != b"hsqs":
        return None
    inodes, mtime, bs, frags, comp, blog, flags, ids, major, minor = struct.unpack("<IIIIHHHHHH", blob[4:32])
    size = struct.unpack("<Q", blob[40:48])[0]
    return dict(block_size=bs, comp=comp, size=size, mtime=mtime)


def unpack(src, out):
    d = load(src)
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "GEMINI_PACK.orig.BIN"), "wb").write(d)
    meta = []
    for p in table(d):
        blob = d[BASE + p["off"]:BASE + p["off"] + p["padded"]]
        info = squash_info(blob)
        p["squashfs"] = info
        short = p["name"].rstrip(".")
        if info and p["name"] in SQUASH_PARTS:
            img = os.path.join(out, short + ".sqfs")
            open(img, "wb").write(blob[:info["size"]])
            dest = os.path.join(out, "parts", short)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            shutil.rmtree(dest, ignore_errors=True)
            subprocess.run(["unsquashfs", "-no-xattrs", "-q", "-d", dest, img], check=True)
            p["sha_tree"] = tree_hash(dest)
        meta.append(p)
        print(f"{p['name']:8} off=0x{p['off']:08x} padded=0x{p['padded']:07x} squashfs={bool(info)}")
    json.dump(meta, open(os.path.join(out, "meta.json"), "w"), indent=1)
    print("unpacked to", out)


def tree_hash(root):
    h = hashlib.sha1()
    for dp, dn, fn in sorted(os.walk(root)):
        dn.sort()
        for f in sorted(fn):
            p = os.path.join(dp, f)
            h.update(os.path.relpath(p, root).encode())
            if os.path.islink(p):
                h.update(os.readlink(p).encode())
            else:
                st = os.stat(p)
                h.update(str(st.st_mode).encode())
                h.update(open(p, "rb").read())
    return h.hexdigest()


def repack(out, dst):
    meta = json.load(open(os.path.join(out, "meta.json")))
    buf = bytearray(open(os.path.join(out, "GEMINI_PACK.orig.BIN"), "rb").read())
    so = find_script(buf)
    ssize, stext = script_text(buf, so)
    stext = bytearray(stext)
    changed = False
    for p in meta:
        short = p["name"].rstrip(".")
        dest = os.path.join(out, "parts", short)
        if p.get("squashfs") is None or not os.path.isdir(dest):
            continue
        if tree_hash(dest) == p["sha_tree"]:
            continue
        info = p["squashfs"]
        img = os.path.join(out, short + ".new.sqfs")
        comp = {1: "gzip", 2: "lzma", 3: "lzo", 4: "xz", 5: "lz4", 6: "zstd"}[info["comp"]]
        # Same options as the vendor images (unsquashfs -s): LZO lzo1x_999 level 9,
        # 32 KiB blocks, not NFS-exportable. Fall back to 128 KiB blocks if it doesn't fit.
        for bs in (info["block_size"], 131072):
            args = ["mksquashfs", dest, img, "-noappend", "-no-xattrs", "-no-exports", "-nopad",
                    "-comp", comp, "-b", str(bs), "-quiet"]
            if comp == "lzo":
                args += ["-Xalgorithm", "lzo1x_999", "-Xcompression-level", "9"]
            subprocess.run(args, check=True, stdout=subprocess.DEVNULL)
            new = open(img, "rb").read()
            if len(new) <= p["padded"]:
                break
            print(f"{p['name']}: {len(new)} bytes with {bs}-byte blocks > slot {p['padded']}, retrying")
        else:
            raise SystemExit(f"{p['name']}: new image {len(new)} > slot {p['padded']}")
        region = new + b"\0" * (p["padded"] - len(new))
        old_region = bytes(buf[BASE + p["off"]:BASE + p["off"] + p["padded"]])
        buf[BASE + p["off"]:BASE + p["off"] + p["padded"]] = region
        # chunk md5s in the main script (same order, unique values)
        for a, b in zip(chunk_md5s(old_region), chunk_md5s(region)):
            n = stext.count(a.encode())
            if n != 1:
                raise SystemExit(f"{p['name']}: md5 {a} found {n} times in script")
            stext = stext.replace(a.encode(), b.encode())
        md5 = hashlib.md5(region).hexdigest().encode()
        buf[p["entry"] + 32:p["entry"] + 64] = md5
        print(f"{p['name']}: rebuilt ({len(new)} / {p['padded']} bytes)")
        changed = True
    if not changed:
        print("nothing changed")
    buf[so + 64:so + 64 + ssize] = stext
    fix_uimage(buf, so)
    buf[0xE0 + 0x0A:0xE0 + 0x0A + 32] = hashlib.md5(bytes(buf[BASE:])).hexdigest().encode()
    open(dst, "wb").write(buf)
    verify(dst)


def verify(path):
    d = load(path)
    ok = True
    hdr_md5 = d[0xEA:0xEA + 32].decode()
    if hashlib.md5(d[BASE:]).hexdigest() != hdr_md5:
        print("header md5 MISMATCH"); ok = False
    so = find_script(d)
    ssize, stext = script_text(d, so)
    h = bytearray(d[so:so + 64]); hcrc = struct.unpack(">I", h[4:8])[0]; h[4:8] = b"\0" * 4
    if zlib.crc32(bytes(h)) != hcrc or zlib.crc32(stext) != struct.unpack(">I", d[so + 24:so + 28])[0]:
        print("script uImage CRC MISMATCH"); ok = False
    for p in table(d):
        region = d[BASE + p["off"]:BASE + p["off"] + p["padded"]]
        if hashlib.md5(region).hexdigest() != p["md5"]:
            print(f"{p['name']}: table md5 MISMATCH"); ok = False
        for c in chunk_md5s(region):
            if c.encode() not in stext:
                print(f"{p['name']}: chunk md5 {c} not in script"); ok = False
    print("verify:", "OK" if ok else "FAILED")
    if not ok:
        sys.exit(1)


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd == "unpack":
        unpack(sys.argv[2], sys.argv[3])
    elif cmd == "repack":
        repack(sys.argv[2], sys.argv[3])
    elif cmd == "verify":
        verify(sys.argv[2])
    else:
        print(__doc__)
