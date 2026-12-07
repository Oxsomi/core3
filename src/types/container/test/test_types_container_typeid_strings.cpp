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

//The C test framework carries an extern "C" guard, so it is included inside oxc::c (after the wrapper,
// which already pulled its C-header deps into oxc::c; type_id.h arrives through string.h).
namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc;

//makeObjectId is a macro whose expansion refers to bare U32 and EDataType_Object, and those names only
// exist inside oxc::c, so the two are brought into file scope to keep the macro usable as written.
using c::U32;
using c::EDataType_Object;

//Tests for CharString_createFromETypeId, CharString_createFromETypeIdHLSL and ETypeId_parse:
//name rows per type class, HLSL flag behaviour, parse refusals and allocation failures.

typedef struct TestTypeIdName {
	c::TypeId id;
	const c::C8 *name;
} TestTypeIdName;

/* One row per type class: the 13 scalar types, a vector and a matrix per family that exercises the
	name-building branches, and the width-1 matrix edge. Every row checks both directions: createFromETypeId
	formats the name and ETypeId_parse accepts it back. */

static const TestTypeIdName typeIdNames[] = {
	{ (c::TypeId) c::ETypeId_C8,      "C8" },       //Char falls to the default dataType branch
	{ (c::TypeId) c::ETypeId_B1,      "B1" },       //Bool scalar: no stride digits
	{ (c::TypeId) c::ETypeId_I8,      "I8" },       //Int, stride 8 (the default stride branch)
	{ (c::TypeId) c::ETypeId_I16,     "I16" },      //Int, stride 16
	{ (c::TypeId) c::ETypeId_I32,     "I32" },      //Int, stride 32
	{ (c::TypeId) c::ETypeId_I64,     "I64" },      //Int, stride 64
	{ (c::TypeId) c::ETypeId_U8,      "U8" },       //UInt, stride 8
	{ (c::TypeId) c::ETypeId_U16,     "U16" },      //UInt, stride 16
	{ (c::TypeId) c::ETypeId_U32,     "U32" },      //UInt, stride 32
	{ (c::TypeId) c::ETypeId_U64,     "U64" },      //UInt, stride 64
	{ (c::TypeId) c::ETypeId_F16,     "F16" },      //Float, stride 16
	{ (c::TypeId) c::ETypeId_F32,     "F32" },      //Float, stride 32
	{ (c::TypeId) c::ETypeId_F64,     "F64" },      //Float, stride 64
	{ (c::TypeId) c::ETypeId_B1x2,    "B1x2" },     //Bool vector: no stride digits, then 'x' + width
	{ (c::TypeId) c::ETypeId_I8x2,    "I8x2" },     //Int vector: height 1 stops after the width digit
	{ (c::TypeId) c::ETypeId_U16x3,   "U16x3" },    //UInt vector, width 3
	{ (c::TypeId) c::ETypeId_F32x4,   "F32x4" },    //Float vector, width at the 4 edge
	{ (c::TypeId) c::ETypeId_I32x2x3, "I32x2x3" },  //Int matrix: 'x' + width + 'x' + height
	{ (c::TypeId) c::ETypeId_I32x1x2, "I32x1x2" },  //Matrix keeps a width of 1 in the name
	{ (c::TypeId) c::ETypeId_B1x4x4,  "B1x4x4" },   //Bool matrix, both dimensions at the 4 edge
};

/* HLSL names under all three support flags ORed together (Has16Bit | HasF64 | HasI64): one row per scalar
	class plus the vector suffix. The flag interactions themselves are covered by the HLSL flags test below;
	ETypeId_C8 has no HLSL name and is covered there (it errors). */

