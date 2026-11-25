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

//types/math/quat_impl.inc.h

//The out of line quaternion functions declared by the inline half, for one float type.
//The quaternion source includes this once per float type, after binding the QUAT_ names of the inline half plus
// QUAT_T_NAME(x), a scalar name such as F32_##x, and QUAT_LITERAL(x), a literal such as x##f.
//They are undefined at the end.

#ifndef QUAT_T
	#error Define QUAT_T, the scalar type, e.g. F32
#endif

#ifndef QUAT_VEC
	#error Define QUAT_VEC, the vector type, e.g. F32x4
#endif

#ifndef QUAT_TYPE
	#error Define QUAT_TYPE, the quaternion type, e.g. QuatF32
#endif

#ifndef QUAT_NAME
	#error Define QUAT_NAME(x), e.g. #define QUAT_NAME(x) QuatF32_##x
#endif

#ifndef QUAT_VEC_NAME
	#error Define QUAT_VEC_NAME(x), e.g. #define QUAT_VEC_NAME(x) F32x4_##x
#endif

#ifndef QUAT_T_NAME
	#error Define QUAT_T_NAME(x), e.g. #define QUAT_T_NAME(x) F32_##x
#endif

#ifndef QUAT_LITERAL
	#error Define QUAT_LITERAL(x), e.g. #define QUAT_LITERAL(x) x##f
#endif

//Rotate around an axis with an angle
// https://en.wikipedia.org/wiki/Conversion_between_quaternions_and_Euler_angles#Definition

QUAT_TYPE QUAT_NAME(angleAxis)(QUAT_VEC axis, QUAT_T angle) {

	axis = QUAT_VEC_NAME(normalize3)(axis);

	angle *= QUAT_LITERAL(0.5);

	QUAT_T sinA2, cosA2;
	QUAT_T_NAME(sincos)(angle, &sinA2, &cosA2);

	QUAT_VEC q = QUAT_VEC_NAME(mul)(axis, QUAT_VEC_NAME(xxxx4)(sinA2));

	return QUAT_VEC_NAME(setWCopy)(q, cosA2);
}

QUAT_TYPE QUAT_NAME(fromEuler)(QUAT_VEC eulerXYZDeg) {

	//Half the angle in turns, so a multiple of 180 degrees is exact.
	const QUAT_VEC halfTurns = QUAT_VEC_NAME(div)(eulerXYZDeg, QUAT_VEC_NAME(xxxx4)(QUAT_LITERAL(720.)));

	QUAT_VEC s, c;
	QUAT_VEC_NAME(sincosTurn)(halfTurns, &s, &c);

	QUAT_T cx = QUAT_VEC_NAME(x)(c);
	QUAT_T cy = QUAT_VEC_NAME(y)(c);
	QUAT_T cz = QUAT_VEC_NAME(z)(c);

	QUAT_T sx = QUAT_VEC_NAME(x)(s);
	QUAT_T sy = QUAT_VEC_NAME(y)(s);
	QUAT_T sz = QUAT_VEC_NAME(z)(s);

	return QUAT_NAME(normalize)(QUAT_NAME(create)(
		sx * cy * cz + cx * sy * sz,
		cx * sy * cz - sx * cy * sz,
		cx * cy * sz + sx * sy * cz,
		cx * cy * cz - sx * sy * sz
	));
}

QUAT_VEC QUAT_NAME(toEuler)(QUAT_TYPE q) {

	q = QUAT_NAME(normalize)(q);
	QUAT_T qx = QUAT_NAME(x)(q);
	QUAT_T qy = QUAT_NAME(y)(q);
	QUAT_T qz = QUAT_NAME(z)(q);
	QUAT_T qw = QUAT_NAME(w)(q);

	//For intrinsic XYZ: R = Rx * Ry * Rz
	QUAT_T r12 = 2 * (qy * qz - qw * qx);
	QUAT_T r22 = 1 - 2 * (qx * qx + qy * qy);
	QUAT_T r02 = 2 * (qx * qz + qw * qy);
	QUAT_T r01 = 2 * (qx * qy - qw * qz);
	QUAT_T r00 = 1 - 2 * (qy * qy + qz * qz);

	QUAT_T roll, pitch, yaw;

	//Check for gimbal lock
	if (QUAT_T_NAME(abs)(r02) >= (QUAT_T) (1 - 1e-6)) {

		//Pitch is +-90deg and yaw is 0 by convention
		pitch = QUAT_T_NAME(signInc)(r02) * QUAT_T_NAME(PI) * (QUAT_T)0.5;
		yaw = 0;

		QUAT_T r10 = 2 * (qx * qy + qw * qz);
		QUAT_T r11 = 1 - 2 * (qx * qx + qz * qz);

		roll = QUAT_T_NAME(atan2)(r10 * QUAT_T_NAME(signInc)(r02), r11);
	}

	else {
		pitch = QUAT_T_NAME(asin)(r02);
		roll = QUAT_T_NAME(atan2)(-r12, r22);
		yaw = QUAT_T_NAME(atan2)(-r01, r00);
	}

	return QUAT_VEC_NAME(mul)(QUAT_VEC_NAME(create3)(roll, pitch, yaw), QUAT_VEC_NAME(xxxx4)(QUAT_T_NAME(RAD_TO_DEG)));
}

