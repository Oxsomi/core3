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

//formats/ply/test/test_ply_mutation.cpp
//
//A deterministic mutation corpus for the PLY readers: every mutated input has to come back as a plain true
//or false in bounded time, never crash and never leak, and every true has to satisfy the invariants a
//consumer binds a BLAS to - indexCount a multiple of three, every index inside the vertex count, the vertex
//count inside the header's declared bound, and no NaN in positions the input never carried one in.
//
//The corpus is a fixed xorshift64, not libFuzzer and not a CMake flag: the seed is a constant below, and
//the first invariant failure prints its seed, iteration and rand, so a red run names its own input and the
//run reproduces exactly. Each iteration mutates one seed once and runs every reader over the result:
//Ply_readHeader, two
//Ply_readRange spans (the declared one and one past it, which is the span bound seen from outside),
//Ply_read. The runs and true/false counts per reader are printed at the end.
//Ply_readParallel stays out of this corpus: its refusal rows live in Test_plyParallelTruncated, and the
//queue's thread count is platform state this suite, which links no Platform, cannot query.

#include "types/container/memory_stream.hpp"

//The C test framework carries an extern "C" guard, so it goes inside oxc::c after the wrapper, which
//already pulled its C-header dependencies into oxc::c. mesh_test.h has no such guard, so its include is
//wrapped here to give the harness functions C linkage, matching the C-compiled mesh_test_util.
namespace oxc { namespace c {
	#include "types/test/test.h"
	extern "C" {
		#include "types/mesh/test/mesh_test.h"
	}
	#include "formats/ply/ply_file.h"
	#include "types/base/error.h"
} }

using namespace oxc::c;

//The corpus seed and the iterations per seed. Every mutation derives from this one value, and the first
//invariant failure prints it along with the iteration and rand, so a red run points at the exact input.

#define PLY_MUT_SEED 0x9E3779B97F4A7C15ULL
#define PLY_MUT_ITERATIONS 1500

//The vacuity floors: the least number of accepted mutated inputs the header and full readers must take on
//every seed, and the least the range reader must take on each strided seed. Set to about half the lowest
//measured count, so a healthy run clears them with room and a reader that refuses everything fails its floor
//asserts. The probe reader reads one vertex past the declared count and must refuse every input, so it has
//no acceptance floor; see the floor block for the measured numbers.

#define PLY_MUT_ACCEPT_FLOOR 150
#define PLY_MUT_RANGE_FLOOR 200

typedef struct PlyMutSeed {

	const C8 *name;
	Buffer bytes;

} PlyMutSeed;

//The runs and the trues per reader, then the invariant failure counters. Every mutated input is checked
//against the invariants below and each failure is counted here instead of printing an assert per iteration;
//the loops then end in one assert per counter. firstFailSeen latches the first invariant failure so its seed,
//iteration and rand are printed once, naming the exact input that produced it. The seed arrays hold the
//per-seed accepted counts and, for the two span readers, the per-seed run counts: the vacuity floors the post
//loop asserts read, since a reader turned into refusing everything must fail here instead of going green.
//workFails counts the seeds whose mutation work buffer could not be made.

typedef struct PlyMutCounts {

	U64 headerRuns, headerOk;
	U64 rangeRuns, rangeOk;
	U64 probeRuns, probeOk;
	U64 readRuns, readOk;
	U64 exactFails, headerOffFails, vcountFails, posLenFails, nanFails, indexFails;
	U64 workFails;
	U64 seedHeaderOk[8], seedRangeOk[8], seedProbeOk[8], seedReadOk[8];
	U64 seedRangeRuns[8], seedProbeRuns[8];
	Bool firstFailSeen;

} PlyMutCounts;

//The format is the one thing a writer takes beyond the shared signature, so each one gets a wrapper, the
//same three test_ply_write.c drives its round trips with.

static Bool Ply_writeAscii(
	const MeshInput *in, const MeshInfo *info, EMeshFlags layout,
	StreamRef *stream, U64 *off, const Allocator *alloc, Error *e_rr
) {
	return Ply_write(in, info, layout, EPlyWriteFormat_Ascii, stream, off, alloc, e_rr);
}

static Bool Ply_writeLittle(
	const MeshInput *in, const MeshInfo *info, EMeshFlags layout,
	StreamRef *stream, U64 *off, const Allocator *alloc, Error *e_rr
) {
	return Ply_write(in, info, layout, EPlyWriteFormat_BinaryLittleEndian, stream, off, alloc, e_rr);
}

static Bool Ply_writeBig(
	const MeshInput *in, const MeshInfo *info, EMeshFlags layout,
	StreamRef *stream, U64 *off, const Allocator *alloc, Error *e_rr
) {
	return Ply_write(in, info, layout, EPlyWriteFormat_BinaryBigEndian, stream, off, alloc, e_rr);
}

//The plainest valid PLY there is: three positions and one triangle, the geometry-only seed the writer turns
//into all three formats.

static const C8 *const triPly =
	"ply\nformat ascii 1.0\n"
	"element vertex 3\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 1\nproperty list uchar int vertex_indices\nend_header\n"
	"0 0 0\n1 0 0\n0 1 0\n"
	"3 0 1 2\n";

//The quad with a normal and a uv per corner, the same literal test_ply_write.c drives its round trips with,
//so the normals+uv seed carries every property a vertex can name.

