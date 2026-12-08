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

//types/container/test/test_types_container_buffer_crc_utf.cpp

#include "types/container/buffer.hpp"

//The C test framework carries an extern "C" guard, so test.h is included inside oxc::c after the
// wrapper, which already pulled buffer.h and its C-header deps into oxc::c.
namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/log.h"
}}

//This TU exercises the C Buffer API directly, so the whole oxc::c namespace is brought in unqualified.
using namespace oxc::c;

static const U32 CRC_EXPECTED_5000[4] = {
	0xA808BFF9, 0xA5B14A70, 0x66DD8A74, 0xB17735D6
};
//crc5000 of a 5000 byte buffer filled by an LCG seeded 0x9E3779B97F4A7C15, at seeds
// 0x00000000, 0x00000001, 0x9E3779B9 and 0xFFFFFFFF.

static const U32 CRC_EXPECTED_RANDOM[100] = {
	0xA084B881, 0xC661803F, 0xB9697590, 0x90C0D1A7, 0x8D1529A1, 0xE9173203, 0xF41EF1F0, 0x65824349,
	0x01D18864, 0x641DE393, 0x48FDABE8, 0x16D57BD1, 0xAA31EC9A, 0x4AB4A2B0, 0x8FC272D5, 0xCD224055,
	0x3774F739, 0x90AD14E3, 0xE5024E3B, 0xFCCCB357, 0x97EC38AA, 0x21C742E9, 0x281F6DE8, 0x0A6FEA0D,
	0x9045F882, 0x94947ABF, 0x3212BA46, 0xD0C67F4E, 0xADE3417E, 0xA8D9A1B2, 0xF027FBCB, 0xC9A642AD,
	0xD178B73F, 0x3614D7D8, 0xD7782592, 0x5D3C9A30, 0x8288E012, 0x41C74B53, 0x40F23891, 0x3B591ADD,
	0x8F142BE8, 0x05ABA214, 0x79239F55, 0x239108A2, 0x0C998389, 0xC08CE537, 0x3F7D7BBA, 0x04016869,
	0x52EF449E, 0x3C2CAB64, 0x518B36A8, 0x729CF6D7, 0x03B7E373, 0xC02AC878, 0x8D495355, 0x0A5531C5,
	0x7D7E391F, 0xCEFBE523, 0x1A8998D6, 0x74514966, 0xCA10965B, 0xD657F430, 0x01811B1F, 0x882AEB0F,
	0xE4E9CF63, 0x43C1CD71, 0xFA81FCA6, 0x286B20DC, 0x29BE8E84, 0x0B5E5E4A, 0x690AFCE0, 0x3805C22D,
	0x10927F34, 0x4FB1EFC9, 0x9A5B3E2D, 0x0B98708B, 0x858DD766, 0x50F98CE3, 0x686882DE, 0x7612E763,
	0x9750CA52, 0x8E8144F7, 0x9540A5A1, 0x601BF6A5, 0x1D3532D3, 0x9C4BD18E, 0x620344C1, 0x41AE8F1D,
	0x1C9625A1, 0x77E62BB0, 0xAC84F0D5, 0x7EAE79BD, 0xD2B64288, 0x982CB64F, 0x9A889084, 0xFAF6E9EE,
	0xF3FCB07F, 0x523CC0CD, 0xB3C54812, 0x6DEDDB2C
};
//crc of 100 LCG buffers (seed 0x2545F4914F6CDD1D): length = next byte % 301, then that many content bytes.

static const U32 CRC_EXPECTED_60000 = 0xD12E2F29;

//crc of a 60000 byte buffer filled by an LCG seeded 0x1234567890ABCDEF. The hardware long block
// loop (24576 bytes per fold) only engages at this size, which 5000 never reaches.

static const U64 CRC60000_SPLITS[] = {
	0, 1, 7, 8, 9, 15, 16, 17, 63, 64, 65, 767,
	768, 769, 1000, 8192, 24575, 24576, 24577, 30000, 49152, 59232, 59999
};
//split points into the 60000 byte buffer: inside the first long block, after a long block, and
// with head and tail both over 768 bytes so both block loops are walked.

static const U32 CRC_EXPECTED_UNALIGNED[16] = {
	0xA808BFF9, 0xBE2852B5, 0x7E5067C8, 0x6143D764, 0x08F8D665, 0xB6075B81, 0x58192EB3, 0xF48FF0A0,
	0x440250AB, 0x818A0C75, 0x67A024D8, 0x8715229C, 0x466CE72A, 0x167BA32F, 0xCB827FF7, 0x88065574
};
//crc of storage[i:i+5000] for i = 0..15, storage a 5016 byte block filled by an LCG seeded
// 0x9E3779B97F4A7C15; the 16 views cover every alignment mod 8. Entry 0 == CRC_EXPECTED_5000[0].

