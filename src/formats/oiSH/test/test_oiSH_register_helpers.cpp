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

//formats/oiSH/test/test_oiSH_register_helpers.cpp

#include "formats/oiSH.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the
// wrapper, which already pulled the sh headers this file tests against in there

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/allocator.h"
	#include "types/base/string_read_helper.h"
	#include "types/container/buffer.h"
	#include "types/container/list_basic_types.h"
}}

using namespace oxc::c;

//The shared test header keeps compound literals in its helpers and stays C only, so the one
// helper this file needs from it is defined here instead (its body is plain assignments).

static GfxBindings makeDualBinding(U32 set, U32 spirvBinding, U32 dxilBinding) {

	GfxBindings b = GfxBindings_dummy();
	b.arr[EGfxBinaryType_SPIRV].space = set;
	b.arr[EGfxBinaryType_SPIRV].binding = spirvBinding;
	b.arr[EGfxBinaryType_DXIL].space = set;
	b.arr[EGfxBinaryType_DXIL].binding = dxilBinding;
	return b;
}

//An allocator that always fails, used to prove SHRegisterRuntime_createCopy propagates allocation errors
// The callbacks are stored in the C Allocator struct, so they carry C language linkage

extern "C" {

static Bool registerHelpersFailingAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	(void) allocator;
	(void) length;
	(void) output;

	retError(clean, Error_outOfMemory(0, "registerHelpersFailingAlloc() simulates OOM"));

clean:
	return s_uccess;
}

static void registerHelpersFailingFree(void *allocator, Buffer buf) {
	(void) allocator;
	(void) buf;
}

}

//A sampler register with one SPIRV binding, a reference name and no arrays or shader buffer

static inline SHRegisterRuntime makeSamplerRegisterRuntime(void) {

	SHRegisterRuntime reg = { };

	reg.reg.bindings = GfxBindings_dummy();
	reg.reg.bindings.arr[EGfxBinaryType_SPIRV].space = 0;
	reg.reg.bindings.arr[EGfxBinaryType_SPIRV].binding = 0;
	reg.reg.registerType = EGfxRegisterType_Sampler;
	reg.reg.isUsedFlag = 0x1;
	reg.name = CharString_createRefCStrConst("mySampler");
	reg.hash = 0x1234567890ABCDEFull;
	reg.nameHash = 0x1122334455667788ull;

	return reg;
}

//A small shader buffer holding one F32 variable "time", used for the shader buffer equality rows

static SBFile makeRegisterHelpersTimeSBFile(Test *t) {

	SBFile sb = { };

	if(!SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &sb, &t->err)) {

		Test_assert(t, "makeRegisterHelpersTimeSBFile: create", false);
		return SBFile{ };
	}

	CharString name = CharString_createRefCStrConst("time");

	if(!SBFile_addVariableAsType(&sb, &name, 0, U16_MAX, ESBType_F32, ESBVarFlag_None, NULL, t->alloc, &t->err)) {

		Test_assert(t, "makeRegisterHelpersTimeSBFile: addVar", false);
		SBFile_free(&sb, t->alloc);
		return SBFile{ };
	}

	return sb;
}

