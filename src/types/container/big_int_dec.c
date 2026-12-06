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

//types/container/big_int_dec.c

#include "types/container/big_int.h"
#include "types/base/error.h"
#include "types/container/string.h"
#include "types/base/string_mut.h"
#include "types/base/c8.h"
#include "types/base/constants.h"

//Divides the limbs in place by a divisor between 1 and U32_MAX and returns the remainder.
//The 32 bit halves keep every intermediate inside a U64, the same path BigInt_createFromDec
// takes to multiply by 10; no 128 bit native type is needed anywhere.
static U64 BigInt_decDivide(U64 *limbs, U64 len, U64 divisor) {

	U64 rem = 0;
	U64 i = len;

	while (i != 0) {
		--i;

		const U64 hi = limbs[i] >> 32;
		const U64 lo = limbs[i] & U32_MAX;

		const U64 cur1 = (rem << 32) | hi;
		const U64 q1 = cur1 / divisor;

		rem = cur1 - q1 * divisor;

		const U64 cur2 = (rem << 32) | lo;
		const U64 q2 = cur2 / divisor;

		limbs[i] = (q1 << 32) | q2;
		rem = cur2 - q2 * divisor;
	}

	return rem;
}

//True when any limb is nonzero.
static Bool BigInt_decAny(const U64 *limbs, U64 len) {

	for(U64 j = 0; j < len; ++j)
		if(limbs[j])
			return true;

	return false;
}

//Writes the decimal digits of b into stringify->result in groups of nine, least significant group first.
//The buffer holds the digit bound of BigInt_bitCount rounded up to full groups. leadingZeros true pads the
// output to the digit bound itself, the decimal width of the storage, false trims it back to the digits.
Bool BigInt_dec(const BigIntStringify *stringify, BigInt b, Error *e_rr) {

	Bool s_uccess = true;
	Bool allocated = false;
	U64 limbs[0xFF] = { 0 };

	if (!stringify || !stringify->result)
		retError(clean, Error_nullPointer(0, "BigInt_dec()::stringify and result are required"));

	//0.30103 sits above log10 of 2, so floor(bits * 0.30103) + 1 never runs below the digit count
	// of any value that fits the storage bits, and the zero value still needs its single digit
	const U64 digits = ((U64) BigInt_bitCount(b) * 30103) / 100000 + 1;
	const U64 len = ((digits + 8) / 9) * 9;

	gotoIfError3(clean, CharString_resize(stringify->result, len, '0', stringify->alloc, e_rr));
	allocated = true;

	C8 *resultPtr = stringify->result->ptrNonConst;

	for(U64 j = 0; j < len; ++j)
		resultPtr[j] = '0';

	for(U64 j = 0; j < b.length; ++j)
		limbs[j] = b.data[j];

	U64 pos = len;
	U64 topGroup = 0;

	do {
		U64 group = BigInt_decDivide(limbs, b.length, 1000000000);

		topGroup = group;

		for(U64 k = 0; k < 9; ++k) {
			resultPtr[--pos] = (C8) ('0' + (group % 10));
			group /= 10;
		}
	} while (BigInt_decAny(limbs, b.length));

	U64 topDigits = 1;

	for(U64 d = topGroup / 10; d != 0; d /= 10)
		++topDigits;

	if (stringify->leadingZeros)
		gotoIfError3(clean, CharString_eraseAtCount(stringify->result, 0, len - digits, e_rr));
	else
		gotoIfError3(clean, CharString_eraseAtCount(stringify->result, 0, pos + 9 - topDigits, e_rr));

clean:
	if(!s_uccess && allocated)
		CharString_free(stringify->result, stringify->alloc);

	return s_uccess;
}
