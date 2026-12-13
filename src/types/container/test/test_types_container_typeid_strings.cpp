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

//types/container/test/test_types_container_typeid_strings.cpp
//TypeId <-> CharString names: createFromETypeId/HLSL rows per type class, parse refusals, allocation failures.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/test/failing_allocator.h"
	#include "types/container/test/refusal.h"
}}

using namespace oxc::c;

typedef struct TestTypeIdName {
	TypeId id;
	const C8 *name;
} TestTypeIdName;

static const TestTypeIdName typeIdNames[] = {
	{ (TypeId) ETypeId_C8, "C8" }, { (TypeId) ETypeId_B1, "B1" },
	{ (TypeId) ETypeId_I8, "I8" }, { (TypeId) ETypeId_I16, "I16" },
	{ (TypeId) ETypeId_I32, "I32" }, { (TypeId) ETypeId_I64, "I64" },
	{ (TypeId) ETypeId_U32, "U32" }, { (TypeId) ETypeId_F32, "F32" },
	{ (TypeId) ETypeId_B1x2, "B1x2" }, { (TypeId) ETypeId_I8x2, "I8x2" },
	{ (TypeId) ETypeId_I32x2x3, "I32x2x3" }, { (TypeId) ETypeId_I32x1x2, "I32x1x2" },
	{ (TypeId) ETypeId_B1x4x4, "B1x4x4" },
};

static void Test_typeIdCNames(Test *t) {

	Test_setModule(t, "CharString typeid C names");

	for(U64 i = 0; i < sizeof(typeIdNames) / sizeof(typeIdNames[0]); ++i) {

		const TypeId id = typeIdNames[i].id;
		const C8 *name = typeIdNames[i].name;

		CharString result = CharString_createNull();
		const Bool named = CharString_createFromETypeId(id, t->alloc, &result, &t->err) &&
			CharString_equalsCStringSensitive(&result, name);
		CharString_free(&result, t->alloc);

		Test_assert(t, name, named && ETypeId_parse(CharString_createRefCStrConst(name)) == id);
	}

	CharString nullResult = CharString_createNull();
	const Bool nullErr = CharString_createFromETypeId((TypeId) ETypeId_F32, t->alloc, &nullResult, NULL) &&
		CharString_equalsCStringSensitive(&nullResult, "F32");
	CharString_free(&nullResult, t->alloc);
	Test_assert(t, "createFromETypeId succeeds with NULL e_rr", nullErr);
}

typedef struct TestHlslName {
	const C8 *name;
	TypeId id;
	EHLSLStringifyFlags flags;
	const C8 *expected;
} TestHlslName;

static const EHLSLStringifyFlags strict16 = (EHLSLStringifyFlags)(EHLSLStringifyFlags_Has16Bit | EHLSLStringifyFlags_IsStrict);

static const TestHlslName hlslNameRows[] = {
	{ "none I8 promotes to int", (TypeId) ETypeId_I8, EHLSLStringifyFlags_None, "int" },
	{ "none I16 promotes to int", (TypeId) ETypeId_I16, EHLSLStringifyFlags_None, "int" },
	{ "none F16 promotes to float", (TypeId) ETypeId_F16, EHLSLStringifyFlags_None, "float" },
	{ "none B1 is bool", (TypeId) ETypeId_B1, EHLSLStringifyFlags_None, "bool" },
	{ "none I32 is int", (TypeId) ETypeId_I32, EHLSLStringifyFlags_None, "int" },
	{ "none U32 is uint", (TypeId) ETypeId_U32, EHLSLStringifyFlags_None, "uint" },
	{ "none F32 is float", (TypeId) ETypeId_F32, EHLSLStringifyFlags_None, "float" },
	{ "none I8x2 is int2", (TypeId) ETypeId_I8x2, EHLSLStringifyFlags_None, "int2" },
	{ "none I32x2x3 is int2x3", (TypeId) ETypeId_I32x2x3, EHLSLStringifyFlags_None, "int2x3" },
	{ "16bit I8 is int16_t", (TypeId) ETypeId_I8, EHLSLStringifyFlags_Has16Bit, "int16_t" },
	{ "16bit I16 is int16_t", (TypeId) ETypeId_I16, EHLSLStringifyFlags_Has16Bit, "int16_t" },
	{ "16bit F16 is float16_t", (TypeId) ETypeId_F16, EHLSLStringifyFlags_Has16Bit, "float16_t" },
	{ "16bit I8x2 is int16_t2", (TypeId) ETypeId_I8x2, EHLSLStringifyFlags_Has16Bit, "int16_t2" },
	{ "16bit F16x3 is float16_t3", (TypeId) ETypeId_F16x3, EHLSLStringifyFlags_Has16Bit, "float16_t3" },
	{ "strict 16bit I16 is int16_t", (TypeId) ETypeId_I16, strict16, "int16_t" },
	{ "64int I64 is int64_t", (TypeId) ETypeId_I64, EHLSLStringifyFlags_HasI64, "int64_t" },
	{ "64int U64 is uint64_t", (TypeId) ETypeId_U64, EHLSLStringifyFlags_HasI64, "uint64_t" },
	{ "64int I64x2 is int64_t2", (TypeId) ETypeId_I64x2, EHLSLStringifyFlags_HasI64, "int64_t2" },
	{ "64int U64x1x2 is uint64_t1x2", (TypeId) ETypeId_U64x1x2, EHLSLStringifyFlags_HasI64, "uint64_t1x2" },
	{ "64int I32 stays int", (TypeId) ETypeId_I32, EHLSLStringifyFlags_HasI64, "int" },
	{ "64float F64 is double", (TypeId) ETypeId_F64, EHLSLStringifyFlags_HasF64, "double" },
};

