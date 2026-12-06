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

//formats/oiSB/test/test_oiSB_equals_print.cpp

#include "types/container/string.hpp"

//sb_file.h reaches vec4.h, whose SSE include pulls <stdlib.h> in through mm_malloc.h; pulled for
// the first time inside a namespace it lands the C library declarations in the namespace
#include <stdlib.h>

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the
// wrapper, which already pulled the string C headers in there.

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/oiSB/sb_file.h"
	#include "types/container/list_basic_types.h"
	#include "types/container/test/basic_alloc.h"
}}

using namespace oxc::c;

//Live allocation counter for the freeUnderlying test: it wraps the basic allocator so the run
// stays balanced for the suite's leak gate while the test counts what freeUnderlying returned
typedef struct SbLiveCount {
	I64 live;
} SbLiveCount;

//Builds a file holding a single root scalar variable, optionally carrying a multi dimensional array.
//bufferSize is generous so the array always fits; equals only compares it across files that share it.
static Bool sbBuildVar(Test *t, SBFile *sb, const C8 *name, ESBType type, const U32 *dims, U64 dimCount) {

	if (!SBFile_create(ESBSettingsFlags_None, 512, t->alloc, sb, &t->err))
		return false;

	CharString str = CharString_createRefCStrConst(name);
	ListU32 arrays = {};
	ListU32 *arraysPtr = NULL;

	if (dims && dimCount > 0) {
		if (!ListU32_createRefConst(dims, dimCount, &arrays, &t->err))
			return false;

		arraysPtr = &arrays;
	}

	return SBFile_addVariableAsType(sb, &str, 0, U16_MAX, type, ESBVarFlag_None, arraysPtr, t->alloc, &t->err);
}

//Adds one root scalar variable to a file that was created already.
static Bool sbAddRootVar(Test *t, SBFile *sb, const C8 *name, U32 offset) {

	CharString str = CharString_createRefCStrConst(name);

	return SBFile_addVariableAsType(sb, &str, offset, U16_MAX, ESBType_F32,
		ESBVarFlag_None, NULL, t->alloc, &t->err
	);
}

