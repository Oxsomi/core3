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

//types/math/test/test_types_math_quat.c

#include "test_types_math_shared.h"
#include "types/math/quat.h"
#include "types/math/rand.h"

void Test_quatBasic(Test *test) {

	Test_setModule(test, "QuatF32 basic");

	QuatF32 q = QuatF32_create(1, 2, 3, 4);

	Test_assert(test, "QuatF32_x", QuatF32_x(q) == 1);
	Test_assert(test, "QuatF32_y", QuatF32_y(q) == 2);
	Test_assert(test, "QuatF32_z", QuatF32_z(q) == 3);
	Test_assert(test, "QuatF32_w", QuatF32_w(q) == 4);
	Test_assert(test, "QuatF32_neq", !QuatF32_neq(q, QuatF32_create(1, 2, 3, 4)));

	Bool getMatches = true;

	for(U8 i = 0; i < 4; ++i)
		if(QuatF32_get(q, i) != (F32) (i + 1))
			getMatches = false;

	Test_assert(test, "QuatF32_get", getMatches);

	QuatF32 setX = QuatF32_identity(), setY = setX, setZ = setX, setW = setX, setLane = setX;

	QuatF32_setX(&setX, 5);
	QuatF32_setY(&setY, 5);
	QuatF32_setZ(&setZ, 5);
	QuatF32_setW(&setW, 5);
	QuatF32_set(&setLane, 2, 5);

	Test_assert(test, "QuatF32_setX", F32x4_eqExact4(setX, QuatF32_create(5, 0, 0, 1)));
	Test_assert(test, "QuatF32_setY", F32x4_eqExact4(setY, QuatF32_create(0, 5, 0, 1)));
	Test_assert(test, "QuatF32_setZ", F32x4_eqExact4(setZ, QuatF32_create(0, 0, 5, 1)));
	Test_assert(test, "QuatF32_setW", F32x4_eqExact4(setW, QuatF32_create(0, 0, 0, 5)));
	Test_assert(test, "QuatF32_set", F32x4_eqExact4(setLane, QuatF32_create(0, 0, 5, 1)));

	Test_assert(test, "QuatF32_conj", F32x4_eqExact4(QuatF32_conj(q), QuatF32_create(-1, -2, -3, 4)));

	//lerp is component-wise and does not keep the length; slerp does.

	Test_assert(test, "QuatF32_lerp", F32x4_eqExact4(
		QuatF32_lerp(QuatF32_identity(), QuatF32_create(2, 4, 6, 1), 0.25f), QuatF32_create(0.5f, 1, 1.5f, 1)
	));

	const F32 invLen = 1 / F32_sqrt(F32_pow2(1) + F32_pow2(2) + F32_pow2(3) + F32_pow2(4));
	const QuatF32 norm = QuatF32_create(1 * invLen, 2 * invLen, 3 * invLen, 4 * invLen);

	Test_assert(test, "QuatF32_normalize", !QuatF32_neq(QuatF32_normalize(q), norm));

	//A drift of 1e-3 per lane separates the loose quaternion tolerance of eq from the vector default of eqPrecise.

	const QuatF32 drifted = F32x4_add(norm, F32x4_xxxx4(1e-3f));

	Test_assert(test, "QuatF32_eq tolerates drift", QuatF32_eq(norm, drifted));
	Test_assert(test, "QuatF32_eq rejects another rotation", !QuatF32_eq(norm, QuatF32_identity()));
	Test_assert(test, "QuatF32_eqPrecise rejects drift", !QuatF32_eqPrecise(norm, drifted));
	Test_assert(test, "QuatF32_eqPrecise accepts equal", QuatF32_eqPrecise(norm, norm));
	Test_assert(test, "QuatF32_neqPrecise reports drift", QuatF32_neqPrecise(norm, drifted));
	Test_assert(test, "QuatF32_neqPrecise accepts equal", !QuatF32_neqPrecise(norm, norm));

	//The inverse holds for ANY quaternion, so q times its inverse is the identity whatever the length.
	//A quaternion of length 2 is what separates that from the conjugate, which only agrees on a unit one.

	const QuatF32 identity = QuatF32_identity();
	const QuatF32 unit = QuatF32_create(0, 0, 0.6f, 0.8f);
	const QuatF32 scaled = F32x4_mul(unit, F32x4_xxxx4(2));

	Test_assert(test, "QuatF32_inverse of a unit", !QuatF32_neq(QuatF32_mul(unit, QuatF32_inverse(unit)), identity));

	Test_assert(
		test, "QuatF32_inverse of a non unit",
		!QuatF32_neq(QuatF32_mul(scaled, QuatF32_inverse(scaled)), identity)
	);

	//inverseNormalized takes the unit case only, and there it has to agree with the general one.

	Test_assert(
		test, "QuatF32_inverseNormalized matches",
		!QuatF32_neq(QuatF32_inverseNormalized(unit), QuatF32_inverse(unit))
	);

	Test_assert(
		test, "QuatF32_inverseNormalized inverts",
		!QuatF32_neq(QuatF32_mul(unit, QuatF32_inverseNormalized(unit)), identity)
	);
}

