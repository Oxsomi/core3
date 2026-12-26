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

#include "types/container/memory_stream.hpp"

#include "types/mesh/test/mesh_mutation.hpp"

namespace oxc { namespace c {
	#include "formats/ply/ply_file.h"
	#include "types/base/error.h"
} }

using namespace oxc::c;

static const U64 plyMutAcceptFloor = 150;
static const U64 plyMutRangeFloor = 200;

typedef struct PlyMutCounts {
	U64 headerRuns, headerOk;
	U64 rangeRuns, rangeOk;
	U64 probeRuns, probeOk, probeFails;
	U64 readRuns, readOk;
	U64 exactFails, headerOffFails, vcountFails, posLenFails, nanFails, indexFails;
	U64 workFails;
	U64 seedHeaderOk[8], seedRangeOk[8], seedProbeOk[8], seedReadOk[8];
	U64 seedRangeRuns[8], seedProbeRuns[8];
	Bool firstFailSeen;
} PlyMutCounts;

static Bool Ply_writeAscii(
	const MeshInput *in,
	const MeshInfo *info,
	EMeshFlags layout,
	StreamRef *stream,
	U64 *off,
	const Allocator *alloc,
	Error *e_rr
) {
	return Ply_write(in, info, layout, EPlyWriteFormat_Ascii, stream, off, alloc, e_rr);
}

static Bool Ply_writeLittle(
	const MeshInput *in,
	const MeshInfo *info,
	EMeshFlags layout,
	StreamRef *stream,
	U64 *off,
	const Allocator *alloc,
	Error *e_rr
) {
	return Ply_write(in, info, layout, EPlyWriteFormat_BinaryLittleEndian, stream, off, alloc, e_rr);
}

static Bool Ply_writeBig(
	const MeshInput *in,
	const MeshInfo *info,
	EMeshFlags layout,
	StreamRef *stream,
	U64 *off,
	const Allocator *alloc,
	Error *e_rr
) {
	return Ply_write(in, info, layout, EPlyWriteFormat_BinaryBigEndian, stream, off, alloc, e_rr);
}

static const C8 *const triPly =
	"ply\nformat ascii 1.0\n"
	"element vertex 3\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 1\nproperty list uchar int vertex_indices\nend_header\n"
	"0 0 0\n1 0 0\n0 1 0\n"
	"3 0 1 2\n";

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

static const C8 *const quadListPly =
	"ply\nformat ascii 1.0\n"
	"element vertex 4\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 2\nproperty list uchar int vertex_indices\nend_header\n"
	"0 0 0\n1 0 0\n1 1 0\n0 1 0\n"
	"4 0 1 2 3\n3 0 1 2\n";

static const C8 *const headerOnlyPly =
	"ply\nformat ascii 1.0\n"
	"element vertex 0\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 0\nproperty list uchar int vertex_indices\nend_header\n";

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

static const C8 specBinaryPly[] =
	"ply\nformat binary_little_endian 1.0\ncomment hand written\n"
	"element vertex 3\n"
	"property float x\nproperty float y\nproperty float z\n"
	"element face 1\nproperty list uchar int vertex_indices\nend_header\n"
	"\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
	"\x00\x00\x80\x3f\x00\x00\x00\x3f\x00\x00\x80\x3e"
	"\x00\x00\x00\x3f\x00\x00\x80\x3e\x00\x00\x00\x00"
	"\x03\x00\x00\x00\x00\x01\x00\x00\x00\x02\x00\x00\x00";

