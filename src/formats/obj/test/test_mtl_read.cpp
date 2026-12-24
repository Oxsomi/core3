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
		#include "test_obj_shared.h"
	}
}}

OXC_BIND_LIST_UNDERLYING(ListCharString, ListCharString_freeUnderlying(&l, &a))
OXC_BIND_LIST(ListU32)

using namespace oxc::c;

static Bool materialMatches(const Material &m, const F32 (&expected)[12]) {

	const F32 actual[] = {
		m.kd[0], m.kd[1], m.kd[2], m.ks[0], m.ks[1], m.ks[2],
		m.ke[0], m.ke[1], m.ke[2], m.ns, m.ni, m.d
	};

	return Buffer_eq(Buffer_createRefConst(actual, sizeof(actual)), Buffer_createRefConst(expected, sizeof(expected)));
}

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
	{ "kaTooFew", "newmtl a\nKa 1 2\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 5 },
	{ "trTooMany", "newmtl a\nTr 1 2\n", NULL, 0, 0, 0, false, EGenericError_InvalidParameter, 0, 7 },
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

static Bool repeated(Test *t, const C8 *prefix, U64 prefixTimes, C8 fill, U64 fillTimes, oxc::Buffer *buf) {

	using namespace oxc;

	const U64 prefixLen = StringView(prefix).length();
	const U64 body = prefixLen * prefixTimes;

	if(!Test_assert(t, "repeatedCreate", buf->createUninitializedBytes(body + fillTimes + 1, &t->err)))
		return false;

	U8 *p = buf->handle().ptrNonConst;

	for(U64 i = 0; i < body + fillTimes; ++i)
		p[i] = i < body ? (U8) prefix[i % prefixLen] : (U8) fill;

	p[body + fillTimes] = '\n';
	return true;
}

static Bool readMtlBuf(Test *t, const void *bytes, U64 len, const Allocator *readAlloc, ListMaterial *out) {

	using namespace oxc;
	using oxc::Buffer;
	using oxc::MemoryStream;

	Buffer input(*t->alloc);
	MemoryStreamType types(t->alloc);
	MemoryStream stream;
	U64 off = 0;

	if(!Test_assert(t, "mtlBufCreate", input.createUninitializedBytes(len, &t->err)))
		return false;

	if(!Test_assert(t, "mtlBufCopy", Buffer_memcpy(input.handle(), Buffer_createRefConst(bytes, len))))
		return false;

	if(!Test_assert(t, "mtlBufStream", MemoryStream::fromBufferRegion(input, types, stream, 0, len, &t->err)))
		return false;

	return Mtl_read((StreamRef*) stream.handle(), &off, out, readAlloc, &t->err) != 0;
}

static Bool readObjExBuf(
	Test *t,
	const void *bytes,
	U64 len,
	const Allocator *readAlloc,
	MeshResult *r,
	ListCharString *names,
	ListCharString *mtllibs
) {

	using namespace oxc;
	using oxc::Buffer;
	using oxc::MemoryStream;
	using oxc::RefPtr;

	Buffer input(*t->alloc);
	MemoryStreamType types(t->alloc);
	MemoryStream src;
	RefPtr<c::MemoryStream> positions;
	RefPtr<c::MemoryStream> indices;
	RefPtr<c::MemoryStream> triangles;
	MeshOutput output = {};
	MemoryStreamRef *positionsRef = NULL;
	MemoryStreamRef *indicesRef = NULL;
	MemoryStreamRef *trianglesRef = NULL;
	U64 off = 0;

	if(!Test_assert(t, "objBufCreate", input.createUninitializedBytes(len, &t->err)))
		return false;

	if(!Test_assert(t, "objBufCopy", Buffer_memcpy(input.handle(), Buffer_createRefConst(bytes, len))))
		return false;

	if(!Test_assert(t, "objBufStream", MemoryStream::fromBufferRegion(input, types, src, 0, len, &t->err)))
		return false;

	if(!Test_assert(t, "objPositionsStream",
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &positionsRef, &t->err)
	))
		return false;

	positions = RefPtr<c::MemoryStream>::adopt(positionsRef);

	if(!Test_assert(t, "objIndicesStream",
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &indicesRef, &t->err)
	))
		return false;

	indices = RefPtr<c::MemoryStream>::adopt(indicesRef);

	if(!Test_assert(t, "objTrianglesStream",
		MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &types.type, &trianglesRef, &t->err)
	))
		return false;

	triangles = RefPtr<c::MemoryStream>::adopt(trianglesRef);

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

