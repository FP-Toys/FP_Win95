#!/usr/bin/env python3
# Python port of pack_reloc.c, for hosts without a C compiler (e.g. Windows).
# Usage: pack_reloc.py elf_binary output
import struct
import sys

SHT_RELA, SHT_REL = 4, 9
R_ARM_RELATIVE = 23


def die(msg):
    sys.stderr.write("!!! " + msg + "\n")
    sys.exit(1)


def find_rel(data):
    if len(data) < 52 or data[:4] != b"\x7fELF":
        die("bad ELF binary")
    e_entry, = struct.unpack_from("<I", data, 24)
    e_shoff, = struct.unpack_from("<I", data, 32)
    e_shentsize, e_shnum = struct.unpack_from("<HH", data, 46)
    if e_shentsize != 40 or e_shoff > len(data) or \
            (len(data) - e_shoff) // 40 < e_shnum:
        die("bad ELF binary")
    rel = []
    for i in range(e_shnum):
        sh = struct.unpack_from("<10I", data, e_shoff + i * 40)
        sh_type, sh_offset, sh_size = sh[1], sh[4], sh[5]
        if sh_type not in (SHT_REL, SHT_RELA):
            continue
        sys.stderr.write("found %s (%u)\n" %
                         ("SHT_REL" if sh_type == SHT_REL else "SHT_RELA", i))
        if sh_offset > len(data) or len(data) - sh_offset < sh_size:
            die("section out of bounds")
        relsize = 8 if sh_type == SHT_REL else 12
        for k in range(sh_size // relsize):
            r_offset, r_info = struct.unpack_from("<II", data, sh_offset + k * relsize)
            if r_info & 0xff == R_ARM_RELATIVE:
                if r_offset & 3:
                    die("unaligned offset (0x%08x)" % r_offset)
                rel.append(r_offset)
            else:
                sys.stderr.write("unknown rel type (0x%08x, type = %i)\n" %
                                 (r_offset, r_info & 0xff))
    return e_entry, rel


def pack_reloc(rel, nbits, maxrun, out=None):
    n_rel = len(rel)
    c1 = (1 << nbits) - 1
    c2 = 0xff - c1
    maxrun1 = maxrun2 = maxrun // 2
    if nbits < 1 or nbits > 7 or c2 <= maxrun:
        die("bad pack options")
    n = 2
    if out is not None:
        out += [nbits, maxrun]
    i = 0
    while i < n_rel:
        a = rel[i]
        j = 0
        if maxrun2 and i and a != 1 and a == rel[i - 1]:
            j += 1
            while j < maxrun2 and i + j < n_rel and rel[i + j] == a:
                j += 1
            i += j - 1
            a = maxrun - j * 2 + 1
        else:
            if a == 1:
                j += 1
                while j <= maxrun1 and i + j < n_rel and rel[i + j] == a:
                    j += 1
                j -= 1
                i += j
            a = maxrun - j * 2 if j else a + maxrun
        while a >= c2:
            if out is not None:
                out.append(a & c1)
            a >>= nbits
            n += 1
        if out is not None:
            out.append(a + c1 + 1)
        i += 1
        n += 1
    if out is not None:
        out.append(maxrun + c1 + 1)
    return n + 1


def pack_check(rel, buf):
    i, j, dist = 2, 0, 0
    nbits, maxrun = buf[0], buf[1]
    while True:
        a, shl = maxrun, 0
        while True:
            if i >= len(buf):
                die("pack_check failed")
            b = buf[i]
            i += 1
            a -= b << shl
            shl += nbits
            if b >> nbits:
                break
        a += 1 << shl
        if not a:
            break
        b = a >> 1
        dist = dist if a & 1 else 1
        if b < 0:
            dist = -a
        while True:
            if j >= len(rel) or rel[j] != dist:
                die("pack_check failed")
            j += 1
            b -= 1
            if b < 0:
                break
    if i != len(buf):
        die("pack_check failed")


def main():
    if len(sys.argv) != 3:
        sys.stderr.write("Usage: pack_reloc elf_binary output\n")
        return 1
    with open(sys.argv[1], "rb") as f:
        data = f.read()
    e_entry, rel = find_rel(data)
    sys.stderr.write("found %u relocations\n" % len(rel))
    rel.sort()
    prev = 0
    for i, off in enumerate(rel):
        if off < e_entry:
            die("reloc < e_entry")
        off -= e_entry
        if off >= 4 << 20:
            die("reloc >= 4MB")
        if off == prev:
            die("duplicated reloc")
        rel[i] = (off - prev) >> 2
        prev = off
    best = None
    for j in range(0, 128, 8):
        for i in range(1, 8):
            score = pack_reloc(rel, i, j)
            if best is None or score < best[0]:
                best = (score, i, j)
                sys.stderr.write("pack(%u, %u) : %u\n" % (i, j, score))
    buf = []
    pack_reloc(rel, best[1], best[2], buf)
    if len(buf) != best[0]:
        die("pack size mismatch")
    pack_check(rel, buf)
    with open(sys.argv[2], "wb") as f:
        f.write(bytes(buf))
        f.write(b"\0" * (-len(buf) & 3))
    return 0


if __name__ == "__main__":
    sys.exit(main())
