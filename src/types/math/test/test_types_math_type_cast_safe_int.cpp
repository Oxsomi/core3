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

//types/math/test/test_types_math_type_cast_safe_int.cpp

//error.hpp is the C++ wrapper for the error.h that test.h pulls in; it goes first at global
// scope so the system headers it needs (stdbool/stdint/assert) land outside any namespace.
#include "types/base/error.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/constants.h"
	#include "types/math/type_cast_safe.h"
}}

//Boundary rows for the safe int casts of I16/I32/I64/U16/U32/U64. A value outside [type_MIN, type_MAX]
// must fail with the named error; a value inside must succeed.

//Tables, row structs and helpers live in an anonymous namespace: internal linkage keeps the
// names from colliding with any other TU; the extern "C" entry below is the only exported symbol.
namespace {

using namespace oxc::c;

//One _fromInt row: input, expected success, expected value and the error a refusal must give.
typedef struct TypeCastSafeIntFromIntRow {
	I64 v;
	Bool ok;
	I64 exp;
	EGenericError err;
	const C8 *name;
} TypeCastSafeIntFromIntRow;

//One row of a _fromUInt table; exp is I64 because every success value of these casts fits in I64.
typedef struct TypeCastSafeIntFromUIntRow {
	U64 v;
	Bool ok;
	I64 exp;
	EGenericError err;
	const C8 *name;
} TypeCastSafeIntFromUIntRow;

//I16_fromInt: v outside [-32768, 32767] must fail with the error named; *res keeps its
// sentinel (23130) after a refusal.
static const TypeCastSafeIntFromIntRow typeCastSafeIntI16fromIntRows[] = {
	{ I64_MIN, false, 0, EGenericError_Underflow, "I16_fromInt(I64_MIN)" },
	{ -32769, false, 0, EGenericError_Underflow, "I16_fromInt(-32769)" },
	{ -32768, true, -32768, EGenericError_None, "I16_fromInt(-32768)" },
	{ 32767, true, 32767, EGenericError_None, "I16_fromInt(32767)" },
	{ 32768, false, 0, EGenericError_Overflow, "I16_fromInt(32768)" },
	{ I64_MAX, false, 0, EGenericError_Overflow, "I16_fromInt(I64_MAX)" },
};

//I32_fromInt: v outside [-2147483648, 2147483647] must fail with the error named; *res keeps its
// sentinel (1515870810) after a refusal.
static const TypeCastSafeIntFromIntRow typeCastSafeIntI32fromIntRows[] = {
	{ I64_MIN, false, 0, EGenericError_Underflow, "I32_fromInt(I64_MIN)" },
	{ -2147483649, false, 0, EGenericError_Underflow, "I32_fromInt(-2147483649)" },
	{ (-2147483647 - 1), true, (-2147483647 - 1), EGenericError_None, "I32_fromInt(-2147483648)" },
	{ 2147483647, true, 2147483647, EGenericError_None, "I32_fromInt(2147483647)" },
	{ 2147483648, false, 0, EGenericError_Overflow, "I32_fromInt(2147483648)" },
	{ I64_MAX, false, 0, EGenericError_Overflow, "I32_fromInt(I64_MAX)" },
};

//U16_fromInt: v outside [0, 65535] must fail with the error named; *res keeps its
// sentinel (42405) after a refusal.
static const TypeCastSafeIntFromIntRow typeCastSafeIntU16fromIntRows[] = {
	{ I64_MIN, false, 0, EGenericError_Underflow, "U16_fromInt(I64_MIN)" },
	{ -1, false, 0, EGenericError_Underflow, "U16_fromInt(-1)" },
	{ 0, true, 0, EGenericError_None, "U16_fromInt(0)" },
	{ 65535, true, 65535, EGenericError_None, "U16_fromInt(65535)" },
	{ 65536, false, 0, EGenericError_Overflow, "U16_fromInt(65536)" },
	{ I64_MAX, false, 0, EGenericError_Overflow, "U16_fromInt(I64_MAX)" },
};

//U32_fromInt: v outside [0, 4294967295] must fail with the error named; *res keeps its
// sentinel (2779096485) after a refusal.
static const TypeCastSafeIntFromIntRow typeCastSafeIntU32fromIntRows[] = {
	{ I64_MIN, false, 0, EGenericError_Underflow, "U32_fromInt(I64_MIN)" },
	{ -1, false, 0, EGenericError_Underflow, "U32_fromInt(-1)" },
	{ 0, true, 0, EGenericError_None, "U32_fromInt(0)" },
	{ 4294967295, true, 4294967295, EGenericError_None, "U32_fromInt(4294967295)" },
	{ 4294967296, false, 0, EGenericError_Overflow, "U32_fromInt(4294967296)" },
	{ I64_MAX, false, 0, EGenericError_Overflow, "U32_fromInt(I64_MAX)" },
};

//U64_fromInt: v outside [0, I64_MAX] must fail with the error named; *res keeps its
// sentinel (11936128518282651045) after a refusal.
static const TypeCastSafeIntFromIntRow typeCastSafeIntU64fromIntRows[] = {
	{ I64_MIN, false, 0, EGenericError_Underflow, "U64_fromInt(I64_MIN)" },
	{ -1, false, 0, EGenericError_Underflow, "U64_fromInt(-1)" },
	{ 0, true, 0, EGenericError_None, "U64_fromInt(0)" },
	{ I64_MAX, true, I64_MAX, EGenericError_None, "U64_fromInt(I64_MAX)" },
};

//I16_fromUInt: v outside [0, 32767] must fail with the error named; *res keeps its
// sentinel (23130) after a refusal.
static const TypeCastSafeIntFromUIntRow typeCastSafeIntI16fromUIntRows[] = {
	{ 0, true, 0, EGenericError_None, "I16_fromUInt(0)" },
	{ 32767, true, 32767, EGenericError_None, "I16_fromUInt(32767)" },
	{ 32768, false, 0, EGenericError_Overflow, "I16_fromUInt(32768)" },
	{ U64_MAX - 1, false, 0, EGenericError_Overflow, "I16_fromUInt(U64_MAX - 1)" },
	{ U64_MAX, false, 0, EGenericError_Overflow, "I16_fromUInt(U64_MAX)" },
};

//I32_fromUInt: v outside [0, 2147483647] must fail with the error named; *res keeps its
// sentinel (1515870810) after a refusal.
static const TypeCastSafeIntFromUIntRow typeCastSafeIntI32fromUIntRows[] = {
	{ 0, true, 0, EGenericError_None, "I32_fromUInt(0)" },
	{ 2147483647, true, 2147483647, EGenericError_None, "I32_fromUInt(2147483647)" },
	{ 2147483648, false, 0, EGenericError_Overflow, "I32_fromUInt(2147483648)" },
	{ U64_MAX - 1, false, 0, EGenericError_Overflow, "I32_fromUInt(U64_MAX - 1)" },
	{ U64_MAX, false, 0, EGenericError_Overflow, "I32_fromUInt(U64_MAX)" },
};

//I64_fromUInt: v outside [0, I64_MAX] must fail with the error named; *res keeps its
// sentinel (6510615555426900570) after a refusal.
static const TypeCastSafeIntFromUIntRow typeCastSafeIntI64fromUIntRows[] = {
	{ 0, true, 0, EGenericError_None, "I64_fromUInt(0)" },
	{ I64_MAX, true, I64_MAX, EGenericError_None, "I64_fromUInt(I64_MAX)" },
	{ (U64) 1 << 63, false, 0, EGenericError_Overflow, "I64_fromUInt(2^63)" },
	{ U64_MAX - 1, false, 0, EGenericError_Overflow, "I64_fromUInt(U64_MAX - 1)" },
	{ U64_MAX, false, 0, EGenericError_Overflow, "I64_fromUInt(U64_MAX)" },
};

//U16_fromUInt: v outside [0, 65535] must fail with the error named; *res keeps its
// sentinel (42405) after a refusal.
static const TypeCastSafeIntFromUIntRow typeCastSafeIntU16fromUIntRows[] = {
	{ 0, true, 0, EGenericError_None, "U16_fromUInt(0)" },
	{ 65535, true, 65535, EGenericError_None, "U16_fromUInt(65535)" },
	{ 65536, false, 0, EGenericError_Overflow, "U16_fromUInt(65536)" },
	{ U64_MAX - 1, false, 0, EGenericError_Overflow, "U16_fromUInt(U64_MAX - 1)" },
	{ U64_MAX, false, 0, EGenericError_Overflow, "U16_fromUInt(U64_MAX)" },
};

//U32_fromUInt: v outside [0, 4294967295] must fail with the error named; *res keeps its
// sentinel (2779096485) after a refusal.
static const TypeCastSafeIntFromUIntRow typeCastSafeIntU32fromUIntRows[] = {
	{ 0, true, 0, EGenericError_None, "U32_fromUInt(0)" },
	{ 4294967295, true, 4294967295, EGenericError_None, "U32_fromUInt(4294967295)" },
	{ 4294967296, false, 0, EGenericError_Overflow, "U32_fromUInt(4294967296)" },
	{ U64_MAX - 1, false, 0, EGenericError_Overflow, "U32_fromUInt(U64_MAX - 1)" },
	{ U64_MAX, false, 0, EGenericError_Overflow, "U32_fromUInt(U64_MAX)" },
};

} // namespace

