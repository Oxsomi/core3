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

//types/base/test/test_types_base_mathi.c

#include "test_types_base_shared.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"

void Test_mathu(Test *test) {

	Test_setModule(test, "Mathu");

	//U32

	//Exps

	Test_assert(test, "U32_exp10", U32_exp10(0) == 1);
	Test_assert(test, "U32_exp10", U32_exp10(1) == 10);
	Test_assert(test, "U32_exp10", U32_exp10(9) == 1000000000);
	Test_assert(test, "U32_exp10 out of bounds", U32_exp10(10) == (U32) -1);

	Test_assert(test, "U32_exp2", U32_exp2(0) == 1);
	Test_assert(test, "U32_exp2", U32_exp2(1) == 2);
	Test_assert(test, "U32_exp2", U32_exp2(31) == 0x80000000);
	Test_assert(test, "U32_exp2 out of bounds", U32_exp2(32) == (U32) -1);

	//Safe div
	
	Test_assert(test, "U32_safeDiv", U32_safeDiv(10, 2) == 5);
	Test_assert(test, "U32_safeDiv", U32_safeDiv(7, 0) == 0);
	Test_assert(test, "U32_safeDiv", U32_safeDiv(0, 5) == 0);

	//ROR / ROL (Rotate right/left)

	Test_assert(test, "U32_rol", U32_rol(1, 1) == 2);
	Test_assert(test, "U32_ror", U32_ror(2, 1) == 1);

	Test_assert(test, "U32_rol", U32_rol(0xDEADBEEF, 16) == 0xBEEFDEAD);
	Test_assert(test, "U32_ror", U32_ror(0xDEADBEEF, 16) == 0xBEEFDEAD);
	Test_assert(test, "U32_rol", U32_rol(0xDEADBEEF, 8) == 0xADBEEFDE);
	Test_assert(test, "U32_ror", U32_ror(0xDEADBEEF, 8) == 0xEFDEADBE);

	Test_assert(test, "U32_rol round", U32_ror(U32_rol(0xDEADBEEF, 7), 7) == 0xDEADBEEF);
	Test_assert(test, "U32_ror round", U32_rol(U32_ror(0xDEADBEEF, 13), 13) == 0xDEADBEEF);

	Test_assert(test, "U32_rol", U32_rol(0xABCDu, 0) == 0xABCDu);
	Test_assert(test, "U32_ror", U32_ror(0xABCDu, 0) == 0xABCDu);

	//U64

	Test_assert(test, "U64_exp10", U64_exp10(0) == 1);
	Test_assert(test, "U64_exp10", U64_exp10(19) == UINT64_C(10000000000000000000));
	Test_assert(test, "U64_exp10", U64_exp10(20) == (U64) -1);

	Test_assert(test, "U64_exp2", U64_exp2(0) == 1);
	Test_assert(test, "U64_exp2", U64_exp2(63) == UINT64_C(0x8000000000000000));
	Test_assert(test, "U64_exp2", U64_exp2(64) == (U64) -1);

	Test_assert(test, "U64_safeDiv", U64_safeDiv(100, 10) == 10);
	Test_assert(test, "U64_safeDiv", U64_safeDiv(1, 0) == 0);

	Test_assert(test, "U64_rol", U64_rol(0xDEADBEEFCAFEBABE, 8) == 0xADBEEFCAFEBABEDE);
	Test_assert(test, "U64_ror", U64_ror(0xDEADBEEFCAFEBABE, 8) == 0xBEDEADBEEFCAFEBA);

	//U16

	Test_assert(test, "U16_exp10", U16_exp10(0) == 1);
	Test_assert(test, "U16_exp10", U16_exp10(4) == 10000);
	Test_assert(test, "U16_exp10", U16_exp10(5) == (U16) -1);

	Test_assert(test, "U16_exp2", U16_exp2(0) == 1);
	Test_assert(test, "U16_exp2", U16_exp2(15) == 0x8000u);
	Test_assert(test, "U16_exp2", U16_exp2(16) == (U16) -1);

	Test_assert(test, "U16_safeDiv", U16_safeDiv(100, 4) == 25);
	Test_assert(test, "U16_safeDiv", U16_safeDiv(100, 0) == 0);

	//U8

	Test_assert(test, "U8_exp10", U8_exp10(0) == 1);
	Test_assert(test, "U8_exp10", U8_exp10(2) == 100);
	Test_assert(test, "U8_exp10", U8_exp10(3) == (U8) -1);

	Test_assert(test, "U8_exp2", U8_exp2(0) == 1);
	Test_assert(test, "U8_exp2", U8_exp2(7) == 128);
	Test_assert(test, "U8_exp2", U8_exp2(8) == (U8) -1);

	Test_assert(test, "U8_safeDiv", U8_safeDiv(200, 4) == 50);
	Test_assert(test, "U8_safeDiv", U8_safeDiv(200, 0) == 0);

	//Compare takes pointers to the values

	{
		const U32 u32Small = 1, u32Large = 0xFFFFFFFE, u32Max = U32_MAX, u32Zero = 0;
		const U64 u64Small = 1, u64Large = UINT64_C(0xFFFFFFFFFFFFFFFE), u64Max = U64_MAX, u64Zero = 0;
		const U8 u8Small = 1, u8Large = 200, u8Min = 0, u8Max = U8_MAX;
		const U16 u16Small = 1, u16Zero = 0, u16Max = U16_MAX;

		Test_assert(test, "U32_compare Lt", U32_compare(&u32Small, &u32Large, NULL) == ECompareResult_Lt);
		Test_assert(test, "U32_compare Gt", U32_compare(&u32Large, &u32Small, NULL) == ECompareResult_Gt);
		Test_assert(test, "U32_compare Eq", U32_compare(&u32Large, &u32Large, NULL) == ECompareResult_Eq);
		Test_assert(test, "U32_compare max", U32_compare(&u32Max, &u32Zero, NULL) == ECompareResult_Gt);

		Test_assert(test, "U64_compare Lt", U64_compare(&u64Small, &u64Large, NULL) == ECompareResult_Lt);
		Test_assert(test, "U64_compare Gt", U64_compare(&u64Large, &u64Small, NULL) == ECompareResult_Gt);
		Test_assert(test, "U64_compare Eq", U64_compare(&u64Large, &u64Large, NULL) == ECompareResult_Eq);
		Test_assert(test, "U64_compare max", U64_compare(&u64Max, &u64Zero, NULL) == ECompareResult_Gt);

		Test_assert(test, "U8_compare", U8_compare(&u8Small, &u8Large, NULL) == ECompareResult_Lt);
		Test_assert(test, "U8_compare Eq", U8_compare(&u8Large, &u8Large, NULL) == ECompareResult_Eq);
		Test_assert(test, "U8_compare extremes Lt", U8_compare(&u8Min, &u8Max, NULL) == ECompareResult_Lt);
		Test_assert(test, "U8_compare extremes Gt", U8_compare(&u8Max, &u8Min, NULL) == ECompareResult_Gt);

		Test_assert(test, "U16_compare Lt", U16_compare(&u16Small, &u16Max, NULL) == ECompareResult_Lt);
		Test_assert(test, "U16_compare Gt", U16_compare(&u16Max, &u16Small, NULL) == ECompareResult_Gt);
		Test_assert(test, "U16_compare Eq", U16_compare(&u16Max, &u16Max, NULL) == ECompareResult_Eq);
		Test_assert(test, "U16_compare zero", U16_compare(&u16Zero, &u16Max, NULL) == ECompareResult_Lt);
	}

	//Bits, at both ends of every width and in between

	Test_assert(test, "U64_bitCount", U64_bitCount(0) == 0);
	Test_assert(test, "U64_bitCount", U64_bitCount(1) == 1);
	Test_assert(test, "U64_bitCount", U64_bitCount(U64_MAX) == 64);
	Test_assert(test, "U64_bitCount", U64_bitCount(UINT64_C(0x8000000000000001)) == 2);
	Test_assert(test, "U64_bitCount", U64_bitCount(UINT64_C(0xF0F0F0F0F0F0F0F0)) == 32);
	Test_assert(test, "U64_bitCount", U64_bitCount(UINT64_C(0xDEADBEEFCAFEBABE)) == 46);

	Test_assert(test, "U64_bitScan none", U64_bitScan(0) == U8_MAX);
	Test_assert(test, "U64_bitScan", U64_bitScan(1) == 0);
	Test_assert(test, "U64_bitScan", U64_bitScan(0xF0) == 7);
	Test_assert(test, "U64_bitScan", U64_bitScan(UINT64_C(0x0000000100000000)) == 32);
	Test_assert(test, "U64_bitScan", U64_bitScan(UINT64_C(0x8000000000000001)) == 63);

	Test_assert(test, "U64_bitScanReverse none", U64_bitScanReverse(0) == U8_MAX);
	Test_assert(test, "U64_bitScanReverse", U64_bitScanReverse(1) == 0);
	Test_assert(test, "U64_bitScanReverse", U64_bitScanReverse(0xF0) == 4);
	Test_assert(test, "U64_bitScanReverse", U64_bitScanReverse(UINT64_C(0x0000000100000000)) == 32);
	Test_assert(test, "U64_bitScanReverse", U64_bitScanReverse(UINT64_C(0x8000000000000000)) == 63);

	Test_assert(test, "U32_bitCount", U32_bitCount(U32_MAX) == 32);
	Test_assert(test, "U32_bitCount", U32_bitCount(0x80000001) == 2);
	Test_assert(test, "U32_bitScan none", U32_bitScan(0) == U8_MAX);
	Test_assert(test, "U32_bitScan", U32_bitScan(0x80000001) == 31);
	Test_assert(test, "U32_bitScanReverse", U32_bitScanReverse(0x80000000) == 31);
	Test_assert(test, "U32_bitScanReverse", U32_bitScanReverse(0x00010100) == 8);

	Test_assert(test, "U16_bitCount", U16_bitCount(U16_MAX) == 16);
	Test_assert(test, "U16_bitScan", U16_bitScan(0x8001) == 15);
	Test_assert(test, "U16_bitScanReverse", U16_bitScanReverse(0x8000) == 15);

	Test_assert(test, "U8_bitCount", U8_bitCount(U8_MAX) == 8);
	Test_assert(test, "U8_bitScan", U8_bitScan(0x81) == 7);
	Test_assert(test, "U8_bitScanReverse none", U8_bitScanReverse(0) == U8_MAX);
	Test_assert(test, "U8_bitScanReverse", U8_bitScanReverse(0x80) == 7);
}