extern "C" void Test_SHRegister_arrayCount(Test *t) {

	Test_setModule(t, "SHRegister_arrayCount: flattened descriptor counts");

	//One row per distinct case: the zero-iteration path, a zero dim, the products, the exact fits and the
	// saturate, including the row that sits exactly on the overflow guard boundary

	//A NULL list never enters the loop, so it flattens to one
	Test_assert(t, "NULL list is one", SHRegister_arrayCount(NULL) == 1);

	ListU32 empty = { };

	//An empty list takes the same zero-iteration path as NULL and also flattens to one
	Test_assert(t, "empty list is one", SHRegister_arrayCount(&empty) == 1);

	ListU32 dims = { };

	static const U32 four[] = { 4 };

	//A single dim is the product itself
	Test_assert(t, "dims ref [4]", ListU32_createRefConst(four, 1, &dims, &t->err));
	Test_assert(t, "[4] single dim is four", SHRegister_arrayCount(&dims) == 4);

	static const U32 twoThree[] = { 2, 3 };
	dims = ListU32{ };

	//Two dims multiply into their product
	Test_assert(t, "dims ref [2,3]", ListU32_createRefConst(twoThree, 2, &dims, &t->err));
	Test_assert(t, "[2,3] product is six", SHRegister_arrayCount(&dims) == 6);

	static const U32 twoZeroThree[] = { 2, 0, 3 };
	dims = ListU32{ };

	//Any zero dim zeroes the count, whatever follows it
	Test_assert(t, "dims ref [2,0,3]", ListU32_createRefConst(twoZeroThree, 3, &dims, &t->err));
	Test_assert(t, "[2,0,3] any zero dim is zero", SHRegister_arrayCount(&dims) == 0);

	static const U32 halfBit[] = { (U32) 1 << 31, (U32) 1 << 31, 2 };
	dims = ListU32{ };

	//2^31 * 2^31 * 2 = 2^63 is half of U64 exactly, the guard must not saturate here
	Test_assert(t, "dims ref [2^31,2^31,2]", ListU32_createRefConst(halfBit, 3, &dims, &t->err));
	Test_assert(t, "[2^31,2^31,2] exact fit 2^63", SHRegister_arrayCount(&dims) == (U64) 1 << 63);

	static const U32 umaxTwice[] = { U32_MAX, U32_MAX };
	dims = ListU32{ };

	//U32_MAX squared is the largest product that still fits, no saturation
	Test_assert(t, "dims ref [U32_MAX,U32_MAX]", ListU32_createRefConst(umaxTwice, 2, &dims, &t->err));
	Test_assert(t, "[U32_MAX,U32_MAX] largest exact fit", SHRegister_arrayCount(&dims) == (U64) U32_MAX * U32_MAX);

	static const U32 umaxTwiceTwo[] = { U32_MAX, U32_MAX, 2 };
	dims = ListU32{ };

	//One factor past the largest fit overflows far beyond the guard and saturates
	Test_assert(t, "dims ref [U32_MAX,U32_MAX,2]", ListU32_createRefConst(umaxTwiceTwo, 3, &dims, &t->err));
	Test_assert(t, "[U32_MAX,U32_MAX,2] overflows to U64_MAX", SHRegister_arrayCount(&dims) == U64_MAX);

	static const U32 pow65536[] = { 65536, 65536, 65536, 65536 };
	dims = ListU32{ };

	//65536^4 = 2^64 sits exactly one past U64_MAX / dim, the guard boundary that saturates
	Test_assert(t, "dims ref [65536^4]", ListU32_createRefConst(pow65536, 4, &dims, &t->err));
	Test_assert(t, "[65536^4] exact boundary saturates", SHRegister_arrayCount(&dims) == U64_MAX);
}

