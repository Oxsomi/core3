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

//formats/obj/test/test_mtl_read.cpp
//The .mtl reader, its resolver, and the material and mtllib name plumbing of Obj_readEx.

#include "types/container/memory_stream.hpp"
#include "types/container/list.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/buffer.h"
	#include "types/mesh/mesh.h"
	#include "formats/obj/mtl_file.h"
	#include "formats/obj/obj_file.h"
	#include "types/base/string_read_helper.h"
	extern "C" {
		#include "types/mesh/test/mesh_test.h"
	}
}}

OXC_BIND_LIST_UNDERLYING(ListCharString, ListCharString_freeUnderlying(&l, &a))
OXC_BIND_LIST(ListU32)

using namespace oxc::c;

//Whether two runs of words hold the same values; the material rows compare what the reader stored with the
// words the file states, so exact equality is what the rows ask for.

static Bool wordsEq(const F32 *a, const F32 *b, U64 words) {
	for(U64 i = 0; i < words; ++i)
		if(a[i] != b[i])
			return false;
	return true;
}

//The input bytes into a buffer the wrapper owns: the stream wraps a buffer it owns, so the bytes are
// copied in rather than referenced.

static const C8 cubeMtl[] =
	"newmtl red\nKd 1 0.5 0.25\nKs 0.1 0.1 0.1\nKe 0 0 0\nKa 0.75 0 0\nNs 96.5\nNi 1.45\nd 0.5\nillum 2\n"
	"map_Kd -s 1 1 1 red_dirt.png\nnewmtl blue\nKd 0 0 1\nKs 1 1 1\nNs 32\nNi 1\nd 1\nillum 1\n";

static const C8 crlfMtl[] = "newmtl red\r\nKd 1 0.5 0.25\r\nnewmtl blue\r\nKd 0 0 1";
static const C8 lfMtl[] = "newmtl red\nKd 1 0.5 0.25\nnewmtl blue\nKd 0 0 1\n";

static const C8 dupMtl[] = "newmtl a\nnewmtl b\nnewmtl c\nnewmtl a\n";

static const C8 cubeObj[] =
	"# a cube, one material per face\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 0 0 1\nv 1 0 1\nv 1 1 1\nv 0 1 1\n"
	"usemtl front\nf 5 6 7 8\nusemtl back\nf 1 4 3 2\nusemtl right\nf 2 3 7 6\n"
	"usemtl left\nf 1 5 8 4\nusemtl top\nf 4 8 7 3\nusemtl bottom\nf 1 2 6 5\n";

//One row per refusal: the bytes or the built input, the reader (false is the .mtl reader), and the error
// fields to expect. An input of NULL is built from prefixTimes copies of prefix plus fillTimes copies of fill.

struct RefusalRow {
	const C8 *name;
	const C8 *input;
	const C8 *prefix;
	U64 prefixTimes;
	C8 fill;
	U64 fillTimes;
	Bool obj;
	EGenericError genericError;
	U32 paramId;
	U32 errorSubId;
};