//Combine two quaternions
// https://stackoverflow.com/questions/19956555/how-to-multiply-two-quaternions

QUAT_TYPE QUAT_NAME(mul)(QUAT_TYPE a, QUAT_TYPE b) {

	//Four scaled copies of b, each shuffled to the term it contributes and signed for it, instead of lane extraction

	return QUAT_VEC_NAME(add)(
		QUAT_VEC_NAME(add)(
			QUAT_VEC_NAME(mul)(b, QUAT_VEC_NAME(wwww)(a)),
			QUAT_VEC_NAME(mul)(
				QUAT_VEC_NAME(mul)(QUAT_VEC_NAME(wzyx)(b), QUAT_VEC_NAME(create4)(1, -1, 1, -1)), QUAT_VEC_NAME(xxxx)(a)
			)
		),
		QUAT_VEC_NAME(add)(
			QUAT_VEC_NAME(mul)(
				QUAT_VEC_NAME(mul)(QUAT_VEC_NAME(zwxy)(b), QUAT_VEC_NAME(create4)(1, 1, -1, -1)), QUAT_VEC_NAME(yyyy)(a)
			),
			QUAT_VEC_NAME(mul)(
				QUAT_VEC_NAME(mul)(QUAT_VEC_NAME(yxwz)(b), QUAT_VEC_NAME(create4)(-1, 1, 1, -1)), QUAT_VEC_NAME(zzzz)(a)
			)
		)
	);
}

QUAT_TYPE QUAT_NAME(targetDirection)(QUAT_VEC origin, QUAT_VEC target, QUAT_VEC up) {

	QUAT_VEC forward = QUAT_VEC_NAME(sub)(target, origin);
	QUAT_T forwardLen = QUAT_VEC_NAME(len3)(forward);

	if (forwardLen < QUAT_LITERAL(1e-6))
		return QUAT_NAME(identity)();

	QUAT_T invForward = QUAT_LITERAL(1.0) / forwardLen;
	forward = QUAT_VEC_NAME(mul)(forward, QUAT_VEC_NAME(xxxx4)(invForward));

	QUAT_VEC right = QUAT_VEC_NAME(cross3)(up, forward);
	QUAT_T rightLen = QUAT_VEC_NAME(len3)(right);

	if (rightLen < QUAT_LITERAL(1e-6)) {
		QUAT_VEC tempUp = QUAT_VEC_NAME(create3)(0, 1, 0);
		right = QUAT_VEC_NAME(cross3)(tempUp, forward);
		rightLen = QUAT_VEC_NAME(len3)(right);

		if (rightLen < QUAT_LITERAL(1e-6)) {
			right = QUAT_VEC_NAME(create3)(1, 0, 0);
			rightLen = 1;
		}
	}
	QUAT_T invRight = QUAT_LITERAL(1.0) / rightLen;
	right = QUAT_VEC_NAME(mul)(right, QUAT_VEC_NAME(xxxx4)(invRight));

	QUAT_VEC trueUp = QUAT_VEC_NAME(cross3)(forward, right);
	return QUAT_NAME(fromOrientation)(right, trueUp, forward);
}