extern "C" void Test_SHRegister_isPresentIn(Test *t) {

	Test_setModule(t, "SHRegister_isPresentIn: binding and push constant presence");

	//One row per branch: the NULL/type guard, the dummy-binding absence, a set binding per type and the
	// push constant used-flag path (SPIRV) versus the binding fallback (everything else)
	Test_assert(t, "NULL register", !SHRegister_isPresentIn(NULL, EGfxBinaryType_SPIRV));

	SHRegister reg = { };
	reg.registerType = EGfxRegisterType_Sampler;
	reg.bindings = GfxBindings_dummy();

	Test_assert(t, "no bindings", !SHRegister_isPresentIn(&reg, EGfxBinaryType_SPIRV));
	Test_assert(t, "type Count refused", !SHRegister_isPresentIn(&reg, EGfxBinaryType_Count));

	reg.bindings = makeDualBinding(0, 0, 2);
	Test_assert(t, "both bindings SPIRV", SHRegister_isPresentIn(&reg, EGfxBinaryType_SPIRV));
	Test_assert(t, "both bindings DXIL", SHRegister_isPresentIn(&reg, EGfxBinaryType_DXIL));

	reg.bindings = GfxBindings_dummy();
	reg.bindings.arr[EGfxBinaryType_SPIRV].space = 0;
	reg.bindings.arr[EGfxBinaryType_SPIRV].binding = 0;
	Test_assert(t, "SPIRV only", SHRegister_isPresentIn(&reg, EGfxBinaryType_SPIRV));
	Test_assert(t, "SPIRV only leaves DXIL absent", !SHRegister_isPresentIn(&reg, EGfxBinaryType_DXIL));

	//One half of the binding alone marks presence: the other half stays U32_MAX
	reg.bindings = GfxBindings_dummy();
	reg.bindings.arr[EGfxBinaryType_SPIRV].binding = 0;
	Test_assert(t, "SPIRV binding set, space U32_MAX", SHRegister_isPresentIn(&reg, EGfxBinaryType_SPIRV));

	reg.bindings = GfxBindings_dummy();
	reg.bindings.arr[EGfxBinaryType_SPIRV].space = 0;
	Test_assert(t, "SPIRV space set, binding U32_MAX", SHRegister_isPresentIn(&reg, EGfxBinaryType_SPIRV));

	reg.bindings = GfxBindings_dummy();
	reg.bindings.arr[EGfxBinaryType_DXIL].space = 1;
	reg.bindings.arr[EGfxBinaryType_DXIL].binding = 0;
	Test_assert(t, "DXIL only", SHRegister_isPresentIn(&reg, EGfxBinaryType_DXIL));
	Test_assert(t, "DXIL only leaves SPIRV absent", !SHRegister_isPresentIn(&reg, EGfxBinaryType_SPIRV));

	//Push constants read the used flag for SPIRV and the bindings otherwise
	reg = SHRegister{ };
	reg.registerType = EGfxRegisterType_PushConstants;
	reg.isUsedFlag = 0x1;
	reg.bindings = GfxBindings_dummy();

	Test_assert(t, "push constants used", SHRegister_isPresentIn(&reg, EGfxBinaryType_SPIRV));

	reg.isUsedFlag = 0x0;
	Test_assert(t, "push constants unused", !SHRegister_isPresentIn(&reg, EGfxBinaryType_SPIRV));

	reg.isUsedFlag = 0x1;
	reg.bindings = makeDualBinding(0, 0, 2);
	Test_assert(t, "push constants DXIL binding", SHRegister_isPresentIn(&reg, EGfxBinaryType_DXIL));
}