void Test_quatAngleAxis(Test *test) {

	Test_setModule(test, "QuatF32_angleAxis");

	const F32 isq2  = 1 / F32_sqrt(2);
	const F32 isq3  = 1 / F32_sqrt(3);
	const F32 norm3 = isq2 * isq3;

	const F32x4 axes[] = {
		F32x4_create3(0, 0, 1),
		F32x4_create3(0, 1, 0),
		F32x4_create3(0, 1, 1),
		F32x4_create3(1, 0, 0),
		F32x4_create3(1, 0, 1),
		F32x4_create3(1, 1, 0),
		F32x4_create3(1, 1, 1)
	};

	static const U64 axisCount = sizeof(axes) / sizeof(axes[0]);

	const F32 angles[] = {
		0,
		F32_PI * 0.5f,
		F32_PI,
		F32_PI * 1.5f,
		F32_PI * 2.0f
	};

	const QuatF32 expected[] = {

		//angle = 0
		QuatF32_identity(),
		QuatF32_identity(),
		QuatF32_identity(),
		QuatF32_identity(),
		QuatF32_identity(),
		QuatF32_identity(),
		QuatF32_identity(),

		//angle = 90deg
		QuatF32_create(0,        0,        isq2,    isq2),
		QuatF32_create(0,        isq2,    0,        isq2),
		QuatF32_create(0,        0.5f,    0.5f,    isq2),
		QuatF32_create(isq2,    0,        0,        isq2),
		QuatF32_create(0.5f,    0,        0.5f,    isq2),
		QuatF32_create(0.5f,    0.5f,    0,        isq2),
		QuatF32_create(norm3,    norm3,    norm3,    isq2),

		//angle = 180deg
		QuatF32_create(0,        0,        1,        0),
		QuatF32_create(0,        1,        0,        0),
		QuatF32_create(0,        isq2,    isq2,    0),
		QuatF32_create(1,        0,        0,        0),
		QuatF32_create(isq2,    0,        isq2,    0),
		QuatF32_create(isq2,    isq2,    0,        0),
		QuatF32_create(isq3,    isq3,    isq3,    0),

		//angle = 270deg
		QuatF32_create(0,        0,        isq2,    -isq2),
		QuatF32_create(0,        isq2,    0,        -isq2),
		QuatF32_create(0,        0.5f,    0.5f,    -isq2),
		QuatF32_create(isq2,    0,        0,        -isq2),
		QuatF32_create(0.5f,    0,        0.5f,    -isq2),
		QuatF32_create(0.5f,    0.5f,    0,        -isq2),
		QuatF32_create(norm3,    norm3,    norm3,    -isq2),

		//angle = 360deg
		F32x4_negate(QuatF32_identity()),
		F32x4_negate(QuatF32_identity()),
		F32x4_negate(QuatF32_identity()),
		F32x4_negate(QuatF32_identity()),
		F32x4_negate(QuatF32_identity()),
		F32x4_negate(QuatF32_identity()),
		F32x4_negate(QuatF32_identity()),
	};

	for (U64 i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i)
		Test_assert(test, "QuatF32_angleAxis",
			!QuatF32_neq(QuatF32_angleAxis(axes[i % axisCount], angles[i / axisCount]), expected[i])
		);
}

