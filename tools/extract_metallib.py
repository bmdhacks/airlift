#!/usr/bin/env python3
"""Extract AIR bitcode blobs from a .metallib (MTLB) container.

Independent reimplementation of the container walk described in
zhuowei/MetalShaderTools (MIT, (c) 2018 Zhuowei Zhang) and its metallib_notes.txt.
See docs/references.md for the format. Verified against the 117-shader Mina corpus.

Usage:
    extract_metallib.py <input.metallib> [out_dir]

Writes <out_dir>/<funcName>.air for each function. With no out_dir, writes next
to the input. The resulting .air files are plain LLVM bitcode: `llvm-dis x.air`.
"""
import sys
import os
import struct


def _u16(b, i):
    return struct.unpack_from("<H", b, i)[0]


def _u32(b, i):
    return struct.unpack_from("<I", b, i)[0]


def parse_metallib(data):
    """Return list of (name, bitcode_bytes) for each function in the container."""
    if data[:4] != b"MTLB":
        raise ValueError("not a metallib (missing MTLB magic)")

    dir_off = _u32(data, 0x18)        # directory / contents table
    payload_off = _u32(data, 0x48)    # first bitcode payload; blobs are concatenated

    num_entries = _u32(data, dir_off)
    cur = dir_off + 4

    entries = []  # (name, size)
    for _ in range(num_entries):
        cur += 4  # u32 entry_size (unused; we walk tags)
        name = None
        size = None
        while True:
            tag = data[cur:cur + 4]
            if tag == b"ENDT":        # terminator: no length field
                cur += 4
                break
            tag_len = _u16(data, cur + 4)
            body = cur + 6
            if tag == b"NAME":
                name = data[body:body + tag_len - 1].decode("utf-8")  # null-terminated
            elif tag == b"MDSZ":
                size = _u32(data, body)  # blobs in this corpus are < 4 KiB
            cur += 6 + tag_len
        if name is None or size is None:
            raise ValueError("entry missing NAME/MDSZ tag")
        entries.append((name, size))

    out = []
    off = payload_off
    for name, size in entries:
        out.append((name, data[off:off + size]))
        off += size
    return out


def main(argv):
    if not (2 <= len(argv) <= 3):
        print(__doc__)
        return 2
    inp = argv[1]
    out_dir = argv[2] if len(argv) == 3 else os.path.dirname(os.path.abspath(inp))
    os.makedirs(out_dir, exist_ok=True)

    with open(inp, "rb") as f:
        data = f.read()

    funcs = parse_metallib(data)
    for name, blob in funcs:
        path = os.path.join(out_dir, name + ".air")
        with open(path, "wb") as f:
            f.write(blob)
        print(f"{name:32s} {len(blob):6d} bytes  -> {path}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
