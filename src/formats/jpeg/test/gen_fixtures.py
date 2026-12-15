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

#formats/jpeg/test/gen_fixtures.py
#
#Fixture generator for the OxC3 baseline JPEG test suite. It carries its own small baseline
#encoder (forward DCT, Annex-K quantisation tables scaled by quality, Annex-K Huffman coding,
#FF00 stuffing, restart intervals) so the suite needs no encoder dependency, then decodes every
#fixture with the SYSTEM libjpeg-turbo 2.1.5 through ctypes at AUTHORING time to get the expected
#pixels, and stores per fixture and scale the output width, height and a CRC32C of those pixels.
#The tree tests only ever compare Buffer_crc32c against the stored digests.
#
#Run from the repository root with:  python3 -I src/formats/jpeg/test/gen_fixtures.py
#Fixed seed: the picture patterns are deterministic, so regenerating reproduces the same files.
#Do not edit test_jpeg_fixtures.cpp by hand; it is generated output.

import ctypes
import io
import math
import os
import random
import struct
import sys

# ---------------------------------------------------------------- CRC32C (Castagnoli, reflected)
# Same polynomial and reflection as the tree's Buffer_crc32c: init 0xFFFFFFFF, final XOR
# 0xFFFFFFFF. Verified below against the check value of the standard test string.

_CRC_TABLE = []

for _i in range(256):
	_c = _i
	for _ in range(8):
		_c = (_c >> 1) ^ (0x82F63B78 if _c & 1 else 0)
	_CRC_TABLE.append(_c)


def crc32c(data):

	c = 0xFFFFFFFF

	for b in data:
		c = _CRC_TABLE[(c ^ b) & 0xFF] ^ (c >> 8)

	return c ^ 0xFFFFFFFF


#Self-test against the tree's own vectors (src/types/container/test/test_types_container_crc32c.c):
#the digest the tests compare against is Buffer_crc32c, so these are the values that must match.
assert crc32c(b"") == 0x00000000, "CRC32C check value mismatch (empty)"
assert crc32c(b"a") == 0xC1D04330, "CRC32C check value mismatch (a)"
assert crc32c(b"abc") == 0x364B3FB7, "CRC32C check value mismatch (abc)"
assert crc32c(b"123456789") == 0xE3069283, "CRC32C check value mismatch (123456789)"

# ---------------------------------------------------------------- Annex-K standard Huffman tables
# T.81 K.1: counts of codes per length (lengths 1..16) plus the symbols in canonical order.

DC_LUMA_COUNTS = [0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0]
DC_LUMA_VALS = list(range(12))

DC_CHROMA_COUNTS = [0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0]
DC_CHROMA_VALS = list(range(12))

AC_LUMA_COUNTS = [0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7D]
AC_LUMA_VALS = [
	0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07,
	0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xA1, 0x08, 0x23, 0x42, 0xB1, 0xC1, 0x15, 0x52, 0xD1, 0xF0,
	0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0A, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x25, 0x26, 0x27, 0x28,
	0x29, 0x2A, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49,
	0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69,
	0x6A, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
	0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7,
	0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3, 0xC4, 0xC5,
	0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE1, 0xE2,
	0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8,
	0xF9, 0xFA,
]

AC_CHROMA_COUNTS = [0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77]
AC_CHROMA_VALS = [
	0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71,
	0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xA1, 0xB1, 0xC1, 0x09, 0x23, 0x33, 0x52, 0xF0,
	0x15, 0x62, 0x72, 0xD1, 0x0A, 0x16, 0x24, 0x34, 0xE1, 0x25, 0xF1, 0x17, 0x18, 0x19, 0x1A, 0x26,
	0x27, 0x28, 0x29, 0x2A, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
	0x49, 0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68,
	0x69, 0x6A, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
	0x88, 0x89, 0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xA2, 0xA3, 0xA4, 0xA5,
	0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3,
	0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA,
	0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8,
	0xF9, 0xFA,
]

#Annex-K AC tables carry 162 symbols each (T.81 K.1); the DC tables carry 12.
assert len(AC_LUMA_VALS) == sum(AC_LUMA_COUNTS) == 162
assert len(AC_CHROMA_VALS) == sum(AC_CHROMA_COUNTS) == 162
assert sum(DC_LUMA_COUNTS) == len(DC_LUMA_VALS) == 12
assert sum(DC_CHROMA_COUNTS) == len(DC_CHROMA_VALS) == 12