void Test_quatFromEuler(Test *test) {

	Test_setModule(test, "QuatF32_fromEuler");

	const F32 isq2 = 1.0f / F32_sqrt(2);

	const F32x4 eulerAngles[] = {
		F32x4_create3(-120, 10, 270),
		F32x4_create3(45, 30, 60),
		F32x4_create3(0, 0, 0),
		F32x4_create3(90, 0, 0),
		F32x4_create3(0, 90, 0),
		F32x4_create3(0, 0, 90),
		F32x4_create3(0, 90, 90),
		F32x4_create3(90, 90, 0),
		F32x4_create3(90, 0, 90),
		F32x4_create3(90, 90, 90)
	};

	const QuatF32 expected[] = {
		QuatF32_create( 0.6408564f,  0.579228f,   0.4055798f, -0.2988362f),
		QuatF32_create( 0.4396797f,  0.02226f,    0.5319757f,  0.7233174f),
		QuatF32_identity(),
		QuatF32_create( isq2,  0,     0,    isq2),
		QuatF32_create( 0,     isq2,  0,    isq2),
		QuatF32_create( 0,     0,     isq2, isq2),
		QuatF32_create( 0.5f,  0.5f,  0.5f, 0.5f),
		QuatF32_create( 0.5f,  0.5f,  0.5f, 0.5f),
		QuatF32_create( 0.5f, -0.5f,  0.5f, 0.5f),
		QuatF32_create( isq2,  0,     isq2, 0),
	};

	for (U64 i = 0; i < sizeof(eulerAngles) / sizeof(eulerAngles[0]); ++i)
		Test_assert(test, "QuatF32_fromEuler",
			!QuatF32_neq(QuatF32_fromEuler(eulerAngles[i]), expected[i])
		);

	//Half of a multiple of 180 degrees is a whole number of quarter turns, so one component is exactly +-1

	Bool exact = true;

	for (I32 x = -3; x <= 3; ++x)
		for (I32 y = -3; y <= 3; ++y)
			for (I32 z = -3; z <= 3; ++z) {

				const QuatF32 q = QuatF32_fromEuler(F32x4_create3((F32) x * 180, (F32) y * 180, (F32) z * 180));
				U8 units = 0, zeros = 0;

				for (U8 i = 0; i < 4; ++i) {
					units += F32_abs(F32x4_get(q, i)) == 1;
					zeros += F32x4_get(q, i) == 0;
				}

				exact &= units == 1 && zeros == 3;
			}

	Test_assert(test, "multiples of 180 degrees are exact", exact);
}