extern "C" void Test_SHRegisterRuntime_equals(Test *t) {

	Test_setModule(t, "SHRegisterRuntime_equals: per field identity with the hash prefilter forced equal");

	SHRegisterRuntime base = makeSamplerRegisterRuntime();

	//Self and identical copies
	Test_assert(t, "self", SHRegisterRuntime_equals(&base, &base));

	SHRegisterRuntime same = base;
	Test_assert(t, "identical copy", SHRegisterRuntime_equals(&base, &same));

	//Name content
	SHRegisterRuntime otherName = base;
	otherName.name = CharString_createRefCStrConst("otherSampler");
	otherName.hash = base.hash;
	Test_assert(t, "different name", !SHRegisterRuntime_equals(&base, &otherName));

	//Register bytes
	SHRegisterRuntime diffBinding = base;
	diffBinding.reg.bindings.arr[EGfxBinaryType_SPIRV].binding = 1;
	diffBinding.hash = base.hash;
	Test_assert(t, "different binding", !SHRegisterRuntime_equals(&base, &diffBinding));

	SHRegisterRuntime diffType = base;
	diffType.reg.registerType = EGfxRegisterType_SamplerComparisonState;
	diffType.hash = base.hash;
	Test_assert(t, "different register type", !SHRegisterRuntime_equals(&base, &diffType));

	SHRegisterRuntime diffUsed = base;
	diffUsed.reg.isUsedFlag ^= 1;
	diffUsed.hash = base.hash;
	Test_assert(t, "different used flag", !SHRegisterRuntime_equals(&base, &diffUsed));

	SHRegisterRuntime diffDim = base;
	diffDim.reg.arrayDimOrId = 7;
	diffDim.hash = base.hash;
	Test_assert(t, "different array dim", !SHRegisterRuntime_equals(&base, &diffDim));

	SHRegisterRuntime diffTexture = base;
	diffTexture.reg.texture = GfxTextureFormat{
		.primitive = EGfxTexturePrimitive_Float,
		.formatId = ETextureFormatId_RGBA8
	};
	diffTexture.hash = base.hash;
	Test_assert(t, "different texture format", !SHRegisterRuntime_equals(&base, &diffTexture));

	SHRegisterRuntime diffNameId = base;
	diffNameId.reg.nameId = 3;
	diffNameId.hash = base.hash;
	Test_assert(t, "different name id", !SHRegisterRuntime_equals(&base, &diffNameId));

	//Arrays compare by content, not by storage
	static const U32 dimOne[] = { 1 };
	static const U32 dimTwo[] = { 2 };
	static const U32 dimOneTwo[] = { 1, 1 };
	static const U32 dimOneAgain[] = { 1 };

	SHRegisterRuntime a = base;
	Test_assert(t, "arrays ref [1]", ListU32_createRefConst(dimOne, 1, &a.arrays, &t->err));

	SHRegisterRuntime diffArrays = a;
	diffArrays.arrays = ListU32{ };
	Test_assert(t, "arrays ref [2]", ListU32_createRefConst(dimTwo, 1, &diffArrays.arrays, &t->err));
	diffArrays.hash = a.hash;
	Test_assert(t, "different array values", !SHRegisterRuntime_equals(&a, &diffArrays));

	SHRegisterRuntime diffArraysLen = a;
	diffArraysLen.arrays = ListU32{ };
	Test_assert(t, "arrays ref [1,1]", ListU32_createRefConst(dimOneTwo, 2, &diffArraysLen.arrays, &t->err));
	diffArraysLen.hash = a.hash;
	Test_assert(t, "different array lengths", !SHRegisterRuntime_equals(&a, &diffArraysLen));

	SHRegisterRuntime sameArrays = a;
	sameArrays.arrays = ListU32{ };
	Test_assert(t, "arrays ref [1] again", ListU32_createRefConst(dimOneAgain, 1, &sameArrays.arrays, &t->err));
	sameArrays.hash = a.hash;
	Test_assert(t, "equal array values across storage", SHRegisterRuntime_equals(&a, &sameArrays));

	//Shader buffers: a filled file differs from a zeroed one, two equal files compare equal
	SHRegisterRuntime filled = base;
	filled.shaderBuffer = makeRegisterHelpersTimeSBFile(t);
	filled.hash = base.hash;
	Test_assert(t, "filled vs zero shader buffer", !SHRegisterRuntime_equals(&base, &filled));

	SHRegisterRuntime filledTwo = base;
	filledTwo.shaderBuffer = makeRegisterHelpersTimeSBFile(t);
	filledTwo.hash = filled.hash;
	Test_assert(t, "two equal shader buffers", SHRegisterRuntime_equals(&filled, &filledTwo));

	SBFile_free(&filled.shaderBuffer, t->alloc);
	SBFile_free(&filledTwo.shaderBuffer, t->alloc);

	//The hash prefilter refuses before any field comparison
	SHRegisterRuntime diffHash = base;
	diffHash.hash ^= 1;
	Test_assert(t, "different hash", !SHRegisterRuntime_equals(&base, &diffHash));

	//NULL sides
	Test_assert(t, "NULL a", !SHRegisterRuntime_equals(NULL, &base));
	Test_assert(t, "NULL b", !SHRegisterRuntime_equals(&base, NULL));

	//Note: SHRegisterRuntime_equals(NULL, NULL) returns true (a == b first). Deliberately not asserted:
	//the contract says at least one side must be non NULL, so the both NULL row is out of scope.
}

