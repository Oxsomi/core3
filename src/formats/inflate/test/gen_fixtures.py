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

# Generates test_inflate_fixtures_gen.cpp: python zlib streams and crafted streams the decoder must refuse.
# Deterministic (fixed seed); run with: python3 -I gen_fixtures.py
import zlib
import random

random.seed(11)

def raw_deflate(data, level, wbits=-15):
	co = zlib.compressobj(level, zlib.DEFLATED, wbits)
	return co.compress(data) + co.flush()

class BitWriter:
	def __init__(self):
		self.bits = []
	def put(self, value, n):        # LSB-first: plain block bits and extra bits
		for i in range(n):
			self.bits.append((value >> i) & 1)
	def put_code(self, value, n):   # Huffman codes go out most-significant first
		for i in range(n - 1, -1, -1):
			self.bits.append((value >> i) & 1)
	def align(self):
		while len(self.bits) % 8:
			self.bits.append(0)
	def bytes(self):
		self.align()
		out = bytearray()
		for i in range(0, len(self.bits), 8):
			b = 0
			for j in range(8):
				b |= self.bits[i + j] << j
			out.append(b)
		return bytes(out)

def canonical_codes(lengths):
	# RFC 1951 3.2.2: within each length, symbols in ascending order get consecutive codes;
	# the code counter shifts up one bit per length.
	counts = [0] * 16
	for length in lengths:
		counts[length] += 1
	codes = [0] * len(lengths)
	code = 0
	for bits in range(1, 16):
		code <<= 1
		for sym in range(len(lengths)):
			if lengths[sym] == bits:
				codes[sym] = code
				code += 1
	return codes

CL_ORDER = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15]

def dynamic_header(bw, hlit, hdist, hclen, clLens):
	# clLens is indexed by code-length symbol (0..18); the HCLEN field counts how many of the
	# 19 length fields follow, and they are emitted in CL_ORDER.
	bw.put(1, 1)                    # BFINAL
	bw.put(2, 2)                    # BTYPE 10: dynamic
	bw.put(hlit - 257, 5)
	bw.put(hdist - 1, 5)
	bw.put(hclen - 4, 4)
	for sym in CL_ORDER[:hclen]:
		bw.put(clLens[sym], 3)

def fixed_lit(bw, lit):
	# The fixed literal/length code table (RFC 1951 3.2.6).
	if lit <= 143:
		bw.put_code(0x30 + lit, 8)
	elif lit <= 255:
		bw.put_code(0x190 + lit - 144, 9)
	elif lit <= 279:
		bw.put_code(lit - 256, 7)
	else:
		bw.put_code(0xC0 + lit - 280, 8)

def first_btype(stream, raw):
	# BTYPE of the first block: zlib streams carry a two-byte header before the deflate data.
	off = 0 if raw else 2
	return (stream[off] >> 1) & 3

# ---- good fixtures: (name, stream, expect, raw, expectKind, repeatByte) ----
good = []

def add(name, stream, expect, raw=False, kind="bytes", repeat=0):
	good.append((name, stream, expect, raw, kind, repeat))

stored_data = bytes(range(256)) * 3
stored_z = zlib.compress(stored_data, 0)
assert first_btype(stored_z, False) == 0, "level 0 did not produce a stored block"
add("stored_z", stored_z, stored_data)

fixed_data = b"abab" * 40
fixed_z = zlib.compress(fixed_data, 1)
assert first_btype(fixed_z, False) == 1, "level 1 did not produce a fixed block"
add("fixed_z", fixed_z, fixed_data)

words = [bytes(random.randrange(97, 123) for _ in range(random.randrange(3, 9))) for _ in range(400)]
dyn6_data = b" ".join(words)
dyn_z6 = zlib.compress(dyn6_data, 6)
assert first_btype(dyn_z6, False) == 2, "level 6 did not produce a dynamic block"
add("dyn_z6", dyn_z6, dyn6_data)