//Runs every row of a safe int cast table: the cast must return row.ok, leave *res at the sentinel after
// a refusal and fill e_rr with row.err; each row starts from Error_none() so the check is not vacuous.
#define TestTypeCastSafeIntRows(test, fn, type, sentinel, rows) do {                                                    \
	const U64 rowCount = (U64) (sizeof(rows) / sizeof((rows)[0]));                                                      \
									\
	for(U64 ri = 0; ri < rowCount; ++ri) {                                                                              \
		const auto row = rows[ri];                                                                                      \
		const type expect = row.ok ? (type) row.exp : sentinel;                                                         \
		type out = sentinel;                                                                                            \
		Error err = Error_none();                                                                                       \
						\
		Test_assert(test, row.name, fn(row.v, &out, &err) == row.ok && out == expect && err.genericError == row.err);   \
	}                                                                                                                   \
} while(0)

//One out-of-range call with e_rr NULL per refusal site: a refusal must return false even when there
// is no Error to fill. The res NULL sites are covered by TestTypeCastSafeIntNullRes below.
#define TestTypeCastSafeIntNullErr(test, fn, type, sentinel, v) do {                                                    \
	type out = sentinel;                                                                                                \
					\
	Test_assert(test, #fn "_nullErr", !fn(v, &out, NULL));                                                              \
} while(0)

