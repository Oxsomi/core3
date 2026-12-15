#!/usr/bin/env python3
# OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
# Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.	See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
# Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
# To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
# This is called dual licensing.

# Generates test_png_fixtures_gen.cpp: hand-built PNG fixtures as C arrays with python-computed expect lists.

import zlib, struct

def lcg(seed):
    state = seed & 0x7FFFFFFF
    def rnd(n):
        nonlocal state
        state = (state * 1103515245 + 12345) & 0x7FFFFFFF
        return state % n
    return rnd

def chunk(typ, data):
    return struct.pack(">I", len(data)) + typ + data + struct.pack(">I", zlib.crc32(typ + data) & 0xFFFFFFFF)

def filter_row(row, filt, bpp, prev):
    out = bytearray(len(row))
    for i in range(len(row)):
        a = row[i - bpp] if i >= bpp else 0
        b = prev[i] if prev is not None else 0
        c = prev[i - bpp] if (prev is not None and i >= bpp) else 0
        x = row[i]
        if filt == 0: d = x
        elif filt == 1: d = x - a
        elif filt == 2: d = x - b
        elif filt == 3: d = x - ((a + b) >> 1)
        else:
            p = a + b - c
            pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
            pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
            d = x - pr
        out[i] = d & 0xFF
    return bytes(out)

def pack_samples(flat, depth):
    if depth >= 8:
        return b"".join(struct.pack(">H", v) for v in flat) if depth == 16 else bytes(flat)
    return pack_subbyte(flat, depth)

def pack_subbyte(flat, depth):
    out = bytearray((len(flat) * depth + 7) // 8)
    for i, v in enumerate(flat):
        bit = i * depth
        out[bit >> 3] |= (v & ((1 << depth) - 1)) << (8 - depth - (bit & 7))
    return bytes(out)

CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}

def gen_rows(w, h, ch, depth, seed, maxv=None):
    rnd = lcg(seed)
    hi = maxv if maxv is not None else (1 << depth)
    return [[rnd(hi) for _ in range(w * ch)] for _ in range(h)]