static const C8 *const quadPly =
	"ply\nformat ascii 1.0\n"
	"element vertex 4\n"
	"property float x\nproperty float y\nproperty float z\n"
	"property float nx\nproperty float ny\nproperty float nz\n"
	"property float s\nproperty float t\n"
	"element face 2\nproperty list uchar int vertex_indices\nend_header\n"
	"1 0 0 0 0 1 0 0\n"
	"2 0 0 0 0 1 1 0\n"
	"2 1 0 0 0 1 1 1\n"
	"1 1 0 0 0 1 0 1\n"
	"3 0 1 2\n3 0 2 3\n";

//A polygon list carrying a quad and a triangle, hand written because MeshInput.indices is three U32 per
//triangle and the writer cannot emit a quad.

static const C8 *const quadListPly =
	"ply\nformat ascii 1.0\n"
	"element vertex 4\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 2\nproperty list uchar int vertex_indices\nend_header\n"
	"0 0 0\n1 0 0\n1 1 0\n0 1 0\n"
	"4 0 1 2 3\n3 0 1 2\n";

//Header only: both elements declare zero records and the body is empty. Hand written because writing an
//empty mesh through Ply_write is not a tested path.

static const C8 *const headerOnlyPly =
	"ply\nformat ascii 1.0\n"
	"element vertex 0\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 0\nproperty list uchar int vertex_indices\nend_header\n";

//Hand written from the PLY specification: an ASCII file carrying a comment and runs of whitespace inside a
//vertex record. No blank line, though: the ASCII body is parsed one line per element record, so a blank line
//would be read as an empty record and refuse the file.

static const C8 *const specAsciiPly =
	"ply\nformat ascii 1.0\ncomment hand written from the spec\n"
	"element vertex 3\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 2\nproperty list uchar int vertex_indices\nend_header\n"
	"0 0 0\n"
	"1   0   0.5\n"
	"0.25 1 0\n"
	"3 0 1 2\n"
	"3 0 2 1\n";

//Hand written from the PLY specification: a binary little endian file with a comment, three vertices and one
//face, the floats spelled out so the bytes do not come from the writer. The face names vertices 0, 1 and 2,
//all of which the header declares: a face index past the vertex count is an out of bounds read the reader
//refuses. The array holds embedded NUL bytes, so its length is sizeof minus the trailing terminator, never
//strlen.

static const C8 specBinaryPly[] =
	"ply\nformat binary_little_endian 1.0\ncomment hand written\n"
	"element vertex 3\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 1\nproperty list uchar int vertex_indices\nend_header\n"
	"\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
	"\x00\x00\x80\x3f\x00\x00\x00\x3f\x00\x00\x80\x3e"
	"\x00\x00\x00\x3f\x00\x00\x80\x3e\x00\x00\x00\x00"
	"\x03\x00\x00\x00\x00\x01\x00\x00\x00\x02\x00\x00\x00";

static U64 Test_plyMutRand(U64 *state) {

	U64 x = *state;

	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;

	*state = x;
	return x;
}