void Test_quatToEuler(Test *test) {

	Test_setModule(test, "QuatF32_toEuler");

	const F32 isq2 = 1.0f / F32_sqrt(2);

	const QuatF32 quats[] = {
		QuatF32_create( 0.6408564f,  0.579228f,   0.4055798f, -0.2988362f),
		QuatF32_create( 0.4396797f,  0.02226f,    0.5319757f,  0.7233174f),
		QuatF32_identity(),
		QuatF32_create( isq2,  0,     0,    isq2),
		QuatF32_create( 0,     isq2,  0,    isq2),
		QuatF32_create( 0,     0,     isq2, isq2),
		QuatF32_create( 0.5f,  0.5f,  0.5f, 0.5f),
		QuatF32_create( 0.5f,  0.5f,  0.5f, 0.5f),
		QuatF32_create( 0.5f, -0.5f,  0.5f, 0.5f),
		QuatF32_create( isq2,  0,     isq2, 0),
	};

	for (U64 i = 0; i < sizeof(quats) / sizeof(quats[0]); ++i) {

		const QuatF32 backTest = QuatF32_fromEuler(QuatF32_toEuler(quats[i]));

		F32x4 backMat[3], checkMat[3];
		QuatF32_toOrientation(backTest,  &backMat[0],  &backMat[1],  &backMat[2]);
		QuatF32_toOrientation(quats[i],  &checkMat[0], &checkMat[1], &checkMat[2]);

		for (U8 j = 0; j < 3; ++j)
			Test_assert(test, "QuatF32_toEuler",
				!F32x4_neqApproxAdv4(backMat[j], checkMat[j], 2e-2f, 2e-2f)
			);
	}

	const F32 pitches[] = { -89.9f, -85, 85, 89.9f };

	for(U64 i = 0; i < sizeof(pitches) / sizeof(pitches[0]); ++i) {

		const QuatF32 input = QuatF32_fromEuler(F32x4_create3(10, pitches[i], 20));
		const QuatF32 output = QuatF32_fromEuler(QuatF32_toEuler(input));

		Test_assert(test, "near vertical Euler preserves orientation", F32x4_eqApproxAdv4(input, output, 1e-3f, 1e-3f));
	}
}

void Test_quatMul(Test *test) {

	Test_setModule(test, "QuatF32_mul");

	const F32 isq2 = 1.0f / F32_sqrt(2);

	const QuatF32 mulA[] = {
		QuatF32_identity(),
		QuatF32_create(isq2, 0,    0,    isq2),        //90deg X
		QuatF32_create(0,    isq2, 0,    isq2),        //90deg Y
		QuatF32_create(0,    0,    isq2, isq2),        //90deg Z
	};

	const QuatF32 mulB[] = {
		QuatF32_create(isq2, 0,    0,    isq2),        //90deg X
		QuatF32_create(0,    isq2, 0,    isq2),        //90deg Y
		QuatF32_create(0,    0,    isq2, isq2),        //90deg Z
		QuatF32_identity(),
	};

	const QuatF32 expected[] = {
		QuatF32_create(isq2, 0,    0,    isq2),        //identity * X90 = X90
		QuatF32_create(0.5f, 0.5f, 0.5f, 0.5f),        //X90 * Y90
		QuatF32_create(0.5f, 0.5f, 0.5f, 0.5f),        //Y90 * Z90
		QuatF32_create(0,    0,    isq2, isq2),        //Z90 * identity = Z90
	};

	for (U32 i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i)
		Test_assert(test, "QuatF32_mul",
			!QuatF32_neq(QuatF32_mul(mulA[i], mulB[i]), expected[i])
		);
}