def build(w, h, depth, ctype, rows, interlace=0, filters=None, plte=None, trns=None, idat_split=0, extra=b""):
    chn = CHANNELS[ctype]
    bpp = max(1, chn * depth // 8)
    idat = bytearray()
    prev = None
    ri = 0
    def emit(packed):
        nonlocal prev, ri, idat
        filt = (filters[ri % len(filters)] if filters else ri % 5)
        idat.append(filt)
        idat += filter_row(packed, filt, bpp, prev)
        prev = packed
        ri += 1
    if interlace:
        xs = [0, 4, 0, 2, 0, 1, 0]; ys = [0, 0, 4, 0, 2, 0, 1]
        xst = [8, 8, 4, 4, 2, 2, 1]; yst = [8, 8, 8, 4, 4, 2, 2]
        for i in range(7):
            pw = (w - xs[i] + xst[i] - 1) // xst[i]
            ph = (h - ys[i] + yst[i] - 1) // yst[i]
            if pw <= 0 or ph <= 0:
                continue
            prev = None    #Up refers to the previous scanline of the same pass only
            for py in range(ph):
                flat = []
                for px in range(pw):
                    sy = ys[i] + py * yst[i]; sx = xs[i] + px * xst[i]
                    flat += rows[sy][sx * chn:(sx + 1) * chn]
                emit(pack_samples(flat, depth))
    else:
        for y in range(h):
            emit(pack_samples(rows[y], depth))
    ihdr = struct.pack(">IIBBBBB", w, h, depth, ctype, 0, 0, interlace)
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr)
    out += extra    #ancillary chunks (skipped by the decoder), inserted right after IHDR
    if plte is not None:
        out += chunk(b"PLTE", plte)
    if trns is not None:
        out += chunk(b"tRNS", trns)
    comp = zlib.compress(bytes(idat), 9)
    if idat_split:
        n = max(1, len(comp) // idat_split)
        for i in range(0, len(comp), n):
            out += chunk(b"IDAT", comp[i:i + n])
    else:
        out += chunk(b"IDAT", comp)
    out += chunk(b"IEND", b"")
    return out
def expected(w, h, depth, ctype, rows, plte=None, trns=None):
    #PNG samples are big-endian, output samples little-endian; sub-byte gray scales to 0..255;
    #tRNS becomes an alpha channel.
    chn = CHANNELS[ctype]
    out = bytearray()
    for y in range(h):
        for x in range(w):
            s = rows[y][x * chn:(x + 1) * chn]
            if ctype == 3:
                #An index at or past PLTE is refused by the decoder, so no good fixture reaches the
                #fallback; a tRNS shorter than PLTE leaves the remaining indices fully opaque.
                i = s[0]
                pc = len(plte) // 3
                rgb = plte[3 * i:3 * i + 3] if i < pc else b"\x00\x00\x00"
                a = trns[i] if (trns is not None and i < len(trns)) else 255
                out += bytes(rgb) + bytes([a])
            elif ctype == 0:
                raw = s[0]
                v = raw * {1: 255, 2: 85, 4: 17}.get(depth, 1) if depth < 8 else raw
                if depth == 16:
                    out += struct.pack("<H", v)
                else:
                    out.append(v)
                if trns is not None:
                    if depth == 16:
                        tv = struct.unpack(">H", trns[0:2])[0]
                        out += struct.pack("<H", 0 if raw == tv else 65535)
                    else:
                        out += bytes([0 if raw == trns[1] else 255])
            elif ctype == 2:
                tv = [trns[1 + 2 * c] for c in range(3)] if (trns is not None and depth < 16) \
                    else ([struct.unpack(">H", trns[2 * c:2 * c + 2])[0] for c in range(3)] if trns is not None else None)
                if depth == 16:
                    for c in range(3):
                        out += struct.pack("<H", s[c])
                    out += struct.pack("<H", 0 if (tv and s == tv) else 65535)
                else:
                    out += bytes(s)
                    out += bytes([0 if (tv and s == tv) else 255])
            elif ctype == 4:
                for c in range(2):
                    out += struct.pack("<H", s[c]) if depth == 16 else bytes([s[c]])
            else:
                for c in range(4):
                    out += struct.pack("<H", s[c]) if depth == 16 else bytes([s[c]])
    return bytes(out)

# fmt codes: 0 R8, 1 RG8, 2 RGBA8, 3 R16, 4 RG16, 5 RGBA16 (match ETextureFormatId ordering)
def fmt_of(depth, ctype, has_trns):
    if ctype == 3:
        return 2
    if ctype == 0:
        return (3 if depth == 16 else 0) if not has_trns else (4 if depth == 16 else 1)
    if ctype == 4:
        return 4 if depth == 16 else 1
    return 5 if depth == 16 else 2

fixtures = []       # (name, png, fmtcode, w, h, expect)
info_fixtures = []  # (name, png, w, h, fmtcode, gamma, xPixPerM, yPixPerM, decodeOk)
bad = []            # (name, png, decode subId, readInfo subId or None when readInfo accepts it)

def good(name, png, fmtcode, w, h, expect):
    fixtures.append((name, png, fmtcode, w, h, expect))

def good_info(name, png, w, h, fmtcode, gamma, xPixPerM, yPixPerM, decodeOk):
    info_fixtures.append((name, png, w, h, fmtcode, gamma, xPixPerM, yPixPerM, decodeOk))

def bad_fixture(name, png, sub, info_sub=None):
    bad.append((name, png, sub, info_sub))

def cname(name):
    parts = name.split("_")
    return parts[0] + "".join(p[:1].upper() + p[1:] for p in parts[1:])

# ---------------------------------------------------------------- representative fixtures
# colour type at each legal depth; the default filter cycling (ri % 5) keeps the encoder honest.
r = gen_rows(4, 2, 1, 1, 11, maxv=2);   good("gray1",  build(4, 2, 1, 0, r), fmt_of(1, 0, False), 4, 2, expected(4, 2, 1, 0, r))
r = gen_rows(4, 2, 1, 2, 12, maxv=4);   good("gray2",  build(4, 2, 2, 0, r), fmt_of(2, 0, False), 4, 2, expected(4, 2, 2, 0, r))
r = gen_rows(4, 2, 1, 4, 13, maxv=16);  good("gray4",  build(4, 2, 4, 0, r), fmt_of(4, 0, False), 4, 2, expected(4, 2, 4, 0, r))
r = gen_rows(4, 2, 1, 8, 14);           good("gray8",  build(4, 2, 8, 0, r), fmt_of(8, 0, False), 4, 2, expected(4, 2, 8, 0, r))
r = gen_rows(3, 2, 1, 16, 15);          good("gray16", build(3, 2, 16, 0, r), fmt_of(16, 0, False), 3, 2, expected(3, 2, 16, 0, r))

r = gen_rows(3, 2, 3, 8, 21);           good("rgb8",   build(3, 2, 8, 2, r), fmt_of(8, 2, False), 3, 2, expected(3, 2, 8, 2, r))
r = gen_rows(2, 2, 3, 16, 22);          good("rgb16",  build(2, 2, 16, 2, r), fmt_of(16, 2, False), 2, 2, expected(2, 2, 16, 2, r))

plte2 = bytes((i * 61 + 11) & 0xFF for i in range(6))     # 2-entry palette
plte4 = bytes((i * 61 + 11) & 0xFF for i in range(12))    # 4-entry palette
plte16 = bytes((i * 37) & 0xFF for i in range(48))    # 16 palette entries
r = gen_rows(4, 2, 1, 1, 31, maxv=2);   good("pal1", build(4, 2, 1, 3, r, plte=plte2), fmt_of(1, 3, False), 4, 2, expected(4, 2, 1, 3, r, plte=plte2))
r = gen_rows(4, 2, 1, 2, 32, maxv=4);   good("pal2", build(4, 2, 2, 3, r, plte=plte4), fmt_of(2, 3, False), 4, 2, expected(4, 2, 2, 3, r, plte=plte4))
r = gen_rows(4, 2, 1, 4, 33, maxv=16);  good("pal4", build(4, 2, 4, 3, r, plte=plte16), fmt_of(4, 3, False), 4, 2, expected(4, 2, 4, 3, r, plte=plte16))
plte256 = bytes((i * 13 + 7) & 0xFF for i in range(768))    # full 256-entry palette
r = gen_rows(4, 2, 1, 8, 34, maxv=256); good("pal8", build(4, 2, 8, 3, r, plte=plte256), fmt_of(8, 3, False), 4, 2, expected(4, 2, 8, 3, r, plte=plte256))

r = gen_rows(3, 2, 2, 8, 41);           good("ga8",   build(3, 2, 8, 4, r), fmt_of(8, 4, False), 3, 2, expected(3, 2, 8, 4, r))
r = gen_rows(2, 2, 2, 16, 42);          good("ga16",  build(2, 2, 16, 4, r), fmt_of(16, 4, False), 2, 2, expected(2, 2, 16, 4, r))

r = gen_rows(3, 2, 4, 8, 51);           good("rgba8",  build(3, 2, 8, 6, r), fmt_of(8, 6, False), 3, 2, expected(3, 2, 8, 6, r))
r = gen_rows(2, 2, 4, 16, 52);          good("rgba16", build(2, 2, 16, 6, r), fmt_of(16, 6, False), 2, 2, expected(2, 2, 16, 6, r))

# every filter type at least once, and Paeth at bpp 1, 3, 4 and 8 (filters[ri % 5] == ri here)
r = gen_rows(4, 5, 1, 8, 61);   good("filt_bpp1", build(4, 5, 8, 0, r, filters=[0, 1, 2, 3, 4]), fmt_of(8, 0, False), 4, 5, expected(4, 5, 8, 0, r))
r = gen_rows(4, 5, 3, 8, 62);   good("filt_bpp3", build(4, 5, 8, 2, r, filters=[0, 1, 2, 3, 4]), fmt_of(8, 2, False), 4, 5, expected(4, 5, 8, 2, r))
r = gen_rows(4, 5, 4, 8, 63);   good("filt_bpp4", build(4, 5, 8, 6, r, filters=[0, 1, 2, 3, 4]), fmt_of(8, 6, False), 4, 5, expected(4, 5, 8, 6, r))
r = gen_rows(4, 5, 4, 16, 64);  good("filt_bpp8", build(4, 5, 16, 6, r, filters=[0, 1, 2, 3, 4]), fmt_of(16, 6, False), 4, 5, expected(4, 5, 16, 6, r))

# Adam7: one image smaller than 8x8 (pass 2 comes out empty) and one bigger image (all seven passes)
r = gen_rows(5, 3, 1, 8, 71);   good("adam7_small", build(5, 3, 8, 0, r, interlace=1), fmt_of(8, 0, False), 5, 3, expected(5, 3, 8, 0, r))
r = gen_rows(17, 9, 3, 8, 72);  good("adam7_big", build(17, 9, 8, 2, r, interlace=1), fmt_of(8, 2, False), 17, 9, expected(17, 9, 8, 2, r))

# tRNS for gray, RGB and indexed (short), plus the 16-bit gray path; one pixel forced onto the
# transparent value so the alpha path is actually exercised, not just the opaque one.
r = gen_rows(4, 2, 1, 8, 81); r[0][0] = 5
good("trns_gray", build(4, 2, 8, 0, r, trns=bytes([0, 5])), fmt_of(8, 0, True), 4, 2, expected(4, 2, 8, 0, r, trns=bytes([0, 5])))
r = gen_rows(3, 2, 3, 8, 82); r[0][0:3] = [10, 20, 30]
good("trns_rgb", build(3, 2, 8, 2, r, trns=bytes([0, 10, 0, 20, 0, 30])), fmt_of(8, 2, True), 3, 2, expected(3, 2, 8, 2, r, trns=bytes([0, 10, 0, 20, 0, 30])))
r = gen_rows(4, 2, 1, 4, 83, maxv=4); r[0][0] = 1; r[0][1] = 3; r[0][2] = 2
good("trns_pal", build(4, 2, 4, 3, r, plte=plte4, trns=bytes([255, 0, 128])), fmt_of(4, 3, False), 4, 2, expected(4, 2, 4, 3, r, plte=plte4, trns=bytes([255, 0, 128])))
r = gen_rows(3, 2, 1, 16, 84); r[0][0] = 12345
good("trns_gray16", build(3, 2, 16, 0, r, trns=struct.pack(">H", 12345)), fmt_of(16, 0, True), 3, 2, expected(3, 2, 16, 0, r, trns=struct.pack(">H", 12345)))

# Gray tRNS at widths that spill past one byte, and interlaced: the sub-byte converters write two
# bytes per pixel, so the chunk base has to carry the 2-byte output stride.
r = gen_rows(12, 2, 1, 1, 111, maxv=2); r[0][0] = 1
good("gray1_trns_wide", build(12, 2, 1, 0, r, trns=bytes([0, 1])), fmt_of(1, 0, True), 12, 2, expected(12, 2, 1, 0, r, trns=bytes([0, 1])))
r = gen_rows(10, 2, 1, 2, 112, maxv=4); r[0][0] = 1
good("gray2_trns_wide", build(10, 2, 2, 0, r, trns=bytes([0, 1])), fmt_of(2, 0, True), 10, 2, expected(10, 2, 2, 0, r, trns=bytes([0, 1])))
r = gen_rows(6, 2, 1, 4, 113, maxv=16); r[0][0] = 1
good("gray4_trns_wide", build(6, 2, 4, 0, r, trns=bytes([0, 1])), fmt_of(4, 0, True), 6, 2, expected(6, 2, 4, 0, r, trns=bytes([0, 1])))
r = gen_rows(9, 5, 1, 1, 114, maxv=2); r[0][0] = 1
good("gray1_trns_adam7", build(9, 5, 1, 0, r, interlace=1, trns=bytes([0, 1])), fmt_of(1, 0, True), 9, 5, expected(9, 5, 1, 0, r, trns=bytes([0, 1])))
r = gen_rows(9, 5, 1, 2, 115, maxv=4); r[0][0] = 1
good("gray2_trns_adam7", build(9, 5, 2, 0, r, interlace=1, trns=bytes([0, 1])), fmt_of(2, 0, True), 9, 5, expected(9, 5, 2, 0, r, trns=bytes([0, 1])))
r = gen_rows(9, 5, 1, 4, 116, maxv=16); r[0][0] = 1
good("gray4_trns_adam7", build(9, 5, 4, 0, r, interlace=1, trns=bytes([0, 1])), fmt_of(4, 0, True), 9, 5, expected(9, 5, 4, 0, r, trns=bytes([0, 1])))

# IDAT split over several chunks, and an ancillary chunk that must be skipped
r = gen_rows(4, 4, 3, 8, 91);   good("multi_idat", build(4, 4, 8, 2, r, idat_split=3), fmt_of(8, 2, False), 4, 4, expected(4, 4, 8, 2, r))
r = gen_rows(3, 2, 3, 8, 92);   good("skip_text", build(3, 2, 8, 2, r, extra=chunk(b"tEXt", b"Key\0Value")), fmt_of(8, 2, False), 3, 2, expected(3, 2, 8, 2, r))

# ---------------------------------------------------------------- readInfo meta fixtures
good_info("info_gama", build(3, 2, 8, 0, gen_rows(3, 2, 1, 8, 101), extra=chunk(b"gAMA", struct.pack(">I", 45455))), 3, 2, fmt_of(8, 0, False), 45455 / 100000.0, 0, 0, True)
good_info("info_phys", build(3, 2, 8, 0, gen_rows(3, 2, 1, 8, 102), extra=chunk(b"pHYs", struct.pack(">IIB", 2835, 2835, 1))), 3, 2, fmt_of(8, 0, False), 0.0, 2835, 2835, True)
good_info("info_phys_unit0", build(3, 2, 8, 0, gen_rows(3, 2, 1, 8, 103), extra=chunk(b"pHYs", struct.pack(">IIB", 100, 200, 0))), 3, 2, fmt_of(8, 0, False), 0.0, 0, 0, True)
good_info("info_truncated_ihdr", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 3, 2, 8, 0, 0, 0, 0)), 3, 2, fmt_of(8, 0, False), 0.0, 0, 0, False)