static Bool Test_plyMutTokenChar(C8 c) {
	return (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E';
}

static Bool Test_plyMutWhitespace(C8 c) {
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

//Whether bytes[start, end) spells lit. The corpus refuses CharString's parse helpers here only for style,
//so the compare is a plain loop over the two ranges.

static Bool Test_plyMutTokenIs(const U8 *bytes, U64 start, U64 end, const C8 *lit) {

	const U64 litLen = CharString_calcStrLen(lit, U64_MAX);

	if(end - start != litLen)
		return false;

	for(U64 i = 0; i < litLen; ++i)
		if(bytes[start + i] != (U8) lit[i])
			return false;

	return true;
}

//A start offset of a number token sitting on a face line, for the token replacement to aim at. The header is
//scanned for the vertex and face element counts and the end of the header, then the body is walked the way
//the ASCII reader walks it: one line per vertex record, then one line per face record whose first token is
//the corner count. Every remaining token whose first byte can start a number is a candidate, and one is
//picked with the corpus rand. U64_MAX back means no face line was found, and the caller falls back to the
//uniform pick over every token of the input. Binary bodies carry no line structure the scanner can follow,
//so they mostly land on the fallback, which is the same treatment they had before the bias.

static U64 Test_plyMutFaceTokenStart(const U8 *bytes, U64 len, U64 *rand) {

	Bool sawEndHeader = false, sawVertex = false, sawFace = false;
	U64 vertexCount = 0, faceCount = 0;
	U64 pos = 0;

	while(pos < len && !sawEndHeader) {

		U64 lineStart = pos;

		while(pos < len && bytes[pos] != '\n')
			++pos;

		U64 lineEnd = pos;

		if(pos < len)
			++pos;

		if(lineEnd > lineStart && bytes[lineEnd - 1] == '\r')
			--lineEnd;

		U64 p = lineStart;

		while(p < lineEnd && Test_plyMutWhitespace((C8) bytes[p]))
			++p;

		const U64 keywordStart = p;

		while(p < lineEnd && !Test_plyMutWhitespace((C8) bytes[p]))
			++p;

		if(Test_plyMutTokenIs(bytes, keywordStart, p, "end_header")) {
			sawEndHeader = true;
			break;
		}

		if(!Test_plyMutTokenIs(bytes, keywordStart, p, "element"))
			continue;

		while(p < lineEnd && Test_plyMutWhitespace((C8) bytes[p]))
			++p;

		const U64 nameStart = p;

		while(p < lineEnd && !Test_plyMutWhitespace((C8) bytes[p]))
			++p;

		const Bool isVertex = Test_plyMutTokenIs(bytes, nameStart, p, "vertex");
		const Bool isFace = Test_plyMutTokenIs(bytes, nameStart, p, "face");

		if(!isVertex && !isFace)
			continue;

		while(p < lineEnd && Test_plyMutWhitespace((C8) bytes[p]))
			++p;

		const U64 countStart = p;
		U64 digits = 0;

		while(p < lineEnd && (C8) bytes[p] >= '0' && (C8) bytes[p] <= '9') {
			++p;
			++digits;
		}

		//A count the scanner cannot hold, or a face declared before its vertices, is one the bias gives up
		//on: the reader's own parse decides the file either way.

		if(digits == 0 || digits > 19)
			continue;

		U64 count = 0;

		for(U64 i = countStart; i < p; ++i)
			count = count * 10 + (U64) (bytes[i] - '0');

		if(isVertex) {
			sawVertex = true;
			vertexCount = count;
		} else {
			sawFace = true;
			faceCount = count;
		}
	}

	if(!(sawEndHeader && sawVertex && sawFace) || vertexCount == 0 || faceCount == 0)
		return U64_MAX;

	//The body: skip the vertex records the way the ASCII reader does, one line each, then read the face
	//records. A run of the input without a newline ends the walk early, which a binary body does almost
	//immediately, and the scanner returns the fallback.

	U64 candidates[32];
	U64 candidateCount = 0;

	for(U64 rec = 0; rec < vertexCount && pos < len; ++rec) {

		while(pos < len && bytes[pos] != '\n')
			++pos;

		if(pos < len)
			++pos;
	}

	for(U64 rec = 0; rec < faceCount && pos < len; ++rec) {

		U64 lineStart = pos;

		while(pos < len && bytes[pos] != '\n')
			++pos;

		U64 lineEnd = pos;

		if(pos < len)
			++pos;

		if(lineEnd > lineStart && bytes[lineEnd - 1] == '\r')
			--lineEnd;

		U64 p = lineStart;

		while(p < lineEnd && Test_plyMutWhitespace((C8) bytes[p]))
			++p;

		//The first token of a face record is the corner count, and the reader parses it and no further
		//before the indices, so the candidates are the tokens after it.

		while(p < lineEnd && !Test_plyMutWhitespace((C8) bytes[p]))
			++p;

		while(p < lineEnd) {

			while(p < lineEnd && Test_plyMutWhitespace((C8) bytes[p]))
				++p;

			const U64 tokenStart = p;

			while(p < lineEnd && !Test_plyMutWhitespace((C8) bytes[p]))
				++p;

			if(p > tokenStart && Test_plyMutTokenChar((C8) bytes[tokenStart])) {

				if(candidateCount < 32)
					candidates[candidateCount] = tokenStart;

				++candidateCount;
			}
		}

		if(candidateCount == 32)
			break;
	}

	if(candidateCount == 0)
		return U64_MAX;

	return candidates[Test_plyMutRand(rand) % candidateCount];
}

//One mutation per category, picked by the corpus rand: flip one to three bits, set one byte to one of the
//four values a boundary check cares about, truncate, delete a range, duplicate a range onto the end, stamp
//one of the three 4-byte windows over a random offset, or replace one ASCII number token with one of four
//tokens that parse to a huge number, a negative, an infinity or a NaN. Returns the new length.

static U64 Test_plyMutApply(U64 *rand, U8 *bytes, U64 len, U64 cap) {

	if(!len)
		return len;

	switch(Test_plyMutRand(rand) % 7) {

	case 0: {

		const U64 flips = 1 + Test_plyMutRand(rand) % 3;

		for(U64 i = 0; i < flips; ++i)
			bytes[Test_plyMutRand(rand) % len] ^= (U8) (1ULL << (Test_plyMutRand(rand) % 8));

		break;
	}

	case 1: {

		static const U8 values[4] = { 0x00, 0xFF, 0x7F, 0x80 };

		bytes[Test_plyMutRand(rand) % len] = values[Test_plyMutRand(rand) % 4];
		break;
	}

	case 2:

		return Test_plyMutRand(rand) % (len + 1);

	case 3: {

		const U64 start = Test_plyMutRand(rand) % len;
		const U64 size = 1 + Test_plyMutRand(rand) % (len - start);

		//Buffer_memmove copies the shorter of the two lengths, which here is exactly the tail past the
		//deleted range, and it memmoves, so the overlap of the shift is its business, not mine.
		Buffer_memmove(
			Buffer_createRef(bytes + start, len - start), Buffer_createRef(bytes + start + size, len - start - size)
		);

		return len - size;
	}

	case 4: {

		const U64 start = Test_plyMutRand(rand) % len;
		const U64 size = 1 + Test_plyMutRand(rand) % (len - start);

		if(len + size <= cap) {
			Buffer_memmove(
				Buffer_createRef(bytes + len, size), Buffer_createRef(bytes + start, size)
			);

			return len + size;
		}

		break;
	}

	case 5: {

		static const U32 values[3] = { 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF };

		if(len >= 4) {

			const U32 v = values[Test_plyMutRand(rand) % 3];
			const U64 pos = Test_plyMutRand(rand) % (len - 3);

			for(U8 i = 0; i < 4; ++i)
				bytes[pos + i] = (U8) (v >> (8 * i));
		}

		break;
	}

	default: {

		//An ASCII number token out with one of the four the corpus names. A maximal run of token characters
		//is one token; binary seeds carry runs by accident and get the same treatment, which is the point.
		static const C8 *const tokens[4] = { "99999999999", "-1", "1e999", "nan" };

		U64 starts[32];
		U64 count = 0;

		for(U64 i = 0; i < len && count < 32; ++i)
			if(Test_plyMutTokenChar((C8) bytes[i]) && (!i || !Test_plyMutTokenChar((C8) bytes[i - 1])))
				starts[count++] = i;

		if(count) {

			//Half the token replacements aim at a face line's number tokens, which is where the ASCII face
			//index bound is the only thing standing between a mutated input and a face naming a vertex that
			//doesn't exist. The aim coin and the scanner's own pick both ride the corpus rand, so the bias
			//shifts the rand stream deterministically and the corpus stays exactly reproducible. A seed with
			//no face line the scanner can follow falls back to the uniform pick over every token.

			const Bool aimFace = (Test_plyMutRand(rand) & 1) != 0;
			const U64 faceStart = aimFace ? Test_plyMutFaceTokenStart(bytes, len, rand) : U64_MAX;
			const U64 start = faceStart != U64_MAX ? faceStart : starts[Test_plyMutRand(rand) % count];

			U64 end = start;

			while(end < len && Test_plyMutTokenChar((C8) bytes[end]))
				++end;

			const C8 *const token = tokens[Test_plyMutRand(rand) % 4];
			const U64 tokenLen = CharString_calcStrLen(token, U64_MAX);

			if(len + tokenLen - (end - start) <= cap) {

				//Tail right by the difference, then the token into the gap the old token leaves. Both ride
				//Buffer_memmove: the first copies the shorter of the two, the tail, and the second the token.
				Buffer_memmove(
					Buffer_createRef(bytes + start + tokenLen, len - end),
					Buffer_createRefConst(bytes + end, len - end)
				);

				Buffer_memmove(
					Buffer_createRef(bytes + start, tokenLen), Buffer_createRefConst(token, tokenLen)
				);

				len = len + tokenLen - (end - start);
			}
		}

		break;
	}
	}

	return len;
}

//Whether the input carries a NaN already, as an F32 NaN pattern at any alignment or as the three letters
//"nan" in any case. The no-NaN invariant only holds for an input that never named one; an infinity parses
//to an infinity, not to a NaN, so it does not lift the invariant.

static Bool Test_plyMutInputHasNaN(const U8 *bytes, U64 len) {

	for(U64 i = 0; i + 4 <= len; ++i) {

		const U32 w = (U32) bytes[i] | ((U32) bytes[i + 1] << 8) | ((U32) bytes[i + 2] << 16) |
			((U32) bytes[i + 3] << 24);

		if((w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu))
			return true;
	}

	for(U64 i = 0; i + 3 <= len; ++i)
		if (
			(C8) (bytes[i] | 0x20) == 'n' && (C8) (bytes[i + 1] | 0x20) == 'a' && (C8) (bytes[i + 2] | 0x20) == 'n'
		)
			return true;

	return false;
}

//Whether the positions buffer carries a NaN at any of its F32 slots.

static Bool Test_plyMutPositionsHaveNaN(const Buffer positions) {

	const U64 len = Buffer_length(positions);

	for(U64 i = 0; i + 4 <= len; i += 4) {

		const U32 w = (U32) positions.ptr[i] | ((U32) positions.ptr[i + 1] << 8) |
			((U32) positions.ptr[i + 2] << 16) | ((U32) positions.ptr[i + 3] << 24);

		if((w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu))
			return true;
	}

	return false;
}

//Every index inside the vertex count the positions buffer holds, and indexCount a multiple of three.

static Bool Test_plyMutIndicesWellFormed(const MeshResult *r) {

	if(r->info.indexCount % 3)
		return false;

	const U64 count = (U64) r->info.vertexCount;
	const U32 *const indices = (const U32*) r->indices.ptr;

	for(U64 i = 0; i < r->info.indexCount; ++i)
		if((U64) indices[i] >= count)
			return false;

	return true;
}

//Ply_readHeader over the mutated bytes. The header's counts are the header's, unchecked against the body
//(ply_file.h), so all the corpus holds a true here to is that the body offset stays inside the input.

static Bool Test_plyMutReadHeader(
	Test *t, const U8 *bytes, U64 len, MeshInfo *info, MeshHeader *header, U64 *bodyOff, Error *e_rr
) {

	U64 off = 0;
	const RefPtrType type = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *src = NULL;

	if(!MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(bytes, len), 0, len, EMemoryStreamFlags_None, &type, &src, &t->err
	))
		return false;

	//The guard takes the stream's one reference here, so every return below releases it the way the C
	//shape's clean label did, and the read itself stays on the C API.
	const oxc::RefPtr<MemoryStream> srcRef = oxc::RefPtr<MemoryStream>::adopt(src);

	const Bool ok = Ply_readHeader((StreamRef*) src, &off, info, header, t->alloc, e_rr);

	if(ok)
		*bodyOff = off;

	return ok;
}

//Ply_readRange over the mutated bytes into a positions sink, the shape test_ply_range.c reads a span with.
//info is zeroed by the caller, since readRange merges into it.

static Bool Test_plyMutReadRange(
	Test *t, const U8 *bytes, U64 len, const MeshHeader *header, U32 firstVertex, U32 vertexCount,
	MeshInfo *info, Buffer *positions, Error *e_rr
) {

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *src = NULL, *posStream = NULL;

	if(!MemoryStream_createFromBufferRegion(
		Buffer_createRefConst(bytes, len), 0, len, EMemoryStreamFlags_None, &type, &src, &t->err
	))
		return false;

	const oxc::RefPtr<MemoryStream> srcRef = oxc::RefPtr<MemoryStream>::adopt(src);

	if(!MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &type, &posStream, &t->err))
		return false;

	const MeshOutput output = { .positions = (StreamRef*) posStream };

	Bool ok = Ply_readRange(
		(StreamRef*) src, header, EMeshFlags_None, firstVertex, vertexCount, info, &output, t->alloc, e_rr
	);

	if(ok && !MemoryStream_move(&posStream, positions, &t->err))
		ok = false;

	//MemoryStream_move consumed posStream's reference when it succeeded and left the pointer NULL; when
	//the move refused early the stream is still live. The guard takes whatever remains, which is the one
	//dec the C shape owed at its clean label.
	const oxc::RefPtr<MemoryStream> posStreamRef = oxc::RefPtr<MemoryStream>::adopt(posStream);

	return ok;
}

