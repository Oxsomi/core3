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

//types/math/test/test_types_math_mat.c

#include "test_types_math_shared.h"
#include "types/math/mat.h"
#include "types/math/quat.h"
#include "types/math/rand.h"

//The transpose has three separate implementations (SSE shuffles, NEON trn/combine, scalar),
// so it gets checked against an explicitly written out expectation rather than only against its own inverse.

static F32x4x4 Test_matCounting() {
	F32x4x4 m;
	m.v[0] = F32x4_create4( 1,  2,  3,  4);
	m.v[1] = F32x4_create4( 5,  6,  7,  8);
	m.v[2] = F32x4_create4( 9, 10, 11, 12);
	m.v[3] = F32x4_create4(13, 14, 15, 16);
	return m;
}

//Index of the n-th column, counted from 0, whose bit is clear in picked (one bit per column)
static U8 Test_nthFree(U32 picked, U8 n) {
	for(U8 c = 0; c < 4; ++c) {
		if(picked & ((U32) 1 << c))
			continue;
		if(!n)
			return c;
		--n;
	}
	return 0;
}

//The Leibniz sum in double precision, with the sum of the terms' magnitudes as its error scale.

static void Test_matLeibniz(F32x4x4 m, F64 *det, F64 *magnitude) {
	*det = *magnitude = 0;

	//Each row takes a column no row above took: 4, then 3, then 2 choices; the last row gets the one left
	for(U8 a = 0; a < 4; ++a) {
		const U8 p0 = Test_nthFree(0, a);
		const U32 used0 = (U32) 1 << p0;

		for(U8 b = 0; b < 3; ++b) {
			const U8 p1 = Test_nthFree(used0, b);
			const U32 used1 = used0 | ((U32) 1 << p1);

			for(U8 c = 0; c < 2; ++c) {

				const U8 p2 = Test_nthFree(used1, c);
				const U8 p3 = Test_nthFree(used1 | ((U32) 1 << p2), 0);
				const U8 p[4] = { p0, p1, p2, p3 };
				U8 inversions = 0;

				for(U8 i = 0; i < 4; ++i)
					for(U8 j = i + 1; j < 4; ++j)
						if(p[i] > p[j])
							++inversions;

				const F64 term =
					(F64) F32x4x4_get(m, 0, p0) * (F64) F32x4x4_get(m, 1, p1) *
					(F64) F32x4x4_get(m, 2, p2) * (F64) F32x4x4_get(m, 3, p3);

				*det += (inversions & 1) ? -term : term;
				*magnitude += F64_abs(term);
			}
		}
	}
}

