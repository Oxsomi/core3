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

//formats/jpeg/jpeg_idct.c
//Integer IDCTs following the Loeffler/Ligtenberg/Moschytz 12-multiply structure as used by the
// JPEG reference software: full 8x8 plus the reduced 4x4, 2x2 and 1x1 low-pass kernels for scaled
// decode. Arithmetic is laid out to match the reference exactly, constant values and rounding
// included, so output samples are bit-identical to libjpeg's islow pipeline (the property our
// comparison tests rely on). Each pass is columns first, then rows, through an int workspace.

#include "jpeg_internal.h"

//The reference shifts signed intermediates left; that is undefined in C once the value is negative
// or overflows, so shift as unsigned (defined wrap-around) and cast back. The bit pattern, and so
// the bit-exactness against the reference, is unchanged on two's-complement targets.
static inline I32 jpeg_lshift(I32 x, U32 n) {

	return (I32) ((U32) x << n);
}

//The same reasoning covers the products and sums: hostile dequantized coefficients overflow the
// fixed-point intermediates, so every potentially wrapping product and sum goes through unsigned
// arithmetic. Dequantized products themselves (|coef| <= 32767 times quant <= 255) cannot overflow
// and stay plain multiplications.
static inline I32 jpeg_imul(I32 a, I32 b) {

	return (I32) ((U32) a * (U32) b);
}

static inline I32 jpeg_iadd(I32 a, I32 b) {

	return (I32) ((U32) a + (U32) b);
}

static inline I32 jpeg_isub(I32 a, I32 b) {

	return (I32) ((U32) a - (U32) b);
}

//Rounding right shift: add the half (wrapping, as above), then shift. The right shift of a
// negative value is implementation defined in C, but arithmetic (sign-extending) shift is what
// every target we build for does, and the reference relies on it the same way.
static inline I32 jpeg_descale(I32 x, U32 n) {

	return jpeg_iadd(x, 1 << (n - 1)) >> n;
}

//Range limiting exactly as the reference's 1024-entry wrap table (jdmaster.c's
// prepare_range_limit_table): the table also folds in the +128 level shift (the IDCT works on
// level-shifted samples), values beyond the guaranteed intermediate range wrap around instead of
// clamping, and we keep that wrap so corrupt-but-decodable streams produce the same (bogus but
// in-range) samples.
static inline U8 jpeg_rangeLimit(I32 v) {

	const U32 i = (U32) v & 0x3FF;

	if(i < 128)
		return (U8) (i + 128);

	if(i < 512)
		return 255;

	if(i < 896)
		return 0;

	return (U8) (i - 896);
}

//Fixed-point constants (13 bits), same values as the reference tables.
enum {

	FixP2986 = 2446,     //FIX(0.298631336)
	FixP3902 = 3196,     //FIX(0.390180644)
	FixP5412 = 4433,     //FIX(0.541196100)
	FixP7654 = 6270,     //FIX(0.765366865)
	FixP9000 = 7373,     //FIX(0.899976223)
	Fix11759 = 9633,     //FIX(1.175875602)
	Fix15013 = 12299,    //FIX(1.501321110)
	Fix18478 = 15137,    //FIX(1.847759065)
	Fix19616 = 16069,    //FIX(1.961570560)
	Fix20531 = 16819,    //FIX(2.053119869)
	Fix25629 = 20995,    //FIX(2.562915447)
	Fix30727 = 25172,    //FIX(3.072711026)

	FixP2112 = 1730,     //FIX(0.211164243), reduced kernels
	FixP5098 = 4176,     //FIX(0.509795579)
	FixP6013 = 4926,     //FIX(0.601344887)
	FixP7210 = 5906,     //FIX(0.720959822)
	FixP8504 = 6967,     //FIX(0.850430095)
	Fix10616 = 8697,     //FIX(1.061594337)
	Fix12728 = 10426,    //FIX(1.272758580)
	Fix14518 = 11893,    //FIX(1.451774981)
	Fix21727 = 17799,    //FIX(2.172734803)
	Fix36245 = 29692     //FIX(3.624509785)
};