static void expectRefusal(Test *t, const RefusalRow *row) {

	using namespace oxc;
	using oxc::Buffer;

	Buffer built(*t->alloc);
	const Bool hasBuilt = row->prefix != NULL;

	if(hasBuilt && !repeated(t, row->prefix, row->prefixTimes, row->fill, row->fillTimes, &built))
		return;

	const C8 *bytes = hasBuilt ? (const C8*) built.handle().ptr : row->input;
	const U64 length = hasBuilt ? Buffer_length(built.handle())
		: (row->input != NULL ? StringView(row->input).length() : 0);

	ListMaterial materials = {};
	MeshResult r = {};
	List<ListCharString> mtllibs(*t->alloc);

	t->err = Error_none();

	const Bool ok = row->obj ? readObjExBuf(t, bytes, length, t->alloc, &r, NULL, &mtllibs.handle())
		: readMtlBuf(t, bytes, length, t->alloc, &materials);

	const EGenericError errGeneric = t->err.genericError;
	const U32 errParamId = t->err.paramId;
	const U32 errSubId = t->err.errorSubId;

	t->err = Error_none();
	const Bool empty = !materials.length && !materials.ptr;
	Mtl_free(&materials, t->alloc);
	MeshResult_free(t, &r);

	Test_assert(t, row->name, !ok && empty && errGeneric == row->genericError &&
		errParamId == row->paramId && errSubId == row->errorSubId
	);
}

