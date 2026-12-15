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

//types/container/big_int_div.c

#include "types/container/big_int.h"
#include "types/base/error.h"
#include "types/container/buffer.h"
#include "types/base/allocator.h"
#include "types/base/mathi.h"

//With a 32-bit divisor, the next dividend digit and the remainder fit in one U64.
static void bigIntDivModShort(BigInt a, const U32 d, BigInt remOut) {

	U64 remainder = 0;
	const U64 digitCount = 2 * a.length;

	for(U64 pos = digitCount; pos != 0; --pos) {

		const U64 index = pos - 1;
		const U64 shift = (index & 1) ? 32 : 0;
		const U64 word = a.data[index >> 1];
		const U64 window = (remainder << 32) | (U32) (word >> shift);
		const U64 quotient = window / d;

		remainder = window - quotient * d;

		const U64 mask = (U64) 0xFFFFFFFF << shift;
		a.dataNonConst[index >> 1] = (word & ~mask) | (quotient << shift);
	}

	if(remOut.length) {
		remOut.dataNonConst[0] = remainder;
		for(U64 i = 1; i < remOut.length; ++i)
			remOut.dataNonConst[i] = 0;
	}
}

//For the dividend the extra digit stores carry. The normalized divisor has no carry.
static void bigIntNormalize(BigInt value, U64 count, U8 shift, U32 *digits) {

	U32 carry = 0;

	for(U64 i = 0; i < count; ++i) {
		const U32 digit = (U32) (value.data[i >> 1] >> ((i & 1) * 32));
		const U64 wide = ((U64) digit << shift) | carry;
		digits[i] = (U32) wide;
		carry = (U32) (wide >> 32);
	}

	digits[count] = carry;
}

//Knuth algorithm D on normalized base-2^32 digits. Only n - m + 1 quotient digits can be nonzero.
//Normalizing makes the divisor's top bit set, which bounds the quotient estimate. The quotient lands in a in place
// and the remainder is shifted back, so a == q * b + r holds with the original b.
static void bigIntDivModKnuth(BigInt a, BigInt b, BigInt remOut, U64 n, U64 m, U8 shift, U32 *work) {

	U32 *divisorOut = work + n + 1;
	bigIntNormalize(a, n, shift, work);
	bigIntNormalize(b, m, shift, divisorOut);

	//The dividend now sits in work, so a can be zeroed; the quotient digits are OR-ed
	// into it during the main loop below and a keeps its word count.
	for(U64 j = 0; j < a.length; ++j)
		a.dataNonConst[j] = 0;

	for(U64 j = n - m; j != U64_MAX; --j) {

		const U64 topTwo = ((U64) work[j + m] << 32) | work[j + m - 1];
		U64 qhat = topTwo / divisorOut[m - 1];
		U64 rhat = topTwo % divisorOut[m - 1];

		//D3 bounds the estimate to within one digit. A borrow below triggers the final correction.
		while(qhat > U32_MAX || (rhat <= U32_MAX && qhat * divisorOut[m - 2] > ((rhat << 32) | work[j + m - 2]))) {

			--qhat;
			rhat += divisorOut[m - 1];

			if(rhat > U32_MAX)
				break;
		}

		//The product carry and the subtraction borrow are two separate chains: qhat * one digit spans two window digits.
		U64 productCarry = 0;
		U64 borrow = 0;

		for(U64 t = 0; t <= m; ++t) {

			const U64 product = qhat * divisorOut[t] + productCarry;
			const U64 sub = (U32) product + borrow;
			const U32 digit = work[j + t];

			productCarry = product >> 32;
			work[j + t] = (U32) (digit - sub);
			borrow = digit < sub;
		}

		if(borrow) {

			//The estimate was one too large; add v back and step the quotient digit down.
			U64 carryAdd = 0;

			for(U64 t = 0; t < m; ++t) {
				const U64 sum = (U64) work[j + t] + divisorOut[t] + carryAdd;
				work[j + t] = (U32) sum;
				carryAdd = sum >> 32;
			}

			--qhat;
		}

		a.dataNonConst[j >> 1] |= (j & 1) ? qhat << 32 : (U32) qhat;
	}

	if(!remOut.length)
		return;

	//Shift the remainder back by the normalization, least significant digit first.
	const U32 carryMask = shift ? ((U32) 1 << shift) - 1 : 0;

	for(U64 j = 0; j < m; ++j) {
		const U32 digit = work[j];
		const U32 nextLow = j + 1 < m ? work[j + 1] & carryMask : 0;
		work[j] = shift ? (digit >> shift) | (nextLow << (32 - shift)) : digit;
	}

	//Pack the remainder digits into remOut words and zero the words above it.
	const U64 remWords = (m + 1) >> 1;

	for(U64 i = 0; i < remWords; ++i) {
		const U32 lo = work[2 * i];
		const U32 hi = 2 * i + 1 < m ? work[2 * i + 1] : 0;
		remOut.dataNonConst[i] = ((U64) hi << 32) | lo;
	}

	for(U64 i = remWords; i < remOut.length; ++i)
		remOut.dataNonConst[i] = 0;
}

