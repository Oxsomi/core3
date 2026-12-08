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

//types/math/test/test_types_math_frustum.c

#include "test_types_math_shared.h"
#include "types/math/camera.h"
#include "types/math/frustum.h"
#include "types/math/rand.h"

//The frustum of a 90 degree square perspective at the origin: x + z >= 0, z - x >= 0, y + z >= 0, z - y >= 0, 0.1 <= z <= 100.
//Every shape below is clear of a plane by more than rounding unless it says otherwise.

static Bool Test_frustumBox(FrustumF32 f, F32 x0, F32 y0, F32 z0, F32 x1, F32 y1, F32 z1) {
	return FrustumF32_intersectAABB(f, F32x4_create4(x0, y0, z0, 7), F32x4_create4(x1, y1, z1, -3));
}

static Bool Test_frustumSphere(FrustumF32 f, F32 x, F32 y, F32 z, F32 radius) {
	return FrustumF32_intersectSphere(f, F32x4_create4(x, y, z, radius));
}

//Bit i of a set of 32 bit words, for one sample of a seeded sequence

//Outcomes of the seeded sequences below, one bit per sample, pinned so a change in any of them is seen sample by sample
static const U32 Test_frustumPointsPinned[64] = {
	0x80C21002, 0x00108400, 0x00040120, 0x60010010,
	0x08800000, 0x02000011, 0x40281000, 0x00001005,
	0x00402200, 0x00041004, 0x01425001, 0x04000002,
	0x01002044, 0x80101400, 0x00000000, 0x00000000,
	0x20001141, 0x00000101, 0x68000000, 0x00880010,
	0x40200400, 0x00400400, 0x04008001, 0x00000000,
	0x00020006, 0x20000020, 0x04040800, 0x050A2040,
	0x00000100, 0x0008002C, 0x02008020, 0x000801E0,
	0x00040088, 0x12042000, 0x05000000, 0x60001820,
	0x00000804, 0x0080C000, 0x00640000, 0x42020180,
	0x08000010, 0x01040C01, 0x08000000, 0x00081201,
	0x02000100, 0x08000A04, 0x10010000, 0x00000040,
	0x00000004, 0x00004000, 0x00000801, 0x01020100,
	0x00000240, 0x02008000, 0x10008000, 0x1810020A,
	0x00000001, 0x04801200, 0x80801040, 0x2004008A,
	0x80029016, 0x00060000, 0x06094200, 0x00020004
};

static const U32 Test_frustumBoxesPinned[128] = {
	0x0814D101, 0x3CF54480, 0x20063186, 0x034ABE4E,
	0x02A21766, 0x5960105C, 0xD0AEC961, 0x885B4E80,
	0x07385703, 0x2A821B70, 0x68410A2D, 0x2A140A47,
	0x54584074, 0x6861E3A9, 0xA0BD5213, 0x00068484,
	0xFDCF4546, 0x80140993, 0x81388104, 0x3330D501,
	0x600E1A02, 0x7B14CA84, 0x9086D8C5, 0x348EF6B9,
	0x08402200, 0xA0B242F6, 0x8704089E, 0x4A0B6B81,
	0x851C0AB1, 0x20553B84, 0x85B705CE, 0xA8B428B2,
	0x46540C19, 0xA600E521, 0x030E2E25, 0x24C01720,
	0x40C25008, 0x52568028, 0x55169801, 0x5A0D4000,
	0x99B5A29C, 0xC6603255, 0x2218121C, 0x51C04E91,
	0x29840D1B, 0xC2171015, 0x09086846, 0x8156208B,
	0x33140221, 0x38488EA0, 0x38AEA485, 0x7C208014,
	0x4198301E, 0x08358884, 0x6DA0E200, 0x05D809A0,
	0x800925AF, 0x17300D98, 0x6690A807, 0x50510E86,
	0x036A5460, 0xAA031889, 0x0004A04E, 0x9F6F0A64,
	0x0B9480C6, 0x14040F58, 0x50460E84, 0x208BC680,
	0x360700C5, 0x4E90ABF9, 0x49180006, 0xAE60282A,
	0x454E7136, 0x4AB837E9, 0x2E671458, 0xB59D2230,
	0x88D83009, 0x2C524CF1, 0x08269082, 0x60B00C84,
	0xD942C2A8, 0x1E646D08, 0x4B804249, 0x87641B08,
	0x5D035D58, 0xD6066800, 0x7059CEDE, 0x0072CB40,
	0xBBAC323C, 0x14288558, 0x5B3208AC, 0x531C2020,
	0x46C18329, 0x2D00A48E, 0x435CDA13, 0x4AE0221E,
	0x1B118D0C, 0x33271913, 0x6246A6B0, 0x239A252C,
	0x6B460904, 0x058AC010, 0xC886646F, 0x8025DB2B,
	0xA1260241, 0x4B2924E4, 0x3F008058, 0x02C3A0E3,
	0x410E4033, 0x8C190645, 0x1536B002, 0x09D21FB0,
	0x188D4486, 0x80434643, 0x0424260C, 0x000D8496,
	0xD1624976, 0x803A04AA, 0x08328424, 0x045BEC34,
	0x54959023, 0x32015400, 0x89008500, 0x5D0C28A6,
	0x21341412, 0x22027524, 0x0288AA80, 0x01D21889
};