void Test_quatApplyToNormal(Test *test) {

	Test_setModule(test, "QuatF32_applyToNormal");

	const F32 isq2 = 1.0f / F32_sqrt(2);

	const QuatF32 rots[] = {
		QuatF32_identity(),                            //identity x3
		QuatF32_identity(),
		QuatF32_identity(),
		QuatF32_create(isq2, 0,    0,    isq2),        //90deg X x3
		QuatF32_create(isq2, 0,    0,    isq2),
		QuatF32_create(isq2, 0,    0,    isq2),
		QuatF32_create(0,    isq2, 0,    isq2),        //90deg Y x3
		QuatF32_create(0,    isq2, 0,    isq2),
		QuatF32_create(0,    isq2, 0,    isq2),
		QuatF32_create(0,    0,    isq2, isq2),        //90deg Z x3
		QuatF32_create(0,    0,    isq2, isq2),
		QuatF32_create(0,    0,    isq2, isq2),
	};

	const F32x4 normals[] = {
		F32x4_create3(1, 0, 0), F32x4_create3(0, 1, 0), F32x4_create3(0, 0, 1),
		F32x4_create3(1, 0, 0), F32x4_create3(0, 1, 0), F32x4_create3(0, 0, 1),
		F32x4_create3(1, 0, 0), F32x4_create3(0, 1, 0), F32x4_create3(0, 0, 1),
		F32x4_create3(1, 0, 0), F32x4_create3(0, 1, 0), F32x4_create3(0, 0, 1),
	};

	const F32x4 expected[] = {
		F32x4_create3( 1,  0,  0), F32x4_create3(0,  1,  0), F32x4_create3( 0,  0,  1),    //identity
		F32x4_create3( 1,  0,  0), F32x4_create3(0,  0, -1), F32x4_create3( 0,  1,  0),    //90deg X
		F32x4_create3( 0,  0,  1), F32x4_create3(0,  1,  0), F32x4_create3(-1,  0,  0),    //90deg Y
		F32x4_create3( 0, -1,  0), F32x4_create3(1,  0,  0), F32x4_create3( 0,  0,  1),    //90deg Z
	};

	for (U32 i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i)
		Test_assert(test, "QuatF32_applyToNormal",
			!F32x4_neqApprox4(QuatF32_applyToNormal(rots[i], normals[i]), expected[i])
		);

	//Against p + 2w(p x v) + 2((p x v) x v) in double precision, for unit and non unit q; the w of p passes through.
	{
		U32 state = 12345;
		U8 wrong = 0, wrongW = 0, wrongIndependent = 0;

		for(U8 i = 0; i < 64; ++i) {

			F32 r[8];

			for(U8 j = 0; j < 8; ++j) {
				r[j] = Random_nextSignedFloat(&state);
			}

			const QuatF32 q = i & 1 ? QuatF32_normalize(F32x4_load4(r)) : F32x4_mul(F32x4_load4(r), F32x4_xxxx4(1.5f));
			const F32x4 p = F32x4_create4(r[4], r[5], r[6], 7);

			const F64 px = r[4], py = r[5], pz = r[6];
			const F64 vx = F32x4_x(q), vy = F32x4_y(q), vz = F32x4_z(q), w = F32x4_w(q);

			const F64 cx = py * vz - pz * vy, cy = pz * vx - px * vz, cz = px * vy - py * vx;
			const F64 ref[3] = {
				px + 2 * w * cx + 2 * (cy * vz - cz * vy),
				py + 2 * w * cy + 2 * (cz * vx - cx * vz),
				pz + 2 * w * cz + 2 * (cx * vy - cy * vx)
			};

			const F32x4 got = QuatF32_applyToNormal(q, p);
			const F32x4 gotW0 = QuatF32_applyToNormal(q, F32x4_setWCopy(p, 0));

			for(U8 j = 0; j < 3; ++j) {

				const F64 diff = (F64) F32x4_get(got, j) - ref[j];

				if((diff < 0 ? -diff : diff) > 1e-5 * (1 + (ref[j] < 0 ? -ref[j] : ref[j])))
					++wrong;

				if(F32x4_get(got, j) != F32x4_get(gotW0, j))
					++wrongIndependent;
			}

			if(F32x4_w(got) != 7 || F32x4_w(gotW0) != 0)
				++wrongW;
		}

		Test_assert(test, "QuatF32_applyToNormal matches the double precision expansion", wrong == 0);
		Test_assert(test, "QuatF32_applyToNormal keeps the w of p", wrongW == 0);
		Test_assert(test, "QuatF32_applyToNormal xyz do not depend on the w of p", wrongIndependent == 0);
	}
}

