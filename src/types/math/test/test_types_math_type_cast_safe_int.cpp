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

#include "types/base/error.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/constants.h"
	#include "types/math/type_cast_safe.h"
}}

//Boundary rows for the safe int casts of I16/I32/I64/U16/U32/U64. A value outside [type_MIN, type_MAX]
// must fail with the named error and leave *res alone; a value inside must succeed.

using namespace oxc::c;

namespace {

	//One cast row: input, expected success, expected value and the error a refusal must give.
	struct TypeCastSafeIntFromIntRow {
		I64 v;
		Bool ok;
		I64 exp;
		EGenericError err;
		const C8 *name;
	};

	//exp is I64 because every success value of these casts fits in I64.
	struct TypeCastSafeIntFromUIntRow {
		U64 v;
		Bool ok;
		I64 exp;
		EGenericError err;
		const C8 *name;
	};

	static const TypeCastSafeIntFromIntRow typeCastSafeIntI16fromIntRows[] = {
		{ -32769, false, 0, EGenericError_Underflow, "I16_fromInt(-32769)" },
		{ -32768, true, -32768, EGenericError_None, "I16_fromInt(-32768)" },
		{ 32767, true, 32767, EGenericError_None, "I16_fromInt(32767)" },
		{ 32768, false, 0, EGenericError_Overflow, "I16_fromInt(32768)" }
	};

	static const TypeCastSafeIntFromIntRow typeCastSafeIntI32fromIntRows[] = {
		{ -2147483649, false, 0, EGenericError_Underflow, "I32_fromInt(-2147483649)" },
		{ (-2147483647 - 1), true, (-2147483647 - 1), EGenericError_None, "I32_fromInt(-2147483648)" },
		{ 2147483647, true, 2147483647, EGenericError_None, "I32_fromInt(2147483647)" },
		{ 2147483648, false, 0, EGenericError_Overflow, "I32_fromInt(2147483648)" }
	};

	static const TypeCastSafeIntFromIntRow typeCastSafeIntU16fromIntRows[] = {
		{ -1, false, 0, EGenericError_Underflow, "U16_fromInt(-1)" },
		{ 0, true, 0, EGenericError_None, "U16_fromInt(0)" },
		{ 65535, true, 65535, EGenericError_None, "U16_fromInt(65535)" },
		{ 65536, false, 0, EGenericError_Overflow, "U16_fromInt(65536)" }
	};

	static const TypeCastSafeIntFromIntRow typeCastSafeIntU32fromIntRows[] = {
		{ -1, false, 0, EGenericError_Underflow, "U32_fromInt(-1)" },
		{ 0, true, 0, EGenericError_None, "U32_fromInt(0)" },
		{ 4294967295, true, 4294967295, EGenericError_None, "U32_fromInt(4294967295)" },
		{ 4294967296, false, 0, EGenericError_Overflow, "U32_fromInt(4294967296)" }
	};

	static const TypeCastSafeIntFromIntRow typeCastSafeIntU64fromIntRows[] = {
		{ -1, false, 0, EGenericError_Underflow, "U64_fromInt(-1)" },
		{ 0, true, 0, EGenericError_None, "U64_fromInt(0)" },
		{ I64_MAX, true, I64_MAX, EGenericError_None, "U64_fromInt(I64_MAX)" }
	};

	static const TypeCastSafeIntFromUIntRow typeCastSafeIntI16fromUIntRows[] = {
		{ 32767, true, 32767, EGenericError_None, "I16_fromUInt(32767)" },
		{ 32768, false, 0, EGenericError_Overflow, "I16_fromUInt(32768)" }
	};

	static const TypeCastSafeIntFromUIntRow typeCastSafeIntI32fromUIntRows[] = {
		{ 2147483647, true, 2147483647, EGenericError_None, "I32_fromUInt(2147483647)" },
		{ 2147483648, false, 0, EGenericError_Overflow, "I32_fromUInt(2147483648)" }
	};

	static const TypeCastSafeIntFromUIntRow typeCastSafeIntI64fromUIntRows[] = {
		{ I64_MAX, true, I64_MAX, EGenericError_None, "I64_fromUInt(I64_MAX)" },
		{ (U64) 1 << 63, false, 0, EGenericError_Overflow, "I64_fromUInt(2^63)" }
	};

	static const TypeCastSafeIntFromUIntRow typeCastSafeIntU16fromUIntRows[] = {
		{ 65535, true, 65535, EGenericError_None, "U16_fromUInt(65535)" },
		{ 65536, false, 0, EGenericError_Overflow, "U16_fromUInt(65536)" }
	};

	static const TypeCastSafeIntFromUIntRow typeCastSafeIntU32fromUIntRows[] = {
		{ 4294967295, true, 4294967295, EGenericError_None, "U32_fromUInt(4294967295)" },
		{ 4294967296, false, 0, EGenericError_Overflow, "U32_fromUInt(4294967296)" }
	};