static const U32 Test_frustumSpheresPinned[128] = {
	0x0814D501, 0x3EFD4480, 0x60263186, 0x074EBE5E,
	0x02E21776, 0x5B62105E, 0xD1AEC961, 0x887B6E90,
	0x27395703, 0x3E821B71, 0xE8490A2D, 0x3A141B47,
	0x54584074, 0x6C63E3A9, 0xF1BD5213, 0x50068784,
	0xFFCF5546, 0xA0562993, 0x83388304, 0x3330D501,
	0x610E1A02, 0x7B14CEA6, 0x92AEDAC7, 0x348EF6F9,
	0x18482A00, 0xA0B242F6, 0xE744599E, 0x4B0B6B81,
	0x851C0AB1, 0xA05D3F94, 0x8DB705CE, 0xA8B428B2,
	0x5E540C19, 0xA600E521, 0x430E2E25, 0x24C01722,
	0x7CC2F888, 0xDA5E8028, 0x55569803, 0xDA8D4080,
	0x9BB5B29C, 0xC6607A55, 0x2218123C, 0x59D04EB1,
	0xA9A40D1B, 0xC3971215, 0x092868C7, 0xA9D6329B,
	0x333447A5, 0x38498EA0, 0x38BEA69D, 0x7C609515,
	0x4598B01E, 0x08B5A884, 0x6DA2E200, 0x85D809A0,
	0x860935AF, 0x17B00D9E, 0x6690A807, 0x50510E86,
	0x236A5660, 0xAA83188D, 0x0214B86E, 0xBF6F0A66,
	0x0B9484CE, 0x14444F58, 0x504E0E86, 0x208BC690,
	0xBE0700C5, 0x4E90BBF9, 0x49584086, 0xBE602C2B,
	0x754E733E, 0xCAB877ED, 0x2E671658, 0xF79D22B0,
	0x98D8308D, 0x6D564CF1, 0x88269082, 0x60B02F84,
	0xD942C6B8, 0x1E766D0A, 0x4B884249, 0x8764DB49,
	0x5D075D58, 0xD6066802, 0x7059CEDE, 0x007EDF42,
	0xFBAC723D, 0x9429A558, 0x5B328AAF, 0x531C2020,
	0x56D18329, 0x2D00A4AE, 0x437CDA13, 0x4AE0E21E,
	0x1B158D0C, 0x73275913, 0x6246E6B0, 0x239A252E,
	0x6B560D06, 0x058AC010, 0xC886666F, 0x8125DB2F,
	0xA1360241, 0x4B2924E5, 0x3F4082DA, 0x4EC3A0EB,
	0x410E54F3, 0x8C196647, 0x3D76B002, 0x09D25FB0,
	0x188DC486, 0x80C3466F, 0x0434260C, 0x000D8DB6,
	0xD16249FF, 0xC03A06AA, 0x0CB2862C, 0x045BEC34,
	0x54959023, 0x72015400, 0x8980C500, 0x5F0C28E6,
	0x25345412, 0x66027567, 0x2AB8AA80, 0x01D618A9
};

static void Test_bitSet(U32 *bits, U32 i, Bool value) {
	if(value)
		bits[i >> 5] |= (U32) 1 << (i & 31);
}

