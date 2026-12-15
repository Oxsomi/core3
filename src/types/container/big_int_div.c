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

//True when b represents zero: b is empty or all of its words are zero. A zero word is
// padding and does not make b zero, so the scan has to look at every word.
static Bool bigIntIsZero(BigInt b) {

	for(U64 i = 0; i < b.length; ++i) {
		if(b.data[i])
			return false;
	}

	return true;
}

//Divides a by the single 32 bit digit d, highest digit first, the short division way.
//The remainder stays below d, so the window (remainder, digit) fits 64 bits and every
// quotient digit fits 32 bits. This takes one step per 32 bit digit of a, two per word,
// each step one 64 by 32 bit division, and never loops over bits. The quotient digits
// land in a in place, highest first, which keeps a's word count, and the single
// remainder digit lands in remOut.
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

		//Write the quotient digit over the digit just read. The loop runs from the
		// highest digit down and the read-modify-write keeps the other half of the word,
		// so a digit is never read again after it was written.
		const U64 mask = (U64) 0xFFFFFFFF << shift;
		a.dataNonConst[index >> 1] = (word & ~mask) | (quotient << shift);
	}

	if(remOut.length) {
		remOut.dataNonConst[0] = remainder;
		for(U64 i = 1; i < remOut.length; ++i)
			remOut.dataNonConst[i] = 0;
	}
}