static const U64 CRC_SHORT_LENS[] = { 0, 7, 8, 23, 39, 40 };

static const U32 CRC_EXPECTED_SHORT[6] = {
	0x00000000, 0xFDD3D729, 0xE29E2AA2, 0xB38546A2, 0xBA230653, 0x94580B3E
};
//crc of storage[1:1+L] at the branch-boundary lengths only: 0 empty, 7 head fills exactly to
// alignment, 8 first non-empty tail, 23 first slice-by-16 pass, 39 second pass with no tail, 40 end.

static const U64 CRC_EXTREME_LENS[] = { 0, 1, 2, 3, 255, 256, 257, 300 };

static const U32 CRC_EXPECTED_EXTREME[8] = {
	0x00000000, 0x87B2DBCC, 0x95607695, 0xFC9B54ED, 0xB64E2D57, 0xB4E9E8CB, 0x27465F6F, 0x928AC32E
};
//crc of the first L bytes of one LCG stream seeded 0x0BADC0FFEE123456; the lengths (0..3, 255/256/257, 300)
// pin the tail branches that the random draw above (4..254) never produced.

static const U64 UTF8_VALID_ASCII[4] = {
	0xFFFFFFFF00002600ULL,
	0x7FFFFFFFFFFFFFFFULL,
	0x0000000000000000ULL,
	0x0000000000000000ULL
};
//The single bytes the UTF-8 acceptor treats as valid, C8_isValidAscii: 09..0A, 0D..0D and 20..7E.

static const U8 UTF8_BOUNDARY_SEQ[][4] = {
	{ 0xE0, 0x80, 0x80, 0x00 },
	{ 0xE0, 0x9F, 0x80, 0x00 },
	{ 0xE0, 0xA0, 0x80, 0x00 },
	{ 0xE0, 0xBF, 0x80, 0x00 },
	{ 0xED, 0x80, 0x80, 0x00 },
	{ 0xED, 0x9F, 0x80, 0x00 },
	{ 0xED, 0xA0, 0x80, 0x00 },
	{ 0xED, 0xBF, 0x80, 0x00 },
	{ 0xF0, 0x80, 0x80, 0x80 },
	{ 0xF0, 0x8F, 0x80, 0x80 },
	{ 0xF0, 0x90, 0x80, 0x80 },
	{ 0xF0, 0xBF, 0x80, 0x80 },
	{ 0xF4, 0x80, 0x80, 0x80 },
	{ 0xF4, 0x8F, 0x80, 0x80 },
	{ 0xF4, 0x90, 0x80, 0x80 },
	{ 0xF4, 0xBF, 0x80, 0x80 },
	{ 0xF5, 0x80, 0x80, 0x80 },
	{ 0xF8, 0x80, 0x80, 0x80 },
	{ 0xFF, 0x80, 0x80, 0x80 },
	{ 0xED, 0x9F, 0xBF, 0x00 },
	{ 0xF4, 0x8F, 0xBF, 0xBF },
};

static const U8 UTF8_BOUNDARY_LEN[] = { 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 4 };

static const Bool UTF8_BOUNDARY_WANT[] = {
	false, false, true, true, true, true, false, false,
	false, false, true, true, true, true, false, false,
	false, false, false, true, true,
};

static const C8 *UTF8_BOUNDARY_NAME[] = {
	"E0 80 80 reject",
	"E0 9F 80 reject",
	"E0 A0 80 accept",
	"E0 BF 80 accept",
	"ED 80 80 accept",
	"ED 9F 80 accept",
	"ED A0 80 reject",
	"ED BF 80 reject",
	"F0 80 80 80 reject",
	"F0 8F 80 80 reject",
	"F0 90 80 80 accept",
	"F0 BF 80 80 accept",
	"F4 80 80 80 accept",
	"F4 8F 80 80 accept",
	"F4 90 80 80 reject",
	"F4 BF 80 80 reject",
	"F5 80 80 80 reject",
	"F8 80 80 80 reject",
	"FF 80 80 80 reject",
	"ED 9F BF accept",
	"F4 8F BF BF accept",
};
//3- and 4-byte leads at the E0/ED/F0/F4 continuation limits and the F5..FF invalid leads, each
// with a valid tail.