void Test_mathi(Test *test) {

	Test_setModule(test, "Mathi");

	//I32

	//Exp

	Test_assert(test, "I32_exp10", I32_exp10(0) == 1);
	Test_assert(test, "I32_exp10", I32_exp10(9) == 1000000000);
	Test_assert(test, "I32_exp10", I32_exp10(10) == -1);
	Test_assert(test, "I32_exp10", I32_exp10(-1) == -1);

	Test_assert(test, "I32_exp2", I32_exp2(0) == 1);
	Test_assert(test, "I32_exp2", I32_exp2(30) == 0x40000000);
	Test_assert(test, "I32_exp2", I32_exp2(31) == -1);
	Test_assert(test, "I32_exp2", I32_exp2(-1) == -1);

	//Abs
	
	Test_assert(test, "I32_abs", I32_abs(0) == 0);
	Test_assert(test, "I32_abs", I32_abs(5) == 5);
	Test_assert(test, "I32_abs", I32_abs(-5) == 5);
	Test_assert(test, "I32_abs", I32_abs(-100) == 100);

	//abs(T_MIN) has no representable positive result, so it must wrap back to T_MIN (defined, not UB).

	Test_assert(test, "I32_abs I32_MIN", I32_abs(I32_MIN) == I32_MIN);

	//Safe div
	
	Test_assert(test, "I32_safeDiv", I32_safeDiv(9, 3) == 3);
	Test_assert(test, "I32_safeDiv", I32_safeDiv(-9, -3) == 3);
	Test_assert(test, "I32_safeDiv", I32_safeDiv(-9, 3) == -3);
	Test_assert(test, "I32_safeDiv", I32_safeDiv(9, -3) == -3);
	Test_assert(test, "I32_safeDiv", I32_safeDiv(9, 0) == 0);
	{
		volatile I32 min32 = I32_MIN, neg1 = -1, neg2 = -2, pos2 = 2;
		Test_assert(test, "I32_safeDiv min/-1", I32_safeDiv(min32, neg1) == I32_MAX);
		Test_assert(test, "I32_safeDiv min/0", I32_safeDiv(min32, 0) == 0);
		Test_assert(test, "I32_safeDiv min/1", I32_safeDiv(min32, 1) == I32_MIN);
		Test_assert(test, "I32_safeDiv min/-2", I32_safeDiv(min32, neg2) == 0x40000000);
		Test_assert(test, "I32_safeDiv min/2", I32_safeDiv(min32, pos2) == -0x40000000);
	}

	//I64

	Test_assert(test, "I64_exp10", I64_exp10(0) == 1);
	Test_assert(test, "I64_exp10", I64_exp10(18) == 1000000000000000000);
	Test_assert(test, "I64_exp10", I64_exp10(19) == -1);
	Test_assert(test, "I64_exp10", I64_exp10(-1) == -1);

	Test_assert(test, "I64_exp2", I64_exp2(0) == 1);
	Test_assert(test, "I64_exp2", I64_exp2(62) == 0x4000000000000000);
	Test_assert(test, "I64_exp2", I64_exp2(63) == -1);
	Test_assert(test, "I64_exp2", I64_exp2(-1) == -1);

	Test_assert(test, "I64_abs", I64_abs(0) == 0);
	Test_assert(test, "I64_abs", I64_abs(1) == 1);
	Test_assert(test, "I64_abs", I64_abs(-1) == 1);
	Test_assert(test, "I64_abs", I64_abs(-1000000000) == 1000000000);
	Test_assert(test, "I64_abs I64_MIN", I64_abs(I64_MIN) == I64_MIN);

	Test_assert(test, "I64_safeDiv", I64_safeDiv(100, 7) == 14);
	Test_assert(test, "I64_safeDiv", I64_safeDiv(100, 0) == 0);
	Test_assert(test, "I64_safeDiv min/-1", I64_safeDiv(I64_MIN, -1) == I64_MAX);

	//I16

	Test_assert(test, "I16_exp10", I16_exp10(0) == 1);
	Test_assert(test, "I16_exp10", I16_exp10(4) == 10000);
	Test_assert(test, "I16_exp10", I16_exp10(5) == -1);
	Test_assert(test, "I16_exp10", I16_exp10(-1) == -1);

	Test_assert(test, "I16_exp2", I16_exp2(0) == 1);
	Test_assert(test, "I16_exp2", I16_exp2(14) == 0x4000);
	Test_assert(test, "I16_exp2", I16_exp2(15) == -1);
	Test_assert(test, "I16_exp2", I16_exp2(-1) == -1);

	Test_assert(test, "I16_abs", I16_abs(0) == 0);
	Test_assert(test, "I16_abs", I16_abs(32767) == 32767);
	Test_assert(test, "I16_abs", I16_abs(-32767) == 32767);
	Test_assert(test, "I16_abs I16_MIN", I16_abs(I16_MIN) == I16_MIN);
	Test_assert(test, "I16_safeDiv", I16_safeDiv(100, 5) == 20);
	Test_assert(test, "I16_safeDiv", I16_safeDiv(100, 0) == 0);
	Test_assert(test, "I16_safeDiv min/-1", I16_safeDiv(I16_MIN, -1) == I16_MAX);

	//I8

	Test_assert(test, "I8_exp10", I8_exp10(0) == 1);
	Test_assert(test, "I8_exp10", I8_exp10(2) == 100);
	Test_assert(test, "I8_exp10", I8_exp10(3) == -1);
	Test_assert(test, "I8_exp10", I8_exp10(-1) == -1);

	Test_assert(test, "I8_exp2", I8_exp2(0) == 1);
	Test_assert(test, "I8_exp2", I8_exp2(6) == 0x40);
	Test_assert(test, "I8_exp2", I8_exp2(7) == -1);
	Test_assert(test, "I8_exp2", I8_exp2(-1) == -1);

	Test_assert(test, "I8_abs", I8_abs(0) == 0);
	Test_assert(test, "I8_abs", I8_abs(127) == 127);
	Test_assert(test, "I8_abs", I8_abs(-127) == 127);
	Test_assert(test, "I8_abs I8_MIN", I8_abs(I8_MIN) == I8_MIN);
	Test_assert(test, "I8_safeDiv", I8_safeDiv(100, 5) == 20);
	Test_assert(test, "I8_safeDiv", I8_safeDiv(100, 0) == 0);
	Test_assert(test, "I8_safeDiv min/-1", I8_safeDiv(I8_MIN, -1) == I8_MAX);

	//Compare takes pointers to the values and is signed

	{
		const I32 i32Neg = -1, i32Pos = 1, i32Min = I32_MIN, i32Max = I32_MAX;
		const I64 i64Neg = -1, i64Pos = 1, i64Min = I64_MIN, i64Max = I64_MAX;
		const I8 i8Neg = -1, i8Pos = 1, i8Min = I8_MIN, i8Max = I8_MAX;
		const I16 i16Neg = -1, i16Pos = 1, i16Min = I16_MIN, i16Max = I16_MAX;

		Test_assert(test, "I32_compare negative", I32_compare(&i32Neg, &i32Pos, NULL) == ECompareResult_Lt);
		Test_assert(test, "I32_compare min max", I32_compare(&i32Min, &i32Max, NULL) == ECompareResult_Lt);
		Test_assert(test, "I64_compare negative", I64_compare(&i64Neg, &i64Pos, NULL) == ECompareResult_Lt);
		Test_assert(test, "I64_compare min max", I64_compare(&i64Min, &i64Max, NULL) == ECompareResult_Lt);
		Test_assert(test, "I8_compare negative", I8_compare(&i8Neg, &i8Pos, NULL) == ECompareResult_Lt);
		Test_assert(test, "I8_compare Eq", I8_compare(&i8Neg, &i8Neg, NULL) == ECompareResult_Eq);
		Test_assert(test, "I8_compare extremes Lt", I8_compare(&i8Min, &i8Max, NULL) == ECompareResult_Lt);
		Test_assert(test, "I8_compare extremes Gt", I8_compare(&i8Max, &i8Min, NULL) == ECompareResult_Gt);

		Test_assert(test, "I16_compare negative", I16_compare(&i16Neg, &i16Pos, NULL) == ECompareResult_Lt);
		Test_assert(test, "I16_compare Eq", I16_compare(&i16Neg, &i16Neg, NULL) == ECompareResult_Eq);
		Test_assert(test, "I16_compare extremes Lt", I16_compare(&i16Min, &i16Max, NULL) == ECompareResult_Lt);
		Test_assert(test, "I16_compare extremes Gt", I16_compare(&i16Max, &i16Min, NULL) == ECompareResult_Gt);
	}
}