# ---------------------------------------------------------------- Annex-K standard quant tables
# T.81 K.1, zigzag order (row-major index of the table below is the zigzag position).

_Q_LUMA_ZIGZAG = [
	16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56,
	14, 17, 22, 29, 51, 87, 80, 62, 18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113,
	92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99,
]

_Q_CHROMA_ZIGZAG = [
	17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 24, 48, 78, 99, 99, 99, 99,
	47, 66, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
	99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
]

# T.81 Table 3.5 zigzag: zz[i] is the row-major position of the i-th stored coefficient.
ZZ = [
	0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
	12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
	35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
	58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
]


def quality_scale(quality):

	#libjpeg's jpeg_quality_scaling: 50 is neutral, below 50 the tables are stretched, above 50
	#they are shrunk.
	return 5000 // quality if quality < 50 else 200 - quality * 2


def make_quant_table(zigzag_base, quality):

	scale = quality_scale(quality)
	table = [0] * 64

	for zz_pos in range(64):
		v = (zigzag_base[zz_pos] * scale + 50) // 100
		table[zz_pos] = max(1, min(255, v))

	#Return natural (row-major) order: the encoder walks zigzag but stores natural like the tree's
	#parseDqt does (frame->quant[tq][jpeg_zigzag[i]] = body[pos + i]).
	natural = [0] * 64

	for zz_pos in range(64):
		natural[ZZ[zz_pos]] = table[zz_pos]

	return natural
# ---------------------------------------------------------------- Forward DCT and quantisation

def fdct2d(block):

	#Orthonormal DCT-II, the exact inverse of the standard IDCT the decoders apply:
	#F(u,v) = 1/4 * c(u) * c(v) * sum_x sum_y f(x,y) cos((2x+1)u pi/16) cos((2y+1)v pi/16).
	tmp = [0.0] * 64
	out = [0.0] * 64

	for y in range(8):

		for u in range(8):

			s = 0.0

			for x in range(8):
				s += block[y * 8 + x] * math.cos(math.pi * (2 * x + 1) * u / 16)

			tmp[y * 8 + u] = s

	for v in range(8):

		for u in range(8):

			s = 0.0

			for y in range(8):
				s += tmp[y * 8 + u] * math.cos(math.pi * (2 * y + 1) * v / 16)

			out[v * 8 + u] = 0.25 * (1.0 if u else 1.0 / math.sqrt(2)) * (1.0 if v else 1.0 / math.sqrt(2)) * s

	return out


def magnitude(v):

	#T.81 F.12: the number of magnitude bits a difference needs (0 for a zero difference).
	a = abs(v)
	s = 0

	while a:
		a >>= 1
		s += 1

	return s


def huff_codes(counts, vals):

	#Canonical code assignment (T.81 F.1): {symbol: (code, length)}.
	codes = {}
	code = 0
	k = 0

	for l in range(1, 17):

		for _ in range(counts[l - 1]):
			codes[vals[k]] = (code, l)
			code += 1
			k += 1

		code <<= 1

	return codes


class BitWriter:

	#Collects coded bits and emits stuffed bytes: every 0xFF data byte is followed by 0x00.
	def __init__(self):

		self.out = bytearray()
		self.acc = 0
		self.n = 0

	def write(self, value, n):

		for i in range(n - 1, -1, -1):
			self.acc = (self.acc << 1) | ((value >> i) & 1)
			self.n += 1

			if self.n == 8:
				b = self.acc & 0xFF
				self.out.append(b)

				if b == 0xFF:
					self.out.append(0x00)

				self.acc = 0
				self.n = 0

	def flush(self):

		#Pad the final partial byte with 1 bits; decoders discard them at the next marker.
		while self.n:
			self.write(1, 1)

	def emit_marker(self, code):

		#Restart and EOI markers: byte-aligned, never stuffed.
		self.flush()
		self.out.append(0xFF)
		self.out.append(code)