static const TestTypeIdName typeIdHlsl[] = {
	{ (c::TypeId) c::ETypeId_B1,    "bool" },       //Bool scalar
	{ (c::TypeId) c::ETypeId_I8,    "int16_t" },    //8-bit int takes the 16-bit name under Has16Bit
	{ (c::TypeId) c::ETypeId_I16,   "int16_t" },    //16-bit int keeps it through the stride-16 branch
	{ (c::TypeId) c::ETypeId_I32,   "int" },        //32-bit int
	{ (c::TypeId) c::ETypeId_I64,   "int64_t" },    //64-bit int under HasI64
	{ (c::TypeId) c::ETypeId_U8,    "uint16_t" },   //8-bit uint under Has16Bit
	{ (c::TypeId) c::ETypeId_U16,   "uint16_t" },   //16-bit uint
	{ (c::TypeId) c::ETypeId_U32,   "uint" },       //32-bit uint
	{ (c::TypeId) c::ETypeId_U64,   "uint64_t" },   //64-bit uint under HasI64
	{ (c::TypeId) c::ETypeId_F16,   "float16_t" },  //16-bit float under Has16Bit
	{ (c::TypeId) c::ETypeId_F32,   "float" },      //32-bit float
	{ (c::TypeId) c::ETypeId_F64,   "double" },     //64-bit float under HasF64
	{ (c::TypeId) c::ETypeId_U32x3, "uint3" },      //Vector: base name + width digit, no 'x' prefix
};

static void Test_typeIdCNames(c::Test *t) {

	c::Test_setModule(t, "CharString typeid C names");

	//The name literal doubles as the section string: a Failed line names the type, and the assert's source
	// text says which of the two directions failed.

	for (c::U64 i = 0; i < sizeof(typeIdNames) / sizeof(typeIdNames[0]); ++i) {

		const c::TypeId id = typeIdNames[i].id;
		const c::C8 *name = typeIdNames[i].name;

		c::CharString result = c::CharString_createNull();
		const c::Bool named = c::CharString_createFromETypeId(id, t->alloc, &result, &t->err) &&
			c::CharString_equalsCStringSensitive(&result, name);
		c::CharString_free(&result, t->alloc);

		Test_assert(t, name, named);

		Test_assert(t, name, c::ETypeId_parse(c::CharString_createRefCStrConst(name)) == id);
	}
}

static void Test_typeIdHlslNames(c::Test *t) {

	c::Test_setModule(t, "CharString typeid HLSL names");

	//The flags are ORed, and the int result of enum arithmetic is cast back to the enum (C++ has no
	// implicit int-to-enum conversion)
	const c::EHLSLStringifyFlags fullFlags = (c::EHLSLStringifyFlags)(
		c::EHLSLStringifyFlags_Has16Bit | c::EHLSLStringifyFlags_HasF64 | c::EHLSLStringifyFlags_HasI64);

	for (c::U64 i = 0; i < sizeof(typeIdHlsl) / sizeof(typeIdHlsl[0]); ++i) {

		const c::TypeId id = typeIdHlsl[i].id;
		const c::C8 *name = typeIdHlsl[i].name;

		c::CharString result = c::CharString_createNull();
		const c::Bool named = c::CharString_createFromETypeIdHLSL(id, fullFlags, t->alloc, &result, &t->err) &&
			c::CharString_equalsCStringSensitive(&result, name);
		c::CharString_free(&result, t->alloc);

		Test_assert(t, name, named);
	}
}

static c::Bool Test_hlslIs(c::Test *t, c::TypeId id, c::EHLSLStringifyFlags flags, const c::C8 *expected) {

	c::CharString result = c::CharString_createNull();
	const c::Bool named = c::CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, &t->err) &&
		c::CharString_equalsCStringSensitive(&result, expected);
	c::CharString_free(&result, t->alloc);

	return named;
}

//A failing HLSL call is run once with a real Error and once with e_rr NULL; the output must stay untouched.
static c::Bool Test_hlslErrors(c::Test *t, c::TypeId id, c::EHLSLStringifyFlags flags) {

	c::CharString result = c::CharString_createNull();
	c::Error err = c::Error_none();

	const c::Bool reported = !c::CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, &err) &&
		err.genericError == c::EGenericError_InvalidState && !result.ptr;
	c::CharString_free(&result, t->alloc);

	const c::Bool nullErr = !c::CharString_createFromETypeIdHLSL(id, flags, t->alloc, &result, NULL) && !result.ptr;
	c::CharString_free(&result, t->alloc);

	return reported && nullErr;
}