extern "C" void Test_SHRegisterRuntime_hash(Test *t) {

	Test_setModule(t, "SHRegisterRuntime_hash: deterministic hash and input validation");

	SHRegisterRuntime base = makeSamplerRegisterRuntime();

	static const U32 dims[] = { 2, 3 };
	ListU32 arrayRef = { };

	Test_assert(t, "array ref [2,3]", ListU32_createRefConst(dims, 2, &arrayRef, &t->err));

	//Determinism and success with a NULL Error
	U64 hash1 = 0, hash2 = 0, hashNoErr = 0, hashEmpty = 0, hashArrays = 0;

	Test_assert(t, "hash once", SHRegisterRuntime_hash(&base.reg, &base.name, NULL, NULL, &hash1, &t->err));
	Test_assert(t, "hash twice", SHRegisterRuntime_hash(&base.reg, &base.name, NULL, NULL, &hash2, &t->err));
	Test_assert(t, "deterministic", hash1 == hash2);

	Test_assert(t, "hash without e_rr", SHRegisterRuntime_hash(&base.reg, &base.name, NULL, NULL, &hashNoErr, NULL));
	Test_assert(t, "e_rr NULL gives the same value", hashNoErr == hash1);

	//NULL arrays and an empty list contribute identically
	ListU32 emptyArrays = { };

	Test_assert(t, "hash with empty arrays", SHRegisterRuntime_hash(
		&base.reg, &base.name, &emptyArrays, NULL, &hashEmpty, &t->err
	));

	Test_assert(t, "NULL arrays equals empty arrays", hashEmpty == hash1);

	Test_assert(t, "hash with arrays", SHRegisterRuntime_hash(&base.reg, &base.name, &arrayRef, NULL, &hashArrays, &t->err));
	Test_assert(t, "arrays change the hash", hashArrays != hash1);

	//The stored hash of an added sampler equals a direct hash of its stored parts
	ListSHRegisterRuntime list = { };
	CharString name = CharString_createRefCStrConst("mySampler");
	GfxBindings bindings = makeDualBinding(0, 0, 2);

	Test_assert(t, "add sampler", ListSHRegisterRuntime_addSampler(
		&list, 0x1, false, &name, &arrayRef, bindings, t->alloc, &t->err
	));

	U64 storedHash = list.ptr[0].hash;
	U64 directHash = 0;

	Test_assert(t, "direct hash of stored parts", SHRegisterRuntime_hash(
		&list.ptrNonConst[0].reg, &list.ptrNonConst[0].name, &list.ptrNonConst[0].arrays, NULL, &directHash, &t->err
	));

	Test_assert(t, "stored hash equals direct hash", directHash == storedHash);

	ListSHRegisterRuntime_freeUnderlying(&list, t->alloc);

	//registr NULL
	Error err = Error_none();
	U64 res = 0xDEADBEEFCAFEBABE;

	Test_assert(t, "registr NULL", !SHRegisterRuntime_hash(NULL, &base.name, NULL, NULL, &res, &err));
	Test_assert(t, "registr NULL error kind", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "registr NULL paramId", err.paramId == 0);
	Test_assert(t, "registr NULL res untouched", res == 0xDEADBEEFCAFEBABE);
	Test_assert(t, "registr NULL without e_rr", !SHRegisterRuntime_hash(NULL, &base.name, NULL, NULL, NULL, NULL));

	//name NULL
	err = Error_none();
	res = 0xDEADBEEFCAFEBABE;

	Test_assert(t, "name NULL", !SHRegisterRuntime_hash(&base.reg, NULL, NULL, NULL, &res, &err));
	Test_assert(t, "name NULL error kind", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "name NULL paramId", err.paramId == 1);
	Test_assert(t, "name NULL res untouched", res == 0xDEADBEEFCAFEBABE);
	Test_assert(t, "name NULL without e_rr", !SHRegisterRuntime_hash(&base.reg, NULL, NULL, NULL, NULL, NULL));

	//res NULL
	err = Error_none();

	Test_assert(t, "res NULL", !SHRegisterRuntime_hash(&base.reg, &base.name, NULL, NULL, NULL, &err));
	Test_assert(t, "res NULL error kind", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "res NULL paramId", err.paramId == 4);
	Test_assert(t, "res NULL without e_rr", !SHRegisterRuntime_hash(&base.reg, &base.name, NULL, NULL, NULL, NULL));

	//Name length above U32_MAX is refused before the buffer is read.
	//The exact fit (length == U32_MAX) is not constructible without a 4 GiB buffer, so it is not tested.
	static C8 shortName[4] = { 'a', 'b', 'c', 0 };
	CharString lyingName = {
		.ptr = shortName,
		.lenAndNullTerminated = (U64) U32_MAX + 1,
		.capacityAndRefInfo = U64_MAX
	};

	err = Error_none();
	res = 0xDEADBEEFCAFEBABE;

	Test_assert(t, "name length overflow", !SHRegisterRuntime_hash(&base.reg, &lyingName, NULL, NULL, &res, &err));
	Test_assert(t, "name overflow error kind", err.genericError == EGenericError_OutOfBounds);
	Test_assert(t, "name overflow id", err.paramValue0 == (U64) U32_MAX + 1);
	Test_assert(t, "name overflow res untouched", res == 0xDEADBEEFCAFEBABE);
	Test_assert(t, "name overflow without e_rr", !SHRegisterRuntime_hash(&base.reg, &lyingName, NULL, NULL, NULL, NULL));

	//Arrays length above U32_MAX is refused before the buffer is read.
	ListU32 lyingArrays = {
		.ptr = NULL,
		.length = (U64) U32_MAX + 1,
		.capacityAndRefInfo = U64_MAX
	};

	err = Error_none();
	res = 0xDEADBEEFCAFEBABE;

	Test_assert(t, "arrays length overflow", !SHRegisterRuntime_hash(&base.reg, &base.name, &lyingArrays, NULL, &res, &err));
	Test_assert(t, "arrays overflow error kind", err.genericError == EGenericError_OutOfBounds);
	Test_assert(t, "arrays overflow id", err.paramValue0 == (U64) U32_MAX + 1);
	Test_assert(t, "arrays overflow res untouched", res == 0xDEADBEEFCAFEBABE);
	Test_assert(t, "arrays overflow without e_rr", !SHRegisterRuntime_hash(
		&base.reg, &base.name, &lyingArrays, NULL, NULL, NULL
	));
}