//The fixed LCG stream the oracle walks: state = state * multiplier + increment (mod 2^64),
// byte = the top byte of the new state. Deterministic inputs, no rand().
static U8 lcgNextByte(U64 *state) {

	*state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
	return (U8) (*state >> 56);
}

//A 1-byte sequence is accepted iff its byte is in the valid set the oracle pins, UTF8_VALID_ASCII.
static Bool utf8SeqValid1(U8 b) {

	return ((UTF8_VALID_ASCII[b >> 6] >> (b & 63)) & 1) != 0;
}

//A 2-byte sequence is one 2-byte code point (lead C2..DF, continuation 80..BF) or two valid
// ASCII bytes.
static Bool utf8SeqValid2(U8 b0, U8 b1) {

	if(b0 >= 0xC2 && b0 <= 0xDF && b1 >= 0x80 && b1 <= 0xBF)
		return true;

	return utf8SeqValid1(b0) && utf8SeqValid1(b1);
}

extern "C" void Test_bufferCrcUtf(Test *t) {

	const Allocator *alloc = t->alloc;
	Error err = Error_none();
	Error *e_rr = &err;

	// -- Buffer_crc32cChained ------------------------------------------------------------------------

	Test_setModule(t, "Buffer_crc32cChained");

	{
		//The published CRC-32C check vector ("123456789" = 0xE3069283) through the chained entry point.
		static const U8 known[] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };

		const U32 crcKnown = Buffer_crc32cChained(Buffer_createRefConst(known, sizeof(known)), 0);

		Test_assert(t, "chained 123456789 == 0xE3069283", crcKnown == 0xE3069283);

		//An empty buffer is the identity of chaining: chained(empty, prev) == prev, both implementations.
		static const U32 prevs[] = { 0, 1, 0x12345678, 0xFFFFFFFF };

		U64 mismatches = 0, firstMismatch = 0;

		for (U64 i = 0; i < sizeof(prevs) / sizeof(prevs[0]); ++i) {

			const Buffer empty = Buffer_createRefConst(NULL, 0);
			const U32 hardware = Buffer_crc32cChained(empty, prevs[i]);
			const U32 fallback = Buffer_crc32cFallbackChained(empty, prevs[i]);

			if (hardware != prevs[i] || fallback != prevs[i]) {
				if (mismatches == 0)
					firstMismatch = i;

				++mismatches;
			}
		}

		Test_assert(t, "empty chained returns crcPrev", mismatches == 0);

		if (mismatches != 0)
			Log_debugLn(alloc, "empty chained: first mismatch at index %" PRIu64 " of 4", (U64) firstMismatch);
	}

	{
		//The 5000 byte split buffer: one exactly-sized heap allocation, LCG filled, crcFull anchored
		// to the oracle at seed 0.
		Buffer full = Buffer_createNull();

		const Bool created = Buffer_createUninitializedBytes(5000, alloc, &full, e_rr);

		Test_assert(t, "create 5000 bytes", created);

		if (created) {

			Test_assert(t, "5000 bytes allocated", Buffer_length(full) == 5000);

			U64 state = 0x9E3779B97F4A7C15ULL;

			for (U64 i = 0; i < 5000; ++i)
				full.ptrNonConst[i] = lcgNextByte(&state);

			const U32 crcFull = Buffer_crc32cChained(full, 0);

			//crc(a || b) == chained(crc(a), b) at every split named in the task, including both ends.
			static const U64 splits[] = { 0, 1, 7, 8, 9, 15, 16, 17, 63, 64, 65, 4099 };

			U64 mismatches = 0, firstMismatch = 0;

			for (U64 i = 0; i < sizeof(splits) / sizeof(splits[0]); ++i) {

				const U64 split = splits[i];
				const Buffer head = Buffer_createRefConst(full.ptr, split);
				const Buffer tail = Buffer_createRefConst((const U8 *) full.ptr + split, 5000 - split);
				const U32 crcChained = Buffer_crc32cChained(tail, Buffer_crc32cChained(head, 0));

				if (crcChained != crcFull) {
					if (mismatches == 0)
						firstMismatch = i;

					++mismatches;
				}
			}

			Test_assert(t, "split chains to the whole", mismatches == 0);

			if (mismatches != 0)
				Log_debugLn(alloc, "split chains: first mismatch at index %" PRIu64 " of 12", (U64) firstMismatch);

			//Non-zero running CRCs against the oracle table, through both entry points.
			static const U32 seeds[] = { 0x00000000, 0x00000001, 0x9E3779B9, 0xFFFFFFFF };

			mismatches = 0;
			firstMismatch = 0;

			for (U64 i = 0; i < sizeof(seeds) / sizeof(seeds[0]); ++i) {

				const U32 crc = Buffer_crc32cChained(full, seeds[i]);

				if (crc != CRC_EXPECTED_5000[i]) {
					if (mismatches == 0)
						firstMismatch = i;

					++mismatches;
				}
			}

			Test_assert(t, "seeded whole matches oracle (hardware)", mismatches == 0);

			if (mismatches != 0)
				Log_debugLn(alloc, "seeded whole (hardware): first mismatch at index %" PRIu64 " of 4", (U64) firstMismatch);

			//The chaining property has to hold for a seed that is not in the table either.
			{
				const U32 seed = 0x0BADC0DE;
				const Buffer head = Buffer_createRefConst(full.ptr, 1234);
				const Buffer tail = Buffer_createRefConst((const U8 *) full.ptr + 1234, 5000 - 1234);
				const U32 seededSplit = Buffer_crc32cChained(tail, Buffer_crc32cChained(head, seed));
				const U32 seededWhole = Buffer_crc32cChained(full, seed);

				Test_assert(t, "seeded split chains", seededSplit == seededWhole);
			}

			Buffer_free(&full, alloc);
		}
	}

	{
		//The hardware long block loop only engages at 24576 bytes and beyond, so a 60000 byte row
		// anchors the whole buffer to the oracle and re-checks the chaining property across splits.
		Buffer full = Buffer_createNull();

		const Bool created = Buffer_createUninitializedBytes(60000, alloc, &full, e_rr);

		Test_assert(t, "create 60000 bytes", created);

		if (created) {

			U64 state = 0x1234567890ABCDEFULL;

			for (U64 i = 0; i < 60000; ++i)
				full.ptrNonConst[i] = lcgNextByte(&state);

			const U32 crcFull = Buffer_crc32cChained(full, 0);

			Test_assert(t, "whole 60000 bytes match oracle", crcFull == CRC_EXPECTED_60000);

			U64 mismatches = 0, firstMismatch = 0;

			for (U64 i = 0; i < sizeof(CRC60000_SPLITS) / sizeof(CRC60000_SPLITS[0]); ++i) {

				const U64 split = CRC60000_SPLITS[i];
				const Buffer head = Buffer_createRefConst(full.ptr, split);
				const Buffer tail = Buffer_createRefConst((const U8 *) full.ptr + split, 60000 - split);
				const U32 crcChained = Buffer_crc32cChained(tail, Buffer_crc32cChained(head, 0));

				if (crcChained != crcFull) {
					if (mismatches == 0)
						firstMismatch = i;

					++mismatches;
				}
			}

			Test_assert(t, "60000 split chains to the whole", mismatches == 0);

			if (mismatches != 0)
				Log_debugLn(alloc, "60000 split chains: first mismatch at index %" PRIu64 " of 23", (U64) firstMismatch);

			Buffer_free(&full, alloc);
		}
	}

	// -- Buffer_crc32cFallbackChained ---------------------------------------------------------------

	Test_setModule(t, "Buffer_crc32cFallbackChained");

	{
		//The scalar slice-by-16 fallback has to agree with the hardware path and with the oracle on
		// 100 LCG-random vectors of length = next byte % 301, each a view into one 300 byte buffer.
		U64 state = 0x2545F4914F6CDD1DULL;
		Buffer buf = Buffer_createNull();

		Test_assert(t, "random buffer allocated", Buffer_createUninitializedBytes(300, alloc, &buf, e_rr));
		Test_assert(t, "random buffer length", Buffer_length(buf) == 300);

		U64 mismatches = 0, firstMismatch = 0;

		for (U64 i = 0; i < 100; ++i) {

			const U64 length = lcgNextByte(&state) % 301;

			for (U64 j = 0; j < length; ++j)
				buf.ptrNonConst[j] = lcgNextByte(&state);

			const Buffer view = Buffer_createRefConst(buf.ptr, length);
			const U32 hardware = Buffer_crc32cChained(view, 0);
			const U32 fallback = Buffer_crc32cFallbackChained(view, 0);

			if (hardware != CRC_EXPECTED_RANDOM[i] || fallback != CRC_EXPECTED_RANDOM[i]) {
				if (mismatches == 0)
					firstMismatch = i;

				++mismatches;
			}
		}

		Test_assert(t, "CRC random vectors match", mismatches == 0);

		if (mismatches != 0)
			Log_debugLn(alloc, "CRC random vectors: first mismatch at index %" PRIu64 " of 100", (U64) firstMismatch);

		Buffer_free(&buf, alloc);
	}

	{
		//The random draw above produced lengths 4..254 only, so these rows pin the tail-branch
		// extremes, each a prefix of one LCG stream checked through both entry points.
		Buffer stream = Buffer_createNull();

		Test_assert(t, "create 300 byte extreme stream", Buffer_createUninitializedBytes(300, alloc, &stream, e_rr));

		U64 state = 0x0BADC0FFEE123456ULL;

		for (U64 i = 0; i < 300; ++i)
			stream.ptrNonConst[i] = lcgNextByte(&state);

		U64 mismatches = 0, firstMismatch = 0;

		for (U64 i = 0; i < sizeof(CRC_EXTREME_LENS) / sizeof(CRC_EXTREME_LENS[0]); ++i) {

			const Buffer view = Buffer_createRefConst(stream.ptr, CRC_EXTREME_LENS[i]);
			const U32 hardware = Buffer_crc32cChained(view, 0);
			const U32 fallback = Buffer_crc32cFallbackChained(view, 0);

			if (hardware != CRC_EXPECTED_EXTREME[i] || fallback != CRC_EXPECTED_EXTREME[i]) {
				if (mismatches == 0)
					firstMismatch = i;

				++mismatches;
			}
		}

		Test_assert(t, "extreme vectors match", mismatches == 0);

		if (mismatches != 0)
			Log_debugLn(alloc, "extreme vectors: first mismatch at index %" PRIu64 " of 8", (U64) firstMismatch);

		Buffer_free(&stream, alloc);
	}

	{
		//The fallback head loop only runs for unaligned starts, so the unaligned coverage builds 16 views
		// into one 5016 byte LCG filled block; every view must give both paths the oracle CRC.
		Buffer storage = Buffer_createNull();

		Test_assert(t, "create storage for unaligned views", Buffer_createUninitializedBytes(5016, alloc, &storage, e_rr));

		U64 state = 0x9E3779B97F4A7C15ULL;

		for (U64 i = 0; i < 5016; ++i)
			storage.ptrNonConst[i] = lcgNextByte(&state);

		U64 mismatches = 0, firstMismatch = 0;

		for (U64 off = 0; off < 16; ++off) {

			const Buffer view = Buffer_createRefConst((const U8 *) storage.ptr + off, 5000);
			const U32 hardware = Buffer_crc32cChained(view, 0);
			const U32 fallback = Buffer_crc32cFallbackChained(view, 0);

			if (hardware != CRC_EXPECTED_UNALIGNED[off] || fallback != CRC_EXPECTED_UNALIGNED[off]) {
				if (mismatches == 0)
					firstMismatch = off;

				++mismatches;
			}
		}

		Test_assert(t, "CRC unaligned vectors match", mismatches == 0);

		if (mismatches != 0)
			Log_debugLn(alloc, "CRC unaligned vectors: first mismatch at offset %" PRIu64 " of 16", (U64) firstMismatch);

		mismatches = 0;
		firstMismatch = 0;

		for (U64 i = 0; i < sizeof(CRC_SHORT_LENS) / sizeof(CRC_SHORT_LENS[0]); ++i) {

			const Buffer view = Buffer_createRefConst((const U8 *) storage.ptr + 1, CRC_SHORT_LENS[i]);
			const U32 hardware = Buffer_crc32cChained(view, 0);
			const U32 fallback = Buffer_crc32cFallbackChained(view, 0);

			if (hardware != CRC_EXPECTED_SHORT[i] || fallback != CRC_EXPECTED_SHORT[i]) {
				if (mismatches == 0)
					firstMismatch = i;

				++mismatches;
			}
		}

		Test_assert(t, "short vectors match", mismatches == 0);

		if (mismatches != 0)
			Log_debugLn(alloc, "CRC short vectors: first mismatch at index %" PRIu64 " of 6", (U64) firstMismatch);

		Buffer_free(&storage, alloc);
	}

	{
		//The chaining property through the fallback entry point at the same splits the hardware rows
		// use, so a mutant in either path's split handling is caught on both.
		Buffer full = Buffer_createNull();

		Test_assert(t, "create 5000 bytes (fallback splits)", Buffer_createUninitializedBytes(5000, alloc, &full, e_rr));

		U64 state = 0x9E3779B97F4A7C15ULL;

		for (U64 i = 0; i < 5000; ++i)
			full.ptrNonConst[i] = lcgNextByte(&state);

		static const U64 splits[] = { 0, 1, 7, 8, 9, 15, 16, 17, 63, 64, 65, 4099 };
		const U32 crcFull = Buffer_crc32cFallbackChained(full, 0);

		U64 mismatches = 0, firstMismatch = 0;

		for (U64 i = 0; i < sizeof(splits) / sizeof(splits[0]); ++i) {

			const U64 split = splits[i];
			const Buffer head = Buffer_createRefConst(full.ptr, split);
			const Buffer tail = Buffer_createRefConst((const U8 *) full.ptr + split, 5000 - split);
			const U32 crcChained = Buffer_crc32cFallbackChained(tail, Buffer_crc32cFallbackChained(head, 0));

			if (crcChained != crcFull) {
				if (mismatches == 0)
					firstMismatch = i;

				++mismatches;
			}
		}

		Test_assert(t, "fallback split chains to the whole", mismatches == 0);

		if (mismatches != 0)
			Log_debugLn(alloc, "fallback split chains: first mismatch at index %" PRIu64 " of 12", (U64) firstMismatch);

		Buffer_free(&full, alloc);
	}

	{
		//The fallback against the same seeded table, so the long U64 loop and tail widths are
		// anchored there too. The bytes are regenerated from the same seed as above.
		Buffer full = Buffer_createNull();

		Test_assert(t, "create 5000 bytes (fallback)", Buffer_createUninitializedBytes(5000, alloc, &full, e_rr));

		U64 state = 0x9E3779B97F4A7C15ULL;

		for (U64 i = 0; i < 5000; ++i)
			full.ptrNonConst[i] = lcgNextByte(&state);

		static const U32 seeds[] = { 0x00000000, 0x00000001, 0x9E3779B9, 0xFFFFFFFF };

		U64 mismatches = 0, firstMismatch = 0;

		for (U64 i = 0; i < sizeof(seeds) / sizeof(seeds[0]); ++i) {

			const U32 crc = Buffer_crc32cFallbackChained(full, seeds[i]);

			if (crc != CRC_EXPECTED_5000[i]) {
				if (mismatches == 0)
					firstMismatch = i;

				++mismatches;
			}
		}

		Test_assert(t, "seeded whole matches oracle (fallback)", mismatches == 0);

		if (mismatches != 0)
			Log_debugLn(alloc, "seeded whole (fallback): first mismatch at index %" PRIu64 " of 4", (U64) firstMismatch);

		Buffer_free(&full, alloc);
	}

	// -- Buffer_isUnicode utf8 ------------------------------------------------------------------------

	Test_setModule(t, "Buffer_isUnicode utf8");

	{
		//Pure ASCII is accepted, pinned at threshold 1 (the strictest).
		static const U8 ascii[] = { 'h', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd' };
		const Buffer asciiBuf = Buffer_createRefConst(ascii, sizeof(ascii));

		Test_assert(t, "ascii at threshold 1", Buffer_isUTF8(asciiBuf, 1.0f));
	}

	{
		//Valid 2, 3 and 4 byte sequences (U+00E9, U+20AC, U+1F600) mixed with ASCII.
		static const U8 utf8Valid[] = {
			'a', 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80
		};

		const Buffer validBuf = Buffer_createRefConst(utf8Valid, sizeof(utf8Valid));

		Test_assert(t, "valid multi-byte utf8 at threshold 1", Buffer_isUTF8(validBuf, 1.0f));

		//Empty is unicode before anything else.
		Test_assert(t, "empty utf8", Buffer_isUTF8(Buffer_createRefConst(NULL, 0), 0.75f));
	}

	{
		//Invalid encodings: overlong forms, a lone continuation byte, a truncated lead byte at the end,
		// a surrogate encoded as UTF-8 and an out-of-range lead, each rejected at the named threshold.
		static const U8 overlong2[] = { 0xC0, 0x80 };
		static const U8 overlong3[] = { 0xE0, 0x80, 0x80 };
		static const U8 loneContinuation[] = { 0x80 };
		static const U8 truncated[] = { 'a', 'b', 'c', 0xC3 };
		static const U8 surrogateInUtf8[] = { 0xED, 0xA0, 0x80 };
		static const U8 tooBig[] = { 0xF5, 0x80, 0x80, 0x80 };

		Test_assert(t, "overlong 2-byte rejected", !Buffer_isUTF8(Buffer_createRefConst(overlong2, 2), 0.75f));
		Test_assert(t, "overlong 3-byte rejected", !Buffer_isUTF8(Buffer_createRefConst(overlong3, 3), 0.75f));
		Test_assert(t, "lone continuation rejected", !Buffer_isUTF8(Buffer_createRefConst(loneContinuation, 1), 0.75f));
		Test_assert(t, "truncated lead rejected", !Buffer_isUTF8(Buffer_createRefConst(truncated, 4), 0.9f));
		Test_assert(t, "truncated lead tolerated at 0.5", Buffer_isUTF8(Buffer_createRefConst(truncated, 4), 0.5f));
		Test_assert(t, "utf8-encoded surrogate rejected", !Buffer_isUTF8(Buffer_createRefConst(surrogateInUtf8, 3), 0.75f));
		Test_assert(t, "out-of-range lead rejected", !Buffer_isUTF8(Buffer_createRefConst(tooBig, 4), 0.75f));
	}

	{
		//Threshold 0 keeps anything with at least one valid position; threshold 1 rejects any
		// invalid position.
		static const U8 allInvalid4[] = { 0x80, 0x80, 0x80, 0x80 };
		static const U8 halfInvalid4[] = { 'a', 0x80, 'b', 0x80 };
		static const U8 oneInvalid2[] = { 'a', 0x80 };

		Test_assert(t, "all invalid rejected at threshold 0", !Buffer_isUTF8(Buffer_createRefConst(allInvalid4, 4), 0.0f));
		Test_assert(t, "half invalid kept at threshold 0", Buffer_isUTF8(Buffer_createRefConst(halfInvalid4, 4), 0.0f));
		Test_assert(t, "one invalid rejected at threshold 1", !Buffer_isUTF8(Buffer_createRefConst(oneInvalid2, 2), 1.0f));
	}

	{
		U8 sixteen[16];

		for (U64 i = 0; i < 16; ++i)
			sixteen[i] = 'a';

		for (U64 i = 6; i < 10; ++i)
			sixteen[i] = 0x80;

		const Buffer sixteenBuf = Buffer_createRefConst(sixteen, 16);

		//4/16 = 0.25 = 1 - 0.75 exactly: met but not exceeded, and the code rejects.
		Test_assert(t, "exact fit 4/16 invalid at 0.75", !Buffer_isUTF8(sixteenBuf, 0.75f));

		sixteen[9] = 'a';

		//3/16 = 0.1875 < 0.25.
		Test_assert(t, "3/16 invalid kept at 0.75", Buffer_isUTF8(sixteenBuf, 0.75f));

		sixteen[9] = 0x80;
		sixteen[10] = 0x80;

		//5/16 = 0.3125 >= 0.25.
		Test_assert(t, "5/16 invalid rejected at 0.75", !Buffer_isUTF8(sixteenBuf, 0.75f));

		sixteen[11] = 0x80;
		sixteen[12] = 0x80;

		//7/16 = 0.4375: kept at 0.5, rejected at 0.6.
		Test_assert(t, "7/16 invalid kept at 0.5", Buffer_isUTF8(sixteenBuf, 0.5f));
		Test_assert(t, "7/16 invalid rejected at 0.6", !Buffer_isUTF8(sixteenBuf, 0.6f));
	}

	{
		//The exhaustive sweep: every 1- and 2-byte sequence at threshold 1.0, checked against the compact
		// predicate utf8SeqValid1 / utf8SeqValid2, one assert per pass.
		U8 one[1], two[2];
		Bool allOneByte = true, allTwoByte = true;

		for (U64 b = 0; b < 256; ++b) {
			one[0] = (U8) b;

			const Bool got = Buffer_isUTF8(Buffer_createRefConst(one, 1), 1.0f);
			allOneByte = allOneByte && (got == utf8SeqValid1((U8) b));
		}

		for (U64 b0 = 0; b0 < 256; ++b0) {
			two[0] = (U8) b0;

			for (U64 b1 = 0; b1 < 256; ++b1) {
				two[1] = (U8) b1;

				const Bool got = Buffer_isUTF8(Buffer_createRefConst(two, 2), 1.0f);
				allTwoByte = allTwoByte && (got == utf8SeqValid2((U8) b0, (U8) b1));
			}
		}

		Test_assert(t, "all 256 1-byte sequences match the oracle", allOneByte);
		Test_assert(t, "all 65536 2-byte sequences match the oracle", allTwoByte);
	}

	{
		//The boundary leads, each checked at threshold 1.0 against the oracle's expected validity.
		U64 mismatches = 0, firstMismatch = 0;

		for (U64 i = 0; i < sizeof(UTF8_BOUNDARY_NAME) / sizeof(UTF8_BOUNDARY_NAME[0]); ++i) {

			const Buffer seq = Buffer_createRefConst(UTF8_BOUNDARY_SEQ[i], UTF8_BOUNDARY_LEN[i]);

			if (Buffer_isUTF8(seq, 1.0f) != UTF8_BOUNDARY_WANT[i]) {
				if (mismatches == 0)
					firstMismatch = i;

				++mismatches;
			}
		}

		Test_assert(t, "boundary leads match oracle", mismatches == 0);

		if (mismatches != 0)
			Log_debugLn(alloc, "boundary leads: first mismatch at index %" PRIu64 " of 21 (%s)",
				(U64) firstMismatch, UTF8_BOUNDARY_NAME[firstMismatch]
			);
	}

	// -- Buffer_isUnicode utf16 ----------------------------------------------------------------------

	Test_setModule(t, "Buffer_isUnicode utf16");

	{
		//UTF-16LE "hello": every code unit is printable ASCII, pinned at threshold 1.
		static const U8 helloLe[] = { 'h', 0, 'e', 0, 'l', 0, 'l', 0, 'o', 0 };
		static const U8 odd3[] = { 'a', 0, 'b' };

		const Buffer helloBuf = Buffer_createRefConst(helloLe, sizeof(helloLe));

		Test_assert(t, "utf16 hello at threshold 1", Buffer_isUTF16(helloBuf, 1.0f));

		//Empty is unicode before anything else; the direct call pins the isUTF16 flag.
		Test_assert(t, "empty utf16", Buffer_isUnicode(Buffer_createRefConst(NULL, 0), 0.75f, true));

		//An odd byte length is rejected outright.
		Test_assert(t, "odd length rejected at threshold 0", !Buffer_isUTF16(Buffer_createRefConst(odd3, 3), 0.0f));
	}

	{
		//A valid surrogate pair (U+1F600) plus ASCII, no lone surrogates: valid at threshold 1.
		static const U8 pairLe[] = { 0x3D, 0xD8, 0x00, 0xDE, 'a', 0 };
		static const U8 loneHigh[] = { 'a', 0, 0x3D, 0xD8 };
		static const U8 loneLow[] = { 0x00, 0xDC };
		static const U8 control[] = { 0x01, 0x00 };

		const Buffer pairBuf = Buffer_createRefConst(pairLe, sizeof(pairLe));
		const Buffer loneHighBuf = Buffer_createRefConst(loneHigh, sizeof(loneHigh));
		const Buffer loneLowBuf = Buffer_createRefConst(loneLow, sizeof(loneLow));
		const Buffer controlBuf = Buffer_createRefConst(control, sizeof(control));

		Test_assert(t, "surrogate pair valid at threshold 1", Buffer_isUTF16(pairBuf, 1.0f));

		//A lone high surrogate at the end: the pair is truncated, one invalid unit in four bytes.
		Test_assert(t, "lone high rejected at 0.9", !Buffer_isUTF16(loneHighBuf, 0.9f));
		Test_assert(t, "lone high kept at 0.5", Buffer_isUTF16(loneHighBuf, 0.5f));

		//A lone low surrogate as the only unit, and a control code unit (ASCII range but not
		// valid ASCII): one invalid unit in two bytes, invalid fraction 0.5.
		Test_assert(t, "lone low rejected at 0.75", !Buffer_isUTF16(loneLowBuf, 0.75f));
		Test_assert(t, "control unit rejected at 0.75", !Buffer_isUTF16(controlBuf, 0.75f));
	}

	{
		//The threshold boundary in UTF-16: 8 bytes, one invalid unit, invalid fraction 1/8 = 0.125.
		U8 eight[8] = { 'a', 0, 'b', 0, 0x01, 0, 'c', 0 };

		const Buffer eightBuf = Buffer_createRefConst(eight, sizeof(eight));

		//1/8 = 1 - 0.875 exactly: met but not exceeded, and the code rejects.
		Test_assert(t, "exact fit 1/8 invalid at 0.875", !Buffer_isUTF16(eightBuf, 0.875f));

		//1/8 < 1 - 0.75 = 0.25.
		Test_assert(t, "1/8 invalid kept at 0.75", Buffer_isUTF16(eightBuf, 0.75f));
	}
}