static void Test_typeIdHlslFlags(c::Test *t) {

	c::Test_setModule(t, "CharString typeid HLSL flags");

	const c::EHLSLStringifyFlags none = c::EHLSLStringifyFlags_None;
	const c::EHLSLStringifyFlags has16 = c::EHLSLStringifyFlags_Has16Bit;
	const c::EHLSLStringifyFlags hasF64 = c::EHLSLStringifyFlags_HasF64;
	const c::EHLSLStringifyFlags hasI64 = c::EHLSLStringifyFlags_HasI64;
	const c::EHLSLStringifyFlags strict = c::EHLSLStringifyFlags_IsStrict;
	const c::EHLSLStringifyFlags all = (c::EHLSLStringifyFlags)(has16 | hasF64 | hasI64 | strict);

	//No 16/64-bit support: 8 and 16-bit ints soft-promote to int/uint, F16 to float, 64-bit types error

	Test_assert(t, "HLSL none I8 promotes to int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I8, none, "int"));
	Test_assert(t, "HLSL none U8 promotes to uint", Test_hlslIs(t, (c::TypeId) c::ETypeId_U8, none, "uint"));
	Test_assert(t, "HLSL none I16 promotes to int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I16, none, "int"));
	Test_assert(t, "HLSL none U16 promotes to uint", Test_hlslIs(t, (c::TypeId) c::ETypeId_U16, none, "uint"));
	Test_assert(t, "HLSL none F16 promotes to float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16, none, "float"));
	Test_assert(t, "HLSL none B1 is bool", Test_hlslIs(t, (c::TypeId) c::ETypeId_B1, none, "bool"));
	Test_assert(t, "HLSL none I32 is int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32, none, "int"));
	Test_assert(t, "HLSL none U32 is uint", Test_hlslIs(t, (c::TypeId) c::ETypeId_U32, none, "uint"));
	Test_assert(t, "HLSL none F32 is float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F32, none, "float"));
	Test_assert(t, "HLSL none I8x2 is int2", Test_hlslIs(t, (c::TypeId) c::ETypeId_I8x2, none, "int2"));
	Test_assert(t, "HLSL none F16x4 is float4", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16x4, none, "float4"));
	Test_assert(t, "HLSL none B1x3 is bool3", Test_hlslIs(t, (c::TypeId) c::ETypeId_B1x3, none, "bool3"));
	Test_assert(t, "HLSL none I32x2x3 is int2x3", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32x2x3, none, "int2x3"));
	Test_assert(t, "HLSL none I32x1x2 is int1x2", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32x1x2, none, "int1x2"));
	Test_assert(t, "HLSL none I64 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I64, none));
	Test_assert(t, "HLSL none U64 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_U64, none));
	Test_assert(t, "HLSL none F64 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_F64, none));
	Test_assert(t, "HLSL none C8 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_C8, none));
	Test_assert(t, "HLSL none Undefined errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_Undefined, none));
	Test_assert(t, "HLSL none object id errors", Test_hlslErrors(t, makeObjectId(LIBRARYID_DEFAULT, 3, 0), none));

	//Has16Bit gives the 16-bit names for 8 and 16-bit ints and F16, and leaves 32-bit types alone

	Test_assert(t, "HLSL 16bit I8 is int16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I8, has16, "int16_t"));
	Test_assert(t, "HLSL 16bit U8 is uint16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_U8, has16, "uint16_t"));
	Test_assert(t, "HLSL 16bit I16 is int16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I16, has16, "int16_t"));
	Test_assert(t, "HLSL 16bit U16 is uint16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_U16, has16, "uint16_t"));
	Test_assert(t, "HLSL 16bit F16 is float16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16, has16, "float16_t"));
	Test_assert(t, "HLSL 16bit I32 stays int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32, has16, "int"));
	Test_assert(t, "HLSL 16bit F32 stays float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F32, has16, "float"));
	Test_assert(t, "HLSL 16bit I8x2 is int16_t2", Test_hlslIs(t, (c::TypeId) c::ETypeId_I8x2, has16, "int16_t2"));
	Test_assert(t, "HLSL 16bit F16x3 is float16_t3", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16x3, has16, "float16_t3"));
	Test_assert(t, "HLSL 16bit I64 still errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I64, has16));
	Test_assert(t, "HLSL 16bit F64 still errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_F64, has16));

	//IsStrict denies every soft promotion: 8-bit and 16-bit and F16 error without Has16Bit, 32-bit stays

	Test_assert(t, "HLSL strict I8 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I8, strict));
	Test_assert(t, "HLSL strict I16 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I16, strict));
	Test_assert(t, "HLSL strict U16 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_U16, strict));
	Test_assert(t, "HLSL strict F16 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_F16, strict));
	Test_assert(t, "HLSL strict I32 is int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32, strict, "int"));
	Test_assert(t, "HLSL strict F32 is float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F32, strict, "float"));
	Test_assert(t, "HLSL strict B1 is bool", Test_hlslIs(t, (c::TypeId) c::ETypeId_B1, strict, "bool"));

	//Strict plus Has16Bit still denies the 8-bit type but accepts the 16-bit ones

	Test_assert(t, "HLSL strict 16bit I8 errors",
		Test_hlslErrors(t, (c::TypeId) c::ETypeId_I8, (c::EHLSLStringifyFlags)(has16 | strict))
	);

	Test_assert(t, "HLSL strict 16bit I16 is int16_t",
		Test_hlslIs(t, (c::TypeId) c::ETypeId_I16, (c::EHLSLStringifyFlags)(has16 | strict), "int16_t")
	);

	Test_assert(t, "HLSL strict 16bit F16 is float16_t",
		Test_hlslIs(t, (c::TypeId) c::ETypeId_F16, (c::EHLSLStringifyFlags)(has16 | strict), "float16_t")
	);

	//HasI64 and HasF64 unlock the 64-bit names only

	Test_assert(t, "HLSL 64int I64 is int64_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I64, hasI64, "int64_t"));
	Test_assert(t, "HLSL 64int U64 is uint64_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_U64, hasI64, "uint64_t"));
	Test_assert(t, "HLSL 64int I64x2 is int64_t2", Test_hlslIs(t, (c::TypeId) c::ETypeId_I64x2, hasI64, "int64_t2"));
	Test_assert(t, "HLSL 64int U64x1x2 is uint64_t1x2", Test_hlslIs(t, (c::TypeId) c::ETypeId_U64x1x2, hasI64, "uint64_t1x2"));
	Test_assert(t, "HLSL 64int I32 stays int", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32, hasI64, "int"));
	Test_assert(t, "HLSL 64float F64 is double", Test_hlslIs(t, (c::TypeId) c::ETypeId_F64, hasF64, "double"));
	Test_assert(t, "HLSL 64float F64x2x3 is double2x3", Test_hlslIs(t, (c::TypeId) c::ETypeId_F64x2x3, hasF64, "double2x3"));
	Test_assert(t, "HLSL 64float F32 stays float", Test_hlslIs(t, (c::TypeId) c::ETypeId_F32, hasF64, "float"));
	Test_assert(t, "HLSL 64float I64 still errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I64, hasF64));

	//All flags together: everything except the 8-bit type, which IsStrict denies even with Has16Bit

	Test_assert(t, "HLSL all I8 errors", Test_hlslErrors(t, (c::TypeId) c::ETypeId_I8, all));
	Test_assert(t, "HLSL all I16 is int16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I16, all, "int16_t"));
	Test_assert(t, "HLSL all F16 is float16_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_F16, all, "float16_t"));
	Test_assert(t, "HLSL all I64 is int64_t", Test_hlslIs(t, (c::TypeId) c::ETypeId_I64, all, "int64_t"));
	Test_assert(t, "HLSL all F64 is double", Test_hlslIs(t, (c::TypeId) c::ETypeId_F64, all, "double"));
	Test_assert(t, "HLSL all B1 is bool", Test_hlslIs(t, (c::TypeId) c::ETypeId_B1, all, "bool"));
	Test_assert(t, "HLSL all I32x2x3 is int2x3", Test_hlslIs(t, (c::TypeId) c::ETypeId_I32x2x3, all, "int2x3"));
}

//A success call with e_rr NULL: every e_rr write in both functions goes through retError, which guards
// the pointer, so the success path never touches it.
static void Test_typeIdNullErr(c::Test *t) {

	c::Test_setModule(t, "CharString typeid NULL e_rr");

	c::CharString result = c::CharString_createNull();
	const c::Bool cNamed = c::CharString_createFromETypeId((c::TypeId) c::ETypeId_F32, t->alloc, &result, NULL) &&
		c::CharString_equalsCStringSensitive(&result, "F32");
	c::CharString_free(&result, t->alloc);
	Test_assert(t, "createFromETypeId succeeds with NULL e_rr", cNamed);

	result = c::CharString_createNull();
	const c::Bool hNamed = c::CharString_createFromETypeIdHLSL(
		(c::TypeId) c::ETypeId_F32, c::EHLSLStringifyFlags_None, t->alloc, &result, NULL
	) && c::CharString_equalsCStringSensitive(&result, "float");
	c::CharString_free(&result, t->alloc);
	Test_assert(t, "createFromETypeIdHLSL succeeds with NULL e_rr", hNamed);
}

static void Test_typeIdParseInvalid(c::Test *t) {

	c::Test_setModule(t, "ETypeId_parse invalid");

	//Every string the grammar does not accept must give ETypeId_Undefined; the valid names themselves round
	// trip in the C names test above.

	static const c::C8 *invalid[] = {
		"",                          //Empty
		"C", "I", "U", "F", "B",     //Prefix only
		"c8", "i8", "u8", "f16", "b1",   //Lower case is not accepted
		"C88", "C8x", "C8 ",         //Trailing after C8
		"I1", "U3", "F6", "B2",      //Bad scalar
		"I0", "I5", "I9", "U7", "F2", "B0",   //Bad first digit
		"I15", "I10", "I38", "I18", "F65",    //Bad second digit
		"F8",                        //F8 is not a type
		"I80", "I8x", "U32x44", "I8x22",      //Trailing digit or lone x
		"I8x0", "I8x1", "I8x5",      //Bad vector width
		"I8xx2", "I8x2x",            //Bad x placement
		"I8x2y2",                    //Matrix separator is not 'x' (the width-2 matrix form reaches the check)
		"I8x2x0", "I8x2x1", "I8x2x5",         //Bad matrix height
		"B1x", "B1x0", "B1x1", "B1x5", "B1x22", "B1x2x1", "B1x2x5", "B1x2x",
		"F16x2x", "F32x0x2", "U64x1x5",
	};

	for (c::U64 i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {

		//The input literal doubles as the section string, so a Failed line names the rejected input
		Test_assert(t, invalid[i],
			c::ETypeId_parse(c::CharString_createRefCStrConst(invalid[i])) == (c::TypeId) c::ETypeId_Undefined
		);
	}
}

static void Test_typeIdParseNul(c::Test *t) {

	c::Test_setModule(t, "ETypeId_parse embedded NUL");

	//The grammar sees the CharString length, not a C string stop: an embedded NUL is just another byte.

	static const c::C8 nulI8[] = { 'I', '8', '\0', '\0' };
	static const c::C8 nulDigit[] = { 'I', '\0', '8', '\0' };
	static const c::C8 nulC8[] = { 'C', '8', '\0', '\0' };
	static const c::C8 nulLead[] = { '\0', 'I', '8', '\0' };

	const c::CharString nulTests[] = {
		c::CharString_createRefSizedConst(nulI8, 3, true),
		c::CharString_createRefSizedConst(nulDigit, 3, true),
		c::CharString_createRefSizedConst(nulC8, 3, true),
		c::CharString_createRefSizedConst(nulLead, 3, true),
	};

	//The description doubles as the section string, so a Failed line names where the NUL sits
	static const c::C8 *nulWhat[] = {
		"NUL where x should follow",
		"NUL where a digit should be",
		"trailing NUL after a full name",
		"NUL lead",
	};

	for (c::U64 i = 0; i < sizeof(nulTests) / sizeof(nulTests[0]); ++i) {

		Test_assert(t, nulWhat[i], c::ETypeId_parse(nulTests[i]) == (c::TypeId) c::ETypeId_Undefined);
	}
}

typedef struct TestTypeIdFailAllocator {
	const c::Allocator *alloc;
	c::U64 calls, live, failAt;
} TestTypeIdFailAllocator;

//The Allocator stores these pointers and the C code calls them through them, so they are defined with
// C linkage: -fsanitize/function reads a C++ linkage function type as a call through an incorrect function
// type, the same reason test_platforms_hpp.cpp defines its File_foreach callback here.
extern "C" {
	static c::Bool TestTypeIdFail_alloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

		c::Bool s_uccess = true;
		TestTypeIdFailAllocator *state = (TestTypeIdFailAllocator*) allocator;

		if(++state->calls == state->failAt)
			retError(clean, c::Error_outOfMemory(0, "TypeIdFail_alloc() injected allocation failure"));

		gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));
		++state->live;

	clean:
		return s_uccess;
	}

	static void TestTypeIdFail_free(void *allocator, c::Buffer buffer) {

		TestTypeIdFailAllocator *state = (TestTypeIdFailAllocator*) allocator;

		state->alloc->free(state->alloc->ptr, buffer);
		--state->live;
	}
}

static void Test_typeIdFailures(c::Test *t) {

	c::Test_setModule(t, "CharString typeid allocation failure");

	//The suffix append fails after a successful prefix copy: the prefix must be released and the output cleared

	TestTypeIdFailAllocator cState = { .alloc = t->alloc, .failAt = 2 };
	const c::Allocator cAlloc = { .ptr = &cState, .alloc = TestTypeIdFail_alloc, .free = TestTypeIdFail_free };
	c::CharString result = c::CharString_createNull();
	c::Error err = c::Error_none();

	Test_assert(t, "C suffix allocation fails", !c::CharString_createFromETypeId(
		(c::TypeId) c::ETypeId_U32x2, &cAlloc, &result, &err
	));

	Test_assert(t, "C suffix failure reports allocation error", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "C failure follows a successful prefix allocation", cState.calls == 2);
	Test_assert(t, "C failure releases the prefix allocation", !cState.live);
	Test_assert(t, "C failure clears the output", !result.ptr && !c::CharString_length(result));

	//The same function with the very first allocation failing: nothing is created, nothing leaks

	TestTypeIdFailAllocator hState = { .alloc = t->alloc, .failAt = 1 };
	const c::Allocator hAlloc = { .ptr = &hState, .alloc = TestTypeIdFail_alloc, .free = TestTypeIdFail_free };
	result = c::CharString_createNull();
	err = c::Error_none();

	Test_assert(t, "HLSL prefix allocation fails", !c::CharString_createFromETypeIdHLSL(
		(c::TypeId) c::ETypeId_F32, c::EHLSLStringifyFlags_None, &hAlloc, &result, &err
	));

	Test_assert(t, "HLSL prefix failure reports allocation error", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "HLSL prefix failure makes no allocation", hState.calls == 1);
	Test_assert(t, "HLSL prefix failure leaks nothing", !hState.live);
	Test_assert(t, "HLSL prefix failure clears the output", !result.ptr && !c::CharString_length(result));
}

extern "C" void Test_typeIdStrings(c::Test *t) {
	Test_typeIdCNames(t);
	Test_typeIdHlslNames(t);
	Test_typeIdHlslFlags(t);
	Test_typeIdNullErr(t);
	Test_typeIdParseInvalid(t);
	Test_typeIdParseNul(t);
	Test_typeIdFailures(t);
}