extern "C" void Test_SHRegisterRuntime_createCopy(Test *t) {

	Test_setModule(t, "SHRegisterRuntime_createCopy: deep copy equal to the original");

	SHRegisterRuntime src = makeSamplerRegisterRuntime();

	static const U32 dims[] = { 2, 3 };
	ListU32 arrayRef = { };

	Test_assert(t, "array ref [2,3]", ListU32_createRefConst(dims, 2, &arrayRef, &t->err));

	src.arrays = arrayRef;
	src.shaderBuffer = makeRegisterHelpersTimeSBFile(t);

	//Error rows: nothing is written to res
	SHRegisterRuntime copy = { };

	Error err = Error_none();
	Test_assert(t, "reg NULL", !SHRegisterRuntime_createCopy(NULL, t->alloc, &copy, &err));
	Test_assert(t, "reg NULL error kind", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "reg NULL paramId", err.paramId == 0);
	Test_assert(t, "reg NULL res untouched", copy.name.ptr == NULL);
	Test_assert(t, "reg NULL without e_rr", !SHRegisterRuntime_createCopy(NULL, t->alloc, &copy, NULL));

	copy = SHRegisterRuntime{ };

	err = Error_none();
	Test_assert(t, "res NULL", !SHRegisterRuntime_createCopy(&src, t->alloc, NULL, &err));
	Test_assert(t, "res NULL error kind", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "res NULL paramId", err.paramId == 2);
	Test_assert(t, "res NULL without e_rr", !SHRegisterRuntime_createCopy(&src, t->alloc, NULL, NULL));

	//An already defined res is refused before any write
	CharString preset = CharString_createRefCStrConst("preset");

	copy.name = preset;
	copy.reg.registerType = 0xFF;

	err = Error_none();
	Test_assert(t, "res defined", !SHRegisterRuntime_createCopy(&src, t->alloc, &copy, &err));
	Test_assert(t, "res defined error kind", err.genericError == EGenericError_NullPointer);
	Test_assert(t, "res defined paramId", err.paramId == 2);
	Test_assert(t, "res defined name untouched", CharString_equalsStringSensitive(&copy.name, &preset));
	Test_assert(t, "res defined registerType untouched", copy.reg.registerType == 0xFF);
	Test_assert(t, "res defined without e_rr", !SHRegisterRuntime_createCopy(&src, t->alloc, &copy, NULL));

	//A failing allocator propagates the error
	Allocator failAlloc = { NULL, registerHelpersFailingAlloc, registerHelpersFailingFree };

	copy = SHRegisterRuntime{ };

	err = Error_none();
	Test_assert(t, "failing allocator", !SHRegisterRuntime_createCopy(&src, &failAlloc, &copy, &err));
	Test_assert(t, "failing allocator error kind", err.genericError == EGenericError_OutOfMemory);

	//Success: the copy equals the original in every member
	copy = SHRegisterRuntime{ };

	Test_assert(t, "copy", SHRegisterRuntime_createCopy(&src, t->alloc, &copy, &t->err));
	Test_assert(t, "copy equals original", SHRegisterRuntime_equals(&copy, &src));
	Test_assert(t, "copy hash", copy.hash == src.hash);
	Test_assert(t, "copy nameHash", copy.nameHash == src.nameHash);
	Test_assert(t, "copy name content", CharString_equalsStringSensitive(&copy.name, &src.name));
	Test_assert(t, "copy arrays", ListU32_eq(copy.arrays, src.arrays));
	Test_assert(t, "copy shader buffer", SBFile_equals(&copy.shaderBuffer, &src.shaderBuffer));

	//Two independent copies stay equal after the original is freed
	SHRegisterRuntime copy2 = { };

	Test_assert(t, "second copy", SHRegisterRuntime_createCopy(&src, t->alloc, &copy2, &t->err));

	SHRegisterRuntime_free(&src, t->alloc);

	Test_assert(t, "copies equal after source freed", SHRegisterRuntime_equals(&copy, &copy2));
	Test_assert(t, "copy name survives", CharString_length(copy.name) == 9);
	Test_assert(t, "copy name first byte", copy.name.ptr[0] == 'm');

	SHRegisterRuntime_free(&copy, t->alloc);
	SHRegisterRuntime_free(&copy2, t->alloc);
}

