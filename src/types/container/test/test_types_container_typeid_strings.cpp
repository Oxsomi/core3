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

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

//Tests for CharString_createFromETypeId, CharString_createFromETypeIdHLSL and ETypeId_parse:
//name rows per type class, HLSL flag behaviour, parse refusals and allocation failures.

typedef struct TestTypeIdName {
	TypeId id;
	const C8 *name;
} TestTypeIdName;

/* One row per type class: a scalar per family, a vector per family with name-building branches, and the
	width-1 matrix edge. Every row checks both directions: createFromETypeId formats the name, parse accepts it. */

static const TestTypeIdName typeIdNames[] = {
	{ (TypeId) ETypeId_C8,      "C8" },       //Char falls to the default dataType branch
	{ (TypeId) ETypeId_B1,      "B1" },       //Bool scalar: no stride digits
	{ (TypeId) ETypeId_I8,      "I8" },       //Int, stride 8 (the default stride branch)
	{ (TypeId) ETypeId_I16,     "I16" },      //Int, stride 16
	{ (TypeId) ETypeId_I32,     "I32" },      //Int, stride 32
	{ (TypeId) ETypeId_I64,     "I64" },      //Int, stride 64
	{ (TypeId) ETypeId_U32,     "U32" },      //UInt, stride 32
	{ (TypeId) ETypeId_F32,     "F32" },      //Float, stride 32
	{ (TypeId) ETypeId_B1x2,    "B1x2" },     //Bool vector: no stride digits, then 'x' + width
	{ (TypeId) ETypeId_I8x2,    "I8x2" },     //Int vector: height 1 stops after the width digit
	{ (TypeId) ETypeId_I32x2x3, "I32x2x3" },  //Int matrix: 'x' + width + 'x' + height
	{ (TypeId) ETypeId_I32x1x2, "I32x1x2" },  //Matrix keeps a width of 1 in the name
	{ (TypeId) ETypeId_B1x4x4,  "B1x4x4" },   //Bool matrix, both dimensions at the 4 edge
};

static void Test_typeIdCNames(Test *t) {

	Test_setModule(t, "CharString typeid C names");

	//The name literal doubles as the section string: a Failed line names the type, and the assert's source
	// text says which of the two directions failed.

	for (U64 i = 0; i < sizeof(typeIdNames) / sizeof(typeIdNames[0]); ++i) {

		const TypeId id = typeIdNames[i].id;
		const C8 *name = typeIdNames[i].name;

		CharString result = CharString_createNull();
		const Bool named = CharString_createFromETypeId(id, t->alloc, &result, &t->err) &&
			CharString_equalsCStringSensitive(&result, name);
		CharString_free(&result, t->alloc);

		Test_assert(t, name, named);

		Test_assert(t, name, ETypeId_parse(CharString_createRefCStrConst(name)) == id);
	}
}

static Bool Test_hlslIs(Test *t, TypeId id, EHLSLStringifyFlags flags, const C8 *expected) {

	CharString result = CharString_createNull();
	const Bool named = CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, &t->err) &&
		CharString_equalsCStringSensitive(&result, expected);
	CharString_free(&result, t->alloc);

	return named;
}

//A failing HLSL call is run once with a real Error and once with e_rr NULL; the output must stay untouched.
static Bool Test_hlslErrors(Test *t, TypeId id, EHLSLStringifyFlags flags) {

	CharString result = CharString_createNull();
	Error err = Error_none();

	const Bool reported = !CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, &err) &&
		err.genericError == EGenericError_InvalidState && !result.ptr;
	CharString_free(&result, t->alloc);

	const Bool nullErr = !CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, NULL) && !result.ptr;
	CharString_free(&result, t->alloc);

	return reported && nullErr;
}