static U64 Test_plyMutFaceTokenStart(const U8 *bytes, U64 len, U64 *rand) {

	const C8 *text = (const C8*) bytes;
	U64 vertexCount = 0, faceCount = 0, pos = 0;

	while(pos < len) {

		const CharString line = Test_meshMutLine(text, len, &pos);
		U64 cursor = 0;
		CharString keyword, name, number;

		if(!CharString_nextToken(line, &cursor, &keyword))
			continue;

		if(CharString_equalsCStringSensitive(&keyword, "end_header"))
			break;

		U64 count = 0;

		if (
			!CharString_equalsCStringSensitive(&keyword, "element") ||
			!CharString_nextToken(line, &cursor, &name) || !CharString_nextToken(line, &cursor, &number) ||
			!CharString_parseDec(number, &count)
		)
			continue;

		if(CharString_equalsCStringSensitive(&name, "vertex"))
			vertexCount = count;

		else if(CharString_equalsCStringSensitive(&name, "face"))
			faceCount = count;
	}

	if(!vertexCount || !faceCount)
		return U64_MAX;

	for(U64 rec = 0; rec < vertexCount && pos < len; ++rec)
		Test_meshMutLine(text, len, &pos);

	U64 candidates[32], candidateCount = 0;

	for(U64 rec = 0; rec < faceCount && pos < len; ++rec) {

		const CharString line = Test_meshMutLine(text, len, &pos);
		U64 cursor = 0;
		CharString token;

		if(!CharString_nextToken(line, &cursor, &token))
			continue;

		while(CharString_nextToken(line, &cursor, &token)) {

			if(!Test_meshMutTokenChar(token.ptr[0]))
				continue;

			candidates[candidateCount++] = (U64) (token.ptr - text);

			if(candidateCount == sizeof(candidates) / sizeof(*candidates))
				return candidates[Test_meshMutRand(rand) % candidateCount];
		}
	}

	return candidateCount ? candidates[Test_meshMutRand(rand) % candidateCount] : U64_MAX;
}

static Bool Test_plyMutReadHeader(
	Test *t,
	const oxc::Buffer &exact,
	MeshInfo *info,
	MeshHeader *header,
	U64 *bodyOff,
	Error *e_rr
) {

	U64 off = 0;
	const oxc::MemoryStreamType type(t->alloc);
	oxc::MemoryStream src;

	if(!oxc::MemoryStream::fromBufferRegion(exact, type, src, 0, 0, &t->err))
		return false;

	const Bool ok = Ply_readHeader(src.handle(), &off, info, header, t->alloc, e_rr);

	if(ok)
		*bodyOff = off;

	return ok;
}

static Bool Test_plyMutReadRange(
	Test *t,
	const oxc::Buffer &exact,
	const MeshHeader *header,
	U32 firstVertex,
	U32 vertexCount,
	MeshInfo *info,
	Buffer *positions,
	Error *e_rr
) {

	const oxc::MemoryStreamType type(t->alloc);
	oxc::MemoryStream src;

	if(!oxc::MemoryStream::fromBufferRegion(exact, type, src, 0, 0, &t->err))
		return false;

	MemoryStreamRef *posStream = nullptr;

	if(!MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &type.type, &posStream, &t->err))
		return false;

	const MeshOutput output = { .positions = (StreamRef*) posStream };

	Bool ok = Ply_readRange(
		src.handle(), header, EMeshFlags_None, firstVertex, vertexCount, info, &output, t->alloc, e_rr
	);

	if(ok && !MemoryStream_move(&posStream, positions, &t->err))
		ok = false;

	const oxc::RefPtr<MemoryStream> posStreamRef = oxc::RefPtr<MemoryStream>::adopt(posStream);

	return ok;
}