static const TestHlslName hlslRefusalRows[] = {
	{ "none I64 errors", (TypeId) ETypeId_I64, EHLSLStringifyFlags_None, NULL },
	{ "none U64 errors", (TypeId) ETypeId_U64, EHLSLStringifyFlags_None, NULL },
	{ "none F64 errors", (TypeId) ETypeId_F64, EHLSLStringifyFlags_None, NULL },
	{ "none C8 errors", (TypeId) ETypeId_C8, EHLSLStringifyFlags_None, NULL },
	{ "strict I16 errors", (TypeId) ETypeId_I16, EHLSLStringifyFlags_IsStrict, NULL },
};

static void Test_hlslRow(Test *t, const TestHlslName *row) {

	CharString result = CharString_createNull();
	Error err = Error_none();
	const Bool ok = CharString_createFromETypeIdHLSL(row->id, row->flags, t->alloc, &result, &err);

	if(!row->expected) {
		Test_assertRefused(t, row->name, ok, err, EGenericError_InvalidState, 0, 0);
		Test_assert(t, row->name, !result.ptr);
		CharString_free(&result, t->alloc);
		return;
	}

	Test_assert(t, row->name, ok && CharString_equalsCStringSensitive(&result, row->expected));
	CharString_free(&result, t->alloc);
}

static void Test_typeIdHlslFlags(Test *t) {

	Test_setModule(t, "CharString typeid HLSL flags");

	for(U64 i = 0; i < sizeof(hlslNameRows) / sizeof(hlslNameRows[0]); ++i)
		Test_hlslRow(t, &hlslNameRows[i]);
	for(U64 i = 0; i < sizeof(hlslRefusalRows) / sizeof(hlslRefusalRows[0]); ++i)
		Test_hlslRow(t, &hlslRefusalRows[i]);
}

static void Test_typeIdParseInvalid(Test *t) {

	Test_setModule(t, "ETypeId_parse invalid");

	static const C8 *invalid[] = {
		"",
		"I",
		"i8",
		"C8 ",
		"I0", "F8",
		"I8x0", "I8x5",
		"I8xx2", "I8x2y2",
		"I8x2x0", "I8x2x5",
	};

	for(U64 i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
		const C8 *label = invalid[i][0] != '\0' ? invalid[i] : "empty name";
		Test_assert(t, label, ETypeId_parse(CharString_createRefCStrConst(invalid[i])) == (TypeId) ETypeId_Undefined);
	}

	static const C8 nulDigit[] = { 'I', '\0', '8', '\0' };
	Test_assert(t, "NUL where a digit should be",
		ETypeId_parse(CharString_createRefSizedConst(nulDigit, 3, true)) == (TypeId) ETypeId_Undefined
	);
}

static void Test_typeIdFailures(Test *t) {

	Test_setModule(t, "CharString typeid allocation failure");

	FailingAllocator cState;
	const Allocator cAlloc = FailingAllocator_create(&cState, t->alloc, 2);
	CharString result = CharString_createNull();
	Error err = Error_none();

	Bool ok = CharString_createFromETypeId((TypeId) ETypeId_U32x2, &cAlloc, &result, &err);
	Test_assertOomRefused(t, "C suffix allocation fails", ok, err, &cState, 2, !result.ptr && !CharString_length(result));

	FailingAllocator hState;
	const Allocator hAlloc = FailingAllocator_create(&hState, t->alloc, 1);
	result = CharString_createNull();
	err = Error_none();

	ok = CharString_createFromETypeIdHLSL((TypeId) ETypeId_F32, EHLSLStringifyFlags_None, &hAlloc, &result, &err);
	Test_assertOomRefused(t, "HLSL prefix allocation fails", ok, err, &hState, 1, !result.ptr && !CharString_length(result));
}

extern "C" void Test_typeIdStrings(Test *t) {

	Test_typeIdCNames(t);
	Test_typeIdHlslFlags(t);
	Test_typeIdParseInvalid(t);
	Test_typeIdFailures(t);
}