static const RefusalRow refusalRows[] = {

	{ "kdTooFew", "newmtl a\nKd 1\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 5 },
	{ "kdTooMany", "newmtl a\nKd 1 2 3 4\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 7 },
	{ "nsOverflow", "newmtl a\nNs 1e999\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 6 },
	{ "illumNoValue", "newmtl a\nillum\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 8 },
	{ "illumHigh", "newmtl a\nillum 11\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 9 },
	{ "illumNegative", "newmtl a\nillum -1\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 9 },
	{ "mapNoFile", "newmtl a\nmap_Kd\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 11 },
	{ "newmtlNoName", "newmtl\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 2 },
	{ "paramBeforeNewmtl", "Kd 1 2 3\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 10 },
	{ "controlByte", "newmtl a\001b\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 1 },
	{ "nameTooLong", NULL, "newmtl ", 1, 'a', MTL_NAME_CAP + 1, false, EGenericError_InvalidParameter, 0, 3 },
	{ "pathTooLong", NULL, "newmtl a\nmap_Kd ", 1, 'b', MTL_NAME_CAP + 1, false, EGenericError_InvalidParameter, 0, 4 },
	{ "longLine", NULL, "", 0, 'a', 102400, false, EGenericError_OutOfBounds, 0, 0 },
	{ "materialFlood", NULL, "newmtl a\n", 70000, 0, 0, false, EGenericError_InvalidParameter, 0, 12 },
	{ "mtllibTooLong", NULL, "mtllib ", 1, 'c', MTL_NAME_CAP + 1, true, EGenericError_InvalidParameter, 0, 8 },
	{ "mtllibDotDot", "mtllib ../x.mtl\n", NULL, 0, 0, 0, true, EGenericError_InvalidParameter, 0, 9 },
	{ "mtllibAbsolute", "mtllib /x.mtl\n", NULL, 0, 0, 0, true, EGenericError_InvalidParameter, 0, 9 },
	{ "mtllibDrive", "mtllib C:x.mtl\n", NULL, 0, 0, 0, true, EGenericError_InvalidParameter, 0, 9 },
	{ "mtllibControl", "mtllib x\001y.mtl\n", NULL, 0, 0, 0, true, EGenericError_InvalidParameter, 0, 12 },
};

struct MapRow {
	const C8 *input;
	const C8 *path;
	CharString Material::*field;
};

static const MapRow mapRows[] = {

	{ "newmtl a\nmap_Kd tex.png\n", "tex.png", &Material::mapKd },
	{ "newmtl a\nmap_Kd -s 1 1 1 scaled.png\n", "scaled.png", &Material::mapKd },
	{ "newmtl a\nmap_Kd -clamp on clamped.png\n", "clamped.png", &Material::mapKd },
	{ "newmtl a\nmap_Kd -mm 0 1 -bm 0.5 ranged.png\n", "ranged.png", &Material::mapKd },
	{ "newmtl a\nmap_Kd my tex.png\n", "my tex.png", &Material::mapKd },
	{ "newmtl a\nmap_Kd one.png\nmap_Kd two.png\n", "two.png", &Material::mapKd },
	{ "newmtl a\nmap_Ks ks.png\n", "ks.png", &Material::mapKs },
	{ "newmtl a\nmap_d d.png\n", "d.png", &Material::mapD },
	{ "newmtl a\nmap_Bump upper.png\n", "upper.png", &Material::mapBump },
	{ "newmtl a\nmap_bump lower.png\n", "lower.png", &Material::mapBump },
	{ "newmtl a\nbump bump.png\n", "bump.png", &Material::bump },
};

//prefix*prefixTimes + fill*fillTimes + '\n' into buf, or false with a failure named and buf left empty.

static Bool repeated(Test *t, const C8 *prefix, U64 prefixTimes, C8 fill, U64 fillTimes, oxc::Buffer *buf) {

	const U64 prefixLen = oxc::StringView(prefix).length();
	const U64 body = prefixLen * prefixTimes;

	if(!Test_assert(t, "repeatedCreate", buf->createUninitializedBytes(body + fillTimes + 1, &t->err)))
		return false;

	U8 *p = buf->handle().ptrNonConst;

	for(U64 i = 0; i < body + fillTimes; ++i)
		p[i] = i < body ? (U8) prefix[i % prefixLen] : (U8) fill;

	p[body + fillTimes] = '\n';
	return true;
}

//The bytes through the .mtl reader; false once a create failed, its name already on the failure.

static Bool readMtlBuf(Test *t, const void *bytes, U64 len, const Allocator *readAlloc, ListMaterial *out) {

	oxc::Buffer input(*t->alloc);
	oxc::MemoryStreamType types(t->alloc);
	oxc::MemoryStream stream;
	U64 off = 0;

	if(!Test_assert(t, "mtlBufCreate", input.createUninitializedBytes(len, &t->err)))
		return false;

	if(!Test_assert(t, "mtlBufCopy", Buffer_memcpy(input.handle(), Buffer_createRefConst(bytes, len))))
		return false;

	if(!Test_assert(t, "mtlBufStream", oxc::MemoryStream::fromBufferRegion(input, types, stream, 0, len, &t->err)))
		return false;

	return Mtl_read((StreamRef*) stream.handle(), &off, out, readAlloc, &t->err) != 0;
}

//The bytes through Obj_readEx with its sinks moved into r; false once a create failed, its name already on
// the failure. The sinks are moved out, so nothing is left for the caller to free.

static Bool readObjExBuf(
	Test *t,
	const void *bytes,
	U64 len,
	const Allocator *readAlloc,
	MeshResult *r,
	ListCharString *names,
	ListCharString *mtllibs
) {

	oxc::Buffer input(*t->alloc);
	oxc::MemoryStreamType types(t->alloc);
	oxc::MemoryStream src;
	oxc::RefPtr<MemoryStream> positions;
	oxc::RefPtr<MemoryStream> indices;
	oxc::RefPtr<MemoryStream> triangles;
	MeshOutput output = {};
	MemoryStreamRef *positionsRef = NULL;
	MemoryStreamRef *indicesRef = NULL;
	MemoryStreamRef *trianglesRef = NULL;
	U64 off = 0;

	if(!Test_assert(t, "objBufCreate", input.createUninitializedBytes(len, &t->err)))
		return false;

	if(!Test_assert(t, "objBufCopy", Buffer_memcpy(input.handle(), Buffer_createRefConst(bytes, len))))
		return false;

	if(!Test_assert(t, "objBufStream", oxc::MemoryStream::fromBufferRegion(input, types, src, 0, len, &t->err)))
		return false;

	if(!Test_assert(t, "objPositionsStream",
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &positionsRef, &t->err)
	))
		return false;

	positions = oxc::RefPtr<MemoryStream>::adopt(positionsRef);

	if(!Test_assert(t, "objIndicesStream",
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &indicesRef, &t->err)
	))
		return false;

	indices = oxc::RefPtr<MemoryStream>::adopt(indicesRef);

	if(!Test_assert(t, "objTrianglesStream",
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &trianglesRef, &t->err)
	))
		return false;

	triangles = oxc::RefPtr<MemoryStream>::adopt(trianglesRef);

	output.positions = positionsRef;
	output.indices = indicesRef;
	output.triangles = trianglesRef;

	if(!Obj_readEx(
		(StreamRef*) src.handle(), &off, EMeshFlags_None, &r->info, &output, names, mtllibs, readAlloc, &t->err
	))
		return false;

	MemoryStreamRef *moved = positions.steal();

	if(!Test_assert(t, "objPositionsMove", MemoryStream_move(&moved, &r->positions, &t->err)))
		return false;

	moved = indices.steal();

	if(!Test_assert(t, "objIndicesMove", MemoryStream_move(&moved, &r->indices, &t->err)))
		return false;

	moved = triangles.steal();
	return Test_assert(t, "objTrianglesMove", MemoryStream_move(&moved, &r->triangles, &t->err));
}

//The failing allocator: refuses the failAt'th allocation and counts what ran before it; failAt 0 refuses nothing.

typedef struct ObjFailAllocator {
	const Allocator *alloc;
	U64 calls;
	U64 live;
	U64 failAt;
} ObjFailAllocator;

static Bool ObjFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	ObjFailAllocator *state = (ObjFailAllocator*) allocator;

	if(++state->calls == state->failAt)
		retError(clean, Error_outOfMemory(0, "ObjFail_alloc() injected allocation failure"));

	gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
	++state->live;

clean:
	return s_uccess;
}

static void ObjFail_free(void *allocator, Buffer buffer) {
	ObjFailAllocator *state = (ObjFailAllocator*) allocator;
	state->alloc->free(state->alloc->ptr, buffer);
	--state->live;
}

//One row of refusalRows through its reader, with the error the reader lifted before the frees ran.

static void expectRefusal(Test *t, const RefusalRow *row) {

	oxc::Buffer built(*t->alloc);
	const Bool hasBuilt = row->prefix != NULL && repeated(t, row->prefix, row->prefixTimes, row->fill, row->fillTimes, &built);
	const C8 *bytes = hasBuilt ? (const C8*) built.handle().ptr : row->input;
	const U64 length = hasBuilt ? Buffer_length(built.handle())
		: (row->input != NULL ? oxc::StringView(row->input).length() : 0);

	ListMaterial materials = {};
	MeshResult r = {};
	oxc::List<ListCharString> mtllibs(*t->alloc);

	const Bool ok = row->obj ? readObjExBuf(t, bytes, length, t->alloc, &r, NULL, &mtllibs.handle())
		: readMtlBuf(t, bytes, length, t->alloc, &materials);

	//The harness fails asserts while an error is pending, so lift the fields before the frees run.
	const EGenericError errGeneric = t->err.genericError;
	const U32 errParamId = t->err.paramId;
	const U32 errSubId = t->err.errorSubId;

	t->err = Error_none();
	Mtl_free(&materials, t->alloc);
	MeshResult_free(t, &r);

	Test_assert(t, row->name, !ok && errGeneric == row->genericError &&
		(errGeneric != EGenericError_InvalidParameter ||
			(errParamId == row->paramId && errSubId == row->errorSubId))
	);
}

extern "C" void Test_mtlRead(oxc::c::Test *t) {

	Test_setModule(t, "MTL/read");

	//kd through d are the 12 words a file states; the reader stores what the file gave, word for word.
	static const F32 redWords[12] = {1.0f, 0.5f, 0.25f, 0.1f, 0.1f, 0.1f, 0, 0, 0, 96.5f, 1.45f, 0.5f};
	static const F32 blueWords[12] = {0, 0, 1, 1, 1, 1, 0, 0, 0, 32.0f, 1.0f, 1.0f};

	ListMaterial materials = {};

	if(Test_assert(t, "cubeRead", readMtlBuf(t, cubeMtl, sizeof(cubeMtl) - 1, t->alloc, &materials))) {

		Test_assert(t, "red", materials.length == 2 &&
			CharString_equalsCStringSensitive(&materials.ptr[0].name, "red") &&
			wordsEq(redWords, materials.ptr[0].kd, 12) &&
			materials.ptr[0].illum == 2 &&
			CharString_equalsCStringSensitive(&materials.ptr[0].mapKd, "red_dirt.png")
		);

		Test_assert(t, "blue", materials.length == 2 &&
			CharString_equalsCStringSensitive(&materials.ptr[1].name, "blue") &&
			wordsEq(blueWords, materials.ptr[1].kd, 12) &&
			materials.ptr[1].illum == 1 && !materials.ptr[1].hasKe &&
			materials.ptr[1].mapKd.ptr == NULL
		);
	}

	Mtl_free(&materials, t->alloc);

	//CRLF and no final newline read the same file LF does.
	ListMaterial crlf = {};
	ListMaterial lf = {};
	const Bool crlfRead = readMtlBuf(t, crlfMtl, sizeof(crlfMtl) - 1, t->alloc, &crlf);
	const Bool lfRead = readMtlBuf(t, lfMtl, sizeof(lfMtl) - 1, t->alloc, &lf);
	Bool same = crlfRead && lfRead && crlf.length == lf.length && crlf.length == 2;
	t->err = Error_none();
	for(U64 i = 0; same && i < lf.length; ++i)
		same = same && CharString_equalsStringSensitive(&crlf.ptr[i].name, &lf.ptr[i].name) &&
			wordsEq(crlf.ptr[i].kd, lf.ptr[i].kd, 3);

	Test_assert(t, "crlfSame", same);
	Mtl_free(&crlf, t->alloc);
	Mtl_free(&lf, t->alloc);

	//A newmtl name is the rest of its line, spaces and all; a file with no newmtl is no materials.
	static const C8 spacesMtl[] = "newmtl my material\n";
	ListMaterial spaces = {};
	ListMaterial empty = {};
	const Bool spacesRead = readMtlBuf(t, spacesMtl, sizeof(spacesMtl) - 1, t->alloc, &spaces);
	const Bool emptyRead = readMtlBuf(t, "", 0, t->alloc, &empty);
	t->err = Error_none();
	Test_assert(t, "spacesName", spacesRead && spaces.length == 1 &&
		CharString_equalsCStringSensitive(&spaces.ptr[0].name, "my material")
	);

	Test_assert(t, "emptyCount", emptyRead && empty.length == 0);
	Mtl_free(&spaces, t->alloc);
	Mtl_free(&empty, t->alloc);

	for(U64 i = 0; i < sizeof(mapRows) / sizeof(mapRows[0]); ++i) {

		const oxc::StringView input(mapRows[i].input);
		ListMaterial mapped = {};
		const Bool ok = readMtlBuf(t, input.data(), input.length(), t->alloc, &mapped);

		t->err = Error_none();
		Test_assert(t, mapRows[i].path, ok && mapped.length == 1 &&
			CharString_equalsCStringSensitive(&(mapped.ptr[0].*mapRows[i].field), mapRows[i].path)
		);

		Mtl_free(&mapped, t->alloc);
	}

	for(U64 i = 0; i < sizeof(refusalRows) / sizeof(refusalRows[0]); ++i)
		if(!refusalRows[i].obj)
			expectRefusal(t, &refusalRows[i]);

	//The newmtl push is the reader's fourth allocation: failing it fails the read instead of returning a short list.
	static const C8 pushMtl[] = "newmtl a\n";
	ObjFailAllocator state = { .alloc = t->alloc, .failAt = 4 };
	const Allocator failAlloc = { .ptr = &state, .alloc = ObjFail_alloc, .free = ObjFail_free };
	ListMaterial pushed = {};
	const Bool pushOk = readMtlBuf(t, pushMtl, sizeof(pushMtl) - 1, &failAlloc, &pushed);
	const EGenericError pushErr = t->err.genericError;
	t->err = Error_none();

	Test_assert(t, "mtlPushFail", !pushOk && pushErr == EGenericError_OutOfMemory &&
		state.calls == 4 && state.live == 0 && pushed.length == 0
	);

	Mtl_free(&pushed, t->alloc);
}

extern "C" void Test_mtlResolve(oxc::c::Test *t) {

	Test_setModule(t, "MTL/resolve");

	ListMaterial materials = {};
	oxc::List<ListCharString> names(*t->alloc);
	oxc::List<ListU32> indices(*t->alloc);

	//A name defined twice resolves to its last definition; one the file never gave resolves to none.
	if(Test_assert(t, "dupRead", readMtlBuf(t, dupMtl, sizeof(dupMtl) - 1, t->alloc, &materials))) {

		static const C8 *const asked[3] = { "a", "missing", "b" };
		static const U32 answer[3] = { 3, U32_MAX, 1 };

		Bool pushed = true;

		for(U64 i = 0; i < 3; ++i)
			pushed = pushed && names.pushBack(CharString_createRefCStrConst(asked[i]), &t->err);

		if(Test_assert(t, "resolve", pushed && Mtl_resolveIndices(
			&materials, &names.handle(), &indices.handle(), t->alloc, &t->err
		)))
			Test_assert(t, "resolveIndices", indices.size() == 3 &&
				indices[0] == answer[0] && indices[1] == answer[1] && indices[2] == answer[2]
			);
	}

	Mtl_free(&materials, t->alloc);
}

extern "C" void Test_objReadEx(oxc::c::Test *t) {

	Test_setModule(t, "OBJ/readEx");

	MeshResult r = {};
	oxc::List<ListCharString> names(*t->alloc);
	oxc::List<ListCharString> mtllibs(*t->alloc);

	//The per-face cube: six names in first-use order, each triangle word carrying its own face's material.
	if(Test_assert(t, "roundTrip", readObjExBuf(
		t, cubeObj, sizeof(cubeObj) - 1, t->alloc, &r, &names.handle(), &mtllibs.handle()
	))) {

		static const C8 *const order[6] = { "front", "back", "right", "left", "top", "bottom" };
		Bool namesOk = names.handle().length == 6;
		Bool wordsOk = r.info.vertexCount == 8 && r.info.indexCount == 36 && r.info.materialCount == 6;

		for(U64 i = 0; i < 6; ++i)
			namesOk = namesOk && CharString_equalsCStringSensitive(&names.handle().ptr[i], order[i]);

		for(U32 i = 0; i < 12; ++i)
			wordsOk = wordsOk && MeshTriangle_material(MeshResult_word(&r, i)) == i / 2;

		Test_assert(t, "nameOrder", namesOk);
		Test_assert(t, "countsAndWords", wordsOk);
	}

	static const C8 mtllibObj[] = "mtllib cube.mtl extra.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
	MeshResult libs = {};
	oxc::List<ListCharString> libNames(*t->alloc);

	if(Test_assert(t, "mtllibRead", readObjExBuf(
		t, mtllibObj, sizeof(mtllibObj) - 1, t->alloc, &libs, NULL, &libNames.handle()
	)))
		Test_assert(t, "mtllibNames", libNames.handle().length == 2 &&
			CharString_equalsCStringSensitive(&libNames.handle().ptr[0], "cube.mtl") &&
			CharString_equalsCStringSensitive(&libNames.handle().ptr[1], "extra.mtl")
		);

	static const C8 mtllibInnerDotObj[] = "mtllib a..b.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
	MeshResult mtllibInnerDot = {};
	oxc::List<ListCharString> mtllibInnerDots(*t->alloc);

	if(Test_assert(t, "mtllibInnerDotRead", readObjExBuf(
		t, mtllibInnerDotObj, sizeof(mtllibInnerDotObj) - 1, t->alloc, &mtllibInnerDot, NULL, &mtllibInnerDots.handle()
	)))
		Test_assert(t, "mtllibInnerDotName", mtllibInnerDots.handle().length == 1 &&
			CharString_equalsCStringSensitive(&mtllibInnerDots.handle().ptr[0], "a..b.mtl")
		);

	MeshResult_free(t, &mtllibInnerDot);

	//Obj_read skips mtllib, so a hostile name there reads fine.
	static const C8 dotDotObj[] = "mtllib ../shared/x.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
	Error err = Error_none();
	MeshResult plain = Test_meshRead(t, Obj_read, dotDotObj, sizeof(dotDotObj) - 1, EMeshFlags_None, false, true, &err);

	if(Test_assert(t, "plainObjRead", plain.ok))
		Test_assert(t, "plainObjReadGeometry", plain.info.vertexCount == 3 && plain.info.indexCount == 3);

	for(U64 i = 0; i < sizeof(refusalRows) / sizeof(refusalRows[0]); ++i)
		if(refusalRows[i].obj)
			expectRefusal(t, &refusalRows[i]);

	//The mtllib push is Obj_readEx's seventh allocation: failing it fails the read instead of returning a short list.
	static const C8 failMtllibObj[] = "mtllib a.mtl\n";
	ObjFailAllocator mtllibFailState = { .alloc = t->alloc, .failAt = 7 };
	const Allocator mtllibFailAlloc = { .ptr = &mtllibFailState, .alloc = ObjFail_alloc, .free = ObjFail_free };
	oxc::List<ListCharString> failLibs(*t->alloc);
	MeshResult failResult = {};
	const Bool mtllibPushOk = readObjExBuf(
		t, failMtllibObj, sizeof(failMtllibObj) - 1, &mtllibFailAlloc, &failResult, NULL, &failLibs.handle()
	);

	const EGenericError mtllibPushErr = t->err.genericError;
	t->err = Error_none();

	Test_assert(t, "mtllibPushFail", !mtllibPushOk && mtllibPushErr == EGenericError_OutOfMemory &&
		mtllibFailState.calls == 7 && mtllibFailState.live == 0 && failLibs.handle().length == 0
	);

	//The materialNames push is the ninth allocation: failing it fails the read instead of returning a short list.
	static const C8 failUsemtlObj[] = "usemtl a\n";
	ObjFailAllocator nameFailState = { .alloc = t->alloc, .failAt = 9 };
	const Allocator nameFailAlloc = { .ptr = &nameFailState, .alloc = ObjFail_alloc, .free = ObjFail_free };
	oxc::List<ListCharString> failNames(*t->alloc);
	MeshResult nameResult = {};
	const Bool namePushOk = readObjExBuf(
		t, failUsemtlObj, sizeof(failUsemtlObj) - 1, &nameFailAlloc, &nameResult, &failNames.handle(), NULL
	);

	const EGenericError namePushErr = t->err.genericError;
	t->err = Error_none();

	Test_assert(t, "materialPushFail", !namePushOk && namePushErr == EGenericError_OutOfMemory &&
		nameFailState.calls == 9 && nameFailState.live == 0 && failNames.handle().length == 0
	);

	MeshResult_free(t, &r);
	MeshResult_free(t, &libs);
	MeshResult_free(t, &plain);
}
