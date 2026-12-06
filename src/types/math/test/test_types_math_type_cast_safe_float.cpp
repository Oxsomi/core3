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

//types/math/test/test_types_math_type_cast_safe_float.cpp
//Migrated from .c to .cpp 12-06 (cpp_famC): same rows/asserts; C++ TU per CPP_MIGRATION.md.

//error.hpp is the C++ wrapper for the error.h that test.h pulls in; it goes first at global
//scope so the system headers it needs (stdbool/stdint/assert) land outside any namespace.
#include "types/base/error.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/constants.h"
	#include "types/math/type_cast.h"
	#include "types/math/type_cast_safe.h"
}}

//Constants, macros and helpers live in an anonymous namespace: internal linkage keeps the
//names from colliding with any other TU; the extern "C" entry below is the only exported symbol.
namespace {

using namespace oxc::c;

//F32 bit patterns from the IEEE-754 oracle (float_oracle.py in the unit folder); NaN, +/-Inf and -0.0 are
//built with them so no row depends on a compiler specific float literal. The F64 rows below use values F64
//represents exactly, so they need no bit patterns.
static const U32 f32NanBits     = 0x7FC00000;
static const U32 f32InfBits     = 0x7F800000;
static const U32 f32NegInfBits  = 0xFF800000;
static const U32 f32NegZeroBits = 0x80000000;

//One assert per case. CastFails resets tempErr, calls the function and checks in one assert that the call
//was refused, the output was left untouched and the error code is the expected one. CastNullRes is the same
//for a null result pointer. Success rows pass e_rr = NULL, which also covers the success with NULL e_rr case.
#define CastOK(test, name, call, val, expected)                                                     \
	Test_assert(test, name, (call) && (val) == (expected))
#define CastFails(test, name, call, val, expected, err)                                             \
	tempErr = Error_none();                                                                         \
	Test_assert(test, name, !(call) && (val) == (expected) && tempErr.genericError == (err))
#define CastNullRes(test, name, call)                                                               \
	tempErr = Error_none();                                                                         \
	Test_assert(test, name, !(call) && tempErr.genericError == EGenericError_NullPointer)

static void Test_typeCastSafeFloatI32(Test *test) {

	Test_setModule(test, "Safe float casts I32");

	I32 i32 = I32_MAX;
	Error tempErr = Error_none();

	//I32_fromFloat: the full set for one type; the other types only get boundary rows in the next group.

	CastOK(test, "I32_fromFloat zero", I32_fromFloat(0.0f, &i32, NULL), i32, 0);
	CastOK(test, "I32_fromFloat one", I32_fromFloat(1.0f, &i32, NULL), i32, 1);
	CastOK(test, "I32_fromFloat MAX exact fit", I32_fromFloat(2147483520.0f, &i32, NULL), i32, 2147483520);
	CastOK(test, "I32_fromFloat MIN exact fit", I32_fromFloat(-2147483648.0f, &i32, NULL), i32, I32_MIN);
	CastOK(test, "I32_fromFloat -0.0", I32_fromFloat(F32_fromU32Bits(f32NegZeroBits), &i32, NULL), i32, 0);

	i32 = I32_MAX;

	CastFails(test, "I32_fromFloat MAX + 1", I32_fromFloat(
		2147483648.0f, &i32, &tempErr
	), i32, I32_MAX, EGenericError_Overflow);
	CastFails(test, "I32_fromFloat ulp below MIN", I32_fromFloat(
		-2147483904.0f, &i32, &tempErr
	), i32, I32_MAX, EGenericError_Underflow);
	CastFails(test, "I32_fromFloat fraction", I32_fromFloat(0.5f, &i32, &tempErr), i32, I32_MAX, EGenericError_NotFound);
	CastFails(test, "I32_fromFloat NaN", I32_fromFloat(
		F32_fromU32Bits(f32NanBits), &i32, &tempErr
	), i32, I32_MAX, EGenericError_NaN);
	CastFails(test, "I32_fromFloat +Inf", I32_fromFloat(
		F32_fromU32Bits(f32InfBits), &i32, &tempErr
	), i32, I32_MAX, EGenericError_NaN);
	CastFails(test, "I32_fromFloat -Inf", I32_fromFloat(
		F32_fromU32Bits(f32NegInfBits), &i32, &tempErr
	), i32, I32_MAX, EGenericError_NaN);

	CastNullRes(test, "I32_fromFloat null res", I32_fromFloat(1.0f, NULL, &tempErr));
	Test_assert(test, "I32_fromFloat null res no e_rr", !I32_fromFloat(1.0f, NULL, NULL));

	Test_assert(test, "I32_fromFloat e_rr null", !I32_fromFloat(2147483648.0f, &i32, NULL) && i32 == I32_MAX);

	//I32_fromDouble: only rows where F64 rounding differs from F32; the other branches are shared.

	CastOK(test, "I32_fromDouble MAX exact fit", I32_fromDouble(2147483647.0, &i32, NULL), i32, I32_MAX);

	i32 = I32_MAX;

	CastFails(test, "I32_fromDouble MIN - 1", I32_fromDouble(
		-2147483649.0, &i32, &tempErr
	), i32, I32_MAX, EGenericError_Underflow);
}

static void Test_typeCastSafeFloatBounds(Test *test) {

	Test_setModule(test, "Safe float casts bounds");

	static const I64 maxFitF32 = (I64) 9223371487098961920;    //Largest F32 below 2^63, exact fit for I64
	static const I64 maxFitF64 = (I64) 9223372036854774784;    //Largest F64 below 2^63, exact fit for I64

	I8 i8 = 127;
	I16 i16 = 32767;
	I64 i64 = I64_MAX;
	U8 u8 = 255;
	U16 u16 = 65535;
	U32 u32 = U32_MAX;
	Error tempErr = Error_none();

	//Boundary rows for the remaining integer types: last value in range and first value out of range on
	//each side. The NaN/Inf/fraction/null set lives in the I32 group; these rows only differ per type in
	//the limit values they exercise. I8/I16/U8/U16 limits are exact in F32, so their F32 rows cover both
	//float widths and the F64 rows would restate the same branches.

	CastOK(test, "I8_fromFloat MAX", I8_fromFloat(127.0f, &i8, NULL), i8, 127);
	CastOK(test, "I8_fromFloat MIN", I8_fromFloat(-128.0f, &i8, NULL), i8, -128);

	i8 = 127;

	CastFails(test, "I8_fromFloat MAX + 1", I8_fromFloat(128.0f, &i8, &tempErr), i8, 127, EGenericError_Overflow);
	CastFails(test, "I8_fromFloat MIN - 1", I8_fromFloat(-129.0f, &i8, &tempErr), i8, 127, EGenericError_Underflow);

	CastOK(test, "I16_fromFloat MAX", I16_fromFloat(32767.0f, &i16, NULL), i16, 32767);
	CastOK(test, "I16_fromFloat MIN", I16_fromFloat(-32768.0f, &i16, NULL), i16, -32768);

	i16 = 32767;

	CastFails(test, "I16_fromFloat MAX + 1", I16_fromFloat(32768.0f, &i16, &tempErr), i16, 32767, EGenericError_Overflow);
	CastFails(test, "I16_fromFloat MIN - 1", I16_fromFloat(-32769.0f, &i16, &tempErr), i16, 32767, EGenericError_Underflow);

	//I64_fromFloat: MAX and MIN are not exact in F32, so the exact-fit rows sit one ulp inside the range.

	CastOK(test, "I64_fromFloat MAX exact fit", I64_fromFloat((F32) maxFitF32, &i64, NULL), i64, maxFitF32);
	CastOK(test, "I64_fromFloat MIN exact fit", I64_fromFloat(-9223372036854775808.0f, &i64, NULL), i64, I64_MIN);

	i64 = I64_MAX;

	CastFails(test, "I64_fromFloat MAX + 1", I64_fromFloat(
		9223372036854775808.0f, &i64, &tempErr
	), i64, I64_MAX, EGenericError_Overflow);
	CastFails(test, "I64_fromFloat MIN ulp", I64_fromFloat(
		-9223373136366403584.0f, &i64, &tempErr
	), i64, I64_MAX, EGenericError_Underflow);

	//I64_fromDouble: only rows where F64 rounding differs from F32.

	CastOK(test, "I64_fromDouble MAX exact fit", I64_fromDouble((F64) maxFitF64, &i64, NULL), i64, maxFitF64);

	i64 = I64_MAX;

	CastFails(test, "I64_fromDouble MIN ulp", I64_fromDouble(
		-9223372036854777856.0, &i64, &tempErr
	), i64, I64_MAX, EGenericError_Underflow);

	//Unsigned types: the low side is any negative value, so one row covers it.

	CastOK(test, "U8_fromFloat MAX", U8_fromFloat(255.0f, &u8, NULL), u8, 255);
	CastOK(test, "U16_fromFloat MAX", U16_fromFloat(65535.0f, &u16, NULL), u16, 65535);

	u8 = 255;
	u16 = 65535;

	CastFails(test, "U8_fromFloat MAX + 1", U8_fromFloat(256.0f, &u8, &tempErr), u8, 255, EGenericError_Overflow);
	CastFails(test, "U8_fromFloat negative one", U8_fromFloat(-1.0f, &u8, &tempErr), u8, 255, EGenericError_Underflow);
	CastFails(test, "U16_fromFloat MAX + 1", U16_fromFloat(65536.0f, &u16, &tempErr), u16, 65535, EGenericError_Overflow);
	CastFails(test, "U16_fromFloat negative one", U16_fromFloat(-1.0f, &u16, &tempErr), u16, 65535, EGenericError_Underflow);

	//U32_fromFloat: MAX is not exact in F32, so the exact-fit row sits one ulp below 2^32.

	CastOK(test, "U32_fromFloat MAX exact fit", U32_fromFloat(4294967040.0f, &u32, NULL), u32, 4294967040);

	u32 = U32_MAX;

	CastFails(test, "U32_fromFloat MAX + 1", U32_fromFloat(
		4294967296.0f, &u32, &tempErr
	), u32, U32_MAX, EGenericError_Overflow);
	CastFails(test, "U32_fromFloat negative one", U32_fromFloat(-1.0f, &u32, &tempErr), u32, U32_MAX, EGenericError_Underflow);

	//U32_fromDouble: U32_MAX is exact in F64 but rounds to 2^32 in F32, so this row is new.

	CastOK(test, "U32_fromDouble MAX exact fit", U32_fromDouble(4294967295.0, &u32, NULL), u32, U32_MAX);
}

static void Test_typeCastSafeFloatToFloat(Test *test) {

	Test_setModule(test, "Safe float casts to float");

	static const U64 lastF32 = 18446742974197923840ULL;    //Largest F32 below 2^64
	static const U64 lastF64 = 18446744073709549568ULL;    //Largest F64 below 2^64, 2^64 - 2048

	F32 f32 = 123;
	F64 f64 = 123;
	Error tempErr = Error_none();

	//F32_fromUInt: only rows that test something new. 2^24+1 and 2^53+1 fail the round-trip check, the
	//last exact value below 2^64 fits and the next one does not, U64_MAX trips the range guard.

	CastOK(test, "F32_fromUInt last exact", F32_fromUInt(lastF32, &f32, NULL), f32, (F32) lastF32);

	f32 = 123;

	CastFails(test, "F32_fromUInt 2^24 + 1", F32_fromUInt(16777217, &f32, &tempErr), f32, 123, EGenericError_NotFound);
	CastFails(test, "F32_fromUInt 2^53 + 1", F32_fromUInt(
		9007199254740993ULL, &f32, &tempErr
	), f32, 123, EGenericError_NotFound);
	CastFails(test, "F32_fromUInt last exact + 1", F32_fromUInt(lastF32 + 1, &f32, &tempErr), f32, 123, EGenericError_NotFound);
	CastFails(test, "F32_fromUInt U64_MAX", F32_fromUInt(U64_MAX, &f32, &tempErr), f32, 123, EGenericError_NotFound);

	CastNullRes(test, "F32_fromUInt null res", F32_fromUInt(1, NULL, &tempErr));
	Test_assert(test, "F32_fromUInt null res no e_rr", !F32_fromUInt(1, NULL, NULL));

	Test_assert(test, "F32_fromUInt e_rr null", !F32_fromUInt(U64_MAX, &f32, NULL) && f32 == 123);

	//F64_fromUInt: 2^24+1 is exact here (unlike F32 above), 2^53+1 is the first integer F64 cannot hold.

	CastOK(test, "F64_fromUInt 2^24 + 1", F64_fromUInt(16777217, &f64, NULL), f64, 16777217.0);
	CastOK(test, "F64_fromUInt last exact", F64_fromUInt(lastF64, &f64, NULL), f64, (F64) lastF64);

	f64 = 123;

	CastFails(test, "F64_fromUInt 2^53 + 1", F64_fromUInt(
		9007199254740993ULL, &f64, &tempErr
	), f64, 123, EGenericError_NotFound);
	CastFails(test, "F64_fromUInt last exact + 1", F64_fromUInt(lastF64 + 1, &f64, &tempErr), f64, 123, EGenericError_NotFound);
	CastFails(test, "F64_fromUInt U64_MAX", F64_fromUInt(U64_MAX, &f64, &tempErr), f64, 123, EGenericError_NotFound);

	CastNullRes(test, "F64_fromUInt null res", F64_fromUInt(1, NULL, &tempErr));
	Test_assert(test, "F64_fromUInt null res no e_rr", !F64_fromUInt(1, NULL, NULL));

	Test_assert(test, "F64_fromUInt e_rr null", !F64_fromUInt(U64_MAX, &f64, NULL) && f64 == 123);
}

} // namespace

extern "C" void Test_typeCastSafeFloat(oxc::c::Test *test) {

	using namespace oxc::c;

	Test_typeCastSafeFloatI32(test);
	Test_typeCastSafeFloatBounds(test);
	Test_typeCastSafeFloatToFloat(test);
}