dyn9_data = bytes((i * 7 + (i // 13)) & 0xFF for i in range(2000))
dyn_z9 = zlib.compress(dyn9_data, 9)
assert first_btype(dyn_z9, False) == 2, "level 9 did not produce a dynamic block"
add("dyn_z9", dyn_z9, dyn9_data)

lvl1_data = b"0123456789" * 80
add("lvl1", zlib.compress(lvl1_data, 1), lvl1_data)

add("empty", zlib.compress(b"", 6), b"")

add("rle_repeat", zlib.compress(b"\xAA" * 2048, 9), b"\xAA" * 2048, kind="repeat", repeat=0xAA)

len258_data = b"xyz" * 87    # 261 bytes: three literals plus one maximal 258-long match
add("len258_z", zlib.compress(len258_data, 9), len258_data)

raw_fixed_data = b"raw fixed block " * 50
raw_fixed = raw_deflate(raw_fixed_data, 1)
assert first_btype(raw_fixed, True) == 1, "raw level 1 did not produce a fixed block"
add("raw_fixed", raw_fixed, raw_fixed_data, raw=True)

raw_stored_data = b"raw stored payload"
raw_stored = raw_deflate(raw_stored_data, 0)
assert first_btype(raw_stored, True) == 0, "raw level 0 did not produce a stored block"
add("raw_stored", raw_stored, raw_stored_data, raw=True)
# ---- bad fixtures: streams that must be rejected ----
# (name, stream, raw, errSubId); dstCap stays 0 (plenty) because these rows all fail before
# writing, and the guard-region check in the test covers the limit side.
bad = []

def addBad(name, stream, raw, subId):
	bad.append((name, stream, raw, subId))

# Reserved block type 3.
bw = BitWriter()
bw.put(1, 1)
bw.put(3, 2)
addBad("btype3", bw.bytes(), True, 21)

# Stored block with a broken NLEN.
bw = BitWriter()
bw.put(1, 1)
bw.put(0, 2)
bw.align()
bw.put(2, 16)          # LEN = 2
bw.put(0x00, 16)       # NLEN should be 0xFFFD
bw.put(0x41, 8)
bw.put(0x42, 8)
addBad("stored_nlen", bw.bytes(), True, 4)

# Fixed block that emits a length before any output (distance beyond the output so far).
bw = BitWriter()
bw.put(1, 1)
bw.put(1, 2)
fixed_lit(bw, 257)     # length 3
bw.put_code(0, 5)      # distance symbol 0: distance 1, but nothing written yet
addBad("dist_ahead", bw.bytes(), True, 29)

# Over-subscribed code length table: three 1-bit codes cannot all exist.
clLens = [0] * 19
clLens[16] = clLens[17] = clLens[18] = 1
bw = BitWriter()
dynamic_header(bw, 257, 1, 4, clLens)
addBad("oversubscribed_cl", bw.bytes(), True, 10)

# Incomplete code length table: 1- and 2-bit codes cover only 3/4 of the space.
clLens = [0] * 19
clLens[16] = 1
clLens[17] = 2
bw = BitWriter()
dynamic_header(bw, 257, 1, 4, clLens)
addBad("incomplete_cl", bw.bytes(), True, 10)

# Repeat code 16 as the first code length symbol: no previous length to repeat.
# A single 1-bit code is the one incomplete code the decoder allows.
clLens = [0] * 19
clLens[16] = 1
bw = BitWriter()
dynamic_header(bw, 257, 1, 4, clLens)
bw.put_code(canonical_codes(clLens)[16], 1)
bw.put(0, 2)
addBad("repeat16_noprev", bw.bytes(), True, 12)

# Length repeat past the code length count: 25 x 10 zeros fills 250 of the 258 symbols,
# a 3-repeat reaches 253, then a 6-repeat overflows.
clLens = [0] * 19
clLens[0] = 1
clLens[16] = 2
clLens[17] = 2
codes = canonical_codes(clLens)
bw = BitWriter()
dynamic_header(bw, 257, 1, 4, clLens)
for _ in range(25):
	bw.put_code(codes[17], 2)
	bw.put(7, 3)        # run of 10 zeros
bw.put_code(codes[16], 2)
bw.put(0, 2)           # repeat previous (zero) 3 times: i = 253
bw.put_code(codes[16], 2)
bw.put(3, 2)           # repeat 6 more: 253 + 6 > 258
addBad("repeat_past_count", bw.bytes(), True, 14)

# Truncated input: no bytes at all, so the block header never arrives.
addBad("trunc_header", b"", True, 2)

# Truncated input: stored LEN cut in half.
bw = BitWriter()
bw.put(1, 1)
bw.put(0, 2)
bw.align()
bw.put(2, 8)           # only the low byte of LEN
addBad("trunc_stored_len", bw.bytes(), True, 3)

# Truncated input: dynamic header cut inside the 14-bit field.
bw = BitWriter()
dynamic_header(bw, 257, 1, 4, [0] * 19)
addBad("trunc_dyn_header", bw.bytes()[:1], True, 7)

# Adler-32 mismatch: valid stream, corrupted trailer.
comp = bytearray(zlib.compress(b"adler corruption " * 100, 5))
comp[-1] ^= 0xFF
addBad("adler_bad", bytes(comp), False, 6)

# zlib header: bad CMF/FLG check bits.
comp = zlib.compress(b"header test", 5)
hdr = bytearray(comp[:2])
hdr[1] ^= 0x01
addBad("hdr_checkbits", bytes(hdr) + comp[2:], False, 2)

# zlib header: method not deflate, check bits still valid.
for cmf in range(256):
	if (cmf & 0x0F) == 8:
		continue
	for flg in range(256):
		if ((cmf << 8) | flg) % 31 == 0:
			addBad("hdr_method", bytes([cmf, flg]) + comp[2:], False, 3)
			break
	else:
		continue
	break

# zlib header: FDICT set, check bits still valid.
for flg in range(256):
	if (flg & 0x20) and ((0x78 << 8) | flg) % 31 == 0:
		addBad("hdr_fdict", bytes([0x78, flg]) + comp[2:], False, 5)
		break

# zlib header: window larger than 32 KiB (CINFO > 7), check bits still valid.
for flg in range(256):
	if ((0x88 << 8) | flg) % 31 == 0:
		addBad("hdr_cinfo", bytes([0x88, flg]) + comp[2:], False, 4)
		break

# ---- emission ----

def cname(name):
	# "stored_nlen" -> "inflFxStoredNlen"
	return "inflFx" + "".join(p.capitalize() for p in name.split("_"))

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

header = [
	"//formats/inflate/test/test_inflate_fixtures_gen.cpp",
	"",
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
	"",
	"//formats/inflate/test/test_inflate_fixtures_gen.cpp",
	"",
	"#include \"test_inflate_shared.h\"",
	"",
]

lines = list(header)

for name, stream, expect, raw, kind, repeat in good:
	c = cname(name)
	emit_array(lines, c + "_a", stream)
	if kind == "bytes":
		emit_array(lines, c + "_b", expect)

lines.append("const InflateFixture inflateFixtures[] = {")
for name, stream, expect, raw, kind, repeat in good:
	c = cname(name)
	if kind == "bytes":
		expectExpr = "%s_b, %d" % (c, len(expect))
	else:
		expectExpr = "nullptr, %d" % len(expect)
	kindExpr = "InflateExpect_%s" % kind.capitalize()
	lines.append("\t{ %s, %s_a, %d, %s, %s, 0, %s, %d }," % (
		cstr(name), c, len(stream), "true" if raw else "false", expectExpr, kindExpr, repeat))
lines.append("};")
lines.append("")
lines.append("const U32 inflateFixtureCount = sizeof(inflateFixtures) / sizeof(inflateFixtures[0]);")
lines.append("")

for name, stream, raw, subId in bad:
	c = cname(name)
	emit_array(lines, c + "_a", stream)

lines.append("const InflateBadFixture inflateBadFixtures[] = {")
for name, stream, raw, subId in bad:
	c = cname(name)
	lines.append("\t{ %s, %s_a, %d, %s, %d, 0 }," % (
		cstr(name), c, len(stream), "true" if raw else "false", subId))
lines.append("};")
lines.append("")
lines.append("const U32 inflateBadFixtureCount = sizeof(inflateBadFixtures) / sizeof(inflateBadFixtures[0]);")
lines.append("")

with open("test_inflate_fixtures_gen.cpp", "w") as f:
	f.write("\n".join(lines))

print("wrote test_inflate_fixtures_gen.cpp: %d good, %d bad fixtures" % (len(good), len(bad)))