QUAT_TYPE QUAT_NAME(fromOrientation)(QUAT_VEC right, QUAT_VEC trueUp, QUAT_VEC forward) {

	QUAT_T trace = QUAT_VEC_NAME(x)(right) + QUAT_VEC_NAME(y)(trueUp) + QUAT_VEC_NAME(z)(forward);

	QUAT_T x, y, z, w;

	//Trace positive
	if (trace > 0) {
		QUAT_T s = QUAT_T_NAME(sqrt)(trace + QUAT_LITERAL(1.0)) * QUAT_LITERAL(2.0);

		x =QUAT_VEC_NAME(y)(forward) - QUAT_VEC_NAME(z)(trueUp);  //m21 - m12
		y = QUAT_VEC_NAME(z)(right) - QUAT_VEC_NAME(x)(forward);   //m02 - m20
		z = QUAT_VEC_NAME(x)(trueUp) - QUAT_VEC_NAME(y)(right);    //m10 - m01
		x /= s; y /= s; z /= s;
		w = QUAT_LITERAL(0.25) * s;
	}

	//Largest diagonal is m00 (right.x)
	else if (
		QUAT_VEC_NAME(x)(right) > QUAT_VEC_NAME(y)(trueUp) && QUAT_VEC_NAME(x)(right) > QUAT_VEC_NAME(z)(forward)
	) {
		QUAT_T s = QUAT_T_NAME(sqrt)(
			QUAT_LITERAL(1.0) + QUAT_VEC_NAME(x)(right) - QUAT_VEC_NAME(y)(trueUp) - QUAT_VEC_NAME(z)(forward)
		) * QUAT_LITERAL(2.0);

		QUAT_T invS = QUAT_LITERAL(1.0) / s;

		x = QUAT_LITERAL(0.25) * s;
		y = (QUAT_VEC_NAME(x)(trueUp) + QUAT_VEC_NAME(y)(right)) * invS;
		z = (QUAT_VEC_NAME(x)(forward) + QUAT_VEC_NAME(z)(right)) * invS;
		w = (QUAT_VEC_NAME(y)(forward) - QUAT_VEC_NAME(z)(trueUp)) * invS;
	}

	//Largest diagonal is m11 (trueUp.y)
	else if (QUAT_VEC_NAME(y)(trueUp) > QUAT_VEC_NAME(z)(forward)) {
		QUAT_T s = QUAT_T_NAME(sqrt)(
			QUAT_LITERAL(1.0) + QUAT_VEC_NAME(y)(trueUp) - QUAT_VEC_NAME(x)(right) - QUAT_VEC_NAME(z)(forward)
		) * QUAT_LITERAL(2.0);

		QUAT_T invS = QUAT_LITERAL(1.0) / s;

		x = (QUAT_VEC_NAME(y)(right) + QUAT_VEC_NAME(x)(trueUp)) * invS;
		y = QUAT_LITERAL(0.25) * s;
		z = (QUAT_VEC_NAME(y)(forward) + QUAT_VEC_NAME(z)(trueUp)) * invS;
		w = (QUAT_VEC_NAME(z)(right) - QUAT_VEC_NAME(x)(forward)) * invS;
	}

	//Largest diagonal is m22 (forward.z)
	else {
		QUAT_T s = QUAT_T_NAME(sqrt)(
			QUAT_LITERAL(1.0) + QUAT_VEC_NAME(z)(forward) - QUAT_VEC_NAME(x)(right) - QUAT_VEC_NAME(y)(trueUp)
		) * QUAT_LITERAL(2.0);

		QUAT_T invS = QUAT_LITERAL(1.0) / s;

		x = (QUAT_VEC_NAME(x)(forward) + QUAT_VEC_NAME(z)(right)) * invS;
		y = (QUAT_VEC_NAME(y)(forward) + QUAT_VEC_NAME(z)(trueUp)) * invS;
		z = QUAT_LITERAL(0.25) * s;
		w = (QUAT_VEC_NAME(x)(trueUp) - QUAT_VEC_NAME(y)(right)) * invS;
	}

	return QUAT_NAME(normalize)(QUAT_NAME(create)(x, y, z, w));
}

//Lerp between a and b using percentage (or extrapolate if perc > 1 or < 0)
// https://www.euclideanspace.com/maths/algebra/realNormedAlgebra/quaternions/slerp/index.htm

QUAT_TYPE QUAT_NAME(slerp)(QUAT_TYPE a, QUAT_TYPE b, QUAT_T perc) {

	a = QUAT_NAME(normalize)(a);
	b = QUAT_NAME(normalize)(b);

	QUAT_T cosTheta = QUAT_VEC_NAME(dot4)(a, b);

	if (cosTheta < 0) {
		b = QUAT_VEC_NAME(negate)(b);
		cosTheta = -cosTheta;
	}

	if (cosTheta >= 1)
		return a;

	QUAT_T theta = QUAT_T_NAME(acos)(cosTheta);
	QUAT_T sinTheta2 = QUAT_T_NAME(sqrt)(1 - cosTheta * cosTheta);

	if(cosTheta > 1 - 5e-4)
		return QUAT_NAME(normalize)(QUAT_VEC_NAME(lerp)(a, b, perc));

	QUAT_T invSinTheta2 = 1 / sinTheta2;

	const QUAT_VEC ratios = QUAT_VEC_NAME(mul)(
		QUAT_VEC_NAME(sin)(QUAT_VEC_NAME(create2)(theta * (1 - perc), theta * perc)), QUAT_VEC_NAME(xxxx4)(invSinTheta2)
	);

	QUAT_T ratioA = QUAT_VEC_NAME(x)(ratios);
	QUAT_T ratioB = QUAT_VEC_NAME(y)(ratios);

	a = QUAT_VEC_NAME(mul)(a, QUAT_VEC_NAME(xxxx4)(ratioA));
	b = QUAT_VEC_NAME(mul)(b, QUAT_VEC_NAME(xxxx4)(ratioB));

	return QUAT_NAME(normalize)(QUAT_VEC_NAME(add)(a, b));
}

#undef QUAT_T
#undef QUAT_VEC
#undef QUAT_TYPE
#undef QUAT_NAME
#undef QUAT_VEC_NAME
#undef QUAT_T_NAME
#undef QUAT_LITERAL