static void Test_typeIdHlslFlags(Test *t) {

	Test_setModule(t, "CharString typeid HLSL flags");

	const EHLSLStringifyFlags none = EHLSLStringifyFlags_None;
	const EHLSLStringifyFlags has16 = EHLSLStringifyFlags_Has16Bit;
	const EHLSLStringifyFlags hasF64 = EHLSLStringifyFlags_HasF64;
	const EHLSLStringifyFlags hasI64 = EHLSLStringifyFlags_HasI64;
	const EHLSLStringifyFlags strict = EHLSLStringifyFlags_IsStrict;

	//No 16/64-bit support: 8 and 16-bit ints soft-promote to int/uint, F16 to float, 64-bit types error

	Test_assert(t, "HLSL none I8 promotes to int", Test_hlslIs(t, (TypeId) ETypeId_I8, none, "int"));
	Test_assert(t, "HLSL none U8 promotes to uint", Test_hlslIs(t, (TypeId) ETypeId_U8, none, "uint"));
	Test_assert(t, "HLSL none I16 promotes to int", Test_hlslIs(t, (TypeId) ETypeId_I16, none, "int"));
	Test_assert(t, "HLSL none U16 promotes to uint", Test_hlslIs(t, (TypeId) ETypeId_U16, none, "uint"));
	Test_assert(t, "HLSL none F16 promotes to float", Test_hlslIs(t, (TypeId) ETypeId_F16, none, "float"));
	Test_assert(t, "HLSL none B1 is bool", Test_hlslIs(t, (TypeId) ETypeId_B1, none, "bool"));
	Test_assert(t, "HLSL none I32 is int", Test_hlslIs(t, (TypeId) ETypeId_I32, none, "int"));
	Test_assert(t, "HLSL none U32 is uint", Test_hlslIs(t, (TypeId) ETypeId_U32, none, "uint"));
	Test_assert(t, "HLSL none F32 is float", Test_hlslIs(t, (TypeId) ETypeId_F32, none, "float"));
	Test_assert(t, "HLSL none I8x2 is int2", Test_hlslIs(t, (TypeId) ETypeId_I8x2, none, "int2"));
	Test_assert(t, "HLSL none I32x2x3 is int2x3", Test_hlslIs(t, (TypeId) ETypeId_I32x2x3, none, "int2x3"));
	Test_assert(t, "HLSL none I64 errors", Test_hlslErrors(t, (TypeId) ETypeId_I64, none));
	Test_assert(t, "HLSL none U64 errors", Test_hlslErrors(t, (TypeId) ETypeId_U64, none));
	Test_assert(t, "HLSL none F64 errors", Test_hlslErrors(t, (TypeId) ETypeId_F64, none));
	Test_assert(t, "HLSL none C8 errors", Test_hlslErrors(t, (TypeId) ETypeId_C8, none));

	//Has16Bit gives the 16-bit names for 8 and 16-bit ints and F16

	Test_assert(t, "HLSL 16bit I8 is int16_t", Test_hlslIs(t, (TypeId) ETypeId_I8, has16, "int16_t"));
	Test_assert(t, "HLSL 16bit U8 is uint16_t", Test_hlslIs(t, (TypeId) ETypeId_U8, has16, "uint16_t"));
	Test_assert(t, "HLSL 16bit I16 is int16_t", Test_hlslIs(t, (TypeId) ETypeId_I16, has16, "int16_t"));
	Test_assert(t, "HLSL 16bit U16 is uint16_t", Test_hlslIs(t, (TypeId) ETypeId_U16, has16, "uint16_t"));
	Test_assert(t, "HLSL 16bit F16 is float16_t", Test_hlslIs(t, (TypeId) ETypeId_F16, has16, "float16_t"));
	Test_assert(t, "HLSL 16bit I8x2 is int16_t2", Test_hlslIs(t, (TypeId) ETypeId_I8x2, has16, "int16_t2"));
	Test_assert(t, "HLSL 16bit F16x3 is float16_t3", Test_hlslIs(t, (TypeId) ETypeId_F16x3, has16, "float16_t3"));

	//IsStrict denies every soft promotion: 8-bit and 16-bit and F16 error without Has16Bit

	Test_assert(t, "HLSL strict I8 errors", Test_hlslErrors(t, (TypeId) ETypeId_I8, strict));
	Test_assert(t, "HLSL strict I16 errors", Test_hlslErrors(t, (TypeId) ETypeId_I16, strict));
	Test_assert(t, "HLSL strict U16 errors", Test_hlslErrors(t, (TypeId) ETypeId_U16, strict));
	Test_assert(t, "HLSL strict F16 errors", Test_hlslErrors(t, (TypeId) ETypeId_F16, strict));

	//Strict plus Has16Bit still denies the 8-bit type but accepts the 16-bit ones

	Test_assert(t, "HLSL strict 16bit I8 errors",
		Test_hlslErrors(t, (TypeId) ETypeId_I8, (EHLSLStringifyFlags)(has16 | strict))
	);

	Test_assert(t, "HLSL strict 16bit I16 is int16_t",
		Test_hlslIs(t, (TypeId) ETypeId_I16, (EHLSLStringifyFlags)(has16 | strict), "int16_t")
	);

	Test_assert(t, "HLSL strict 16bit F16 is float16_t",
		Test_hlslIs(t, (TypeId) ETypeId_F16, (EHLSLStringifyFlags)(has16 | strict), "float16_t")
	);

	//HasI64 and HasF64 unlock the 64-bit names only

	Test_assert(t, "HLSL 64int I64 is int64_t", Test_hlslIs(t, (TypeId) ETypeId_I64, hasI64, "int64_t"));
	Test_assert(t, "HLSL 64int U64 is uint64_t", Test_hlslIs(t, (TypeId) ETypeId_U64, hasI64, "uint64_t"));
	Test_assert(t, "HLSL 64int I64x2 is int64_t2", Test_hlslIs(t, (TypeId) ETypeId_I64x2, hasI64, "int64_t2"));
	Test_assert(t, "HLSL 64int U64x1x2 is uint64_t1x2", Test_hlslIs(t, (TypeId) ETypeId_U64x1x2, hasI64, "uint64_t1x2"));
	Test_assert(t, "HLSL 64int I32 stays int", Test_hlslIs(t, (TypeId) ETypeId_I32, hasI64, "int"));
	Test_assert(t, "HLSL 64float F64 is double", Test_hlslIs(t, (TypeId) ETypeId_F64, hasF64, "double"));
	Test_assert(t, "HLSL 64float F32 stays float", Test_hlslIs(t, (TypeId) ETypeId_F32, hasF64, "float"));
	Test_assert(t, "HLSL 64float I64 still errors", Test_hlslErrors(t, (TypeId) ETypeId_I64, hasF64));
}