//SBFile_equals: the hash is only a prefilter, the layout decides equality.
extern "C" void Test_SBFileEqualsEdges(Test *t) {

	Test_setModule(t, "SBFile equals: hash prefilters, layout decides");

	//NULL equals NULL and nothing else

	SBFile sb = {};
	Test_assert(t, "create", SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &sb, &t->err));
	Test_assert(t, "NULL equals NULL", SBFile_equals(NULL, NULL));
	Test_assert(t, "NULL vs file", !SBFile_equals(NULL, &sb));
	Test_assert(t, "file vs NULL", !SBFile_equals(&sb, NULL));
	Test_assert(t, "same instance", SBFile_equals(&sb, &sb));
	SBFile_free(&sb, t->alloc);

	//Two empty files with the same settings are equal

	SBFile a = {};
	SBFile b = {};
	Test_assert(t, "create A", SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &a, &t->err));
	Test_assert(t, "create B", SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &b, &t->err));
	Test_assert(t, "empty files equal", SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Identical built twice are equal

	Test_assert(t, "build A", sbBuildVar(t, &a, "v", ESBType_F32, NULL, 0));
	Test_assert(t, "build B", sbBuildVar(t, &b, "v", ESBType_F32, NULL, 0));
	Test_assert(t, "identical equal", SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//A different hash prefilters to not equal, before any layout is read

	Test_assert(t, "build A type", sbBuildVar(t, &a, "v", ESBType_F32, NULL, 0));
	Test_assert(t, "build B type", sbBuildVar(t, &b, "v", ESBType_I32, NULL, 0));
	Test_assert(t, "differ in type, hash prefilters", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Same hash, differ in name: the names loop decides, not the hash

	Test_assert(t, "build A name", sbBuildVar(t, &a, "va", ESBType_F32, NULL, 0));
	Test_assert(t, "build B name", sbBuildVar(t, &b, "vb", ESBType_F32, NULL, 0));
	b.hash = a.hash;
	Test_assert(t, "same hash differ in name", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Same hash, only a later name differs: the names loop walks every entry

	Test_assert(t, "create LA", SBFile_create(ESBSettingsFlags_None, 64, t->alloc, &a, &t->err));
	Test_assert(t, "create LB", SBFile_create(ESBSettingsFlags_None, 64, t->alloc, &b, &t->err));

	Bool later =
		sbAddRootVar(t, &a, "v0", 0) &&
		sbAddRootVar(t, &a, "v1", 4) &&
		sbAddRootVar(t, &b, "v0", 0) &&
		sbAddRootVar(t, &b, "vX", 4);

	Test_assert(t, "later names built", later);
	b.hash = a.hash;
	Test_assert(t, "same hash later name differs", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Same hash, differ in array shape: the arrays loop decides

	U32 dimsA[2] = { 2, 3 };
	U32 dimsB[2] = { 2, 4 };
	Test_assert(t, "build A arr", sbBuildVar(t, &a, "m", ESBType_F32, dimsA, 2));
	Test_assert(t, "build B arr", sbBuildVar(t, &b, "m", ESBType_F32, dimsB, 2));
	b.hash = a.hash;
	Test_assert(t, "same hash differ in array", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Same hash, the array dims are in a different order: still not equal

	U32 dimsC[2] = { 2, 3 };
	U32 dimsD[2] = { 3, 2 };
	Test_assert(t, "build A order", sbBuildVar(t, &a, "m", ESBType_F32, dimsC, 2));
	Test_assert(t, "build B order", sbBuildVar(t, &b, "m", ESBType_F32, dimsD, 2));
	b.hash = a.hash;
	Test_assert(t, "same hash differ in array order", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Same hash, differ in struct stride: the struct bytes decide

	CharString sName = CharString_createRefCStrConst("S");
	SBStruct structA = { .stride = 16 };
	SBStruct structB = { .stride = 32 };
	Test_assert(t, "create SA", SBFile_create(ESBSettingsFlags_None, 64, t->alloc, &a, &t->err));
	Test_assert(t, "create SB", SBFile_create(ESBSettingsFlags_None, 64, t->alloc, &b, &t->err));
	Test_assert(t, "add struct A", SBFile_addStruct(&a, &sName, structA, t->alloc, &t->err));
	Test_assert(t, "add struct B", SBFile_addStruct(&b, &sName, structB, t->alloc, &t->err));
	b.hash = a.hash;
	Test_assert(t, "same hash differ in struct", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Same hash, differ in a settings flag: the flags compare decides

	Test_assert(t, "create FA", SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &a, &t->err));
	Test_assert(t, "create FB", SBFile_create(ESBSettingsFlags_IsTightlyPacked, 16, t->alloc, &b, &t->err));
	b.hash = a.hash;
	Test_assert(t, "same hash differ in flags", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Same hash, differ in bufferSize: the bufferSize compare decides

	Test_assert(t, "create BA", SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &a, &t->err));
	Test_assert(t, "create BB", SBFile_create(ESBSettingsFlags_None, 32, t->alloc, &b, &t->err));
	b.hash = a.hash;
	Test_assert(t, "same hash differ in bufferSize", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//HideMagicNumber is the only ignored flag

	Test_assert(t, "create HA", SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &a, &t->err));
	Test_assert(t, "create HB", SBFile_create(ESBSettingsFlags_HideMagicNumber, 16, t->alloc, &b, &t->err));
	Test_assert(t, "HideMagicNumber ignored", SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);

	//Same hash, differ in a variable's bytes: the vars compare decides

	Test_assert(t, "build MA", sbBuildVar(t, &a, "v", ESBType_F32, NULL, 0));
	Test_assert(t, "build MB", sbBuildVar(t, &b, "v", ESBType_I32, NULL, 0));
	b.hash = a.hash;
	Test_assert(t, "same hash different layout", !SBFile_equals(&a, &b));
	SBFile_free(&a, t->alloc);
	SBFile_free(&b, t->alloc);
}

//The counting allocator callbacks travel to the C allocator struct, so they keep C linkage.
extern "C" {

static Bool sbCountAlloc(void *ctx, U64 length, Buffer *output, Error *e_rr) {

	Bool ok = BasicAllocator_instance.alloc(BasicAllocator_instance.ptr, length, output, e_rr);

	if (ok)
		((SbLiveCount *) ctx)->live++;

	return ok;
}

static void sbCountFree(void *ctx, Buffer buf) {

	BasicAllocator_instance.free(BasicAllocator_instance.ptr, buf);
	((SbLiveCount *) ctx)->live--;
}

}

//ListSBFile_freeUnderlying: frees every file in the list and then the list itself.
extern "C" void Test_ListSBFileFreeUnderlying(Test *t) {

	Test_setModule(t, "ListSBFile freeUnderlying: frees every file and the list");

	SbLiveCount count = {};
	Allocator alloc = { .ptr = &count, .alloc = sbCountAlloc, .free = sbCountFree };

	//A NULL list is a no-op

	ListSBFile_freeUnderlying(NULL, &alloc);
	Test_assert(t, "NULL list no-op", count.live == 0);

	//An empty list frees without touching the heap

	ListSBFile empty = {};
	Test_assert(t, "empty list create", ListSBFile_create(0, &alloc, &empty, &t->err));
	ListSBFile_freeUnderlying(&empty, &alloc);
	Test_assert(t, "empty list nothing live", count.live == 0);

	//Three files, each with a variable, all freed with the list

	ListSBFile files = {};
	Test_assert(t, "list create", ListSBFile_create(3, &alloc, &files, &t->err));

	Bool built = files.length == 3;

	for (U64 i = 0; built && i < 3; ++i) {
		built = SBFile_create(ESBSettingsFlags_None, 16, &alloc, &files.ptrNonConst[i], &t->err);

		if (built) {
			CharString name = CharString_createRefCStrConst("v");
			built = SBFile_addVariableAsType(
				&files.ptrNonConst[i], &name, 0, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, &alloc, &t->err
			);
		}
	}

	Test_assert(t, "three files built", built);
	Test_assert(t, "live before free", count.live > 0);

	ListSBFile_freeUnderlying(&files, &alloc);
	Test_assert(t, "freeUnderlying nothing live", count.live == 0);
}
