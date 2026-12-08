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

//types/math/test/test_types_math_camera.c

#include "test_types_math_shared.h"
#include "types/math/camera.h"
#include "types/math/frustum.h"

void Test_camera(Test *test) {

	Test_setModule(test, "camera");

	const F32x4x4 id = F32x4x4_identity();

	//========================= projections =========================

	//Left handed, reverse Z: near lands on depth 1, far on 0 after the divide.

	{
		const F32 nearPlane = 0.1f, farPlane = 100;
		const F32x4x4 proj = F32x4x4_perspective(F32_PI / 2, 16.f / 9, nearPlane, farPlane);

		const F32x4 atNear = F32x4x4_transformPoint(proj, F32x4_create4(0, 0, nearPlane, 1));
		const F32x4 atFar = F32x4x4_transformPoint(proj, F32x4_create4(0, 0, farPlane, 1));

		Test_assert(test, "camera perspective near maps to 1", F32_abs(
			F32x4_z(atNear) / F32x4_w(atNear) - 1
		) < 1e-4f);

		Test_assert(test, "camera perspective far maps to 0", F32_abs(
			F32x4_z(atFar) / F32x4_w(atFar)
		) < 1e-4f);

		Test_assert(test, "camera perspective w is view z", F32_abs(F32x4_w(atFar) - farPlane) < 1e-3f);

		Test_assert(test, "camera perspective applies aspect", F32x4x4_get(proj, 0, 0) < F32x4x4_get(proj, 1, 1));

		const F32x4x4 infinite = F32x4x4_perspective(F32_PI / 2, 1, nearPlane, F32_fromU32Bits(0x7F800000));
		const F32x4 infiniteNear = F32x4x4_transformPoint(infinite, F32x4_create4(0, 0, nearPlane, 1));
		const F32x4 distant = F32x4x4_transformPoint(infinite, F32x4_create4(0, 0, 1e10f, 1));

		Test_assert(
			test, "camera infinite perspective near maps to one",
			F32_abs(F32x4_z(infiniteNear) / F32x4_w(infiniteNear) - 1) < 1e-5f
		);

		Test_assert(
			test, "camera infinite perspective distant depth",
			F32_abs(F32x4_z(distant) / F32x4_w(distant) - nearPlane / 1e10f) < 1e-15f
		);
	}

	{
		const F32x4x4 ortho = F32x4x4_ortho(-2, 2, -1, 1, 0, 10);

		Test_assert(test, "camera ortho near maps to 1", F32_abs(
			F32x4_z(F32x4x4_transformPoint(ortho, F32x4_create4(0, 0, 0, 1))) - 1
		) < 1e-5f);

		Test_assert(test, "camera ortho far maps to 0", F32_abs(
			F32x4_z(F32x4x4_transformPoint(ortho, F32x4_create4(0, 0, 10, 1)))
		) < 1e-5f);

		Test_assert(test, "camera ortho right maps to 1", F32_abs(
			F32x4_x(F32x4x4_transformPoint(ortho, F32x4_create4(2, 0, 0, 1))) - 1
		) < 1e-5f);

		Test_assert(test, "camera ortho top maps to 1", F32_abs(
			F32x4_y(F32x4x4_transformPoint(ortho, F32x4_create4(0, 1, 0, 1))) - 1
		) < 1e-5f);

		Test_assert(test, "camera ortho keeps w", F32x4_w(
			F32x4x4_transformPoint(ortho, F32x4_create4(1, 1, 5, 1))
		) == 1);

		Test_assert(test, "camera orthoSize matches centered ortho", F32x4x4_eqApprox(
			F32x4x4_orthoSize(4, 2, 0, 10), ortho
		));
	}

	//========================= jitter =========================

	//The image moves by the offset in NDC and nothing else: z and w are exact, so the depth test holds.

	{
		const F32x4x4 projections[3] = {
			F32x4x4_perspective(1.1f, 1.7f, 0.1f, 100),
			F32x4x4_perspective(1.1f, 1.7f, 0.1f, F32_fromU32Bits(0x7F800000)),
			F32x4x4_ortho(-4, 4, -2, 2, 0.5f, 20)
		};

		const F32x4 probe = F32x4_create4(1.5f, -0.75f, 7, 1);

		Bool moved = true, depthKept = true, identity = true, pixels = true;

		for(U8 i = 0; i < 3; ++i) {

			const F32x4 base = F32x4x4_transform(projections[i], probe);
			const F32x4 jittered = F32x4x4_transform(F32x4x4_jitter(projections[i], 0.25f, -0.5f), probe);
			const F32 w = F32x4_w(base);

			moved &= F32_abs(F32x4_x(jittered) / w - F32x4_x(base) / w - 0.25f) < 1e-5f;
			moved &= F32_abs(F32x4_y(jittered) / w - F32x4_y(base) / w + 0.5f) < 1e-5f;
			depthKept &= F32x4_z(jittered) == F32x4_z(base) && F32x4_w(jittered) == w;
			identity &= F32x4x4_eq(F32x4x4_jitter(projections[i], 0, 0), projections[i]);

			//NDC spans 2, so a pixel is 2 / size.
			const F32x4 inPixels = F32x4x4_transform(F32x4x4_jitterPixels(projections[i], 1.5f, -0.5f, 1920, 1080), probe);

			pixels &= F32_abs((F32x4_x(inPixels) / w - F32x4_x(base) / w) * 1920 / 2 - 1.5f) < 1e-3f;
			pixels &= F32_abs((F32x4_y(inPixels) / w - F32x4_y(base) / w) * 1080 / 2 + 0.5f) < 1e-3f;
		}

		Test_assert(test, "camera jitter moves the projected point by the NDC offset", moved);
		Test_assert(test, "camera jitter keeps z and w", depthKept);
		Test_assert(test, "camera jitter by zero is the same matrix", identity);
		Test_assert(test, "camera jitterPixels moves the projected point by the pixels", pixels);

		const F32x4x4 view = F32x4x4_view(F32x4_create3(2, -3, 4), F32x4_create3(0.3f, 0.7f, -0.4f));

		Test_assert(test, "camera jitter composes with the view", F32x4x4_eqApproxAdv(
			F32x4x4_jitter(F32x4x4_mul(view, projections[0]), 0.1f, 0.2f),
			F32x4x4_mul(view, F32x4x4_jitter(projections[0], 0.1f, 0.2f)), 1e-5f, 1e-5f
		));

		//A point at NDC x = -1.1 is outside the plain left plane and inside the one jittered right by 0.25.

		const F32x4 left = F32x4_create4(-1.1f * 10 / F32x4x4_get(projections[0], 0, 0), 0, 10, 1);
		const FrustumF32 plain = F32x4x4_frustumPlanes(projections[0]);
		const FrustumF32 shifted = F32x4x4_frustumPlanes(F32x4x4_jitter(projections[0], 0.25f, 0));

		Test_assert(test, "camera jitter shifts the frustum with the image", (
			F32x4_dot4(plain.planes[0], left) < 0 &&
			F32x4_dot4(shifted.planes[0], left) > 0
		));
	}

	//========================= lookAt =========================

	{
		const F32x4 eye = F32x4_create4(0, 0, -5, 1);
		const F32x4 center = F32x4_create4(0, 0, 0, 1);
		const F32x4 up = F32x4_create4(0, 1, 0, 0);

		const F32x4x4 view = F32x4x4_lookAt(eye, center, up);

		Test_assert(test, "camera lookAt puts eye at origin", F32x4_eqApproxAdv4(
			F32x4_trunc3(F32x4x4_transformPoint(view, eye)), F32x4_zero(), 1e-3f, 1e-4f
		));

		const F32x4 target = F32x4x4_transformPoint(view, center);
		Test_assert(test, "camera lookAt looks down +Z", F32x4_z(target) > 0);
		Test_assert(test, "camera lookAt target is centered", (
			F32_abs(F32x4_x(target)) < 1e-3f && F32_abs(F32x4_y(target)) < 1e-3f
		));

		const F32x4 a = F32x4_create4(1, 2, 3, 1), b = F32x4_create4(-4, 0, 2, 1);
		const F32 before = F32x4_len3(F32x4_sub(a, b));
		const F32 after = F32x4_len3(F32x4_sub(
			F32x4x4_transformPoint(view, a), F32x4x4_transformPoint(view, b)
		));

		Test_assert(test, "camera lookAt preserves distance", F32_abs(before - after) < 1e-3f);

		Test_assert(test, "camera lookDir agrees with lookAt", F32x4x4_eqApproxAdv(
			F32x4x4_lookDir(eye, F32x4_sub(center, eye), up), view, 1e-4f, 1e-5f
		));

		const F32x4 directions[] = { F32x4_create3(0, 1, 0), F32x4_create3(0, -1, 0), F32x4_create3(1, 2, 3) };

		for(U8 i = 0; i < sizeof(directions) / sizeof(directions[0]); ++i) {

			const F32x4 direction = directions[i];
			const F32x4x4 parallel = F32x4x4_lookDir(eye, direction, direction);
			const F32x4 local = F32x4x4_transformDirection(parallel, direction);

			Test_assert(
				test, "camera parallel up preserves forward", F32_abs(F32x4_x(local)) < 1e-5f &&
				F32_abs(F32x4_y(local)) < 1e-5f && F32_abs(F32x4_z(local) - F32x4_len3(direction)) < 1e-5f
			);

			Test_assert(
				test, "camera parallel up preserves lengths",
				F32_abs(
					F32x4_len3(F32x4x4_transformDirection(parallel, F32x4_create3(1, 2, 3))) -
					F32x4_len3(F32x4_create3(1, 2, 3))
				) < 1e-5f
			);
		}

		Test_assert(test, "camera zero direction and up use the default basis", F32x4x4_eqApprox(
			F32x4x4_lookDir(F32x4_zero(), F32x4_zero(), F32x4_zero()), id
		));
	}

	//========================= construct =========================

	{
		const F32x4x4 basis = F32x4x4_construct(
			F32x4_create3(0, 1, 0), F32x4_create3(0, 0, 1), F32x4_create3(1, 0, 0), F32x4_create3(1, 2, 3)
		);

		Test_assert(test, "camera construct x column", F32x4_eqExact4(F32x4x4_column(basis, 0), F32x4_create4(0, 1, 0, -2)));
		Test_assert(test, "camera construct y column", F32x4_eqExact4(F32x4x4_column(basis, 1), F32x4_create4(0, 0, 1, -3)));
		Test_assert(test, "camera construct z column", F32x4_eqExact4(F32x4x4_column(basis, 2), F32x4_create4(1, 0, 0, -1)));
		Test_assert(test, "camera construct w column", F32x4_eqExact4(F32x4x4_column(basis, 3), F32x4_create4(0, 0, 0, 1)));
	}

	//========================= view =========================

	{
		const F32x4 pos = F32x4_create4(3, -2, 7, 1);
		const F32x4 euler = F32x4_create4(0.2f, 0.4f, 0.6f, 0);

		const F32x4x4 view = F32x4x4_view(pos, euler);

		Test_assert(test, "camera view puts camera at origin", F32x4_eqApproxAdv4(
			F32x4_trunc3(F32x4x4_transformPoint(view, pos)), F32x4_zero(), 1e-3f, 1e-4f
		));
	}

	const F32x4x4 parallel = F32x4x4_lookDir(F32x4_zero(), F32x4_create3(0, 1, 0), F32x4_create3(0, 1, 0));

	Test_assert(test, "camera parallel camera up has a finite basis", F32_isValid(F32x4x4_determinant(parallel)));

	const F32x4x4 infinite = F32x4x4_perspective(F32_PI / 2, 1, 0.1f, F32_fromU32Bits(0x7F800000));
	const F32x4 clip = F32x4x4_transformPoint(infinite, F32x4_create3(0, 0, 0.1f));

	Test_assert(test, "infinite far plane has finite near depth", F32_abs(F32x4_z(clip) / F32x4_w(clip) - 1) < 1e-5f);
}