	//Runs one cast table; *res starts at the sentinel, which a refusal has to leave there.
	//cast is a lambda calling the C function: a C++ function pointer to C code trips -fsanitize=function.
	template<typename T, typename Cast, typename Row, U64 N>
	static void Test_typeCastSafeIntRun(Test *test, const Cast cast, const T sentinel, const Row (&rows)[N]) {
		for(const Row &row : rows) {
			const T expect = row.ok ? (T) row.exp : sentinel;
			T out = sentinel;
			Error err = Error_none();
			Test_assert(test, row.name, cast(row.v, &out, &err) == row.ok && out == expect && err.genericError == row.err);
		}
	}

	//res = NULL must refuse with EGenericError_NullPointer. 0 is in range for every cast.
	template<typename Cast>
	static void Test_typeCastSafeIntNullRes(Test *test, const C8 *name, const Cast cast) {
		Error err = Error_none();
		Test_assert(test, name, !cast(&err) && err.genericError == EGenericError_NullPointer);
	}

} // namespace

extern "C" void Test_typeCastSafeIntRows(Test *test) {

	Test_setModule(test, "Safe int cast fromInt rows");

	Test_typeCastSafeIntRun(
		test, [](I64 v, I16 *res, Error *e) { return I16_fromInt(v, res, e); }, (I16) 0x5A5A, typeCastSafeIntI16fromIntRows
	);

	Test_typeCastSafeIntRun(
		test, [](I64 v, I32 *res, Error *e) { return I32_fromInt(v, res, e); }, (I32) 0x5A5A5A5A, typeCastSafeIntI32fromIntRows
	);

	Test_typeCastSafeIntRun(
		test, [](I64 v, U16 *res, Error *e) { return U16_fromInt(v, res, e); }, (U16) 0xA5A5, typeCastSafeIntU16fromIntRows
	);

	Test_typeCastSafeIntRun(
		test, [](I64 v, U32 *res, Error *e) { return U32_fromInt(v, res, e); }, (U32) 0xA5A5A5A5, typeCastSafeIntU32fromIntRows
	);

	Test_typeCastSafeIntRun(
		test, [](I64 v, U64 *res, Error *e) { return U64_fromInt(v, res, e); },
		(U64) 0xA5A5A5A5A5A5A5A5, typeCastSafeIntU64fromIntRows
	);

	Test_setModule(test, "Safe int cast fromUInt rows");

	Test_typeCastSafeIntRun(
		test, [](U64 v, I16 *res, Error *e) { return I16_fromUInt(v, res, e); }, (I16) 0x5A5A, typeCastSafeIntI16fromUIntRows
	);

	Test_typeCastSafeIntRun(
		test, [](U64 v, I32 *res, Error *e) { return I32_fromUInt(v, res, e); },
		(I32) 0x5A5A5A5A, typeCastSafeIntI32fromUIntRows
	);

	Test_typeCastSafeIntRun(
		test, [](U64 v, I64 *res, Error *e) { return I64_fromUInt(v, res, e); },
		(I64) 0x5A5A5A5A5A5A5A5A, typeCastSafeIntI64fromUIntRows
	);

	Test_typeCastSafeIntRun(
		test, [](U64 v, U16 *res, Error *e) { return U16_fromUInt(v, res, e); }, (U16) 0xA5A5, typeCastSafeIntU16fromUIntRows
	);

	Test_typeCastSafeIntRun(
		test, [](U64 v, U32 *res, Error *e) { return U32_fromUInt(v, res, e); },
		(U32) 0xA5A5A5A5, typeCastSafeIntU32fromUIntRows
	);

	Test_setModule(test, "Safe int cast null res");

	Test_typeCastSafeIntNullRes(test, "I16_fromInt_nullRes", [](Error *e) { return I16_fromInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "I16_fromUInt_nullRes", [](Error *e) { return I16_fromUInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "I32_fromInt_nullRes", [](Error *e) { return I32_fromInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "I32_fromUInt_nullRes", [](Error *e) { return I32_fromUInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "I64_fromUInt_nullRes", [](Error *e) { return I64_fromUInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "U16_fromInt_nullRes", [](Error *e) { return U16_fromInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "U16_fromUInt_nullRes", [](Error *e) { return U16_fromUInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "U32_fromInt_nullRes", [](Error *e) { return U32_fromInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "U32_fromUInt_nullRes", [](Error *e) { return U32_fromUInt(0, NULL, e); });
	Test_typeCastSafeIntNullRes(test, "U64_fromInt_nullRes", [](Error *e) { return U64_fromInt(0, NULL, e); });

	Test_setModule(test, "Safe int cast null e_rr");

	//A refusal with no Error to fill still returns false, on the underflow and on the overflow site.

	I16 out = (I16) 0x5A5A;
	Test_assert(test, "I16_fromInt_nullErr underflow", !I16_fromInt(-32769, &out, NULL));
	Test_assert(test, "I16_fromInt_nullErr overflow", !I16_fromInt(32768, &out, NULL));
}