void Test_quatSlerp(Test *test) {

	Test_setModule(test, "QuatF32_slerp");

	const F32 isq2 = 1.0f / F32_sqrt(2);

	const QuatF32 slerpA[] = {
		QuatF32_identity(),
		QuatF32_create(isq2, 0,    0,    isq2),        //90deg X
		QuatF32_create(0,    isq2, 0,    isq2),        //90deg Y
		QuatF32_create(0.5f, 0.5f, 0.5f, 0.5f),        //X90 * Y90
	};

	const QuatF32 slerpB[] = {
		QuatF32_create(isq2, 0,    0,    isq2),        //90deg X
		QuatF32_create(0,    isq2, 0,    isq2),        //90deg Y
		QuatF32_identity(),
		QuatF32_create(isq2, 0,    0,    isq2),        //90deg X
	};

	const QuatF32 expected50[] = {
		QuatF32_create(0.382683f,     0,            0,     0.923879f),
		QuatF32_create(0.408248276f,  0.408248276f, 0,     0.816496551f),
		QuatF32_create(0,             0.382683f,    0,     0.923879f),
		QuatF32_create(0.65f,         0.27f,        0.27f, 0.65f),
	};

	for (U64 i = 0; i < sizeof(slerpA) / sizeof(slerpA[0]); ++i) {
		Test_assert(test, "QuatF32_slerp t=0",  !QuatF32_neq(QuatF32_slerp(slerpA[i], slerpB[i], 0.0f),  slerpA[i]));
		Test_assert(test, "QuatF32_slerp t=1",  !QuatF32_neq(QuatF32_slerp(slerpA[i], slerpB[i], 1.0f),  slerpB[i]));
		Test_assert(test, "QuatF32_slerp t=.5", !QuatF32_neq(QuatF32_slerp(slerpA[i], slerpB[i], 0.5f), expected50[i]));
	}

	const QuatF32 halfTurn = QuatF32_create(0, 0, 1, 0);
	const F32 fractions[] = { 0.25f, 0.75f };

	for(U64 i = 0; i < sizeof(fractions) / sizeof(fractions[0]); ++i) {

		const QuatF32 expected = QuatF32_angleAxis(F32x4_create3(0, 0, 1), F32_PI * fractions[i]);
		const QuatF32 actual = QuatF32_slerp(QuatF32_identity(), halfTurn, fractions[i]);

		Test_assert(test, "SLERP preserves angular speed", F32x4_eqApproxAdv4(actual, expected, 1e-5f, 1e-5f));
	}

	//q and -q are the same rotation, so slerp has to take the shorter arc whichever sign b comes in with.

	const F32x4 zAxis = F32x4_create3(0, 0, 1);
	const QuatF32 turned = QuatF32_angleAxis(zAxis, 1);

	Test_assert(test, "QuatF32_slerp takes the shorter arc", F32x4_eqApproxAdv4(
		QuatF32_slerp(QuatF32_identity(), F32x4_negate(turned), 0.3f), QuatF32_angleAxis(zAxis, 0.3f), 1e-5f, 1e-5f
	));

	//Rotations this close take the normalized lerp instead of dividing by a vanishing sine, and still land on the arc.

	Test_assert(test, "QuatF32_slerp of close rotations", F32x4_eqApproxAdv4(
		QuatF32_slerp(QuatF32_angleAxis(zAxis, 0.01f), QuatF32_angleAxis(zAxis, 0.03f), 0.5f),
		QuatF32_angleAxis(zAxis, 0.02f), 2e-6f, 1e-7f
	));

	Test_assert(test, "QuatF32_slerp of equal rotations", F32x4_eqExact4(
		QuatF32_slerp(QuatF32_create(0, 0, 0, 2), QuatF32_create(0, 0, 0, 2), 0.7f), QuatF32_identity()
	));
}