extern "C" void Test_mtlRead(Test *t) {

	using namespace oxc;
	using oxc::Buffer;
	using oxc::MemoryStream;

	Test_setModule(t, "MTL/read");

	static const F32 redWords[12] = {1.0f, 0.5f, 0.25f, 0.1f, 0.1f, 0.1f, 0, 0, 0, 96.5f, 1.45f, 0.5f};
	static const F32 blueWords[12] = {0, 0, 1, 1, 1, 1, 0, 0, 0, 32.0f, 1.0f, 1.0f};

	ListMaterial materials = {};

	if(Test_assert(t, "cubeRead", readMtlBuf(t, cubeMtl, sizeof(cubeMtl) - 1, t->alloc, &materials))) {

		Test_assert(t, "red", materials.length == 2 &&
			StringView(materials.ptr[0].name) == "red" &&
			materialMatches(materials.ptr[0], redWords) &&
			materials.ptr[0].illum == 2 &&
			StringView(materials.ptr[0].mapKd) == "red_dirt.png"
		);

		Test_assert(t, "blue", materials.length == 2 &&
			StringView(materials.ptr[1].name) == "blue" &&
			materialMatches(materials.ptr[1], blueWords) &&
			materials.ptr[1].illum == 1 && !materials.ptr[1].hasKe &&
			materials.ptr[1].mapKd.ptr == NULL
		);
	}

	Mtl_free(&materials, t->alloc);

	ListMaterial crlf = {};
	ListMaterial lf = {};
	const Bool crlfRead = readMtlBuf(t, crlfMtl, sizeof(crlfMtl) - 1, t->alloc, &crlf);
	const Bool lfRead = readMtlBuf(t, lfMtl, sizeof(lfMtl) - 1, t->alloc, &lf);
	Bool same = crlfRead && lfRead && crlf.length == lf.length && crlf.length == 2;
	t->err = Error_none();

	for(U64 i = 0; same && i < lf.length; ++i)
		same = same && StringView(crlf.ptr[i].name) == lf.ptr[i].name &&
			Buffer_eq(
				Buffer_createRefConst(crlf.ptr[i].kd, sizeof(crlf.ptr[i].kd)),
				Buffer_createRefConst(lf.ptr[i].kd, sizeof(lf.ptr[i].kd))
			);

	Test_assert(t, "crlfSame", same);
	Mtl_free(&crlf, t->alloc);
	Mtl_free(&lf, t->alloc);

	static const C8 spacesMtl[] = "newmtl my material\n";
	ListMaterial spaces = {};
	ListMaterial empty = {};
	const Bool spacesRead = readMtlBuf(t, spacesMtl, sizeof(spacesMtl) - 1, t->alloc, &spaces);
	const Bool emptyRead = readMtlBuf(t, "", 0, t->alloc, &empty);
	t->err = Error_none();
	Test_assert(t, "spacesName", spacesRead && spaces.length == 1 &&
		StringView(spaces.ptr[0].name) == "my material"
	);

	Test_assert(t, "emptyCount", emptyRead && empty.length == 0);
	Mtl_free(&spaces, t->alloc);
	Mtl_free(&empty, t->alloc);

	for(U64 i = 0; i < sizeof(mapRows) / sizeof(mapRows[0]); ++i) {

		const StringView input(mapRows[i].input);
		ListMaterial mapped = {};
		const Bool ok = readMtlBuf(t, input.data(), input.length(), t->alloc, &mapped);

		t->err = Error_none();
		Test_assert(t, mapRows[i].path, ok && mapped.length == 1 &&
			StringView(mapped.ptr[0].*mapRows[i].field) == mapRows[i].path
		);

		Mtl_free(&mapped, t->alloc);
	}

	for(U64 i = 0; i < sizeof(refusalRows) / sizeof(refusalRows[0]); ++i)
		if(!refusalRows[i].obj)
			expectRefusal(t, &refusalRows[i]);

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

	Mtl_free(&pushed, &failAlloc);

	//The argument guards, and that a refusal leaves out and off untouched.

	Buffer guardInput(*t->alloc);
	MemoryStreamType guardTypes(t->alloc);
	MemoryStream guardStream;
	StreamRef *guardRef = NULL;
	static const C8 guardMtl[] = "#c\nKd 1 2 3\n";

	if (
		Test_assert(t, "guardBuf", guardInput.createUninitializedBytes(sizeof(guardMtl) - 1, &t->err)) &&
		Test_assert(t, "guardCopy", Buffer_memcpy(
			guardInput.handle(), Buffer_createRefConst(guardMtl, sizeof(guardMtl) - 1)
		)) &&
		Test_assert(t, "guardStream", MemoryStream::fromBufferRegion(
			guardInput, guardTypes, guardStream, 0, sizeof(guardMtl) - 1, &t->err
		))
	)
		guardRef = (StreamRef*) guardStream.handle();

	if(guardRef) {

		Error err = Error_none();
		ListMaterial guardOut = {};
		U64 off = 0;

		Test_assert(
			t, "nullStreamRefused",
			!Mtl_read(NULL, &off, &guardOut, t->alloc, &err) &&
			err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
		);

		err = Error_none();
		Test_assert(
			t, "nullOffRefused",
			!Mtl_read(guardRef, NULL, &guardOut, t->alloc, &err) &&
			err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
		);

		err = Error_none();
		Test_assert(
			t, "nullOutRefused",
			!Mtl_read(guardRef, &off, NULL, t->alloc, &err) &&
			err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
		);

		//A refusal past the guards leaves off and out exactly as they were.

		err = Error_none();
		off = 3;
		Test_assert(
			t, "refusalLeavesOffAndOut",
			!Mtl_read(guardRef, &off, &guardOut, t->alloc, &err) &&
			err.genericError == EGenericError_InvalidParameter && err.paramId == 0 && err.errorSubId == 10 &&
			off == 3 && !guardOut.length && !guardOut.ptr
		);

		//A non-empty out is refused before anything is read, and the list keeps what it holds.

		static const C8 oneMtl[] = "newmtl a\n";
		Buffer oneInput(*t->alloc);
		MemoryStream oneStream;

		if (
			Test_assert(t, "oneBuf", oneInput.createUninitializedBytes(sizeof(oneMtl) - 1, &t->err)) &&
			Test_assert(t, "oneCopy", Buffer_memcpy(
				oneInput.handle(), Buffer_createRefConst(oneMtl, sizeof(oneMtl) - 1)
			)) &&
			Test_assert(t, "oneStreamCreate", MemoryStream::fromBufferRegion(
				oneInput, guardTypes, oneStream, 0, sizeof(oneMtl) - 1, &t->err
			))
		) {

			err = Error_none();
			ListMaterial one = {};
			U64 oneOff = 0;
			const Bool oneOk = Mtl_read((StreamRef*) oneStream.handle(), &oneOff, &one, t->alloc, &err);

			err = Error_none();
			const Bool secondRefused = !Mtl_read((StreamRef*) oneStream.handle(), &oneOff, &one, t->alloc, &err) &&
				err.genericError == EGenericError_InvalidOperation && !err.paramId && !err.errorSubId;

			Test_assert(
				t, "nonEmptyOutRefused",
				oneOk && secondRefused &&
				one.length == 1 && StringView(one.ptr[0].name) == "a"
			);

			Mtl_free(&one, t->alloc);
		}
	}
}