//res = NULL must refuse with EGenericError_NullPointer, and must not crash with e_rr NULL either.
//v = 0 is in range for every function, so the null check is the only possible refusal.
#define TestTypeCastSafeIntNullRes(test, fn) do {                                                                       \
	Error err = Error_none();                                                                                           \
					\
	Test_assert(test, #fn "_nullRes", !fn(0, NULL, &err) && err.genericError == EGenericError_NullPointer);             \
	Test_assert(test, #fn "_nullRes", !fn(0, NULL, NULL));                                                              \
} while(0)

extern "C" void Test_typeCastSafeIntRows(oxc::c::Test *test) {

	using namespace oxc::c;

	Test_setModule(test, "Safe int cast fromInt rows");

	TestTypeCastSafeIntRows(test, I16_fromInt, I16, (I16) 0x5A5A, typeCastSafeIntI16fromIntRows);
	TestTypeCastSafeIntRows(test, I32_fromInt, I32, (I32) 0x5A5A5A5A, typeCastSafeIntI32fromIntRows);
	TestTypeCastSafeIntRows(test, U16_fromInt, U16, (U16) 0xA5A5, typeCastSafeIntU16fromIntRows);
	TestTypeCastSafeIntRows(test, U32_fromInt, U32, (U32) 0xA5A5A5A5, typeCastSafeIntU32fromIntRows);
	TestTypeCastSafeIntRows(test, U64_fromInt, U64, (U64) 0xA5A5A5A5A5A5A5A5, typeCastSafeIntU64fromIntRows);

	Test_setModule(test, "Safe int cast fromUInt rows");

	TestTypeCastSafeIntRows(test, I16_fromUInt, I16, (I16) 0x5A5A, typeCastSafeIntI16fromUIntRows);
	TestTypeCastSafeIntRows(test, I32_fromUInt, I32, (I32) 0x5A5A5A5A, typeCastSafeIntI32fromUIntRows);
	TestTypeCastSafeIntRows(test, I64_fromUInt, I64, (I64) 0x5A5A5A5A5A5A5A5A, typeCastSafeIntI64fromUIntRows);
	TestTypeCastSafeIntRows(test, U16_fromUInt, U16, (U16) 0xA5A5, typeCastSafeIntU16fromUIntRows);
	TestTypeCastSafeIntRows(test, U32_fromUInt, U32, (U32) 0xA5A5A5A5, typeCastSafeIntU32fromUIntRows);

	Test_setModule(test, "Safe int cast null res");

	TestTypeCastSafeIntNullRes(test, I16_fromInt);
	TestTypeCastSafeIntNullRes(test, I16_fromUInt);
	TestTypeCastSafeIntNullRes(test, I32_fromInt);
	TestTypeCastSafeIntNullRes(test, I32_fromUInt);
	TestTypeCastSafeIntNullRes(test, I64_fromUInt);
	TestTypeCastSafeIntNullRes(test, U16_fromInt);
	TestTypeCastSafeIntNullRes(test, U16_fromUInt);
	TestTypeCastSafeIntNullRes(test, U32_fromInt);
	TestTypeCastSafeIntNullRes(test, U32_fromUInt);
	TestTypeCastSafeIntNullRes(test, U64_fromInt);

	Test_setModule(test, "Safe int cast null e_rr");

	//One refusal per site: signed casts have an underflow and an overflow site, unsigned casts only
	// overflow, and U64_fromInt has no live overflow site; each site expands the same retError NULL guard.
	TestTypeCastSafeIntNullErr(test, I16_fromInt, I16, (I16) 0x5A5A, -32769);
	TestTypeCastSafeIntNullErr(test, I16_fromInt, I16, (I16) 0x5A5A, 32768);
	TestTypeCastSafeIntNullErr(test, I32_fromInt, I32, (I32) 0x5A5A5A5A, -2147483649);
	TestTypeCastSafeIntNullErr(test, I32_fromInt, I32, (I32) 0x5A5A5A5A, 2147483648);
	TestTypeCastSafeIntNullErr(test, U16_fromInt, U16, (U16) 0xA5A5, -1);
	TestTypeCastSafeIntNullErr(test, U16_fromInt, U16, (U16) 0xA5A5, 65536);
	TestTypeCastSafeIntNullErr(test, U32_fromInt, U32, (U32) 0xA5A5A5A5, -1);
	TestTypeCastSafeIntNullErr(test, U32_fromInt, U32, (U32) 0xA5A5A5A5, 4294967296);
	TestTypeCastSafeIntNullErr(test, U64_fromInt, U64, (U64) 0xA5A5A5A5A5A5A5A5, -1);
	TestTypeCastSafeIntNullErr(test, I16_fromUInt, I16, (I16) 0x5A5A, 32768);
	TestTypeCastSafeIntNullErr(test, I32_fromUInt, I32, (I32) 0x5A5A5A5A, 2147483648);
	TestTypeCastSafeIntNullErr(test, I64_fromUInt, I64, (I64) 0x5A5A5A5A5A5A5A5A, (U64) 1 << 63);
	TestTypeCastSafeIntNullErr(test, U16_fromUInt, U16, (U16) 0xA5A5, 65536);
	TestTypeCastSafeIntNullErr(test, U32_fromUInt, U32, (U32) 0xA5A5A5A5, 4294967296);
}