void Test_quatTargetDirection(Test *test) {

	Test_setModule(test, "QuatF32_targetDirection");

	const F32 isq2 = 1.0f / F32_sqrt(2);

	const F32x4 fwd[] = {
		F32x4_create3( 0,  0,  1),
		F32x4_create3( 1,  0,  0),
		F32x4_create3( 0,  1,  0),
		F32x4_create3( 1,  1,  0),
		F32x4_create3(-1,  0,  1),
		F32x4_create3( 0, -1,  0),
		F32x4_create3( 1,  0,  0),
		F32x4_create3( 0,  0, -1),
		F32x4_create3( 0,  0, -1),
	};

	const F32x4 up[] = {
		F32x4_create3(0,  1,  0),
		F32x4_create3(0,  1,  0),
		F32x4_create3(0,  0,  1),
		F32x4_create3(0,  1,  0),
		F32x4_create3(0,  1,  0),
		F32x4_create3(0,  0,  1),
		F32x4_create3(0,  1,  0),
		F32x4_create3(0, -1,  0),
		F32x4_create3(0,  1,  0),
	};

	const QuatF32 expected[] = {
		QuatF32_create( 0,     0,     0,    1),
		QuatF32_create( 0,    -isq2,  0,    isq2),
		QuatF32_create( 0,     isq2,  isq2, 0),
		QuatF32_create( 0.27f,-0.65f,-0.27f,0.65f),
		QuatF32_create( 0,     0.38f, 0,    0.93f),
		QuatF32_create(-isq2,  0,     0,    isq2),
		QuatF32_create( 0,    -isq2,  0,    isq2),
		QuatF32_create( 1,     0,     0,    0),
		QuatF32_create( 0,     1,     0,    0),
	};

	for (U64 i = 0; i < sizeof(fwd) / sizeof(fwd[0]); ++i)
		Test_assert(test, "QuatF32_targetDirection",
			!QuatF32_neq(QuatF32_targetDirection(F32x4_zero(), fwd[i], up[i]), expected[i])
		);

	for(I32 direction = -1; direction <= 1; direction += 2) {

		const F32x4 vertical = F32x4_create3(0, (F32) direction, 0);
		const QuatF32 rotation = QuatF32_targetDirection(F32x4_zero(), vertical, F32x4_create3(0, 1, 0));

		Test_assert(test, "parallel up fallback is finite", F32_isValid(F32x4_sqLen4(rotation)));
		Test_assert(test, "parallel up fallback points at target", F32x4_eqApproxAdv4(
			QuatF32_forward(rotation), vertical, 1e-5f, 1e-5f
		));
	}

	const F32x4 origin = F32x4_create3(1, 2, 3);

	Test_assert(test, "QuatF32_targetDirection without a direction", F32x4_eqExact4(
		QuatF32_targetDirection(origin, origin, F32x4_create3(0, 1, 0)), QuatF32_identity()
	));
}

static void Test_quatOrientation(Test *test) {

	Test_setModule(test, "QuatF32_fromOrientation");

	for(I32 x = -2; x <= 2; ++x)
		for(I32 y = -2; y <= 2; ++y)
			for(I32 z = -2; z <= 2; ++z) {

				const QuatF32 original = QuatF32_fromEuler(F32x4_create3(x * 70.0f, y * 65.0f, z * 80.0f));
				const F32x4 right = QuatF32_right(original);
				const F32x4 up = QuatF32_up(original);
				const F32x4 forward = QuatF32_forward(original);
				const QuatF32 actual = QuatF32_fromOrientation(right, up, forward);
				const QuatF32 targeted = QuatF32_targetDirection(F32x4_zero(), forward, up);

				Test_assert(test, "orientation preserves right", F32x4_eqApproxAdv4(
					QuatF32_right(actual), right, 1e-5f, 1e-5f
				));

				Test_assert(test, "orientation preserves forward", F32x4_eqApproxAdv4(
					QuatF32_forward(actual), forward, 1e-5f, 1e-5f
				));

				Test_assert(test, "target direction preserves orientation", F32x4_eqApproxAdv4(
					QuatF32_right(targeted), right, 1e-5f, 1e-5f
				) && F32x4_eqApproxAdv4(QuatF32_forward(targeted), forward, 1e-5f, 1e-5f));
			}
}

void Test_quat(Test *test) {
	Test_quatBasic(test);
	Test_quatAngleAxis(test);
	Test_quatFromEuler(test);
	Test_quatToEuler(test);
	Test_quatMul(test);
	Test_quatApplyToNormal(test);
	Test_quatSlerp(test);
	Test_quatTargetDirection(test);
	Test_quatOrientation(test);
}