extern "C" void Test_mtlResolve(Test *t) {

	using namespace oxc;

	Test_setModule(t, "MTL/resolve");

	ListMaterial materials = {};
	List<ListCharString> names(*t->alloc);
	List<ListU32> indices(*t->alloc);

	if(Test_assert(t, "dupRead", readMtlBuf(t, dupMtl, sizeof(dupMtl) - 1, t->alloc, &materials))) {

		static const C8 *const asked[3] = { "a", "missing", "b" };
		static const U32 answer[3] = { 3, U32_MAX, 1 };

		Bool pushed = true;

		for(U64 i = 0; i < 3; ++i)
			pushed = pushed && names.pushBack(StringView(asked[i]).handle(), &t->err);

		if(Test_assert(t, "resolve", pushed && Mtl_resolveIndices(
			&materials, &names.handle(), &indices.handle(), t->alloc, &t->err
		)))
			Test_assert(t, "resolveIndices", indices.size() == 3 &&
				indices[0] == answer[0] && indices[1] == answer[1] && indices[2] == answer[2]
			);
	}

	Mtl_free(&materials, t->alloc);

	//The argument guards of the resolver.

	Error err = Error_none();
	List<ListU32> guardOut(*t->alloc);

	Test_assert(
		t, "resolveNullMaterials",
		!Mtl_resolveIndices(NULL, &names.handle(), &guardOut.handle(), t->alloc, &err) &&
		err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
	);

	err = Error_none();
	Test_assert(
		t, "resolveNullNames",
		!Mtl_resolveIndices(&materials, NULL, &guardOut.handle(), t->alloc, &err) &&
		err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
	);

	err = Error_none();
	Test_assert(
		t, "resolveNullOut",
		!Mtl_resolveIndices(&materials, &names.handle(), NULL, t->alloc, &err) &&
		err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
	);

	//A non-empty out is refused before anything is written, and the list keeps what it holds.

	err = Error_none();
	const Bool guardPush = guardOut.pushBack(7, &t->err);
	t->err = Error_none();

	Test_assert(
		t, "resolveNonEmptyOutRefused",
		guardPush &&
		!Mtl_resolveIndices(&materials, &names.handle(), &guardOut.handle(), t->alloc, &err) &&
		err.genericError == EGenericError_InvalidOperation && !err.paramId && !err.errorSubId &&
		guardOut.size() == 1 && guardOut[0] == 7
	);
}

