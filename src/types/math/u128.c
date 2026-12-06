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

//types/math/u128.c

#include "types/base/mathi.h"
#include "types/math/u128_base.h"

#if _ARCH == ARCH_X86_64 && _COMPILER == COMPILER_MSVC
	#include <immintrin.h>   //the header Microsoft documents for _udiv128
#endif

//The low 128 bits of the product of a and b.
//ll lands at bit 0 and lh and hl at bit 64, so the low word is ll's low half and the
//high word is the sum of the three low halves that meet at bit 64; the hi halves of lh
//and hl and the whole hi * hi term land at bit 128 and up and drop out, carry included.
U128 U128_mul(U128 a, U128 b) {

	const U64 alo = U128_lo(a);
	const U64 ahi = U128_hi(a);
	const U64 blo = U128_lo(b);
	const U64 bhi = U128_hi(b);

	const U128 ll = U128_mul64(alo, blo);
	const U128 lh = U128_mul64(alo, bhi);
	const U128 hl = U128_mul64(ahi, blo);

	const U64 lo = U128_lo(ll);
	const U64 hi = U128_hi(ll) + U128_lo(lh) + U128_lo(hl);

	return U128_createU64x2(lo, hi);
}

//Divides the 128-bit value hi * 2^64 + lo by the nonzero 64-bit d and returns the 64-bit quotient,
//storing the remainder in *r when that is not NULL. Requires hi < d.
//MSVC on x64 has a native _udiv128 for this. clang has no _udiv128 builtin: a declared call
//compiles to an external symbol no Windows library provides, so clang-cl (and every other
//compiler) takes the Hacker's Delight "divlu" path: normalize d so its top bit is set, then
//produce the quotient one 32-bit digit at a time.
//Each digit starts from the estimate e = cur / D1, with D1 the top half of the normalized divisor
//and D1 >= 2^31; that estimate is never below the true digit and is at most 2 too large. The true
//digit always fits 32 bits, and the clamp keeps Z = e * D1 + (e * D0 >> 32) below 2^64; e * D
//itself needs up to 96 bits, so the confirm loop compares through the two 64-bit halves Z and L.
static U64 div128by64(U64 hi, U64 lo, U64 d, U64 *r) {

	#if _ARCH == ARCH_X86_64 && _COMPILER == COMPILER_MSVC

		U64 rem = 0;

		const U64 q = _udiv128(hi, lo, d, &rem);   //output pointer last, like _umul128

		if (r)
			*r = rem;

		return q;

	#else

		//s leading zeros of d; D = d << s has its top bit set, so D1 >= 2^31.
		const U8 s  = (U8) (63 - U64_bitScan(d));
		const U64 D = d << s;
		const U64 D1 = D >> 32;
		const U64 D0 = D & 0xFFFFFFFF;

		//W = (hi * 2^64 + lo) << s, kept as two 64-bit halves; w1 stays below D.
		U64 w1, w0;

		if (s == 0) {
			w1 = hi;
			w0 = lo;
		}
		else {
			w1 = (hi << s) | (lo >> (64 - s));
			w0 = lo << s;
		}

		const U64 h  = w0 >> 32;          //top half of the low word of W
		const U64 W0 = w0 & 0xFFFFFFFF;   //bottom half of the low word of W

		//Step 1: q1 = (w1 * 2^32 + h) / D, r1 the remainder, still in the normalized domain.
		U64 e = w1 / D1;

		if (e > 0xFFFFFFFF)
			e = 0xFFFFFFFF;

		U64 q1 = 0, r1 = 0;

		while(true) {

			const U64 Y = e * D0;
			const U64 Z = e * D1 + (Y >> 32);   //e <= 2^32 - 1 and D1 < 2^32, so Z < 2^64
			const U64 L = Y & 0xFFFFFFFF;

			if (Z > w1 || (Z == w1 && L > h)) {
				e -= 1;                          //estimate too large; at most two rounds
				continue;
			}

			q1 = e;

			U64 dh = w1 - Z;
			U64 dl;

			if (h < L) {
				dh -= 1;
				dl = h + ((U64) 1 << 32) - L;
			}
			else
				dl = h - L;

			r1 = (dh << 32) | dl;
			break;
		}

		//Step 2: q0 = (r1 * 2^32 + W0) / D; the remainder un-normalizes with >> s.
		e = r1 / D1;
		if (e > 0xFFFFFFFF)
			e = 0xFFFFFFFF;

		U64 q0 = 0, r2 = 0;

		while(true) {

			const U64 Y = e * D0;
			const U64 Z = e * D1 + (Y >> 32);
			const U64 L = Y & 0xFFFFFFFF;

			if (Z > r1 || (Z == r1 && L > W0)) {
				e -= 1;
				continue;
			}

			q0 = e;

			U64 dh = r1 - Z;
			U64 dl;

			if (W0 < L) {
				dh -= 1;
				dl = W0 + ((U64) 1 << 32) - L;
			}
			else
				dl = W0 - L;

			r2 = (dh << 32) | dl;
			break;
		}

		if (r)
			*r = r2 >> s;

		return (q1 << 32) | q0;

	#endif
}