static void Test_plyMutRunOne(
	Test *t,
	const C8 *seedName,
	U64 iter,
	U64 rand,
	const oxc::Buffer &exact,
	Bool inputHasNaN,
	PlyMutCounts *counts
) {

	MeshInfo headerInfo = {};
	MeshHeader header = {};
	U64 bodyOff = 0;
	Error headerErr = Error_none();

	++counts->headerRuns;

	const Bool headerOk = Test_plyMutReadHeader(t, exact, &headerInfo, &header, &bodyOff, &headerErr);

	counts->headerOk += (U64) headerOk;

	if(headerOk && bodyOff > Buffer_length(exact.handle()))
		Test_meshMutFail(t, counts, &counts->headerOffFails, "headerOffset", seedName, iter, rand);

	if(headerOk && header.vertexStride) {

		MeshInfo rangeInfo = {};
		Error rangeErr = Error_none();
		oxc::Buffer positions(*t->alloc);

		++counts->rangeRuns;

		const Bool rangeOk = Test_plyMutReadRange(
			t, exact, &header, 0, header.vertexCount, &rangeInfo, &positions.handle(), &rangeErr
		);

		counts->rangeOk += (U64) rangeOk;

		if(rangeOk) {
			if(rangeInfo.vertexCount != header.vertexCount)
				Test_meshMutFail(t, counts, &counts->vcountFails, "rangeVertexCount", seedName, iter, rand);
			if(Buffer_length(positions.handle()) != (U64) header.vertexCount * 12)
				Test_meshMutFail(t, counts, &counts->posLenFails, "rangePosLen", seedName, iter, rand);
			if(!(inputHasNaN || !Test_meshMutPositionsHaveNaN(positions.handle())))
				Test_meshMutFail(t, counts, &counts->nanFails, "rangeNaN", seedName, iter, rand);
		}

		if(header.vertexCount < U32_MAX) {

			MeshInfo probeInfo = {};
			Error probeErr = Error_none();
			oxc::Buffer probePositions(*t->alloc);

			++counts->probeRuns;

			const Bool probeOk = Test_plyMutReadRange(
				t, exact, &header, 0, header.vertexCount + 1, &probeInfo, &probePositions.handle(), &probeErr
			);

			counts->probeOk += (U64) probeOk;

			if (
				probeOk || probeErr.genericError != EGenericError_OutOfBounds ||
				probeErr.paramId != 3 || probeErr.errorSubId
			)
				Test_meshMutFail(t, counts, &counts->probeFails, "rangeRefusal", seedName, iter, rand);
		}
	}

	Error readErr = Error_none();

	++counts->readRuns;

	MeshResult r = Test_meshRead(
		t, Ply_read, exact.handle().ptr, Buffer_length(exact.handle()), EMeshFlags_None, true, false, &readErr
	);

	counts->readOk += (U64) r.ok;

	if(r.ok) {
		if(!Test_meshMutIndicesWellFormed(&r))
			Test_meshMutFail(t, counts, &counts->indexFails, "readIndices", seedName, iter, rand);
		if(Buffer_length(r.positions) != (U64) r.info.vertexCount * 12)
			Test_meshMutFail(t, counts, &counts->posLenFails, "readPosLen", seedName, iter, rand);
		if(headerOk && r.info.vertexCount > header.vertexCount)
			Test_meshMutFail(t, counts, &counts->vcountFails, "readVertexCount", seedName, iter, rand);
		if(!(inputHasNaN || !Test_meshMutPositionsHaveNaN(r.positions)))
			Test_meshMutFail(t, counts, &counts->nanFails, "readNaN", seedName, iter, rand);
	}

	MeshResult_free(t, &r);
}

static void Test_plyMutReadSeedOk(Test *t, const C8 *bytes, U64 len, const C8 *name) {

	Error err = Error_none();
	MeshResult r = Test_meshRead(t, Ply_read, bytes, len, EMeshFlags_None, true, false, &err);
	Test_assert(t, name, r.ok);
	MeshResult_free(t, &r);
}