void Test_mat(Test *test) {

	Test_setModule(test, "mat");

	const F32x4x4 id = F32x4x4_identity();
	const F32x4x4 counting = Test_matCounting();

	//========================= constants and access =========================

	Test_assert(test, "mat identity diagonal", (
		F32x4x4_get(id, 0, 0) == 1 && F32x4x4_get(id, 1, 1) == 1 &&
		F32x4x4_get(id, 2, 2) == 1 && F32x4x4_get(id, 3, 3) == 1
	));

	Test_assert(test, "mat identity off diagonal", F32x4x4_get(id, 0, 1) == 0 && F32x4x4_get(id, 3, 0) == 0);

	//Held in a local rather than indexing the temporary's array member directly;
	//MSVC rejects that under WX as C4223 (non-lvalue array converted to pointer)
	const F32x4x4 zero = F32x4x4_zero();
	Test_assert(test, "mat zero", F32x4_eqExact4(zero.v[0], F32x4_zero()));
	Test_assert(test, "mat eq", F32x4x4_eq(id, F32x4x4_identity()));
	Test_assert(test, "mat neq", F32x4x4_neq(id, F32x4x4_zero()));

	Test_assert(test, "mat row", F32x4_eqExact4(F32x4x4_row(counting, 1), F32x4_create4(5, 6, 7, 8)));
	Test_assert(test, "mat column", F32x4_eqExact4(F32x4x4_column(counting, 1), F32x4_create4(2, 6, 10, 14)));
	Test_assert(test, "mat get is (row, column)", F32x4x4_get(counting, 1, 0) == 5);

	{
		F32x4x4 m = F32x4x4_zero();
		F32x4x4_set(&m, 2, 1, 9);
		Test_assert(test, "mat set", F32x4x4_get(m, 2, 1) == 9);

		F32x4x4_setRow(&m, 0, F32x4_create4(1, 2, 3, 4));
		Test_assert(test, "mat setRow", F32x4_eqExact4(F32x4x4_row(m, 0), F32x4_create4(1, 2, 3, 4)));

		F32x4x4_setColumn(&m, 3, F32x4_create4(5, 6, 7, 8));
		Test_assert(test, "mat setColumn", F32x4_eqExact4(F32x4x4_column(m, 3), F32x4_create4(5, 6, 7, 8)));
	}

	//========================= transpose =========================

	{
		const F32x4x4 t = F32x4x4_transpose(counting);

		Test_assert(test, "mat transpose row 0", F32x4_eqExact4(t.v[0], F32x4_create4(1, 5,  9, 13)));
		Test_assert(test, "mat transpose row 1", F32x4_eqExact4(t.v[1], F32x4_create4(2, 6, 10, 14)));
		Test_assert(test, "mat transpose row 2", F32x4_eqExact4(t.v[2], F32x4_create4(3, 7, 11, 15)));
		Test_assert(test, "mat transpose row 3", F32x4_eqExact4(t.v[3], F32x4_create4(4, 8, 12, 16)));

		Test_assert(test, "mat transpose is an involution", F32x4x4_eq(F32x4x4_transpose(t), counting));
		Test_assert(test, "mat transpose identity", F32x4x4_eq(F32x4x4_transpose(id), id));

		//Row i of the transpose must be column i of the original, by definition
		Bool matchesColumns = true;

		for(U8 i = 0; i < 4; ++i)
			matchesColumns &= F32x4_eqExact4(t.v[i], F32x4x4_column(counting, i));

		Test_assert(test, "mat transpose row i == column i", matchesColumns);
	}

	//========================= component-wise arithmetic =========================

	{
		Test_assert(test, "mat add", F32x4x4_eq(
			F32x4x4_add(counting, counting), F32x4x4_mulScalar(counting, 2)
		));

		Test_assert(test, "mat sub", F32x4x4_eq(F32x4x4_sub(counting, counting), F32x4x4_zero()));
	}

	//========================= multiplication =========================

	{
		Test_assert(test, "mat mul by identity (rhs)", F32x4x4_eq(F32x4x4_mul(counting, id), counting));
		Test_assert(test, "mat mul by identity (lhs)", F32x4x4_eq(F32x4x4_mul(id, counting), counting));

		//The defining property of the convention: mul(a, b) applies a first
		const F32x4x4 a = F32x4x4_translate(F32x4_create4(1, 2, 3, 1));
		const F32x4x4 b = F32x4x4_scale3(2, 2, 2);
		const F32x4 p = F32x4_create4(1, 1, 1, 1);

		Test_assert(test, "mat mul applies lhs first", F32x4_eqApprox4(
			F32x4x4_transform(F32x4x4_mul(a, b), p),
			F32x4x4_transform(b, F32x4x4_transform(a, p))
		));

		//...and that is not the other order, otherwise the test above proves nothing
		Test_assert(test, "mat mul is not commutative here", !F32x4x4_eqApprox(
			F32x4x4_mul(a, b), F32x4x4_mul(b, a)
		));

		//(ab)c == a(bc)
		const F32x4x4 c = F32x4x4_rotateZ(0.5f);
		Test_assert(test, "mat mul associative", F32x4x4_eqApprox(
			F32x4x4_mul(F32x4x4_mul(a, b), c), F32x4x4_mul(a, F32x4x4_mul(b, c))
		));
	}

	//========================= transforms =========================

	{
		const F32x4x4 tr = F32x4x4_translate3(10, 20, 30);
		const F32x4 p = F32x4_create4(1, 2, 3, 1);

		Test_assert(test, "mat translate moves a point", F32x4_eqApprox4(
			F32x4x4_transformPoint(tr, p), F32x4_create4(11, 22, 33, 1)
		));

		//A direction has w = 0, so translation must not touch it; this is the classic normal bug
		Test_assert(test, "mat translate leaves a direction alone", F32x4_eqApprox4(
			F32x4x4_transformDirection(tr, F32x4_create4(1, 0, 0, 0)), F32x4_create4(1, 0, 0, 0)
		));

		Test_assert(test, "mat translation lives in row 3", F32x4_eqExact4(
			F32x4x4_row(tr, 3), F32x4_create4(10, 20, 30, 1)
		));

		const F32x4x4 sc = F32x4x4_scale3(2, 3, 4);

		Test_assert(test, "mat scale scales a point", F32x4_eqApprox4(
			F32x4x4_transformPoint(sc, p), F32x4_create4(2, 6, 12, 1)
		));

		Test_assert(test, "mat scale scales a direction", F32x4_eqApprox4(
			F32x4x4_transformDirection(sc, F32x4_create4(1, 1, 1, 0)), F32x4_create4(2, 3, 4, 0)
		));
	}

	//========================= rotation =========================

	{
		const F32 quarter = F32_PI / 2;

		//Rotating X onto Y about Z
		Test_assert(test, "mat rotateZ quarter turn", F32x4_eqApproxAdv4(
			F32x4x4_transformDirection(F32x4x4_rotateZ(quarter), F32x4_create4(1, 0, 0, 0)),
			F32x4_create4(0, 1, 0, 0), 1e-4f, 1e-5f
		));

		Test_assert(test, "mat rotateX quarter turn", F32x4_eqApproxAdv4(
			F32x4x4_transformDirection(F32x4x4_rotateX(quarter), F32x4_create4(0, 1, 0, 0)),
			F32x4_create4(0, 0, 1, 0), 1e-4f, 1e-5f
		));

		Test_assert(test, "mat rotateY quarter turn", F32x4_eqApproxAdv4(
			F32x4x4_transformDirection(F32x4x4_rotateY(quarter), F32x4_create4(0, 0, 1, 0)),
			F32x4_create4(1, 0, 0, 0), 1e-4f, 1e-5f
		));

		//A full turn is identity, and a rotation preserves length
		Test_assert(test, "mat rotate full turn is identity", F32x4x4_eqApproxAdv(
			F32x4x4_rotateZ(F32_PI * 2), id, 1e-4f, 1e-5f
		));

		const F32x4 d = F32x4_normalize3(F32x4_create4(1, 2, 3, 0));
		const F32x4 rotated = F32x4x4_transformDirection(F32x4x4_rotate(F32x4_create4(0.3f, 0.7f, 1.1f, 0)), d);
		Test_assert(test, "mat rotate preserves length", F32_abs(F32x4_len3(rotated) - F32x4_len3(d)) < 1e-3f);

		//A rotation is orthonormal, so its inverse is its transpose
		const F32x4x4 rot = F32x4x4_rotate(F32x4_create4(0.3f, 0.7f, 1.1f, 0));
		F32x4x4 rotInv = F32x4x4_zero();
		Test_assert(test, "mat rotate is invertible", F32x4x4_inverse(rot, &rotInv));
		Test_assert(test, "mat rotate inverse == transpose", F32x4x4_eqApproxAdv(
			rotInv, F32x4x4_transpose(rot), 1e-3f, 1e-4f
		));

		//Euler order: X is applied first, then Y, then Z
		Test_assert(test, "mat rotate applies X first", F32x4_eqApproxAdv4(
			F32x4x4_transformDirection(rot, F32x4_create4(1, 2, 3, 0)), F32x4_create4(0.44443f, 3.13097f, 1.99988f, 0),
			1e-4f, 1e-5f
		));

		//X is unmoved by the first turn and Y then sends it to -Z; the other order would send it to +Y
		Test_assert(test, "mat rotate quarter turns on X then Y", F32x4_eqApproxAdv4(
			F32x4x4_transformDirection(F32x4x4_rotate(F32x4_create4(quarter, quarter, 0, 0)), F32x4_create4(1, 0, 0, 0)),
			F32x4_create4(0, 0, -1, 0), 1e-4f, 1e-5f
		));
	}

	//========================= determinant =========================

	{
		Test_assert(test, "mat determinant identity", F32_abs(F32x4x4_determinant(id) - 1) < 1e-5f);
		Test_assert(test, "mat determinant zero", F32x4x4_determinant(F32x4x4_zero()) == 0);

		//det(scale) is the product of the diagonal
		Test_assert(test, "mat determinant scale", F32_abs(
			F32x4x4_determinant(F32x4x4_scale3(2, 3, 4)) - 24
		) < 1e-4f);

		//A rotation preserves volume
		Test_assert(test, "mat determinant rotation is 1", F32_abs(
			F32x4x4_determinant(F32x4x4_rotate(F32x4_create4(0.3f, 0.7f, 1.1f, 0))) - 1
		) < 1e-3f);

		//The counting matrix has linearly dependent rows, so it's singular
		Test_assert(test, "mat determinant singular", F32_abs(F32x4x4_determinant(counting)) < 1e-3f);

		//det(transpose) == det
		Test_assert(test, "mat determinant of transpose", F32_abs(
			F32x4x4_determinant(F32x4x4_transpose(counting)) - F32x4x4_determinant(counting)
		) < 1e-3f);

		//Dense matrices against the Leibniz sum, within a few roundings of the sum of the terms' magnitudes.
		//A row swap across the two row pairs negates, and equal rows land within that same rounding of 0.
		U32 state = 12345;
		U8 wrong = 0, wrongSwap = 0, wrongEqual = 0;

		for(U8 i = 0; i < 64; ++i) {

			F32x4x4 m = F32x4x4_zero();

			for(U8 r = 0; r < 4; ++r)
				m.v[r] = Random_nextSignedF32x4(&state);

			F64 ref = 0, magnitude = 0;
			Test_matLeibniz(m, &ref, &magnitude);

			const F64 tolerance = 1e-5 * magnitude;
			const F64 diff = (F64) F32x4x4_determinant(m) - ref;

			if(F64_abs(diff) > tolerance)
				++wrong;

			F32x4x4 swapped = m;
			swapped.v[1] = m.v[2];
			swapped.v[2] = m.v[1];

			const F64 sum = (F64) F32x4x4_determinant(swapped) + (F64) F32x4x4_determinant(m);

			if(F64_abs(sum) > 2 * tolerance)
				++wrongSwap;

			F32x4x4 equal = m;
			equal.v[3] = m.v[0];

			F64 equalRef = 0, equalMagnitude = 0;
			Test_matLeibniz(equal, &equalRef, &equalMagnitude);

			const F64 residue = (F64) F32x4x4_determinant(equal);

			if(F64_abs(residue) > 1e-5 * equalMagnitude)
				++wrongEqual;
		}

		Test_assert(test, "mat determinant of dense matrices matches the Leibniz sum", wrong == 0);
		Test_assert(test, "mat determinant negates for rows swapped across the pairs", wrongSwap == 0);
		Test_assert(test, "mat determinant of equal rows is within rounding of 0", wrongEqual == 0);
	}

	//========================= inverse =========================

	{
		const F32x4x4 m = F32x4x4_transformSRT(
			F32x4_create4(2, 3, 4, 1), F32x4_create4(0.3f, 0.7f, 1.1f, 0), F32x4_create4(5, 6, 7, 1)
		);

		F32x4x4 inv = F32x4x4_zero();
		Test_assert(test, "mat inverse succeeds", F32x4x4_inverse(m, &inv));

		Test_assert(test, "mat m * inv == identity", F32x4x4_eqApproxAdv(
			F32x4x4_mul(m, inv), id, 1e-3f, 1e-4f
		));

		Test_assert(test, "mat inv * m == identity", F32x4x4_eqApproxAdv(
			F32x4x4_mul(inv, m), id, 1e-3f, 1e-4f
		));

		//Round tripping a point through both must land where it started
		const F32x4 p = F32x4_create4(1, -2, 3, 1);
		Test_assert(test, "mat inverse round trips a point", F32x4_eqApproxAdv4(
			F32x4x4_transformPoint(inv, F32x4x4_transformPoint(m, p)), p, 1e-3f, 1e-3f
		));

		//A singular matrix must be reported, not silently filled with inf
		F32x4x4 bad = F32x4x4_identity();
		Test_assert(test, "mat inverse rejects singular", !F32x4x4_inverse(counting, &bad));
		Test_assert(test, "mat inverse leaves result alone on failure", F32x4x4_eq(bad, id));
		Test_assert(test, "mat inverse rejects null result", !F32x4x4_inverse(m, NULL));

		Test_assert(test, "mat inverse of identity is identity", (
			F32x4x4_inverse(id, &inv) && F32x4x4_eqApprox(inv, id)
		));

		const F32 scales[] = { 1e-20f, 1e20f };

		for(U8 i = 0; i < sizeof(scales) / sizeof(scales[0]); ++i) {

			const F32x4x4 scaled = F32x4x4_scale(F32x4_xxxx4(scales[i]));

			if(Test_assert(test, "mat inverse accepts extreme uniform scale", F32x4x4_inverse(scaled, &inv)))
				Test_assert(test, "mat inverse extreme scale product", F32x4x4_eqApproxAdv(
					F32x4x4_mul(scaled, inv), id, 1e-5f, 1e-5f
				));
		}

		inv = id;

		Test_assert(test, "mat inverse refuses an unrepresentable result", !F32x4x4_inverse(
			F32x4x4_scale(F32x4_xxxx4(F32_fromU32Bits(1))), &inv
		));

		Test_assert(test, "mat inverse overflow preserves result", F32x4x4_eq(inv, id));
	}

	//========================= transformSRT =========================

	{
		const F32x4 euler = F32x4_create4(0.2f, 0.4f, 0.6f, 0);

		//SRT: scale is applied before the translation, so the translation isn't scaled
		const F32x4x4 srt = F32x4x4_transformSRT(
			F32x4_create4(2, 2, 2, 1), F32x4_zero(), F32x4_create4(10, 0, 0, 1)
		);

		Test_assert(test, "mat SRT scales then translates", F32x4_eqApprox4(
			F32x4x4_transformPoint(srt, F32x4_create4(1, 0, 0, 1)), F32x4_create4(12, 0, 0, 1)
		));

		const F32x4 scale = F32x4_create4(2, 3, 4, 1);
		const F32x4 translate = F32x4_create4(5, 6, 7, 1);

		const F32x4x4 srtRotated = F32x4x4_transformSRT(scale, euler, translate);

		Test_assert(test, "mat SRT is scale, rotate, translate", F32x4x4_eqApproxAdv(
			srtRotated,
			F32x4x4_mul(F32x4x4_scale(scale), F32x4x4_mul(F32x4x4_rotate(euler), F32x4x4_translate(translate))),
			1e-4f, 1e-5f
		));

		Test_assert(test, "mat SRT puts the origin at the translation", F32x4_eqApproxAdv4(
			F32x4x4_transformPoint(srtRotated, F32x4_create4(0, 0, 0, 1)), translate, 1e-4f, 1e-5f
		));
	}

	//========================= quaternion rotation =========================

	{
		const QuatF32 q = QuatF32_angleAxis(F32x4_create4(0, 0, 1, 0), F32_PI / 2);
		const F32x4 d = F32x4_create4(1, 0, 0, 0);

		Test_assert(test, "mat rotateQuat matches the quaternion", F32x4_eqApproxAdv4(
			F32x4x4_transformDirection(F32x4x4_rotateQuat(q), d),
			F32x4_setWCopy(QuatF32_applyToNormal(q, d), 0),
			1e-3f, 1e-4f
		));

		Test_assert(test, "quaternion angle has the documented opposite matrix sense", F32x4_eqApproxAdv4(
			F32x4x4_transformDirection(F32x4x4_rotateQuat(q), d),
			F32x4x4_transformDirection(F32x4x4_rotateZ(-F32_PI / 2), d),
			1e-3f, 1e-4f
		));
	}

	//The quaternion's Euler order is the matrix's, with the opposite angle sense
	{
		const F32x4 degrees = F32x4_create4(20, 40, 60, 0);
		const F32x4 radians = F32x4_mul(degrees, F32x4_xxxx4(F32_DEG_TO_RAD));

		Test_assert(test, "mat rotateQuat of the quaternion Euler matches rotate of the opposite angles", F32x4x4_eqApproxAdv(
			F32x4x4_rotateQuat(QuatF32_fromEuler(degrees)), F32x4x4_rotate(F32x4_negate(radians)), 1e-3f, 1e-4f
		));
	}

	const F32 scales[] = { 1e-30f, 1e-15f, 1e15f, 1e30f };

	for(U8 i = 0; i < sizeof(scales) / sizeof(scales[0]); ++i) {

		const F32x4x4 scaled = F32x4x4_scale3(scales[i], scales[i], scales[i]);
		F32x4x4 inverse = F32x4x4_zero();

		if(Test_assert(test, "extreme scale is invertible", F32x4x4_inverse(scaled, &inverse)))
			Test_assert(
				test, "extreme scale inverse is finite and accurate",
				F32x4x4_eqApproxAdv(F32x4x4_mul(scaled, inverse), id, 1e-4f, 1e-5f)
			);
	}
}