def code_block(bw, block_natural, pred, dc_codes, ac_codes):

	#One 8x8 block: DC difference against the component predictor, then the AC run/size stream.
	#block_natural is in natural (row-major) order; pred is a one-element list so restarts can reset it.
	diff = block_natural[0] - pred[0]
	pred[0] = block_natural[0]

	s = magnitude(diff)
	code, l = dc_codes[s]
	bw.write(code, l)

	if s:
		bw.write(diff if diff > 0 else diff + (1 << s) - 1, s)

	run = 0

	for k in range(1, 64):

		zz = block_natural[ZZ[k]]

		if zz == 0:
			run += 1
			continue

		while run >= 16:
			code, l = ac_codes[0xF0]    #ZRL: sixteen zeros
			bw.write(code, l)
			run -= 16

		s = magnitude(zz)
		code, l = ac_codes[(run << 4) | s]
		bw.write(code, l)
		bw.write(zz if zz > 0 else zz + (1 << s) - 1, s)
		run = 0

	#EOB only when trailing zeros follow the last coefficient: a block whose last nonzero sits at
	#zigzag 63 ends at k=64 and the decoders never read an EOB there (it would desync the scan).
	if block_natural[ZZ[63]] == 0:
		code, l = ac_codes[0x00]    #EOB
		bw.write(code, l)

# ---------------------------------------------------------------- Marker segments and the encoder

def segment(marker, body):

	return bytes([0xFF, marker]) + struct.pack(">H", len(body) + 2) + body


def app0_jfif(units, xdpi, ydpi):

	#JFIF APP0: tag, version 1.01, units, density, no thumbnail. 14 bytes like the tree's parser wants.
	return b"JFIF\x00" + bytes([1, 1]) + bytes([units]) + struct.pack(">HH", xdpi, ydpi) + bytes([0, 0])


class JpegEncoder:

	#comps: list of (id, hSamp, vSamp, quantId). planar input, one full-resolution plane per
	#component (chroma already subsampled by the caller). Pads every component to the MCU grid by
	#edge replication, exactly like a baseline encoder finishing a partial last MCU.
	def __init__(self, width, height, comps, quality, app0=None, dri=0):

		self.width = width
		self.height = height
		self.comps = comps
		self.quality = quality
		self.app0 = app0
		self.dri = dri

	def encode(self, planes):

		max_h = max(c[1] for c in self.comps)
		max_v = max(c[2] for c in self.comps)
		mcus_x = (self.width + 8 * max_h - 1) // (8 * max_h)
		mcus_y = (self.height + 8 * max_v - 1) // (8 * max_v)

		#Pad each component plane to its MCU-block grid (edge replication). The clamp uses the
		#plane's own dimensions: chroma planes are subsampled, so they are smaller than the image.
		padded = []

		for ci, (cid, h, v, qid) in enumerate(self.comps):

			pw, ph = mcus_x * 8 * h, mcus_y * 8 * v
			plane = planes[ci]
			(plane_h, plane_w) = (len(plane), len(plane[0]))
			out = [[0] * pw for _ in range(ph)]

			for y in range(ph):
				row = plane[min(y, plane_h - 1)]

				for x in range(pw):
					out[y][x] = row[min(x, plane_w - 1)]

			padded.append(out)

		quant = [make_quant_table(_Q_LUMA_ZIGZAG if qid == 0 else _Q_CHROMA_ZIGZAG, self.quality)
			for _, _, _, qid in self.comps]

		dc_codes = [huff_codes(DC_LUMA_COUNTS, DC_LUMA_VALS), huff_codes(DC_CHROMA_COUNTS, DC_CHROMA_VALS)]
		ac_codes = [huff_codes(AC_LUMA_COUNTS, AC_LUMA_VALS), huff_codes(AC_CHROMA_COUNTS, AC_CHROMA_VALS)]

		bw = BitWriter()
		preds = [[0] for _ in self.comps]
		rst_count = 0
		mcu = 0

		for my in range(mcus_y):

			for mx in range(mcus_x):

				for ci, (cid, h, v, qid) in enumerate(self.comps):

					plane = padded[ci]
					q = quant[ci]

					for by in range(v):

						for bx in range(h):

							x0, y0 = (mx * 8 * h + bx * 8), (my * 8 * v + by * 8)
							block = [0.0] * 64

							for y in range(8):
								row = plane[y0 + y]

								for x in range(8):
									block[y * 8 + x] = float(row[x0 + x] - 128)

							coeffs = fdct2d(block)
							qblock = [int(math.floor(coeffs[i] / q[i] + 0.5)) for i in range(64)]
							code_block(bw, qblock, preds[ci], dc_codes[0 if qid == 0 else 1],
								ac_codes[0 if qid == 0 else 1]
							)

				mcu += 1

				if self.dri and mcu % self.dri == 0 and mcu < mcus_x * mcus_y:
					bw.emit_marker(0xD0 + (rst_count & 7))
					rst_count += 1

					for p in preds:
						p[0] = 0

		bw.emit_marker(0xD9)    #EOI

		#Marker stream: SOI, optional APP0, DQT, SOF0, optional DRI, DHT, SOS, entropy data, EOI.
		out = bytearray(b"\xFF\xD8")

		if self.app0:
			out += segment(0xE0, self.app0)

		dqt = bytearray()

		for qid in (0, 1):
			natural = make_quant_table(_Q_LUMA_ZIGZAG if qid == 0 else _Q_CHROMA_ZIGZAG, self.quality)
			dqt.append(qid)
			dqt += bytes(natural[ZZ[i]] for i in range(64))    #Zigzag order in the segment

		out += segment(0xDB, bytes(dqt))

		sof = bytearray([8]) + struct.pack(">HH", self.height, self.width) + bytes([len(self.comps)])

		for cid, h, v, qid in self.comps:
			sof += bytes([cid, (h << 4) | v, qid])

		out += segment(0xC0, bytes(sof))

		if self.dri:
			out += segment(0xDD, struct.pack(">H", self.dri))

		dht = bytearray()

		for class_id, id_, counts, vals in (
			(0, 0, DC_LUMA_COUNTS, DC_LUMA_VALS), (0, 1, DC_CHROMA_COUNTS, DC_CHROMA_VALS),
			(1, 0, AC_LUMA_COUNTS, AC_LUMA_VALS), (1, 1, AC_CHROMA_COUNTS, AC_CHROMA_VALS),
		):
			dht.append((class_id << 4) | id_)
			dht += bytes(counts)
			dht += bytes(vals)

		out += segment(0xC4, bytes(dht))

		sos = bytearray([len(self.comps)])

		for ci, (cid, h, v, qid) in enumerate(self.comps):
			sos += bytes([cid, 0x00 if qid == 0 else 0x11])    #Td|Ta<<4: luma uses tables 0/0, chroma 1/1

		sos += bytes([0, 63, 0])
		out += segment(0xDA, bytes(sos))
		out += bw.out

		return bytes(out)