extern "C" void Test_plyMutation(Test *t) {

	Test_setModule(t, "PLY/mutation");

	const MeshMutSeed seeds[] = {
		{ "ascii", triPly, Ply_writeAscii, false, 0 },
		{ "little", triPly, Ply_writeLittle, false, 0 },
		{ "big", triPly, Ply_writeBig, false, 0 },
		{ "nuv", quadPly, Ply_writeLittle, true, 0 },
		{ "quadList", quadListPly, nullptr, true, 0 },
		{ "headerOnly", headerOnlyPly, nullptr, true, 0 },
		{ "specAscii", specAsciiPly, nullptr, true, 0 },
		{ "specBinary", specBinaryPly, nullptr, true, sizeof(specBinaryPly) - 1 }
	};

	PlyMutCounts counts = {};
	U64 randState = meshMutSeed;

	for(U64 s = 0; s < sizeof(seeds) / sizeof(*seeds); ++s) {

		const U64 headerBefore = counts.headerOk, rangeBefore = counts.rangeOk, probeBefore = counts.probeOk;
		const U64 readBefore = counts.readOk, rangeRunsBefore = counts.rangeRuns, probeRunsBefore = counts.probeRuns;

		Test_meshMutRun(t, seeds[s], Ply_read, Test_plyMutFaceTokenStart, &randState, &counts, Test_plyMutRunOne);

		counts.seedHeaderOk[s] = counts.headerOk - headerBefore;
		counts.seedRangeOk[s] = counts.rangeOk - rangeBefore;
		counts.seedProbeOk[s] = counts.probeOk - probeBefore;
		counts.seedReadOk[s] = counts.readOk - readBefore;
		counts.seedRangeRuns[s] = counts.rangeRuns - rangeRunsBefore;
		counts.seedProbeRuns[s] = counts.probeRuns - probeRunsBefore;

		oxc::String seedLine(*t->alloc);

		if(seedLine.format(nullptr,
			"seed %s: header %llu/%llu, range %llu/%llu, probe %llu/%llu, read %llu/%llu true",
			seeds[s].name,
			(unsigned long long) counts.seedHeaderOk[s], (unsigned long long) meshMutIterations,
			(unsigned long long) counts.seedRangeOk[s], (unsigned long long) counts.seedRangeRuns[s],
			(unsigned long long) counts.seedProbeOk[s], (unsigned long long) counts.seedProbeRuns[s],
			(unsigned long long) counts.seedReadOk[s], (unsigned long long) meshMutIterations
		))
			Test_print(t, seedLine.data());
	}

	Test_assert(t, "plyMutExact", counts.exactFails == 0);
	Test_assert(t, "plyMutHeaderOffset", counts.headerOffFails == 0);
	Test_assert(t, "plyMutVertexCount", counts.vcountFails == 0);
	Test_assert(t, "plyMutPosLen", counts.posLenFails == 0);
	Test_assert(t, "plyMutNaN", counts.nanFails == 0);
	Test_assert(t, "plyMutIndices", counts.indexFails == 0);
	Test_assert(t, "plyMutWork", counts.workFails == 0);

	Test_assert(t, "plyMutAcceptHeaderAscii", counts.seedHeaderOk[0] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptHeaderLittle", counts.seedHeaderOk[1] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptHeaderBig", counts.seedHeaderOk[2] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptHeaderNuv", counts.seedHeaderOk[3] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptHeaderQuadList", counts.seedHeaderOk[4] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptHeaderHeaderOnly", counts.seedHeaderOk[5] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptHeaderSpecAscii", counts.seedHeaderOk[6] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptHeaderSpecBinary", counts.seedHeaderOk[7] >= plyMutAcceptFloor);

	Test_assert(t, "plyMutAcceptReadAscii", counts.seedReadOk[0] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptReadLittle", counts.seedReadOk[1] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptReadBig", counts.seedReadOk[2] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptReadNuv", counts.seedReadOk[3] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptReadQuadList", counts.seedReadOk[4] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptReadHeaderOnly", counts.seedReadOk[5] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptReadSpecAscii", counts.seedReadOk[6] >= plyMutAcceptFloor);
	Test_assert(t, "plyMutAcceptReadSpecBinary", counts.seedReadOk[7] >= plyMutAcceptFloor);

	Test_assert(t, "plyMutRangeRan", counts.rangeRuns > 0);
	Test_assert(t, "plyMutProbeRan", counts.probeRuns > 0);
	Test_assert(t, "plyMutProbeRefused", counts.probeFails == 0);
	Test_assert(t, "plyMutRangeAcceptLittle", counts.seedRangeOk[1] >= plyMutRangeFloor);
	Test_assert(t, "plyMutRangeAcceptBig", counts.seedRangeOk[2] >= plyMutRangeFloor);
	Test_assert(t, "plyMutRangeAcceptNuv", counts.seedRangeOk[3] >= plyMutRangeFloor);
	Test_assert(t, "plyMutRangeAcceptSpecBinary", counts.seedRangeOk[7] >= plyMutRangeFloor);

	oxc::String summary(*t->alloc);

	if(summary.format(
		nullptr,
		"PLY mutation corpus: 8 seeds x %llu iterations, xorshift64 seed 0x%llx"
		"\nheader: %llu runs, %llu true, %llu false"
		"\nrange: %llu runs, %llu true, %llu false"
		"\nrangeProbe: %llu runs, %llu true, %llu false"
		"\nread: %llu runs, %llu true, %llu false",
		(unsigned long long) meshMutIterations, (unsigned long long) meshMutSeed,
		(unsigned long long) counts.headerRuns,
		(unsigned long long) counts.headerOk, (unsigned long long) (counts.headerRuns - counts.headerOk),
		(unsigned long long) counts.rangeRuns,
		(unsigned long long) counts.rangeOk, (unsigned long long) (counts.rangeRuns - counts.rangeOk),
		(unsigned long long) counts.probeRuns,
		(unsigned long long) counts.probeOk, (unsigned long long) (counts.probeRuns - counts.probeOk),
		(unsigned long long) counts.readRuns,
		(unsigned long long) counts.readOk, (unsigned long long) (counts.readRuns - counts.readOk)
	))
		Test_print(t, summary.data());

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
}