//Shared 1-D odd part of the full 8-point transform (pass 1 and pass 2 use the identical math).
//Inputs are the dequantized odd coefficients y7, y5, y3, y1; outputs feed the final stage.
static inline void jpeg_oddPart8(I32 *tmp0, I32 *tmp1, I32 *tmp2, I32 *tmp3) {

	const I32 i0 = *tmp0, i1 = *tmp1, i2 = *tmp2, i3 = *tmp3;

	I32 z1 = jpeg_iadd(i0, i3), z2 = jpeg_iadd(i1, i2), z3 = jpeg_iadd(i0, i2),
		z4 = jpeg_iadd(i1, i3);
	const I32 z5 = jpeg_imul(jpeg_iadd(z3, z4), Fix11759);    //sqrt(2) * c3

	z1 = jpeg_imul(z1, -FixP9000);    //sqrt(2) * ( c7-c3)
	z2 = jpeg_imul(z2, -Fix25629);    //sqrt(2) * (-c1-c3)
	z3 = jpeg_imul(z3, -Fix19616);    //sqrt(2) * (-c3-c5)
	z4 = jpeg_imul(z4, -FixP3902);    //sqrt(2) * ( c5-c3)
	z3 = jpeg_iadd(z3, z5);
	z4 = jpeg_iadd(z4, z5);

	*tmp0 = jpeg_iadd(jpeg_iadd(jpeg_imul(i0, FixP2986), z1), z3);    //sqrt(2) * (-c1+c3+c5-c7)
	*tmp1 = jpeg_iadd(jpeg_iadd(jpeg_imul(i1, Fix20531), z2), z4);    //sqrt(2) * ( c1+c3-c5+c7)
	*tmp2 = jpeg_iadd(jpeg_iadd(jpeg_imul(i2, Fix30727), z2), z3);    //sqrt(2) * ( c1+c3+c5-c7)
	*tmp3 = jpeg_iadd(jpeg_iadd(jpeg_imul(i3, Fix15013), z1), z4);    //sqrt(2) * ( c1+c3-c5-c7)
}

void Jpeg_idctIslow(const JpegBlock block, const U8 *quant, U8 *out, U32 outStride) {

	I32 wsp[64];

	//Pass 1: columns from input into the workspace, scaled up by 2**PASS1_BITS (2).
	for(U32 c = 0; c < 8; ++c) {

		if (
			!block[8 + c] && !block[16 + c] && !block[24 + c] && !block[32 + c] &&
			!block[40 + c] && !block[48 + c] && !block[56 + c]
		) {

			//AC terms all zero: the column transform is just the DC level.
			const I32 dcval = jpeg_lshift((I32) block[c] * (I32) quant[c], 2);

			for(U32 r = 0; r < 8; ++r)
				wsp[r * 8 + c] = dcval;

			continue;
		}

		//Even part, rotator sqrt(2)*c(-6).
		I32 z2 = (I32) block[16 + c] * quant[16 + c];
		I32 z3 = (I32) block[48 + c] * quant[48 + c];
		I32 z1 = jpeg_imul(jpeg_iadd(z2, z3), FixP5412);
		I32 tmp2 = jpeg_iadd(z1, jpeg_imul(z3, -Fix18478));
		I32 tmp3 = jpeg_iadd(z1, jpeg_imul(z2, FixP7654));

		z2 = (I32) block[c] * quant[c];
		z3 = (I32) block[32 + c] * quant[32 + c];

		const I32 tmp0 = jpeg_lshift(jpeg_iadd(z2, z3), 13);
		const I32 tmp1 = jpeg_lshift(jpeg_isub(z2, z3), 13);

		I32 tmp10 = jpeg_iadd(tmp0, tmp3), tmp13 = jpeg_isub(tmp0, tmp3);
		I32 tmp11 = jpeg_iadd(tmp1, tmp2), tmp12 = jpeg_isub(tmp1, tmp2);

		//Odd part.
		I32 o0 = (I32) block[56 + c] * quant[56 + c];
		I32 o1 = (I32) block[40 + c] * quant[40 + c];
		I32 o2 = (I32) block[24 + c] * quant[24 + c];
		I32 o3 = (I32) block[8 + c] * quant[8 + c];

		jpeg_oddPart8(&o0, &o1, &o2, &o3);

		wsp[c] = jpeg_descale(jpeg_iadd(tmp10, o3), 11);
		wsp[7 * 8 + c] = jpeg_descale(jpeg_isub(tmp10, o3), 11);
		wsp[8 + c] = jpeg_descale(jpeg_iadd(tmp11, o2), 11);
		wsp[6 * 8 + c] = jpeg_descale(jpeg_isub(tmp11, o2), 11);
		wsp[2 * 8 + c] = jpeg_descale(jpeg_iadd(tmp12, o1), 11);
		wsp[5 * 8 + c] = jpeg_descale(jpeg_isub(tmp12, o1), 11);
		wsp[3 * 8 + c] = jpeg_descale(jpeg_iadd(tmp13, o0), 11);
		wsp[4 * 8 + c] = jpeg_descale(jpeg_isub(tmp13, o0), 11);
	}

	//Pass 2: rows from workspace to samples, descaling the extra factor of 8 and PASS1_BITS.
	for(U32 r = 0; r < 8; ++r) {

		const I32 *w = &wsp[r * 8];
		U8 *o = out + r * outStride;

		if(!w[1] && !w[2] && !w[3] && !w[4] && !w[5] && !w[6] && !w[7]) {

			const U8 dcval = jpeg_rangeLimit(jpeg_descale(w[0], 5));

			for(U32 i = 0; i < 8; ++i)
				o[i] = dcval;

			continue;
		}

		I32 z2 = w[2], z3 = w[6];
		I32 z1 = jpeg_imul(jpeg_iadd(z2, z3), FixP5412);
		I32 tmp2 = jpeg_iadd(z1, jpeg_imul(z3, -Fix18478));
		I32 tmp3 = jpeg_iadd(z1, jpeg_imul(z2, FixP7654));

		const I32 tmp0 = jpeg_lshift(jpeg_iadd(w[0], w[4]), 13);
		const I32 tmp1 = jpeg_lshift(jpeg_isub(w[0], w[4]), 13);

		I32 tmp10 = jpeg_iadd(tmp0, tmp3), tmp13 = jpeg_isub(tmp0, tmp3);
		I32 tmp11 = jpeg_iadd(tmp1, tmp2), tmp12 = jpeg_isub(tmp1, tmp2);

		I32 o0 = w[7], o1 = w[5], o2 = w[3], o3 = w[1];

		jpeg_oddPart8(&o0, &o1, &o2, &o3);

		o[0] = jpeg_rangeLimit(jpeg_descale(jpeg_iadd(tmp10, o3), 18));
		o[7] = jpeg_rangeLimit(jpeg_descale(jpeg_isub(tmp10, o3), 18));
		o[1] = jpeg_rangeLimit(jpeg_descale(jpeg_iadd(tmp11, o2), 18));
		o[6] = jpeg_rangeLimit(jpeg_descale(jpeg_isub(tmp11, o2), 18));
		o[2] = jpeg_rangeLimit(jpeg_descale(jpeg_iadd(tmp12, o1), 18));
		o[5] = jpeg_rangeLimit(jpeg_descale(jpeg_isub(tmp12, o1), 18));
		o[3] = jpeg_rangeLimit(jpeg_descale(jpeg_iadd(tmp13, o0), 18));
		o[4] = jpeg_rangeLimit(jpeg_descale(jpeg_isub(tmp13, o0), 18));
	}
}