extern "C" void Test_objReadEx(Test *t) {

	using namespace oxc;

	Test_setModule(t, "OBJ/readEx");

	MeshResult r = {};
	List<ListCharString> names(*t->alloc);
	List<ListCharString> mtllibs(*t->alloc);

	if(Test_assert(t, "roundTrip", readObjExBuf(
		t, cubeObj, sizeof(cubeObj) - 1, t->alloc, &r, &names.handle(), &mtllibs.handle()
	))) {

		static const C8 *const order[6] = { "front", "back", "right", "left", "top", "bottom" };
		Bool namesOk = names.handle().length == 6;
		Bool wordsOk = r.info.vertexCount == 8 && r.info.indexCount == 36 && r.info.materialCount == 6;

		for(U64 i = 0; i < 6; ++i)
			namesOk = namesOk && StringView(names.handle().ptr[i]) == order[i];

		for(U32 i = 0; i < 12; ++i)
			wordsOk = wordsOk && MeshTriangle_material(MeshResult_word(&r, i)) == i / 2;

		Test_assert(t, "nameOrder", namesOk);
		Test_assert(t, "countsAndWords", wordsOk);
	}

	static const C8 mtllibObj[] = "mtllib cube.mtl extra.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
	MeshResult libs = {};
	List<ListCharString> libNames(*t->alloc);

	if(Test_assert(t, "mtllibRead", readObjExBuf(
		t, mtllibObj, sizeof(mtllibObj) - 1, t->alloc, &libs, NULL, &libNames.handle()
	)))
		Test_assert(t, "mtllibNames", libNames.handle().length == 2 &&
			StringView(libNames.handle().ptr[0]) == "cube.mtl" &&
			StringView(libNames.handle().ptr[1]) == "extra.mtl"
		);

	static const C8 mtllibInnerDotObj[] = "mtllib a..b.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
	MeshResult mtllibInnerDot = {};
	List<ListCharString> mtllibInnerDots(*t->alloc);

	if(Test_assert(t, "mtllibInnerDotRead", readObjExBuf(
		t, mtllibInnerDotObj, sizeof(mtllibInnerDotObj) - 1, t->alloc, &mtllibInnerDot, NULL, &mtllibInnerDots.handle()
	)))
		Test_assert(t, "mtllibInnerDotName", mtllibInnerDots.handle().length == 1 &&
			StringView(mtllibInnerDots.handle().ptr[0]) == "a..b.mtl"
		);

	MeshResult_free(t, &mtllibInnerDot);

	static const C8 dotDotObj[] = "mtllib ../shared/x.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
	Error err = Error_none();
	MeshResult plain = Test_meshRead(t, Obj_read, dotDotObj, sizeof(dotDotObj) - 1, EMeshFlags_None, false, true, &err);

	if(Test_assert(t, "plainObjRead", plain.ok))
		Test_assert(t, "plainObjReadGeometry", plain.info.vertexCount == 3 && plain.info.indexCount == 3);

	for(U64 i = 0; i < sizeof(refusalRows) / sizeof(refusalRows[0]); ++i)
		if(refusalRows[i].obj)
			expectRefusal(t, &refusalRows[i]);

	static const C8 failMtllibObj[] = "mtllib a.mtl\n";
	ObjFailAllocator mtllibFailState = { .alloc = t->alloc, .failAt = 7 };
	const Allocator mtllibFailAlloc = { .ptr = &mtllibFailState, .alloc = ObjFail_alloc, .free = ObjFail_free };
	List<ListCharString> failLibs(*t->alloc);
	MeshResult failResult = {};
	const Bool mtllibPushOk = readObjExBuf(
		t, failMtllibObj, sizeof(failMtllibObj) - 1, &mtllibFailAlloc, &failResult, NULL, &failLibs.handle()
	);

	const EGenericError mtllibPushErr = t->err.genericError;
	t->err = Error_none();

	Test_assert(t, "mtllibPushFail", !mtllibPushOk && mtllibPushErr == EGenericError_OutOfMemory &&
		mtllibFailState.calls == 7 && mtllibFailState.live == 0 && failLibs.handle().length == 0
	);

	static const C8 failUsemtlObj[] = "usemtl a\n";
	ObjFailAllocator nameFailState = { .alloc = t->alloc, .failAt = 9 };
	const Allocator nameFailAlloc = { .ptr = &nameFailState, .alloc = ObjFail_alloc, .free = ObjFail_free };
	List<ListCharString> failNames(*t->alloc);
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