//Knuth algorithm D on 32 bit digits. The divisor is normalized so its top digit has its
// top bit set, which bounds the quotient estimate; the D3 loop below steps the estimate
// down while it overshoots the window, which leaves it at most one too large, and the add
// back step corrects that. The window W[j..j + m] holds the running remainder with the
// next dividend digit brought in, the normalized divisor sits in divisorOut, and the
// quotient digits are written into a in place, so a keeps its word count. The remainder is
// shifted back by the normalization, so a == q * b + r holds with the original b.
static void bigIntDivModKnuth(BigInt a, BigInt b, BigInt remOut, U32 *work, U32 *divisorOut) {

	U64 topA = a.length;
	U64 topB = b.length;

	while(topA && !a.data[topA - 1])
		--topA;

	while(topB && !b.data[topB - 1])
		--topB;

	U64 n = 2 * topA;
	U64 m = 2 * topB;

	if(topA && !(U32) (a.data[topA - 1] >> 32))
		--n;

	if(topB && !(U32) (b.data[topB - 1] >> 32))
		--m;

	const U32 vTop = (U32) (b.data[topB - 1] >> 32) ? (U32) (b.data[topB - 1] >> 32) : (U32) b.data[topB - 1];
	const U8 shift = (U8) (31 - U32_bitScan(vTop));

	//Bring the normalized dividend into the window slots, the carry bit of the
	// normalization shift into slot n and zero the slot above it.
	U64 carry = 0;

	for(U64 j = 0; j < n; ++j) {

		const U64 word = a.data[j >> 1];
		const U32 digit = (U32) ((j & 1) ? (word >> 32) : word);
		const U32 lower = j ? (U32) (((j - 1) & 1) ? (a.data[(j - 1) >> 1] >> 32) : a.data[(j - 1) >> 1]) : 0;
		const U32 shifted = shift ? (digit << shift) | (lower >> (32 - shift)) : digit;

		carry = shift ? (U64) (digit >> (32 - shift)) : 0;
		work[j] = shifted;
	}

	work[n] = (U32) carry;
	work[n + 1] = 0;

	//The dividend now sits in work, so a can be zeroed; the quotient digits are OR-ed
	// into it during the main loop below and a keeps its word count.
	for(U64 j = 0; j < a.length; ++j)
		a.dataNonConst[j] = 0;

	//The normalized divisor goes into divisorOut, one extra zero slot above it so the
	// multiply subtract loop below can run over m + 1 digits uniformly.
	U32 vCarry = 0;

	for(U64 j = 0; j < m; ++j) {

		const U64 word = b.data[j >> 1];
		const U32 digit = (U32) ((j & 1) ? (word >> 32) : word);

		//vCarry already holds the top shift bits of the previous digit, so it ORs in directly.
		const U32 shifted = shift ? (digit << shift) | vCarry : digit;

		divisorOut[j] = shifted;
		vCarry = shift ? (U32) (digit >> (32 - shift)) : 0;
	}

	divisorOut[m] = vCarry;

	//One iteration per dividend digit, the carry digit first and the least significant
	// digit last. The quotient digit an iteration produces sits at that digit's position,
	// the top iterations produce the zero digits above the quotient.
	for(U64 j = n; j != U64_MAX; --j) {

		const U64 topTwo = ((U64) work[j + m] << 32) | work[j + m - 1];
		U64 qhat = topTwo / divisorOut[m - 1];
		U64 rhat = topTwo % divisorOut[m - 1];

		//The Knuth D3 loop: the estimate can be more than one too large when the window
		// digit above the top two equals the divisor's top digit, so step it down while it
		// overshoots. rhat tracks topTwo - qhat * divisorOut[m - 1]; once rhat no longer
		// fits 32 bits the loop stops, which leaves the estimate at most one too large and
		// the add back below corrects that. m is at least two on this path, so both
		// divisorOut[m - 2] and work[j + m - 2] are always valid.
		while(qhat > U32_MAX || (rhat <= U32_MAX && qhat * divisorOut[m - 2] > ((rhat << 32) | work[j + m - 2]))) {

			--qhat;
			rhat += divisorOut[m - 1];

			if(rhat > U32_MAX)
				break;
		}

		//Multiply subtract qhat * v from the window, least significant digit first. The
		// product carry and the subtraction borrow run as two separate chains: the product
		// of qhat with one divisor digit spans two window digits, so its high half feeds the
		// carry chain while its low half joins the subtraction.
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

		if((j >> 1) < a.length)
			a.dataNonConst[j >> 1] |= (j & 1) ? (U64) qhat << 32 : (U32) qhat;
	}

	//Shift the remainder back by the normalization, least significant digit first.
	const U32 carryMask = shift ? ((U32) 1 << shift) - 1 : 0;

	for(U64 j = 0; j < m; ++j) {
		const U32 digit = work[j];
		const U32 nextLow = j + 1 < m ? work[j + 1] & carryMask : 0;
		work[j] = shift ? (digit >> shift) | (nextLow << (32 - shift)) : digit;
	}

	//Pack the remainder digits into remOut words and zero the words above it.
	const U64 remWords = (m + 1) >> 1;

	if(remOut.length) {

		for(U64 i = 0; i < remWords; ++i) {
			const U32 lo = work[2 * i];
			const U32 hi = 2 * i + 1 < m ? work[2 * i + 1] : 0;
			remOut.dataNonConst[i] = ((U64) hi << 32) | lo;
		}

		for(U64 i = remWords; i < remOut.length; ++i)
			remOut.dataNonConst[i] = 0;
	}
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

//Divides a by b in place and writes the remainder a % b into rem, which may be null.
//a keeps its word count, so its bit count is kept. b must not be zero, a must be writable
// and the three may not share storage; rem must be writable, may be null and otherwise
// holds at least b.length words. When a is smaller than b the quotient is zero and the
// remainder is a.
Bool BigInt_divMod(BigInt *a, BigInt b, BigInt *rem, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	BigInt remDummy = { 0 };
	Buffer workBuffer = Buffer_createNull();
	Buffer divisorBuffer = Buffer_createNull();

	if(!a)
		retError(clean, Error_nullPointer(1, "BigInt_divMod()::a is required"));

	if(a->isConst)
		retError(clean, Error_constData(1, 0, "BigInt_divMod()::a is read only"));

	if(bigIntIsZero(b))
		retError(clean, Error_invalidParameter(2, 0, "BigInt_divMod()::b is zero"));

	//The Knuth path copies a into the window and zeroes a before filling the divisor
	// from b, so b overlapping a would leave a zeroed divisor and crash on a division
	// by zero. This also covers BigInt_div and BigInt_mod, which reach here.
	if(bigIntOverlap(b, *a))
		retError(clean, Error_invalidParameter(2, 1, "BigInt_divMod()::b may not alias a"));

	if(rem) {

		if(rem->isConst)
			retError(clean, Error_constData(3, 0, "BigInt_divMod()::rem is read only"));

		if(bigIntOverlap(*rem, *a))
			retError(clean, Error_invalidParameter(3, 0, "BigInt_divMod()::rem may not alias a"));

		if(bigIntOverlap(*rem, b))
			retError(clean, Error_invalidParameter(3, 2, "BigInt_divMod()::rem may not alias b"));

		if(rem->length < b.length)
			retError(clean, Error_outOfBounds(3, rem->length, b.length,
				"BigInt_divMod()::rem needs at least b.length words"
			));
	}

	//Trim b to its significant words. A single significant word below 2^32 takes the
	// short division path over 32 bit digits, which needs no allocation. A single
	// significant word of 64 bits and anything wider take Knuth algorithm D, where one
	// word is two digits and m is two.
	U64 topB = b.length;

	while(topB && !b.data[topB - 1])
		--topB;

	if(topB == 1 && b.data[0] < ((U64) 1 << 32)) {
		bigIntDivModShort(*a, (U32) b.data[0], rem ? *rem : remDummy);
		goto clean;
	}

	//a < b: the quotient is zero and the remainder is a; checked before the work buffers are allocated.
	U64 topA = a->length;

	while(topA && !a->data[topA - 1])
		--topA;

	if(topA < topB || (topA == topB && a->data[topA - 1] < b.data[topB - 1])) {

		//Copy a into rem before zeroing a; rem holds at least b.length words and a's
		// significant words all fit below topB, so the value survives the copy.
		if(rem) {
			for(U64 i = 0; i < rem->length; ++i)
				rem->dataNonConst[i] = i < a->length ? a->data[i] : 0;
		}

		for(U64 i = 0; i < a->length; ++i)
			a->dataNonConst[i] = 0;

		goto clean;
	}

	const U64 workU32s = 2 * (a->length + b.length) + 2;
	const U64 divisorU32s = 2 * b.length + 1;

	//The early main loop iterations read the window slots above the filled region,
	// work[n + 2 .. n + m], before they are written; Buffer_createEmptyBytes zeroes
	// both buffers and the algorithm relies on that.
	gotoIfError3(clean, Buffer_createEmptyBytes(workU32s * sizeof(U32), alloc, &workBuffer, e_rr));
	gotoIfError3(clean, Buffer_createEmptyBytes(divisorU32s * sizeof(U32), alloc, &divisorBuffer, e_rr));

	bigIntDivModKnuth(
		*a, b, rem ? *rem : remDummy, (U32 *) workBuffer.ptrNonConst, (U32 *) divisorBuffer.ptrNonConst
	);

clean:
	Buffer_free(&divisorBuffer, alloc);
	Buffer_free(&workBuffer, alloc);
	return s_uccess;
}

//Sets a to the quotient a / b, keeping a's word count.
Bool BigInt_div(BigInt *a, BigInt b, const Allocator *alloc, Error *e_rr) {
	return BigInt_divMod(a, b, 0, alloc, e_rr);
}

//Sets a to the remainder a % b, keeping a's word count.
Bool BigInt_mod(BigInt *a, BigInt b, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	BigInt rem = { 0 };
	Buffer remBuffer = Buffer_createNull();

	if(!a)
		retError(clean, Error_nullPointer(1, "BigInt_mod()::a is required"));

	if(a->isConst)
		retError(clean, Error_constData(1, 0, "BigInt_mod()::a is read only"));

	if(bigIntIsZero(b))
		retError(clean, Error_invalidParameter(2, 2, "BigInt_mod()::b is zero"));

	gotoIfError3(clean, Buffer_createEmptyBytes(b.length * sizeof(U64), alloc, &remBuffer, e_rr));

	rem.data = (const U64 *) remBuffer.ptr;
	rem.length = (U8) b.length;

	gotoIfError3(clean, BigInt_divMod(a, b, &rem, alloc, e_rr));

	//Move the remainder into a, a keeps its word count.
	for(U64 i = 0; i < a->length; ++i)
		a->dataNonConst[i] = i < rem.length ? rem.data[i] : 0;

clean:
	Buffer_free(&remBuffer, alloc);
	return s_uccess;
}