//True when the declared word ranges of x and y share a storage byte, high zero words
// included; an empty range overlaps nothing.
static Bool bigIntOverlap(BigInt x, BigInt y) {

	const uintptr_t xStart = (uintptr_t) x.data;
	const uintptr_t yStart = (uintptr_t) y.data;
	const U64 xBytes = BigInt_byteCount(x);
	const U64 yBytes = BigInt_byteCount(y);

	if(!xBytes || !yBytes)
		return false;

	return xStart <= yStart ? yStart - xStart < xBytes : xStart - yStart < yBytes;
}

static Bool bigIntDivide(
	BigInt *a,
	BigInt b,
	BigInt *rem,
	Bool modulo,
	const Allocator *alloc,
	U32 allocId,
	Error *e_rr
) {

	Bool s_uccess = true;
	Buffer work = Buffer_createNull();

	if(!a || (a->length && !a->data))
		retError(clean, Error_nullPointer(0, "bigIntDivide()::dividend storage is required"));

	if(a->isConst)
		retError(clean, Error_constData(0, 0, "bigIntDivide()::a is read only"));

	if(b.length && !b.data)
		retError(clean, Error_nullPointer(1, "bigIntDivide()::divisor storage is required"));

	const U16 highest = BigInt_bitScan(b);

	if(highest == U16_MAX)
		retError(clean, Error_invalidParameter(1, modulo ? 2 : 0, "bigIntDivide()::b is zero"));

	//Knuth zeroes a before it has read all of b, so an aliased b would give a zero divisor.
	if(bigIntOverlap(b, *a))
		retError(clean, Error_invalidParameter(1, 1, "bigIntDivide()::b may not alias a"));

	if(rem) {

		if(rem->length && !rem->data)
			retError(clean, Error_nullPointer(2, "bigIntDivide()::remainder storage is required"));

		if(rem->isConst)
			retError(clean, Error_constData(2, 0, "bigIntDivide()::rem is read only"));

		if(bigIntOverlap(*rem, *a))
			retError(clean, Error_invalidParameter(2, 0, "bigIntDivide()::rem may not alias a"));

		if(bigIntOverlap(*rem, b))
			retError(clean, Error_invalidParameter(2, 2, "bigIntDivide()::rem may not alias b"));

		if(rem->length < b.length)
			retError(clean, Error_outOfBounds(2, rem->length, b.length, "bigIntDivide()::rem needs b.length words"));
	}

	//Both algorithms write the remainder after consuming the dividend, so mod can reuse its storage.
	const BigInt remainder = modulo ? *a : (rem ? *rem : BigInt_createNull());

	if(highest < 32) {
		bigIntDivModShort(*a, (U32) b.data[0], remainder);
		goto clean;
	}

	if(BigInt_lt(*a, b)) {

		if(modulo)
			goto clean;

		if(rem)
			gotoIfError3(clean, BigInt_set(rem, *a, false, alloc, e_rr));

		gotoIfError3(clean, BigInt_set(a, BigInt_createNull(), false, alloc, e_rr));
		goto clean;
	}

	if(!alloc || !alloc->alloc || !alloc->free)
		retError(clean, Error_nullPointer(allocId, "bigIntDivide()::allocation and release callbacks required"));

	const U64 n = BigInt_bitScan(*a) / 32 + 1;
	const U64 m = highest / 32 + 1;
	const U8 shift = (U8) (31 - (highest & 31));

	gotoIfError3(clean, Buffer_createUninitializedBytes((n + m + 2) * sizeof(U32), alloc, &work, e_rr));
	bigIntDivModKnuth(*a, b, remainder, n, m, shift, (U32*) work.ptrNonConst);

clean:
	Buffer_free(&work, alloc);
	return s_uccess;
}

Bool BigInt_divMod(BigInt *a, BigInt b, BigInt *rem, const Allocator *alloc, Error *e_rr) {
	return bigIntDivide(a, b, rem, false, alloc, 3, e_rr);
}

Bool BigInt_div(BigInt *a, BigInt b, const Allocator *alloc, Error *e_rr) {
	return bigIntDivide(a, b, NULL, false, alloc, 2, e_rr);
}

Bool BigInt_mod(BigInt *a, BigInt b, const Allocator *alloc, Error *e_rr) {
	return bigIntDivide(a, b, NULL, true, alloc, 2, e_rr);
}