# ---------------------------------------------------------------- Picture patterns and sampling
# Fixed-seed synthetic pictures; every fixture says in its generated comment what it contains.

import random

_RND = random.Random(0xC0FFEE)    # Fixed seed: regenerating reproduces the same fixtures.


def pattern_444(x, y, w, h):

	#Gradient plus a sharp checker: high contrast so the q95 stream exercises FF00 stuffing.
	r = (x * 255) // max(1, w - 1)
	g = int(128 + 110 * math.sin(0.7 * x + 0.4 * y))
	b = 235 if ((x // 3) + (y // 2)) % 2 else 16
	return r, max(0, min(255, g)), b


def pattern_422(x, y, w, h):

	r = int(128 + 100 * math.sin(0.31 * x))
	g = int(128 + 100 * math.sin(0.23 * y + 1.3))
	b = (x * 8 + y * 5) % 256
	return r, g, b


def pattern_420q30(x, y, w, h):

	#Smooth gradient: at quality 30 the file stays small and the lowpass kernels get real work.
	r = (x * 200) // max(1, w - 1) + 20
	g = (y * 200) // max(1, h - 1) + 20
	b = ((x + y) * 200) // max(1, w + h - 2) + 20
	return r, g, b


def pattern_440(x, y, w, h):

	#Horizontal stripes: 4:4:0 halves the chroma rows, so vertical detail in chroma is the stress.
	r = 230 if y % 4 < 2 else 30
	g = int(128 + 100 * math.sin(0.5 * x))
	b = (x * 13 + y * 7) % 256
	return r, g, b


def pattern_411(x, y, w, h):

	#Vertical stripes: 4:1:1 quarters the chroma columns.
	r = (x * 11) % 256
	g = 220 if x % 6 < 3 else 40
	b = int(128 + 100 * math.sin(0.4 * y + 0.2 * x))
	return r, g, b


def pattern_gray(x, y, w, h):

	#Gradient plus a disc: edges and smooth areas in one gray frame.
	dx, dy = x - w // 2, y - h // 2
	disc = dx * dx + dy * dy <= (min(w, h) // 3) ** 2
	v = (x * 170) // max(1, w - 1) + (255 if disc else 0)
	return v, v, v


def pattern_420dri(x, y, w, h):

	#Blocks plus fixed-seed noise: restart intervals see real coefficient activity.
	by, bx = (y // 8) % 2, (x // 8) % 2
	edge = (x % 8 == 0) or (y % 8 == 0)
	noise = _RND.randrange(256)

	if edge:
		return 250, 250, 250

	if (by + bx) % 2:
		return noise // 2, noise, 255 - noise // 2

	return 30, 30 + noise // 4, 30


def subsample(plane, fh, fv):

	#Box average down to the chroma grid, edge-clamped like every baseline encoder's last column.
	h, w = len(plane), len(plane[0])
	cw, ch = (w + fh - 1) // fh, (h + fv - 1) // fv
	out = [[0] * cw for _ in range(ch)]

	for j in range(ch):

		for i in range(cw):

			s = n = 0

			for dy in range(fv):
				y = min(j * fv + dy, h - 1)

				for dx in range(fh):
					x = min(i * fh + dx, w - 1)
					s += plane[y][x]
					n += 1

			out[j][i] = s // n

	return out


def rgb_to_ycc(r, g, b):

	#BT.601 full range, the standard JPEG colour transform.
	y = 0.299 * r + 0.587 * g + 0.114 * b
	cb = 128 - 0.168736 * r - 0.331264 * g + 0.5 * b
	cr = 128 + 0.5 * r - 0.418688 * g - 0.081312 * b
	cl = lambda v: max(0, min(255, int(v + 0.5)))
	return cl(y), cl(cb), cl(cr)


def make_planes(width, height, pattern, gray):

	#Full-resolution YCbCr planes, then chroma subsampled per the component sampling.
	ys = [[0] * width for _ in range(height)]
	cbs = [[0] * width for _ in range(height)]
	crs = [[0] * width for _ in range(height)]

	for y in range(height):

		for x in range(width):
			r, g, b = pattern(x, y, width, height)
			yv, cbv, crv = rgb_to_ycc(r, g, b)
			ys[y][x], cbs[y][x], crs[y][x] = yv, cbv, crv

	if gray:
		return [ys]

	return [ys, cbs, crs]


#name, w, h, sampling [(id, hSamp, vSamp, quantId)], quality, app0, dri, pattern, gray
FIXTURES = [
	("fx_444_q95", 33, 17, [(1, 1, 1, 0), (2, 1, 1, 1), (3, 1, 1, 1)], 95,
		app0_jfif(1, 96, 96), 0, pattern_444, False),
	("fx_422_q85", 64, 32, [(1, 2, 1, 0), (2, 1, 1, 1), (3, 1, 1, 1)], 85,
		app0_jfif(2, 37, 37), 0, pattern_422, False),
	("fx_420_q30", 33, 17, [(1, 2, 2, 0), (2, 1, 1, 1), (3, 1, 1, 1)], 30,
		None, 0, pattern_420q30, False),
	("fx_440_q95", 64, 32, [(1, 1, 2, 0), (2, 1, 1, 1), (3, 1, 1, 1)], 95,
		None, 0, pattern_440, False),
	("fx_411_q85", 64, 32, [(1, 4, 1, 0), (2, 1, 1, 1), (3, 1, 1, 1)], 85,
		None, 0, pattern_411, False),
	("fx_gray_q95", 33, 17, [(1, 1, 1, 0)], 95,
		None, 0, pattern_gray, True),
	("fx_420_dri_q85", 64, 32, [(1, 2, 2, 0), (2, 1, 1, 1), (3, 1, 1, 1)], 85,
		None, 3, pattern_420dri, False),
]

SCALES = [1, 2, 4, 8]

# ---------------------------------------------------------------- libjpeg-turbo, authoring-time reference only
# The system classic turbojpeg 2.1.5 (the conan packages carry 3.x with the tj3 API -- not this one).
# Signatures verified against the 2.1 header; tjDecompress2 scales from the dst dimensions, TJFLAG_
# FASTUPSAMPLE is do_fancy_upsampling = FALSE and the default
# path is the accurate (islow) DCT. The tree tests never touch this; they compare CRC32C digests.

_TJ_PATH = "/usr/lib/x86_64-linux-gnu/libturbojpeg.so.0"
TJPF_RGBX = 2
TJPF_GRAY = 6
TJFLAG_FASTUPSAMPLE = 256


class LibTurboJPEG:

	def __init__(self, path=_TJ_PATH):

		self.lib = ctypes.CDLL(path)
		lib = self.lib

		lib.tjInitDecompress.restype = ctypes.c_void_p
		lib.tjInitDecompress.argtypes = []
		lib.tjDestroy.restype = None
		lib.tjDestroy.argtypes = [ctypes.c_void_p]
		lib.tjGetErrorStr2.restype = ctypes.c_char_p
		lib.tjGetErrorStr2.argtypes = [ctypes.c_void_p]
		lib.tjDecompressHeader3.restype = ctypes.c_int
		lib.tjDecompressHeader3.argtypes = [
			ctypes.c_void_p, ctypes.POINTER(ctypes.c_ubyte), ctypes.c_size_t,
			ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
			ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
		]
		lib.tjDecompress2.restype = ctypes.c_int
		lib.tjDecompress2.argtypes = [
			ctypes.c_void_p, ctypes.POINTER(ctypes.c_ubyte), ctypes.c_ulong,
			ctypes.POINTER(ctypes.c_ubyte), ctypes.c_int, ctypes.c_int, ctypes.c_int,
			ctypes.c_int, ctypes.c_int,
		]

	def _err(self, h):

		return self.lib.tjGetErrorStr2(h).decode(errors="replace")

	def init(self):

		h = self.lib.tjInitDecompress()

		if not h:
			raise RuntimeError("tjInitDecompress failed")

		return h

	def scaling_factors(self):

		#The scales the library supports, as (numerator, denominator) pairs; the suite must stay
		#inside them. Scale 1/s is the pair {1, s}. Returns None if the symbol is unusable.
		try:
			self.lib.tjGetScalingFactors.restype = ctypes.POINTER(ctypes.c_int)
			self.lib.tjGetScalingFactors.argtypes = [ctypes.POINTER(ctypes.c_int)]
			n = ctypes.c_int(0)
			pairs = self.lib.tjGetScalingFactors(ctypes.byref(n))

			return [(pairs[2 * i], pairs[2 * i + 1]) for i in range(n.value)]
		except Exception:
			return None

	def header(self, h, jpeg):

		buf = (ctypes.c_ubyte * len(jpeg)).from_buffer_copy(jpeg)
		w, hh = ctypes.c_ulong(0), ctypes.c_ulong(0)
		sub, cs = ctypes.c_int(-1), ctypes.c_int(-1)
		r = self.lib.tjDecompressHeader3(h, buf, len(jpeg), ctypes.byref(w), ctypes.byref(hh),
			ctypes.byref(sub), ctypes.byref(cs))

		if r:
			raise RuntimeError("tjDecompressHeader3: " + self._err(h))

		return int(w.value), int(hh.value), sub.value, cs.value

	def decode(self, h, jpeg, dw, dh, bpp):

		buf = (ctypes.c_ubyte * len(jpeg)).from_buffer_copy(jpeg)
		dst = (ctypes.c_ubyte * (dw * dh * bpp))()
		fmt = TJPF_RGBX if bpp == 4 else TJPF_GRAY
		r = self.lib.tjDecompress2(h, buf, len(jpeg), dst, dw, dw * bpp, dh, fmt, TJFLAG_FASTUPSAMPLE)

		if r:
			raise RuntimeError("tjDecompress2 (%dx%d): %s" % (dw, dh, self._err(h)))

		return bytes(dst)

# ---------------------------------------------------------------- Fixture assembly and the C++ emitter

LICENSE = """\
/* OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
*  Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
*
*  This program is free software: you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation, either version 3 of the License, or
*  (at your option) any later version.
*
*  This program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
*  Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
*  To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
*  This is called dual licensing.
*/
"""


def build_jpeg(spec):

	name, w, h, comps, quality, app0, dri, pattern, gray = spec
	planes = make_planes(w, h, pattern, gray)

	if not gray:
		max_h = max(c[1] for c in comps)
		max_v = max(c[2] for c in comps)

		for ci in (1, 2):
			planes[ci] = subsample(planes[ci], max_h // comps[ci][1], max_v // comps[ci][2])

	return JpegEncoder(w, h, comps, quality, app0, dri).encode(planes)


def entropy_range(jpeg):

	#The entropy-coded data between the end of the SOS segment and the EOI; stuffing only happens there.
	sos = jpeg.index(b"\xFF\xDA")
	sos_len = struct.unpack(">H", jpeg[sos + 2:sos + 4])[0]
	return sos + sos_len, len(jpeg) - 2


def c_array(name, data):

	lines = ["static const U8 %s[] = {" % name]

	for i in range(0, len(data), 20):

		chunk = ", ".join("0x%02X" % b for b in data[i:i + 20])
		lines.append("\t" + chunk + ("," if i + 20 < len(data) else ""))

	lines.append("};")
	return "\n".join(lines)


def fixture_comment(spec, jpeg_len, ff00):

	name, w, h, comps, quality, app0, dri, pattern, gray = spec
	desc = {
		"fx_444_q95": "4:4:4, gradient + sharp checker, JFIF 96dpi (units 1), q95",
		"fx_422_q85": "4:2:2, sines + ramp, JFIF 37dpcm (units 2), q85",
		"fx_420_q30": "4:2:0, smooth gradient, no APP0, q30",
		"fx_440_q95": "4:4:0, horizontal stripes, no APP0, q95",
		"fx_411_q85": "4:1:1, vertical stripes, no APP0, q85",
		"fx_gray_q95": "gray, gradient + disc, no APP0, q95",
		"fx_420_dri_q85": "4:2:0, blocks + fixed-seed noise, no APP0, q85, DRI 3 (does not divide the 8 MCUs)",
	}[name]
	line = "//%s: %dx%d, %d bytes%s%s" % (name, w, h, jpeg_len,
		", FF00 stuffing present" if ff00 else "", " -- " + desc)

	if len(line) <= 128:
		return [line]

	#Keep the generated file inside the tree's 128-column limit: the description moves to a
	#continuation line rather than being dropped.
	head, _, tail = line.partition(" -- ")
	return [head + " --", "//  " + tail]


def emit_cpp(results):

	out = [LICENSE.rstrip("\n")]    #the string already ends in a newline; one blank line separates it
	out.append("")
	out.append("//formats/jpeg/test/test_jpeg_fixtures.cpp")
	out.append("//")
	out.append("//Generated by gen_fixtures.py: this directory's own small baseline encoder writes the")
	out.append("//streams, the system libjpeg-turbo 2.1.5 (ctypes, authoring time) decodes them with")
	out.append("//TJFLAG_FASTUPSAMPLE and the accurate DCT, and the expected pixels are stored here as a")
	out.append("//CRC32C per fixture and scale. Do not edit by hand; regenerate with")
	out.append("//    python3 -I src/formats/jpeg/test/gen_fixtures.py")
	out.append("//from the repository root (fixed seed).")
	out.append("")

	for spec, jpeg, _rows, ff00 in results:
		out.extend(fixture_comment(spec, len(jpeg), ff00))

	out.append("")
	out.append("namespace oxc { namespace c {")
	out.append('\t#include "test_jpeg_shared.h"')
	out.append("}}")
	out.append("")
	out.append("using namespace oxc::c;")
	out.append("")

	for spec, jpeg, _rows, _ff00 in results:
		out.append(c_array(spec[0] + "_data", jpeg))
		out.append("")

	out.append("namespace oxc { namespace c {")
	out.append("")
	out.append("const JpegFixture jpegFixtures[] = {")

	for spec, jpeg, _rows, _ff00 in results:
		name, w, h, comps, _quality, _app0, dri, _pattern, _gray = spec
		out.append('\t{ "%s", %s_data, sizeof(%s_data), %d, %d, %d, %d, %d, %d },'
			% (name, name, name, w, h, len(comps), comps[0][1], comps[0][2], dri))

	out.append("};")
	out.append("")
	out.append("const U32 jpegFixtureCount = sizeof(jpegFixtures) / sizeof(jpegFixtures[0]);")
	out.append("")
	out.append("//Expected output per fixture: dimensions and the CRC32C of the reference pixels,")
	out.append("//in scale order 1, 2, 4, 8.")
	out.append("const JpegFixtureExpected jpegFixtureExpected[] = {")

	for spec, _jpeg, rows, _ff00 in results:

		out.append("\t//%s" % spec[0])
		out.append("\t{ { %s }, { %s }, { %s } }," % (
			", ".join(str(r[0]) for r in rows),
			", ".join(str(r[1]) for r in rows),
			", ".join("0x%08X" % r[2] for r in rows)))

	out.append("};")
	out.append("")
	out.append("}}")
	out.append("")
	return "\n".join(out)


def main():

	here = os.path.dirname(os.path.abspath(__file__))
	out_path = os.path.join(here, "test_jpeg_fixtures.cpp")

	tj = LibTurboJPEG()
	h = tj.init()

	factors = tj.scaling_factors()

	if factors:
		missing = [s for s in SCALES if (1, s) not in factors]
		assert not missing, "libjpeg-turbo does not support scale 1/%s (has %s)" % (missing, factors)

	results = []
	pillow_matches = 0
	pillow_total = 0
	ff00_count = 0

	for spec in FIXTURES:

		name, w, h_img, comps, quality, app0, dri, pattern, gray = spec
		jpeg = build_jpeg(spec)

		fw, fh, _sub, cs = tj.header(h, jpeg)
		assert (fw, fh) == (w, h_img), "%s: header says %dx%d, encoder wrote %dx%d" % (name, fw, fh, w, h_img)
		assert cs == (2 if gray else 1), "%s: color space %d unexpected" % (name, cs)

		estart, eend = entropy_range(jpeg)
		ff00 = b"\xFF\x00" in jpeg[estart:eend]
		ff00_count += 1 if ff00 else 0

		bpp = 1 if gray else 4
		rows = []

		for s in SCALES:

			dw, dh = -(-w // s), -(-h_img // s)
			pixels = tj.decode(h, jpeg, dw, dh, bpp)

			if bpp == 4:
				assert all(pixels[i] == 255 for i in range(3, len(pixels), 4)), \
					"%s: alpha != 255 at scale %d" % (name, s)

			rows.append((dw, dh, crc32c(pixels)))

			#Cross-check against Pillow where nearest and fancy upsampling must agree:
			#4:4:4 and gray, full size only. A check, not a test dependency.
			if s == 1 and (gray or all(c[1] == 1 and c[2] == 1 for c in comps)):
				from PIL import Image
				img = Image.open(io.BytesIO(jpeg))
				img = img.convert("L" if gray else "RGB")
				other = bytes(pixels[i] for i in range(len(pixels)) if bpp == 1 or i % 4 != 3)
				pillow_total += 1
				if img.tobytes() == other:
					pillow_matches += 1
				else:
					print("WARNING: %s: Pillow decode differs from libjpeg-turbo" % name)

		results.append((spec, jpeg, rows, ff00))
		print("%-14s %5d bytes  %dx%d  %s" % (name, len(jpeg), w, h_img,
			", ".join("1/%d: %dx%d %08X" % (s, r[0], r[1], r[2]) for s, r in zip(SCALES, rows))))

	assert ff00_count > 0, "no fixture exercises FF00 stuffing (the stuffing mutant would survive)"

	with open(out_path, "w") as f:
		f.write(emit_cpp(results))

	total = sum(len(j) for _s, j, _r, _f in results)
	print("")
	print("%d fixtures, %d bytes of stream data -> %s" % (len(results), total, out_path))
	print("Pillow cross-check: %d/%d matched (4:4:4 and gray, scale 1)" % (pillow_matches, pillow_total))
	print("FF00 stuffing fixtures: %d" % ff00_count)
	#Vectors taken from the tree's own test_types_container_crc32c.c: Buffer_crc32c must agree
	#with these or the fixture digests below are meaningless.
	_crc_ok = (crc32c(b"") == 0x00000000 and crc32c(b"a") == 0xC1D04330
		and crc32c(b"abc") == 0x364B3FB7 and crc32c(b"123456789") == 0xE3069283)
	print("CRC32C self-test: %s" % ("ok" if _crc_ok else "BROKEN"))
	assert _crc_ok, "crc32c does not match Buffer_crc32c test vectors"

	tj.lib.tjDestroy(h)


if __name__ == "__main__":
	main()
