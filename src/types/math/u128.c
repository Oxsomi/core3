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

//Divides a by b and stores the quotient in *quot and the remainder in *rem, when those pointers are not NULL.
//Returns false for b == 0 and leaves the outputs untouched then.
Bool U128_divMod(U128 a, U128 b, U128 *quot, U128 *rem) {

	if (U128_eq(b, U128_zero()))
		return false;

	const U64 alo = U128_lo(a);
	const U64 ahi = U128_hi(a);
	const U64 blo = U128_lo(b);
	const U64 bhi = U128_hi(b);

	//Both values fit in 64 bits and b is nonzero, so one U64 division settles it.
	//The blo != 0 check keeps this path division safe on its own, without leaning on the guard above.
	if (ahi == 0 && bhi == 0 && blo != 0) {

		if (quot)
			*quot = U128_createU64x2(alo / blo, 0);
		if (rem)
			*rem = U128_createU64x2(alo % blo, 0);

		return true;
	}

	//Restoring long division: walk the bits of a from the top down and keep the running remainder below b.
	//Before bit i comes down the remainder is (a >> (i + 1)) reduced by multiples of b, so it stays under
	//2^(127 - i) and the shift below never leaves 128 bits.
	U128 q = U128_zero();
	U128 r = U128_zero();

	U8 start = 0;

	if (ahi)
		start = (U8) (64 + U64_bitScan(ahi));
	else if (alo)
		start = U64_bitScan(alo);

	for (I32 i = start; i >= 0; --i) {

		//Bring the next bit of a down into the remainder.
		r = U128_lsh(r, 1);
		r = U128_or(r, U128_and(U128_rsh(a, (U8) i), U128_one()));

		//When the remainder fits b, subtract it and set that bit of the quotient.
		if (U128_geq(r, b)) {
			r = U128_sub(r, b);
			q = U128_or(q, U128_lsh(U128_one(), (U8) i));
		}
	}

	if (quot)
		*quot = q;
	if (rem)
		*rem = r;

	return true;
}

//The quotient of a by b, or zero when b == 0 (U128_divMod is the checked form).
U128 U128_div(U128 a, U128 b) {

	U128 q = U128_zero();
	U128 r = U128_zero();

	U128_divMod(a, b, &q, &r);

	return q;
}

//The remainder of a by b, or zero when b == 0 (U128_divMod is the checked form).
U128 U128_mod(U128 a, U128 b) {

	U128 q = U128_zero();
	U128 r = U128_zero();

	U128_divMod(a, b, &q, &r);

	return r;
}