# ---------------------------------------------------------------- corrupt fixtures (decode must refuse)
# One per distinct check the decoder performs, plus a few ordering cases. `base` is a small valid RGB8
# image that most of these mutate; the IHDR variants splice a fresh header onto base's IDAT/IEND tail.
# Each call carries the Png_decode errorSubId and the Png_readInfo one, None when the info-only pass
# accepts the file.
base = build(2, 2, 8, 2, gen_rows(2, 2, 3, 8, 120))
ia = base.find(b"IDAT")                            #offset of the "IDAT" type string
ilen = struct.unpack(">I", base[ia - 4:ia])[0]     #compressed byte count
iend_pos = base.find(b"IEND")                      #offset of the "IEND" type string

def ihdr_variant(w=2, h=2, d=8, ct=2, cm=0, fm=0, il=0):
    #A fresh IHDR spliced onto base's IDAT/IEND tail; every field except w/h/d/ct stays legal.
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, d, ct, cm, fm, il)) + base[33:]

bad_fixture("bad_signature", b"\x88PNG\r\n\x1a\n" + base[8:], 2, 1)
bad_fixture("no_ihdr", b"\x89PNG\r\n\x1a\n" + chunk(b"IEND", b""), 39, 39)
bad_fixture("ihdr_not_first", b"\x89PNG\r\n\x1a\n" + chunk(b"tEXt", b"a\0b") + base[8:], 19, 19)
bad_fixture("ihdr_bad_len", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBB", 2, 2, 8, 2, 0, 0)) + base[33:], 20, 20)
bad_fixture("ihdr_twice", base[:33] + chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 2, 8, 2, 0, 0, 0)) + base[33:], 21, 21)
bad_fixture("ihdr_zero_width", ihdr_variant(w=0), 10, 10)
bad_fixture("ihdr_zero_height", ihdr_variant(h=0), 10, 10)
bad_fixture("ihdr_dim_too_big", ihdr_variant(w=0x80000000), 10, 10)
bad_fixture("huge_dims", ihdr_variant(w=0x8000000, h=0x4000000), 3, None)    #w*h*bytesOut crosses the 2^47 bound
bad_fixture("ihdr_bad_depth", ihdr_variant(d=3), 11, 11)
bad_fixture("rgb_depth1", ihdr_variant(d=1), 14, 14)
bad_fixture("ga_depth1", ihdr_variant(d=1, ct=4), 14, 14)
bad_fixture("rgba_depth1", ihdr_variant(d=1, ct=6), 14, 14)
bad_fixture("pal_bad_depth", ihdr_variant(d=16, ct=3), 13, 13)
bad_fixture("ihdr_bad_compression", ihdr_variant(cm=1), 15, 15)
bad_fixture("ihdr_bad_filter", ihdr_variant(fm=1), 15, 15)
bad_fixture("ihdr_bad_interlace", ihdr_variant(il=2), 16, 16)
c = bytearray(base); c[29] ^= 0xFF                  #corrupt the IHDR chunk CRC
bad_fixture("bad_crc_ihdr", bytes(c), 18, 18)
c = bytearray(base); c[ia + 4 + ilen] ^= 0xFF       #corrupt the IDAT chunk CRC
bad_fixture("bad_crc_idat", bytes(c), 18, 18)
bad_fixture("gray_with_plte", build(2, 1, 8, 0, gen_rows(2, 1, 1, 8, 131), plte=plte16), 22, 22)
bad_fixture("pal_no_plte", build(2, 1, 4, 3, gen_rows(2, 1, 1, 4, 132, maxv=16)), 25, 25)
bad_fixture("plte_bad_len", base[:33] + chunk(b"PLTE", b"\x00\x00\x00\x00") + base[33:], 22, 22)
bad_fixture("plte_too_many", base[:33] + chunk(b"PLTE", bytes(771)) + base[33:], 22, 22)
bad_fixture("trns_type6", build(2, 1, 8, 6, gen_rows(2, 1, 4, 8, 133), trns=bytes([0, 10, 0, 20, 0, 30])), 33, 33)
#tRNS must follow PLTE for an indexed image; splice the two chunks in the opposite order to test it.
ip = build(2, 1, 4, 3, gen_rows(2, 1, 1, 4, 137, maxv=16), plte=plte4, trns=bytes([255, 0, 128]))
bad_fixture("trns_before_plte", ip[:33] + ip[57:72] + ip[33:57] + ip[72:], 29, 29)       #tRNS(15B) before PLTE(24B)
ip2 = build(2, 1, 4, 3, gen_rows(2, 1, 1, 4, 138, maxv=16), plte=plte4, trns=b"")
bad_fixture("trns_empty_before_plte", ip2[:33] + ip2[57:69] + ip2[33:57] + ip2[69:], 29, 29)    #empty tRNS(12B) first
bad_fixture("trns_longer_than_plte", build(2, 1, 4, 3, gen_rows(2, 1, 1, 4, 136, maxv=16), plte=plte4, trns=bytes(8)), 32, 32)
bad_fixture("bad_filter_type", build(1, 1, 8, 0, gen_rows(1, 1, 1, 8, 134), filters=[5]), 45, None)
bad_fixture("idat_short_stream", base[:ia - 4] + chunk(b"IDAT", base[ia + 4:ia + 4 + max(1, ilen // 2)]) + base[iend_pos - 4:], 22, None)
bad_fixture("bad_zlib_header", base[:ia - 4] + chunk(b"IDAT", b"\xff\xff\xff\xff") + base[iend_pos - 4:], 1, None)
bad_fixture("no_iend", base[:len(base) - 12], 41, None)
bad_fixture("iend_bad_len", base[:iend_pos - 4] + chunk(b"IEND", b"\0"), 27, None)
bad_fixture("truncated", base[:ia + 4 + ilen // 2], 17, 17)    #cut mid-IDAT-data: declared length exceeds what is left
tc = chunk(b"tEXt", b"a\0b")
comp = base[ia + 4:ia + 4 + ilen]
bad_fixture("idat_noncontig", base[:ia - 4] + chunk(b"IDAT", comp[:5]) + tc + chunk(b"IDAT", comp[5:]) + base[iend_pos - 4:], 26, None)
bad_fixture("no_idat", base[:ia - 4] + chunk(b"IEND", b""), 40, None)
c = bytearray(base); c[ia - 4] = 0xFF              #inflate the IDAT length field to 0xFF......
bad_fixture("chunk_len_huge", bytes(c), 17, 17)
bad_fixture("unknown_critical", base[:33] + chunk(b"XYZW", b"") + base[33:], 37, 37)    #'X' has bit 5 clear -> critical
bad_fixture("idat_empty", base[:ia - 4] + chunk(b"IDAT", b"") + base[iend_pos - 4:], 42, None)

#The exact overflow header, and one just under the 2^47 output bound: the first must
#trip the size guard, the second must slip past it and be caught by the IDAT ratio instead.
bad_fixture("ihdr_pixel_wrap", ihdr_variant(w=0x7FFFFFFF, h=0x40000001, d=16, ct=6), 3, None)
bad_fixture("ihdr_just_under_bound", ihdr_variant(w=0x7FFFFFFF, h=0x2000, d=16, ct=6), 5, None)

#Gray tRNS must be exactly 2 bytes and truecolor exactly 6; a second tRNS is refused.
bad_fixture("trns_gray_bad_len", build(2, 1, 8, 0, gen_rows(2, 1, 1, 8, 141), trns=bytes([0, 5, 9])), 30, 30)
bad_fixture("trns_rgb_bad_len", build(2, 1, 8, 2, gen_rows(2, 1, 3, 8, 142), trns=bytes([0, 10, 0, 20, 0])), 31, 31)
tg = build(2, 1, 8, 0, gen_rows(2, 1, 1, 8, 143), trns=bytes([0, 5]))
it = tg.find(b"tRNS") - 4                                   #start of the tRNS chunk (length field)
tend = it + 12 + struct.unpack(">I", tg[it:it + 4])[0]      #end of that chunk
bad_fixture("trns_twice", tg[:tend] + tg[it:tend] + tg[tend:], 34, 34)

#Palette entries past 2^bitDepth, an index at or past PLTE, bytes after IEND, and data after the
#zlib stream in IDAT are all refused.
bad_fixture("plte_too_many_for_depth", build(2, 1, 1, 3, gen_rows(2, 1, 1, 1, 144, maxv=2), plte=plte4), 23, 23)
bad_fixture("pal_index_oob", build(4, 1, 8, 3, [[255, 3, 100, 1]], plte=plte4), 50, None)
bad_fixture("trailing_after_iend", base + b"\x00\x00\x00\x00", 44, None)
bad_fixture("idat_trailing_data", base[:ia - 4] + chunk(b"IDAT", comp + b"\xff\xff\xff\xff") + base[iend_pos - 4:], 48, None)
#The stream with its own 4-byte trailer appended again: a last-4-bytes Adler-32 compare would read
#the repeat as the checksum and pass, so this row exercises the consumed-length check.
bad_fixture("idat_trailing_trailer", base[:ia - 4] + chunk(b"IDAT", comp + comp[-4:]) + base[iend_pos - 4:], 48, None)

# ---------------------------------------------------------------- emission

FMT_NAMES = ["PngTestFmt_R8", "PngTestFmt_RG8", "PngTestFmt_RGBA8",
             "PngTestFmt_R16", "PngTestFmt_RG16", "PngTestFmt_RGBA16"]

GPL = [
	"/* OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.",
	"*  Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)",
	"*",
	"*  This program is free software: you can redistribute it and/or modify",
	"*  it under the terms of the GNU General Public License as published by",
	"*  the Free Software Foundation, either version 3 of the License, or",
	"*  (at your option) any later version.",
	"*",
	"*  This program is distributed in the hope that it will be useful,",
	"*  but WITHOUT ANY WARRANTY; without even the implied warranty of",
	"*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the",
	"*  GNU General Public License for more details.",
	"*",
	"*  You should have received a copy of the GNU General Public License",
	"*  along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.",
	"*  Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.",
	"*  To prevent this a separate license will have to be requested at contact@osomi.net for a premium;",
	"*  This is called dual licensing.",
	"*/",
]

def emit_array(out, name, blob):
	out.append("static const U8 %s[] = {" % name)
	chunks = [blob[i:i + 25] for i in range(0, len(blob), 25)] or [b""]
	for chunk in chunks:
		if chunk:
			out.append("\t%s," % ",".join(str(b) for b in chunk))
		else:
			out.append("\t0,")    # placeholder so no array is ever zero-sized
	out.append("};")
	out.append("")

def cstr(name):
	return '"%s"' % name

def emit_cpp():
	lines = list(GPL)
	lines += ["", "//formats/png/test/test_png_fixtures_gen.cpp",
		"//Generated by gen_fixtures.py; do not edit by hand.", "",
		"#include \"test_png_shared.h\"", ""]
	for name, png, fmtcode, w, h, expect in fixtures:
		c = cname(name)
		emit_array(lines, "pngFx" + c, png)
		emit_array(lines, "pngFx" + c + "Expect", expect)
	lines.append("const PngFixture pngFixtures[] = {")
	for name, png, fmtcode, w, h, expect in fixtures:
		c = cname(name)
		lines.append("\t{ %s, pngFx%s, %d, %s, %d, %d, pngFx%sExpect, %d }," % (
			cstr(name), c, len(png), FMT_NAMES[fmtcode], w, h, c, len(expect)))
	lines += ["};", "",
		"const U32 pngFixtureCount = sizeof(pngFixtures) / sizeof(pngFixtures[0]);", ""]
	for name, png, sub, info_sub in bad:
		emit_array(lines, "pngBad" + cname(name), png)
	lines.append("const PngBadFixture pngBadFixtures[] = {")
	for name, png, sub, info_sub in bad:
		lines.append("\t{ %s, pngBad%s, %d, EGenericError_InvalidParameter, 0, %d, %s, %d }," % (
			cstr(name), cname(name), len(png), sub, "true" if info_sub is not None else "false", info_sub or 0))
	lines += ["};", "",
		"const U32 pngBadFixtureCount = sizeof(pngBadFixtures) / sizeof(pngBadFixtures[0]);", ""]
	for name, png, w, h, fmtcode, gamma, xp, yp, ok in info_fixtures:
		emit_array(lines, "pngInfo" + cname(name), png)
	lines.append("const PngInfoFixture pngInfoFixtures[] = {")
	for name, png, w, h, fmtcode, gamma, xp, yp, ok in info_fixtures:
		lines.append("\t{ %s, pngInfo%s, %d, %s, %d, %d, %.6ff, %d, %d, %s }," % (
			cstr(name), cname(name), len(png), FMT_NAMES[fmtcode], w, h, gamma, xp, yp,
			"true" if ok else "false"))
	lines += ["};", "",
		"const U32 pngInfoFixtureCount = sizeof(pngInfoFixtures) / sizeof(pngInfoFixtures[0]);", ""]
	with open("test_png_fixtures_gen.cpp", "w") as f:
		f.write("\n".join(lines))
	print("wrote test_png_fixtures_gen.cpp: %d good, %d info, %d bad fixtures" % (
		len(fixtures), len(info_fixtures), len(bad)))

if __name__ == "__main__":
	emit_cpp()