void Test_frustum(Test *test) {

	Test_setModule(test, "frustum");

	//========================= frustum planes =========================

	{
		const F32 nearPlane = 0.1f, farPlane = 100, r = 0.70710678f;
		const F32x4x4 proj = F32x4x4_perspective(F32_PI / 2, 1, nearPlane, farPlane);
		const FrustumF32 f = F32x4x4_frustumPlanes(proj);

		const F32x4 expected[6] = {
			F32x4_create4(r, 0, r, 0), F32x4_create4(-r, 0, r, 0), F32x4_create4(0, r, r, 0), F32x4_create4(0, -r, r, 0),
			F32x4_create4(0, 0, 1, -nearPlane), F32x4_create4(0, 0, -1, farPlane)
		};

		Bool planes = true, unit = true;

		for(U8 i = 0; i < 6; ++i) {
			planes &= F32x4_eqApproxAdv4(f.planes[i], expected[i], 1e-5f, 1e-5f);
			unit &= F32_abs(F32x4_len3(f.planes[i]) - 1) < 1e-6f;
		}

		Test_assert(test, "frustum planes of a perspective", planes);
		Test_assert(test, "frustum planes normals are unit length", unit);

		const F32x4 points[7] = {
			F32x4_create4(0, 0, 10, 1), F32x4_create4(-11, 0, 10, 1), F32x4_create4(11, 0, 10, 1), F32x4_create4(0, -11, 10, 1),
			F32x4_create4(0, 11, 10, 1), F32x4_create4(0, 0, 0.05f, 1), F32x4_create4(0, 0, 101, 1)
		};

		U8 refusedBy[7] = { 0 };

		for(U8 i = 0; i < 7; ++i)
			for(U8 j = 0; j < 6; ++j)
				if(F32x4_dot4(f.planes[j], points[i]) < 0)
					refusedBy[i] |= (U8) (1 << j);

		//The point ahead is refused by none; the others by their own plane, in the order left, right, bottom, top, near, far.
		Test_assert(test, "frustum planes inside is the positive side", (
			refusedBy[0] == 0 && refusedBy[1] == 1 && refusedBy[2] == 2 && refusedBy[3] == 4 && refusedBy[4] == 8 &&
			refusedBy[5] == 16 && refusedBy[6] == 32
		));
	}

	//An infinite far plane has no normal; it holds every point and the other five are the finite ones.

	{
		const F32 nearPlane = 0.1f;
		const FrustumF32 f = F32x4x4_frustumPlanes(F32x4x4_perspective(F32_PI / 2, 1, nearPlane, 100));
		const F32 infinity = F32_fromU32Bits(0x7F800000);
		const FrustumF32 inf = F32x4x4_frustumPlanes(F32x4x4_perspective(F32_PI / 2, 1, nearPlane, infinity));

		Test_assert(test, "frustum planes infinite far plane holds every point", F32x4_eqExact4(
			inf.planes[5], F32x4_create4(0, 0, 0, 1)
		));

		Bool same = true;

		for(U8 i = 0; i < 5; ++i)
			same &= F32x4_eqApproxAdv4(inf.planes[i], f.planes[i], 1e-5f, 1e-5f);

		Test_assert(test, "frustum planes infinite perspective keeps its other planes", same);
	}

	{
		const FrustumF32 f = F32x4x4_frustumPlanes(F32x4x4_ortho(-2, 2, -1, 1, 0.5f, 10));

		const F32x4 expected[6] = {
			F32x4_create4(1, 0, 0, 2), F32x4_create4(-1, 0, 0, 2), F32x4_create4(0, 1, 0, 1), F32x4_create4(0, -1, 0, 1),
			F32x4_create4(0, 0, 1, -0.5f), F32x4_create4(0, 0, -1, 10)
		};

		Bool planes = true;

		for(U8 i = 0; i < 6; ++i)
			planes &= F32x4_eqApproxAdv4(f.planes[i], expected[i], 1e-5f, 1e-5f);

		Test_assert(test, "frustum planes of an orthographic", planes);
	}

	//In a view projection the planes are in world space: a camera at z = -10 looking at +Z has its near plane at z = -9.9.

	{
		const F32x4x4 view = F32x4x4_lookAt(F32x4_create3(0, 0, -10), F32x4_zero(), F32x4_create3(0, 1, 0));
		const FrustumF32 f = F32x4x4_frustumPlanes(F32x4x4_mul(view, F32x4x4_perspective(F32_PI / 2, 1, 0.1f, 100)));

		Test_assert(test, "frustum planes of a view projection are in world space", (
			F32x4_eqApproxAdv4(f.planes[4], F32x4_create4(0, 0, 1, 9.9f), 1e-5f, 1e-5f) &&
			F32x4_eqApproxAdv4(f.planes[5], F32x4_create4(0, 0, -1, 90), 1e-5f, 1e-5f)
		));
	}

	//A point is inside every plane exactly when its clip position is in the clip volume, for a view projection that rotates.
	//Points within 1e-3 of a plane are left out, as they are decided by rounding.

	{
		const F32x4x4 view = F32x4x4_view(F32x4_create3(2, -3, 4), F32x4_create3(0.3f, 0.7f, -0.4f));
		const F32x4x4 viewProj = F32x4x4_mul(view, F32x4x4_perspective(1.2f, 1.6f, 0.5f, 40));
		const FrustumF32 f = F32x4x4_frustumPlanes(viewProj);

		U32 state = 99;
		Bool agrees = true;

		//Bit i: sample i is inside every plane. Pinned below, so the outcome of the seed is checked sample by sample.
		U32 inside[64] = { 0 };

		for(U32 i = 0; i < 2048; ++i) {

			const F32 x = Random_nextSignedFloat(&state) * 40;
			const F32 y = Random_nextSignedFloat(&state) * 40;
			const F32 z = Random_nextSignedFloat(&state) * 40;
			const F32x4 p = F32x4_create4(x, y, z, 1);
			const F32x4 clip = F32x4x4_transform(viewProj, p);
			const F32 w = F32x4_w(clip);

			Bool in = true, close = false;

			for(U8 j = 0; j < 6; ++j) {
				const F32 dist = F32x4_dot4(f.planes[j], p);
				in &= dist >= 0;
				close |= F32_abs(dist) < 1e-3f;
			}

			Test_bitSet(inside, i, in);

			if(close)
				continue;

			const Bool clipInside =
				F32_abs(F32x4_x(clip)) <= w && F32_abs(F32x4_y(clip)) <= w && F32x4_z(clip) >= 0 && F32x4_z(clip) <= w;

			agrees &= in == clipInside;
		}

		Test_assert(test, "frustum planes agree with the clip volume on random points", agrees);
		Test_assert(test, "frustum planes random points match the pinned outcome", Buffer_eq(
			Buffer_createRefConst(inside, sizeof(inside)),
			Buffer_createRefConst(Test_frustumPointsPinned, sizeof(Test_frustumPointsPinned))
		));
	}

	//A plane without a normal keeps the sign of its offset, as a constant: zero holds everything, a negative offset refuses
	// every point. Each bit below is one plane (or one probe shape), so a failure shows which one differs.

	{
		const FrustumF32 none = F32x4x4_frustumPlanes(F32x4x4_zero());
		F32x4x4 negative = F32x4x4_zero();
		F32x4x4_set(&negative, 3, 3, -2);
		const FrustumF32 refuse = F32x4x4_frustumPlanes(negative);

		const F32x4 zeroPlane = F32x4_zero(), refusePlane = F32x4_create4(0, 0, 0, -1);

		U8 noneZero = 0, refuseZero = 0, refuseNegative = 0;

		for (U8 j = 0; j < 6; ++j) {
			noneZero |= (U8) (F32x4_eqExact4(none.planes[j], zeroPlane) << j);
			refuseZero |= (U8) (F32x4_eqExact4(refuse.planes[j], zeroPlane) << j);
			refuseNegative |= (U8) (F32x4_eqExact4(refuse.planes[j], refusePlane) << j);
		}

		Test_assert(test, "zero matrix planes are all zero", noneZero == 0x3F);
		Test_assert(test, "negative offset planes are the refusing constant", refuseNegative == 0x1F);
		Test_assert(test, "negative offset plane without a normal is zero", refuseZero == 0x20);

		//Probes: bit 0 a box, bit 1 a sphere of radius 0, bit 2 a sphere of radius 2. The box's w is ignored and a sphere's w
		// is its radius, so a radius 2 sphere is accepted by the refusing plane: that plane's -1 plus the radius is 1.

		const F32x4 boxMin = F32x4_create4(-1, -1, -1, 0), boxMax = F32x4_create4(1, 1, 1, 0);
		const F32x4 sphere0 = F32x4_create4(0, 0, 0, 0), sphere2 = F32x4_create4(0, 0, 0, 2);

		U8 noneAccepts = 0, refuseAccepts = 0;

		if (FrustumF32_intersectAABB(none, boxMin, boxMax))
			noneAccepts |= 1;

		if (FrustumF32_intersectSphere(none, sphere0))
			noneAccepts |= 2;

		if (FrustumF32_intersectSphere(none, sphere2))
			noneAccepts |= 4;

		if (FrustumF32_intersectAABB(refuse, boxMin, boxMax))
			refuseAccepts |= 1;

		if (FrustumF32_intersectSphere(refuse, sphere0))
			refuseAccepts |= 2;

		if (FrustumF32_intersectSphere(refuse, sphere2))
			refuseAccepts |= 4;

		Test_assert(test, "zero matrix frustum accepts every probe", noneAccepts == 7);
		Test_assert(test, "negative offset frustum refuses the box and the radius 0 sphere", (refuseAccepts & 3) == 0);
		Test_assert(test, "negative offset frustum accepts the radius 2 sphere", refuseAccepts == 4);
	}

	const FrustumF32 f = F32x4x4_frustumPlanes(F32x4x4_perspective(F32_PI / 2, 1, 0.1f, 100));
	const FrustumF32 inf = F32x4x4_frustumPlanes(F32x4x4_perspective(F32_PI / 2, 1, 0.1f, F32_fromU32Bits(0x7F800000)));

	//The w lanes are not 0 or 1.

	Test_assert(test, "frustum box inside", Test_frustumBox(f, -1, -1, 5, 1, 1, 6));
	Test_assert(test, "frustum box left of it", !Test_frustumBox(f, -20, -1, 5, -10, 1, 6));
	Test_assert(test, "frustum box right of it", !Test_frustumBox(f, 10, -1, 5, 20, 1, 6));
	Test_assert(test, "frustum box below it", !Test_frustumBox(f, -1, -20, 5, 1, -10, 6));
	Test_assert(test, "frustum box above it", !Test_frustumBox(f, -1, 10, 5, 1, 20, 6));
	Test_assert(test, "frustum box behind it", !Test_frustumBox(f, -1, -1, -6, 1, 1, -5));
	Test_assert(
		test, "frustum box in front of the near plane", !Test_frustumBox(f, -0.01f, -0.01f, 0.01f, 0.01f, 0.01f, 0.09f)
	);

	Test_assert(test, "frustum box past the far plane", !Test_frustumBox(f, -1, -1, 150, 1, 1, 160));
	Test_assert(test, "frustum box straddling the right plane", Test_frustumBox(f, 0, -1, 5, 10, 1, 6));
	Test_assert(test, "frustum box straddling the left plane", Test_frustumBox(f, -10, -1, 5, 0, 1, 6));
	Test_assert(test, "frustum box straddling the top plane", Test_frustumBox(f, -1, 0, 5, 1, 10, 6));
	Test_assert(test, "frustum box straddling the bottom plane", Test_frustumBox(f, -1, -10, 5, 1, 0, 6));
	Test_assert(test, "frustum box straddling the near plane", Test_frustumBox(f, -1, -1, -1, 1, 1, 1));
	Test_assert(test, "frustum box straddling the far plane", Test_frustumBox(f, -1, -1, 99, 1, 1, 101));
	Test_assert(test, "frustum box just inside the far plane", Test_frustumBox(f, -1, -1, 99.99f, 1, 1, 101));
	Test_assert(test, "frustum box just past the far plane", !Test_frustumBox(f, -1, -1, 100.01f, 1, 1, 101));
	Test_assert(test, "frustum box around the frustum", Test_frustumBox(f, -1000, -1000, -1000, 1000, 1000, 1000));

	Test_assert(test, "frustum sphere inside", Test_frustumSphere(f, 0, 0, 10, 1));
	Test_assert(test, "frustum sphere left of it", !Test_frustumSphere(f, -20, 0, 5, 1));
	Test_assert(test, "frustum sphere behind it", !Test_frustumSphere(f, 0, 0, -10, 1));
	Test_assert(test, "frustum sphere past the far plane", !Test_frustumSphere(f, 0, 0, 101.5f, 1));
	Test_assert(test, "frustum sphere straddling the left plane", Test_frustumSphere(f, -5.5f, 0, 5, 1));
	Test_assert(test, "frustum sphere just outside the left plane", !Test_frustumSphere(f, -7, 0, 5, 1));
	Test_assert(test, "frustum sphere straddling the near plane", Test_frustumSphere(f, 0, 0, 0.1f, 0.5f));
	Test_assert(test, "frustum sphere straddling the far plane", Test_frustumSphere(f, 0, 0, 100.5f, 1));

	//An infinite far plane holds everything the finite one refused.

	Test_assert(test, "frustum infinite box past the far plane", Test_frustumBox(inf, -1, -1, 150, 1, 1, 160));
	Test_assert(test, "frustum infinite sphere far away", Test_frustumSphere(inf, 0, 0, 1e6f, 1));
	Test_assert(test, "frustum infinite still refuses behind", !Test_frustumBox(inf, -1, -1, -6, 1, 1, -5));
	Test_assert(test, "frustum infinite still refuses to the side", !Test_frustumBox(inf, -3e6f, -1, 1e6f, -2e6f, 1, 1.5e6f));

	//The planes are in the space of the matrix: a camera at z = -10 sees the origin, and not what is behind it.

	const F32x4x4 camera = F32x4x4_lookAt(F32x4_create3(0, 0, -10), F32x4_zero(), F32x4_create3(0, 1, 0));
	const FrustumF32 world = F32x4x4_frustumPlanes(F32x4x4_mul(camera, F32x4x4_perspective(F32_PI / 2, 1, 0.1f, 100)));

	Test_assert(test, "frustum world box around the origin", Test_frustumBox(world, -1, -1, -1, 1, 1, 1));
	Test_assert(test, "frustum world box behind the camera", !Test_frustumBox(world, -1, -1, -21, 1, 1, -11));

	const FrustumF32 all = F32x4x4_frustumPlanes(F32x4x4_zero());
	F32x4x4 negative = F32x4x4_zero();
	F32x4x4_set(&negative, 3, 3, -2);
	const FrustumF32 nothing = F32x4x4_frustumPlanes(negative);

	Test_assert(test, "frustum without normals holds a box", Test_frustumBox(all, 1e6f, 1e6f, 1e6f, 2e6f, 2e6f, 2e6f));
	Test_assert(test, "frustum negative offset holds no box", !Test_frustumBox(nothing, -1, -1, -1, 1, 1, 1));
	Test_assert(test, "frustum negative offset holds no sphere", !Test_frustumSphere(nothing, 0, 0, 0, 0.5f));

	//Random boxes against their corners: a box with a corner inside the frustum must pass, and so must a sphere around the box.

	U32 seed = Random_seed(0x4321, 0x8765);

	//Bit i: the box of sample i passes, and bit i of the second set: the sphere around it does. Both are pinned below.
	U32 boxes[128] = { 0 }, spheres[128] = { 0 };
	Bool sound = true, spheresSound = true;

	for(U32 i = 0; i < 4096; ++i) {

		F32 c[6];

		for(U32 j = 0; j < 6; ++j)
			c[j] = Random_nextFloat(&seed) * 60 - 20;

		const F32 h[3] = { Random_nextFloat(&seed) * 4, Random_nextFloat(&seed) * 4, Random_nextFloat(&seed) * 4 };
		const F32x4 lo = F32x4_create3(c[0] - h[0], c[1] - h[1], c[2] - h[2]);
		const F32x4 hi = F32x4_create3(c[0] + h[0], c[1] + h[1], c[2] + h[2]);
		const Bool pass = FrustumF32_intersectAABB(f, lo, hi);
		const Bool sphere = Test_frustumSphere(f, c[0], c[1], c[2], h[0] + h[1] + h[2]);

		Bool cornerInside = false;

		for(U8 corner = 0; corner < 8; ++corner) {

			const F32x4 p = F32x4_create4(
				F32x4_x(corner & 1 ? hi : lo), F32x4_y(corner & 2 ? hi : lo), F32x4_z(corner & 4 ? hi : lo), 1
			);

			Bool inside = true;

			for(U8 j = 0; j < 6; ++j)
				inside &= F32x4_dot4(f.planes[j], p) >= 0;

			cornerInside |= inside;
		}

		Test_bitSet(boxes, i, pass);
		Test_bitSet(spheres, i, sphere);
		sound &= !cornerInside || pass;
		spheresSound &= !cornerInside || sphere;
	}

	Test_assert(test, "frustum random boxes never miss a corner inside", sound);
	Test_assert(test, "frustum random spheres around a box never miss a corner inside", spheresSound);
	Test_assert(test, "frustum random boxes match the pinned outcome", Buffer_eq(
		Buffer_createRefConst(boxes, sizeof(boxes)),
		Buffer_createRefConst(Test_frustumBoxesPinned, sizeof(Test_frustumBoxesPinned))
	));

	Test_assert(test, "frustum random spheres match the pinned outcome", Buffer_eq(
		Buffer_createRefConst(spheres, sizeof(spheres)),
		Buffer_createRefConst(Test_frustumSpheresPinned, sizeof(Test_frustumSpheresPinned))
	));
}