extern "C" void Test_SHRegisterRuntime_free(Test *t) {

	Test_setModule(t, "SHRegisterRuntime_free: frees owned members and tolerates NULL");

	//free tolerates NULL; there is no state to observe, the call itself is the no-crash check
	SHRegisterRuntime_free(NULL, t->alloc);

	SHRegisterRuntime zeroed = { };
	SHRegisterRuntime_free(&zeroed, t->alloc);
	Test_assert(t, "zeroed free leaves it empty", zeroed.name.ptr == NULL);

	//Owned members are freed and the struct is left empty
	SHRegisterRuntime owned = makeSamplerRegisterRuntime();

	static const U32 dims[] = { 1, 2, 3 };
	ListU32 arrayRef = { };
	CharString nameCopy = CharString_createNull();
	ListU32 arraysCopy = { };

	Test_assert(t, "name copy", CharString_createCopy(
		CharString_createRefCStrConst("mySampler"), t->alloc, &nameCopy, &t->err
	));

	Test_assert(t, "array ref [1,2,3]", ListU32_createRefConst(dims, 3, &arrayRef, &t->err));
	Test_assert(t, "arrays copy", ListU32_createCopy(arrayRef, t->alloc, &arraysCopy, &t->err));

	owned.name = nameCopy;
	owned.arrays = arraysCopy;
	owned.shaderBuffer = makeRegisterHelpersTimeSBFile(t);

	SHRegisterRuntime_free(&owned, t->alloc);

	Test_assert(t, "name freed", CharString_length(owned.name) == 0);
	Test_assert(t, "arrays freed", owned.arrays.length == 0);
	Test_assert(t, "shader buffer freed", !SBFile_isFilled(&owned.shaderBuffer));

	//Every member free zeroes its target, so a second free is safe
	SHRegisterRuntime_free(&owned, t->alloc);
	Test_assert(t, "double free leaves it empty", owned.arrays.length == 0);
}