//The portable fallback for U128_divMod with the same contract, compiled on every platform.
//Windows has no native 128-bit division, so U128_divMod calls this there; the tests call it
//directly on every platform and check it against the table and the native result.
Bool U128_divModFallback(U128 a, U128 b, U128 *quot, U128 *rem) {

	if (U128_eq(b, U128_zero()))
		return false;

	const U64 alo = U128_lo(a);
	const U64 ahi = U128_hi(a);
	const U64 blo = U128_lo(b);
	const U64 bhi = U128_hi(b);

	U64 qhi = 0, qlo = 0;
	U128 r = U128_zero();

	//Both values fit in 64 bits and b is nonzero, so one U64 division settles it.
	//This hot path stays ahead of the general path below.
	//The blo != 0 check keeps this path division safe on its own, without leaning on the zero guard above.
	if (ahi == 0 && bhi == 0 && blo != 0) {

		if (quot)
			*quot = U128_createU64x2(alo / blo, 0);
		if (rem)
			*rem = U128_createU64x2(alo % blo, 0);

		return true;
	}

	if (bhi == 0) {

		//64-bit divisor: when a's high half is already below b, one div128by64 call settles the
		//whole division; otherwise the high half contributes a 64-bit quotient of its own and only
		//its remainder goes into div128by64 together with a's low half. The remainder fits 64 bits
		//here because it stays below b.
		U64 r64 = 0;

		if (ahi < blo)
			qlo = div128by64(ahi, alo, blo, &r64);
		else {
			qhi = ahi / blo;
			qlo = div128by64(ahi % blo, alo, blo, &r64);
		}

		r = U128_createU64x2(r64, 0);
	}
	else {

		//128-bit divisor: shift b left so its top bit lands at bit 127 and halve a, which puts the
		//true quotient's top 64 bits in range for one div128by64 call; the quotient fits 64 bits
		//because b is at least 2^64. The estimate can be one too large or one too small, so step
		//down by one and step back up while the product still fits below b.
		const U8 s  = (U8) (63 - U64_bitScan(bhi));
		const U64 v1 = U128_hi(U128_lsh(b, s));
		const U128 u1 = U128_rsh(a, 1);

		U64 q1 = div128by64(U128_hi(u1), U128_lo(u1), v1, NULL);
		U64 q0 = q1 >> (63 - s);

		if (q0 != 0)
			q0 -= 1;

		U128 diff = U128_sub(a, U128_mul(U128_createU64x2(q0, 0), b));

		if (U128_geq(diff, b)) {
			q0 += 1;
			diff = U128_sub(diff, b);
		}

		r = diff;
		qlo = q0;
	}

	if (quot)
		*quot = U128_createU64x2(qlo, qhi);
	if (rem)
		*rem = r;

	return true;
}

//Divides a by b and stores the quotient in *quot and the remainder in *rem, when those pointers are not NULL.
//Returns false for b == 0 and leaves the outputs untouched then.
//Platforms with a native 128-bit type divide with a / b and a % b; Windows calls the portable
//fallback, which is compiled everywhere and checked against the native result in the tests.
Bool U128_divMod(U128 a, U128 b, U128 *quot, U128 *rem) {

	if (U128_eq(b, U128_zero()))
		return false;

	#if U128_NATIVE

		//Both values fit in 64 bits and b is nonzero, so one U64 division settles it.
		//This hot path stays ahead of the 128-bit divide below.
		//The blo != 0 check keeps this path division safe on its own, without leaning on the zero guard above.
		if (U128_hi(a) == 0 && U128_hi(b) == 0 && U128_lo(b) != 0) {

			if (quot)
				*quot = U128_createU64x2(U128_lo(a) / U128_lo(b), 0);
			if (rem)
				*rem = U128_createU64x2(U128_lo(a) % U128_lo(b), 0);
		}
		else {

			if (quot)
				*quot = a / b;
			if (rem)
				*rem = a % b;
		}

		return true;

	#else

		return U128_divModFallback(a, b, quot, rem);

	#endif
}

//The quotient of a by b, or zero when b == 0 (U128_divMod is the checked form).
U128 U128_div(U128 a, U128 b) {

	U128 q = U128_zero();
	U128_divMod(a, b, &q, NULL);
	return q;
}

//The remainder of a by b, or zero when b == 0 (U128_divMod is the checked form).
U128 U128_mod(U128 a, U128 b) {

	U128 r = U128_zero();
	U128_divMod(a, b, NULL, &r);
	return r;
}