//Counts one invariant failure and bumps that invariant's counter. The first failure of any kind prints the
//seed, the iteration and the rand value, so a red run still names the exact input that produced it; every
//later failure only bumps the counter the post loop assert reports, which keeps the run to one assert per
//invariant however often an input breaks it.

static void Test_plyMutFail(
	Test *t, PlyMutCounts *counts, U64 *field, const C8 *which, const C8 *seedName, U64 iter, U64 rand
) {

	++*field;

	if(!counts->firstFailSeen) {

		counts->firstFailSeen = true;
		CharString line = CharString_createNull();

		if(CharString_format(
			t->alloc, &line, NULL, "plyMut failure %s: seed=%s iter=%llu rand=0x%llx", which, seedName,
			(unsigned long long) iter, (unsigned long long) rand
		)) {
			Test_print(t, line.ptr);
		}

		CharString_free(&line, t->alloc);
	}
}

//One mutated input through every reader, with the invariants held on every true. The seed name, iteration
//and rand name the input in a failing report, and counts takes the runs, the trues and the fail counters.

static void Test_plyMutRunOne(
	Test *t, const C8 *seedName, U64 iter, U64 rand, const U8 *bytes, U64 len, Bool inputHasNaN,
	PlyMutCounts *counts
) {

	MeshInfo headerInfo = {};
	MeshHeader header = {};
	U64 bodyOff = 0;
	Error headerErr = Error_none();

	++counts->headerRuns;

	const Bool headerOk = Test_plyMutReadHeader(t, bytes, len, &headerInfo, &header, &bodyOff, &headerErr);

	counts->headerOk += (U64) headerOk;

	if(headerOk && bodyOff > len)
		Test_plyMutFail(t, counts, &counts->headerOffFails, "headerOffset", seedName, iter, rand);

	//Ply_readRange over the declared span, and one past it: the second is the span bound seen from outside,
	//and a true from it carrying more vertices than the header declared is that bound gone. Ascii reports no
	//stride, so a span of it is refused rather than guessed at.

	if(headerOk && header.vertexStride) {

		MeshInfo rangeInfo = {};
		Error rangeErr = Error_none();
		Buffer positions = Buffer_createNull();

		++counts->rangeRuns;

		const Bool rangeOk = Test_plyMutReadRange(
			t, bytes, len, &header, 0, header.vertexCount, &rangeInfo, &positions, &rangeErr
		);

		counts->rangeOk += (U64) rangeOk;

		if(rangeOk) {
			if(rangeInfo.vertexCount != header.vertexCount)
				Test_plyMutFail(t, counts, &counts->vcountFails, "rangeVertexCount", seedName, iter, rand);
			if(Buffer_length(positions) != (U64) header.vertexCount * 12)
				Test_plyMutFail(t, counts, &counts->posLenFails, "rangePosLen", seedName, iter, rand);
			if(!(inputHasNaN || !Test_plyMutPositionsHaveNaN(positions)))
				Test_plyMutFail(t, counts, &counts->nanFails, "rangeNaN", seedName, iter, rand);
		}

		Buffer_free(&positions, t->alloc);

		if(header.vertexCount < U32_MAX) {

			MeshInfo probeInfo = {};
			Error probeErr = Error_none();
			Buffer probePositions = Buffer_createNull();

			++counts->probeRuns;

			const Bool probeOk = Test_plyMutReadRange(
				t, bytes, len, &header, 0, header.vertexCount + 1, &probeInfo, &probePositions, &probeErr
			);

			counts->probeOk += (U64) probeOk;

			if(probeOk) {
				if(probeInfo.vertexCount > header.vertexCount)
					Test_plyMutFail(t, counts, &counts->vcountFails, "probeVertexCount", seedName, iter, rand);
				if(Buffer_length(probePositions) != (U64) probeInfo.vertexCount * 12)
					Test_plyMutFail(t, counts, &counts->posLenFails, "probePosLen", seedName, iter, rand);
				if(!(inputHasNaN || !Test_plyMutPositionsHaveNaN(probePositions)))
					Test_plyMutFail(t, counts, &counts->nanFails, "probeNaN", seedName, iter, rand);
			}

			Buffer_free(&probePositions, t->alloc);
		}
	}

	//Ply_read: the invariants a consumer binds a BLAS to. The read's own error goes to
	//a local slot, never to t->err, so an expected refusal leaves the harness clean for the next assert.

	Error readErr = Error_none();

	++counts->readRuns;

	MeshResult r = Test_meshRead(t, Ply_read, bytes, len, EMeshFlags_None, true, false, &readErr);

	counts->readOk += (U64) r.ok;

	if(r.ok) {
		if(!Test_plyMutIndicesWellFormed(&r))
			Test_plyMutFail(t, counts, &counts->indexFails, "readIndices", seedName, iter, rand);
		if(Buffer_length(r.positions) != (U64) r.info.vertexCount * 12)
			Test_plyMutFail(t, counts, &counts->posLenFails, "readPosLen", seedName, iter, rand);
		if(headerOk && r.info.vertexCount > header.vertexCount)
			Test_plyMutFail(t, counts, &counts->vcountFails, "readVertexCount", seedName, iter, rand);
		if(!(inputHasNaN || !Test_plyMutPositionsHaveNaN(r.positions)))
			Test_plyMutFail(t, counts, &counts->nanFails, "readNaN", seedName, iter, rand);
	}

	MeshResult_free(t, &r);
}