//A success call with e_rr NULL: every e_rr write in both functions goes through retError, which guards
// the pointer, so the success path never touches it.
static void Test_typeIdNullErr(Test *t) {

	Test_setModule(t, "CharString typeid NULL e_rr");

	CharString result = CharString_createNull();
	const Bool cNamed = CharString_createFromETypeId((TypeId) ETypeId_F32, t->alloc, &result, NULL) &&
		CharString_equalsCStringSensitive(&result, "F32");
	CharString_free(&result, t->alloc);
	Test_assert(t, "createFromETypeId succeeds with NULL e_rr", cNamed);

	result = CharString_createNull();
	const Bool hNamed = CharString_createFromETypeIdHLSL(
		(TypeId) ETypeId_F32, EHLSLStringifyFlags_None, t->alloc, &result, NULL
	) && CharString_equalsCStringSensitive(&result, "float");
	CharString_free(&result, t->alloc);
	Test_assert(t, "createFromETypeIdHLSL succeeds with NULL e_rr", hNamed);
}

static void Test_typeIdParseInvalid(Test *t) {

	Test_setModule(t, "ETypeId_parse invalid");

	//Every string the grammar does not accept must give ETypeId_Undefined; the valid names themselves round
	// trip in the C names test above.

	static const C8 *invalid[] = {
		"",                          //Empty
		"C", "I", "U", "F", "B",     //Prefix only
		"c8", "i8", "u8", "f16", "b1",   //Lower case is not accepted
		"C88", "C8x", "C8 ",         //Trailing after C8
		"I1", "U3", "F6", "B2",      //Bad scalar
		"I0", "I5", "I9", "U7", "F2", "B0",   //Bad first digit
		"I15", "I10", "I38", "I18", "F65",    //Bad second digit
		"I12",                                //Both digits valid, but 12 is no stride
		"F8",                        //F8 is not a type
		"I80", "I8x", "U32x44", "I8x22",      //Trailing digit or lone x
		"I8x0", "I8x1", "I8x5",      //Bad vector width
		"I8xx2", "I8x2x",            //Bad x placement
		"I8x2y2",                    //Matrix separator is not 'x' (the width-2 matrix form reaches the check)
		"I8x2x0", "I8x2x1", "I8x2x5",         //Bad matrix height
	};

	for (U64 i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {

		//The input literal doubles as the section string, so a Failed line names the rejected input
		Test_assert(t, invalid[i],
			ETypeId_parse(CharString_createRefCStrConst(invalid[i])) == (TypeId) ETypeId_Undefined
		);
	}
}

static void Test_typeIdParseNul(Test *t) {

	Test_setModule(t, "ETypeId_parse embedded NUL");

	//The grammar sees the CharString length, not a C string stop: an embedded NUL is just another byte
	static const C8 nulDigit[] = { 'I', '\0', '8', '\0' };

	Test_assert(t, "NUL where a digit should be",
		ETypeId_parse(CharString_createRefSizedConst(nulDigit, 3, true)) == (TypeId) ETypeId_Undefined
	);
}

typedef struct TestTypeIdFailAllocator {
	const Allocator *alloc;
	U64 calls, live, failAt;
} TestTypeIdFailAllocator;

//C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function type
extern "C" {
	static Bool TestTypeIdFail_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

		Bool s_uccess = true;
		TestTypeIdFailAllocator *state = (TestTypeIdFailAllocator*) allocator;

		if(++state->calls == state->failAt)
			retError(clean, Error_outOfMemory(0, "TypeIdFail_alloc() injected allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void TestTypeIdFail_free(void *allocator, Buffer buffer) {

		TestTypeIdFailAllocator *state = (TestTypeIdFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

static void Test_typeIdFailures(Test *t) {

	Test_setModule(t, "CharString typeid allocation failure");

	//The suffix append fails after a successful prefix copy: the prefix must be released and the output cleared

	TestTypeIdFailAllocator cState = { .alloc = t->alloc, .failAt = 2 };
	const Allocator cAlloc = { .ptr = &cState, .alloc = TestTypeIdFail_alloc, .free = TestTypeIdFail_free };
	CharString result = CharString_createNull();
	Error err = Error_none();

	Test_assert(t, "C suffix allocation fails", !CharString_createFromETypeId(
		(TypeId) ETypeId_U32x2, &cAlloc, &result, &err
	));

	Test_assert(t, "C suffix failure reports allocation error", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "C failure follows a successful prefix allocation", cState.calls == 2);
	Test_assert(t, "C failure releases the prefix allocation", !cState.live);
	Test_assert(t, "C failure clears the output", !result.ptr && !CharString_length(result));

	//The same function with the very first allocation failing: nothing is created, nothing leaks

	TestTypeIdFailAllocator hState = { .alloc = t->alloc, .failAt = 1 };
	const Allocator hAlloc = { .ptr = &hState, .alloc = TestTypeIdFail_alloc, .free = TestTypeIdFail_free };
	result = CharString_createNull();
	err = Error_none();

	Test_assert(t, "HLSL prefix allocation fails", !CharString_createFromETypeIdHLSL(
		(TypeId) ETypeId_F32, EHLSLStringifyFlags_None, &hAlloc, &result, &err
	));

	Test_assert(t, "HLSL prefix failure reports allocation error", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "HLSL prefix failure makes no allocation", hState.calls == 1);
	Test_assert(t, "HLSL prefix failure leaks nothing", !hState.live);
	Test_assert(t, "HLSL prefix failure clears the output", !result.ptr && !CharString_length(result));
}

extern "C" void Test_typeIdStrings(Test *t) {
	Test_typeIdCNames(t);
	Test_typeIdHlslFlags(t);
	Test_typeIdNullErr(t);
	Test_typeIdParseInvalid(t);
	Test_typeIdParseNul(t);
	Test_typeIdFailures(t);
}