void Jpeg_idct4x4(const JpegBlock block, const U8 *quant, U8 *out, U32 outStride) {

	I32 wsp[64];

	//Pass 1: columns; column 4 is never read by pass 2 and skipped.
	for(U32 c = 0; c < 8; ++c) {

		if(c == 4)
			continue;

		if (
			!block[8 + c] && !block[16 + c] && !block[24 + c] &&
			!block[40 + c] && !block[48 + c] && !block[56 + c]
		) {

			//AC terms all zero; term 4 does not matter for 4x4 output.
			const I32 dcval = jpeg_lshift((I32) block[c] * (I32) quant[c], 2);

			for(U32 r = 0; r < 4; ++r)
				wsp[r * 8 + c] = dcval;

			continue;
		}

		I32 tmp0 = jpeg_lshift((I32) block[c] * (I32) quant[c], 14);

		const I32 z2 = (I32) block[16 + c] * quant[16 + c];
		const I32 z3 = (I32) block[48 + c] * quant[48 + c];
		I32 tmp2 = jpeg_iadd(jpeg_imul(z2, Fix18478), jpeg_imul(z3, -FixP7654));

		const I32 tmp10 = jpeg_iadd(tmp0, tmp2), tmp12 = jpeg_isub(tmp0, tmp2);

		const I32 z1 = (I32) block[56 + c] * quant[56 + c];
		const I32 z4 = (I32) block[40 + c] * quant[40 + c];
		const I32 z5 = (I32) block[24 + c] * quant[24 + c];
		const I32 z6 = (I32) block[8 + c] * quant[8 + c];

		tmp0 = jpeg_iadd(jpeg_iadd(jpeg_imul(z1, -FixP2112), jpeg_imul(z4, Fix14518)),
			jpeg_iadd(jpeg_imul(z5, -Fix21727), jpeg_imul(z6, Fix10616))
		);

		tmp2 = jpeg_iadd(jpeg_iadd(jpeg_imul(z1, -FixP5098), jpeg_imul(z4, -FixP6013)),
			jpeg_iadd(jpeg_imul(z5, FixP9000), jpeg_imul(z6, Fix25629))
		);

		wsp[c] = jpeg_descale(jpeg_iadd(tmp10, tmp2), 12);
		wsp[3 * 8 + c] = jpeg_descale(jpeg_isub(tmp10, tmp2), 12);
		wsp[8 + c] = jpeg_descale(jpeg_iadd(tmp12, tmp0), 12);
		wsp[2 * 8 + c] = jpeg_descale(jpeg_isub(tmp12, tmp0), 12);
	}

	//Pass 2: four rows.
	for(U32 r = 0; r < 4; ++r) {

		const I32 *w = &wsp[r * 8];
		U8 *o = out + r * outStride;

		if(!w[1] && !w[2] && !w[3] && !w[5] && !w[6] && !w[7]) {

			const U8 dcval = jpeg_rangeLimit(jpeg_descale(w[0], 5));

			for(U32 i = 0; i < 4; ++i)
				o[i] = dcval;

			continue;
		}

		I32 tmp0 = jpeg_lshift(w[0], 14);
		I32 tmp2 = jpeg_iadd(jpeg_imul(w[2], Fix18478), jpeg_imul(w[6], -FixP7654));

		const I32 tmp10 = jpeg_iadd(tmp0, tmp2), tmp12 = jpeg_isub(tmp0, tmp2);

		tmp0 = jpeg_iadd(jpeg_iadd(jpeg_imul(w[7], -FixP2112), jpeg_imul(w[5], Fix14518)),
			jpeg_iadd(jpeg_imul(w[3], -Fix21727), jpeg_imul(w[1], Fix10616))
		);

		tmp2 = jpeg_iadd(jpeg_iadd(jpeg_imul(w[7], -FixP5098), jpeg_imul(w[5], -FixP6013)),
			jpeg_iadd(jpeg_imul(w[3], FixP9000), jpeg_imul(w[1], Fix25629))
		);

		o[0] = jpeg_rangeLimit(jpeg_descale(jpeg_iadd(tmp10, tmp2), 19));
		o[3] = jpeg_rangeLimit(jpeg_descale(jpeg_isub(tmp10, tmp2), 19));
		o[1] = jpeg_rangeLimit(jpeg_descale(jpeg_iadd(tmp12, tmp0), 19));
		o[2] = jpeg_rangeLimit(jpeg_descale(jpeg_isub(tmp12, tmp0), 19));
	}
}