//Reads one unmutated seed and asserts the reader takes it: the vacuity half of the corpus, so a corpus whose
//own inputs the reader no longer accepts fails here rather than only on the per-seed floors. len is passed
//because the binary seed carries NUL bytes and so has no string length to derive.

static void Test_plyMutReadSeedOk(Test *t, const C8 *bytes, U64 len, const C8 *name) {

	Error err = Error_none();
	MeshResult r = Test_meshRead(t, Ply_read, bytes, len, EMeshFlags_None, true, false, &err);
	Test_assert(t, name, r.ok);
	MeshResult_free(t, &r);
}

extern "C" void Test_plyMutation(oxc::c::Test *t) {

	Test_setModule(t, "PLY/mutation");

	Buffer seedAscii = Buffer_createNull(), seedLittle = Buffer_createNull(), seedBig = Buffer_createNull(),
		seedNuv = Buffer_createNull(), seedQuadList = Buffer_createNull(), seedHeaderOnly = Buffer_createNull(),
		seedSpecAscii = Buffer_createNull(), seedSpecBinary = Buffer_createNull();

	//Seeds one to three: the geometry-only triangle the repo's own writer emits in all three formats.

	MeshResult tri = Test_meshRead(
		t, Ply_read, triPly, CharString_calcStrLen(triPly, U64_MAX), EMeshFlags_None, false, false, &t->err
	);

	const Bool triOk = Test_assert(t, "triSeed", tri.ok);

	if(triOk) {
		seedAscii = Test_meshWrite(t, Ply_writeAscii, &tri, EMeshFlags_None);
		seedLittle = Test_meshWrite(t, Ply_writeLittle, &tri, EMeshFlags_None);
		seedBig = Test_meshWrite(t, Ply_writeBig, &tri, EMeshFlags_None);
	}

	MeshResult_free(t, &tri);

	//Seed four: the quad mesh with normals and uvs, little endian.

	MeshResult quad = Test_meshRead(
		t, Ply_read, quadPly, CharString_calcStrLen(quadPly, U64_MAX), EMeshFlags_None, true, false, &t->err
	);

	const Bool quadOk = Test_assert(t, "quadSeed", quad.ok);

	if(quadOk) {
		seedNuv = Test_meshWrite(t, Ply_writeLittle, &quad, EMeshFlags_None);
	}

	MeshResult_free(t, &quad);

	//Seeds five to eight, hand written from the specification: the polygon list the writer cannot emit, the
	//header-only file it has no tested path for, an ASCII file with comments and stray whitespace and a
	//binary little endian file whose bytes are spelled out rather than produced by the writer.

	Error copyErr = Error_none();

	const Bool copiesOk =
		Test_assert(t, "quadListSeed", Buffer_createCopy(
			Buffer_createRefConst(quadListPly, CharString_calcStrLen(quadListPly, U64_MAX)), t->alloc, &seedQuadList,
			&copyErr
		)) &&
		Test_assert(t, "headerOnlySeed", Buffer_createCopy(
			Buffer_createRefConst(headerOnlyPly, CharString_calcStrLen(headerOnlyPly, U64_MAX)), t->alloc,
			&seedHeaderOnly, &copyErr
		)) &&
		Test_assert(t, "specAsciiSeed", Buffer_createCopy(
			Buffer_createRefConst(specAsciiPly, CharString_calcStrLen(specAsciiPly, U64_MAX)), t->alloc,
			&seedSpecAscii, &copyErr
		)) &&
		Test_assert(t, "specBinarySeed", Buffer_createCopy(
			Buffer_createRefConst(specBinaryPly, (U64) (sizeof(specBinaryPly) - 1)), t->alloc, &seedSpecBinary,
			&copyErr
		));

	if(Test_assert(t, "seedsWritten",
		triOk && quadOk && copiesOk && Buffer_length(seedAscii) && Buffer_length(seedLittle) &&
		Buffer_length(seedBig) && Buffer_length(seedNuv) && Buffer_length(seedQuadList) &&
		Buffer_length(seedHeaderOnly) && Buffer_length(seedSpecAscii) && Buffer_length(seedSpecBinary)
	)) {

		const PlyMutSeed seeds[8] = {
			{ "ascii", seedAscii }, { "little", seedLittle }, { "big", seedBig },
			{ "nuv", seedNuv }, { "quadList", seedQuadList }, { "headerOnly", seedHeaderOnly },
			{ "specAscii", seedSpecAscii }, { "specBinary", seedSpecBinary }
		};

		PlyMutCounts counts = {};
		U64 randState = PLY_MUT_SEED;

		for(U64 s = 0; s < 8; ++s) {

			const U64 cap = Buffer_length(seeds[s].bytes) * 2 + 64;
			Buffer work = {};
			const Bool workOk = Buffer_createUninitializedBytes(cap, t->alloc, &work, &t->err);

			//The work buffer is infrastructure, not an invariant: a seed whose buffer cannot be made is
			//counted and skipped, and the post loop assert reports the count instead of a per-seed one.

			if(!(workOk && Buffer_length(work) == cap)) {
				++counts.workFails;
				Buffer_free(&work, t->alloc);
				continue;
			}

			//The per-seed accepted counts are the diffs of the reader counters across this seed's loop, so
			//the vacuity floors the post loop asserts read are taken per seed and per reader. The span readers
			//only run on a seed whose header parsed with a stride, so their run counts are diffed too.
			const U64 headerBefore = counts.headerOk, rangeBefore = counts.rangeOk, probeBefore = counts.probeOk;
			const U64 readBefore = counts.readOk, rangeRunsBefore = counts.rangeRuns, probeRunsBefore = counts.probeRuns;

			for(U64 i = 0; i < PLY_MUT_ITERATIONS; ++i) {

				U64 len = Buffer_length(seeds[s].bytes);

				Buffer_memcpy(
					Buffer_createRef(work.ptrNonConst, len), Buffer_createRefConst(seeds[s].bytes.ptr, len)
				);

				const U64 randBefore = randState;

				len = Test_plyMutApply(&randState, work.ptrNonConst, len, cap);

				//Every entry point reads an exact-length heap buffer, not the mutated copy's slack. A read
				//past the input's end leaves the allocation and lands on whatever the heap holds next, which
				//is the over-read the corpus exists to catch; work's cap stays the mutation's room to grow
				//into. len 0 makes Buffer_createUninitializedBytes hand back a null buffer, the empty input
				//every entry point already refuses.

				Buffer exact = Buffer_createNull();
				const Bool exactOk = Buffer_createUninitializedBytes(len, t->alloc, &exact, &t->err);

				if(!(exactOk && Buffer_length(exact) == len)) {
					Test_plyMutFail(t, &counts, &counts.exactFails, "exact", seeds[s].name, i, randBefore);
					Buffer_free(&exact, t->alloc);
					continue;
				}

				Buffer_memcpy(Buffer_createRef(exact.ptrNonConst, len), Buffer_createRefConst(work.ptrNonConst, len));

				const Bool inputHasNaN = Test_plyMutInputHasNaN(exact.ptr, len);

				Test_plyMutRunOne(t, seeds[s].name, i, randBefore, exact.ptr, len, inputHasNaN, &counts);

				Buffer_free(&exact, t->alloc);
			}

			//Per seed: how many of this seed's mutated inputs each reader accepted, which also shows whether
			//a hand written seed is one the reader takes at all and whether the span readers ran on it. The
			//accepted counts are what the post loop floor asserts read; the line is a log, so a failed append
			//only drops the line and never fails the run.

			counts.seedHeaderOk[s] = counts.headerOk - headerBefore;
			counts.seedRangeOk[s] = counts.rangeOk - rangeBefore;
			counts.seedProbeOk[s] = counts.probeOk - probeBefore;
			counts.seedReadOk[s] = counts.readOk - readBefore;
			counts.seedRangeRuns[s] = counts.rangeRuns - rangeRunsBefore;
			counts.seedProbeRuns[s] = counts.probeRuns - probeRunsBefore;

			CharString seedLine = CharString_createNull();

			if(CharString_appendFormat(t->alloc, &seedLine, NULL,
				"seed %s: header %llu/%llu, range %llu/%llu, probe %llu/%llu, read %llu/%llu true",
				seeds[s].name,
				(unsigned long long) counts.seedHeaderOk[s], (unsigned long long) PLY_MUT_ITERATIONS,
				(unsigned long long) counts.seedRangeOk[s], (unsigned long long) counts.seedRangeRuns[s],
				(unsigned long long) counts.seedProbeOk[s], (unsigned long long) counts.seedProbeRuns[s],
				(unsigned long long) counts.seedReadOk[s], (unsigned long long) PLY_MUT_ITERATIONS
			))
				Test_print(t, seedLine.ptr);

			CharString_free(&seedLine, t->alloc);

			Buffer_free(&work, t->alloc);
		}

		//One assert per invariant, after the loops: every failure was counted inside them, and the first
		//failure already printed its seed, iteration and rand, so a red run says which invariant broke and
		//where, while a green run stays a handful of asserts instead of tens of thousands.

		Test_assert(t, "plyMutExact", counts.exactFails == 0);
		Test_assert(t, "plyMutHeaderOffset", counts.headerOffFails == 0);
		Test_assert(t, "plyMutVertexCount", counts.vcountFails == 0);
		Test_assert(t, "plyMutPosLen", counts.posLenFails == 0);
		Test_assert(t, "plyMutNaN", counts.nanFails == 0);
		Test_assert(t, "plyMutIndices", counts.indexFails == 0);
		Test_assert(t, "plyMutWork", counts.workFails == 0);

		//The vacuity floors. Every mutated input each reader accepted per seed is counted above; a reader
		//turned into refusing everything drops its seed counts to zero and fails here instead of leaving the
		//suite green on zero accepted reads. Measured on a healthy run (8 seeds x 1500 iterations): the header
		//reader accepts 320 to 672 per seed and the full reader 312 to 465, so PLY_MUT_ACCEPT_FLOOR sits at
		//about half the lowest of those. The range reader only runs on a seed whose header parsed with a
		//stride - the four ASCII seeds report none - and accepts 457 to 567 of the strided seeds, so
		//PLY_MUT_RANGE_FLOOR is about half that and is checked on the four strided seeds only. The probe
		//reader asks for one vertex past the declared count and must refuse every input, so it has no
		//acceptance floor; its floor is that it ran at all (plyMutProbeRan), and an accepted probe read
		//would trip the vertex-count invariant above instead.

		Test_assert(t, "plyMutAcceptHeaderAscii", counts.seedHeaderOk[0] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptHeaderLittle", counts.seedHeaderOk[1] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptHeaderBig", counts.seedHeaderOk[2] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptHeaderNuv", counts.seedHeaderOk[3] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptHeaderQuadList", counts.seedHeaderOk[4] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptHeaderHeaderOnly", counts.seedHeaderOk[5] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptHeaderSpecAscii", counts.seedHeaderOk[6] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptHeaderSpecBinary", counts.seedHeaderOk[7] >= PLY_MUT_ACCEPT_FLOOR);

		Test_assert(t, "plyMutAcceptReadAscii", counts.seedReadOk[0] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptReadLittle", counts.seedReadOk[1] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptReadBig", counts.seedReadOk[2] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptReadNuv", counts.seedReadOk[3] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptReadQuadList", counts.seedReadOk[4] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptReadHeaderOnly", counts.seedReadOk[5] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptReadSpecAscii", counts.seedReadOk[6] >= PLY_MUT_ACCEPT_FLOOR);
		Test_assert(t, "plyMutAcceptReadSpecBinary", counts.seedReadOk[7] >= PLY_MUT_ACCEPT_FLOOR);

		Test_assert(t, "plyMutRangeRan", counts.rangeRuns > 0);
		Test_assert(t, "plyMutProbeRan", counts.probeRuns > 0);
		Test_assert(t, "plyMutRangeAcceptLittle", counts.seedRangeOk[1] >= PLY_MUT_RANGE_FLOOR);
		Test_assert(t, "plyMutRangeAcceptBig", counts.seedRangeOk[2] >= PLY_MUT_RANGE_FLOOR);
		Test_assert(t, "plyMutRangeAcceptNuv", counts.seedRangeOk[3] >= PLY_MUT_RANGE_FLOOR);
		Test_assert(t, "plyMutRangeAcceptSpecBinary", counts.seedRangeOk[7] >= PLY_MUT_RANGE_FLOOR);

		//The runs and the true/false counts per reader, which is what the corpus reports. A failed append
		//only drops the report line, so the summary is logged, not asserted.

		CharString summary = CharString_createNull();

		if(CharString_appendFormat(t->alloc, &summary, NULL,
			"PLY mutation corpus: 8 seeds x %llu iterations, xorshift64 seed 0x%llx",
			(unsigned long long) PLY_MUT_ITERATIONS, (unsigned long long) PLY_MUT_SEED
		)) {

			//OOM here would truncate the report, not corrupt anything, so the appends ride unchecked.
			CharString_appendFormat(t->alloc, &summary, NULL,
				"\nheader: %llu runs, %llu true, %llu false", (unsigned long long) counts.headerRuns,
				(unsigned long long) counts.headerOk, (unsigned long long) (counts.headerRuns - counts.headerOk)
			);

			CharString_appendFormat(t->alloc, &summary, NULL,
				"\nrange: %llu runs, %llu true, %llu false", (unsigned long long) counts.rangeRuns,
				(unsigned long long) counts.rangeOk, (unsigned long long) (counts.rangeRuns - counts.rangeOk)
			);

			CharString_appendFormat(t->alloc, &summary, NULL,
				"\nrangeProbe: %llu runs, %llu true, %llu false", (unsigned long long) counts.probeRuns,
				(unsigned long long) counts.probeOk, (unsigned long long) (counts.probeRuns - counts.probeOk)
			);

			CharString_appendFormat(t->alloc, &summary, NULL,
				"\nread: %llu runs, %llu true, %llu false", (unsigned long long) counts.readRuns,
				(unsigned long long) counts.readOk, (unsigned long long) (counts.readRuns - counts.readOk)
			);

			Test_print(t, summary.ptr);
		}

		CharString_free(&summary, t->alloc);
	}

	//Every unmutated seed must read. The four writer seeds are read while their seed buffers are built
	//(triSeed, quadSeed), and the four hand written ones are read here, so a corpus whose own inputs the
	//reader no longer takes fails on its seeds instead of only on the floors.

	Test_plyMutReadSeedOk(
		t, quadListPly, CharString_calcStrLen(quadListPly, U64_MAX), "plySeedQuadList"
	);

	Test_plyMutReadSeedOk(
		t, headerOnlyPly, CharString_calcStrLen(headerOnlyPly, U64_MAX), "plySeedHeaderOnly"
	);

	Test_plyMutReadSeedOk(
		t, specAsciiPly, CharString_calcStrLen(specAsciiPly, U64_MAX), "plySeedSpecAscii"
	);

	Test_plyMutReadSeedOk(t, specBinaryPly, (U64) (sizeof(specBinaryPly) - 1), "plySeedSpecBinary");

	Buffer_free(&seedAscii, t->alloc);
	Buffer_free(&seedLittle, t->alloc);
	Buffer_free(&seedBig, t->alloc);
	Buffer_free(&seedNuv, t->alloc);
	Buffer_free(&seedQuadList, t->alloc);
	Buffer_free(&seedHeaderOnly, t->alloc);
	Buffer_free(&seedSpecAscii, t->alloc);
	Buffer_free(&seedSpecBinary, t->alloc);
}