extern "C" void Test_EGfxTexturePrimitive_fromTextureFormat(Test *t) {

	Test_setModule(t, "EGfxTexturePrimitive_fromTextureFormat: the documented primitive mappings");

	//Hand built rows for the mapping quirks the switch in sh_registers.c resolves explicitly

	//An uninitialised format reads back as the SInt primitive
	Test_assert(t, "Undefined maps to SInt",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_Undefined) == EGfxTexturePrimitive_SInt
	);

	//A format whose primitive is Undefined falls through to the switch default 0xff
	Test_assert(t, "format 0 maps to the default 0xff",
		EGfxTexturePrimitive_fromTextureFormat((ETextureFormat) 0) == 0xff
	);

	//BGR10A2 is a UNormBGR kind that reports as UNorm with four components
	Test_assert(t, "BGR10A2 is UNorm with four components",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_BGR10A2)
			== (EGfxTexturePrimitive) (EGfxTexturePrimitive_UNorm | EGfxTexturePrimitive_Component4)
	);

	//RGB9E5 packs as a three-component float
	Test_assert(t, "RGB9E5 is Float with three components",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_RGB9E5)
			== (EGfxTexturePrimitive) (EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component3)
	);

	//BC4 is a single-component compressed block, so it maps to bare Float
	Test_assert(t, "BC4 is Float",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_BC4) == EGfxTexturePrimitive_Float
	);

	//The single-channel R8 family maps to its primitive with no component bits
	Test_assert(t, "R8u is UInt",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_R8u) == EGfxTexturePrimitive_UInt
	);

	Test_assert(t, "R8i is SInt",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_R8i) == EGfxTexturePrimitive_SInt
	);

	Test_assert(t, "R8s is SNorm",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_R8s) == EGfxTexturePrimitive_SNorm
	);

	Test_assert(t, "R8 is UNorm",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_R8) == EGfxTexturePrimitive_UNorm
	);

	//A single-channel float carries no component bits
	Test_assert(t, "R32f is Float",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_R32f) == EGfxTexturePrimitive_Float
	);

	//RGBA16f packs as a four-component float
	Test_assert(t, "RGBA16f is Float with four components",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_RGBA16f)
			== (EGfxTexturePrimitive) (EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4)
	);

	//ASTC_4x4 is a four-component compressed float block
	Test_assert(t, "ASTC_4x4 is Float with four components",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_ASTC_4x4)
			== (EGfxTexturePrimitive) (EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4)
	);

	//BC7_sRGB is the sRGB four-component compressed float block
	Test_assert(t, "BC7_sRGB is Float with four components",
		EGfxTexturePrimitive_fromTextureFormat(ETextureFormat_BC7_sRGB)
			== (EGfxTexturePrimitive) (EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4)
	);
}