void Jpeg_idct2x2(const JpegBlock block, const U8 *quant, U8 *out, U32 outStride) {

	I32 wsp[16];

	//Pass 1: columns; columns 2, 4 and 6 are never read by pass 2.
	for(U32 c = 0; c < 8; ++c) {

		if(c == 2 || c == 4 || c == 6)
			continue;

		if(!block[8 + c] && !block[24 + c] && !block[40 + c] && !block[56 + c]) {

			//AC terms all zero; terms 2, 4 and 6 do not matter for 2x2 output.
			const I32 dcval = jpeg_lshift((I32) block[c] * (I32) quant[c], 2);

			wsp[c] = dcval;
			wsp[8 + c] = dcval;

			continue;
		}

		const I32 tmp10 = jpeg_lshift((I32) block[c] * (I32) quant[c], 15);

		const I32 tmp0 = jpeg_iadd(
			jpeg_iadd(
				jpeg_imul((I32) block[56 + c] * quant[56 + c], -FixP7210),
				jpeg_imul((I32) block[40 + c] * quant[40 + c], FixP8504)
			),
			jpeg_iadd(
				jpeg_imul((I32) block[24 + c] * quant[24 + c], -Fix12728),
				jpeg_imul((I32) block[8 + c] * quant[8 + c], Fix36245)
			)
		);

		wsp[c] = jpeg_descale(jpeg_iadd(tmp10, tmp0), 13);
		wsp[8 + c] = jpeg_descale(jpeg_isub(tmp10, tmp0), 13);
	}

	//Pass 2: two rows.
	for(U32 r = 0; r < 2; ++r) {

		const I32 *w = &wsp[r * 8];
		U8 *o = out + r * outStride;

		if(!w[1] && !w[3] && !w[5] && !w[7]) {

			const U8 dcval = jpeg_rangeLimit(jpeg_descale(w[0], 5));

			o[0] = dcval;
			o[1] = dcval;

			continue;
		}

		const I32 tmp10 = jpeg_lshift(w[0], 15);

		const I32 tmp0 = jpeg_iadd(
			jpeg_iadd(jpeg_imul(w[7], -FixP7210), jpeg_imul(w[5], FixP8504)),
			jpeg_iadd(jpeg_imul(w[3], -Fix12728), jpeg_imul(w[1], Fix36245))
		);

		o[0] = jpeg_rangeLimit(jpeg_descale(jpeg_iadd(tmp10, tmp0), 20));
		o[1] = jpeg_rangeLimit(jpeg_descale(jpeg_isub(tmp10, tmp0), 20));
	}
}

void Jpeg_idct1x1(const JpegBlock block, const U8 *quant, U8 *out) {

	//The whole block collapses to its average: one eighth of the dequantized DC.
	const I32 dcval = jpeg_descale((I32) block[0] * quant[0], 3);

	*out = jpeg_rangeLimit(dcval);
}
