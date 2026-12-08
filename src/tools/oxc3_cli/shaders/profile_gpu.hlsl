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

//tools/oxc3_cli/shaders/profile_gpu.hlsl
//
//The FMA, fixed point and software ray triangle kernels of `OxC3 profile gpu_*`, a TYPE row per type they run in.
//Every entry declares the extensions of the whole file, so it compiles once.

#include "profile_gpu_common.hlsli"
#include "@intersect.hlsli"

[[oxc::extension("16BitTypes", "F64", "I64")]]
[[oxc::uniforms(U32 TYPE = 0)]]
[[oxc::uniforms(U32 TYPE = 1)]]
[[oxc::uniforms(U32 TYPE = 2)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void fmaChains(U32 i : SV_DispatchThreadID) {

	#ifdef $$TYPE

		if($$TYPE == PROFILE_TYPE_16) {

			const F16x2 base = (F16x2) (F32x2((F32) i, (F32) (i + 1)) * 1e-3);
			const F16x2 sum = profileFma<F16x2>(base, (F16x2) 1e-3, (F16x2) _push.mul, (F16x2) _push.add);

			if(sum.x == (F16) -1)
				profileOutput.Store<F32>(0, (F32) sum.y);
		}

		else if($$TYPE == PROFILE_TYPE_F64) {

			const F64 sum = profileFma<F64>((F64) ((F32) i * 1e-9), 1e-9, _push.mul, _push.add);

			if(sum == -1)
				profileOutput.Store<F32>(0, (F32) sum);
		}

		else {

			const F32 sum = profileFma<F32>((F32) i * 1e-9, 1e-9, _push.mul, _push.add);

			if(sum == -1)
				profileOutput.Store<F32>(0, sum);
		}

	#endif
}

//The fixed point rows run one loop, in the form T each converts the positions to.

template<typename T>
void profileCameraRelative(T camera, T step, T object) {

	F32x3 sum = 0.xxx;

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {
		camera = fixedPointAdd(camera, step);
		sum += fixedPointToFloat(fixedPointSub(object, camera));
	}

	profileStore(sum);
}

[[oxc::extension("16BitTypes", "F64", "I64")]]
[[oxc::uniforms(U32 TYPE = 0)]]
[[oxc::uniforms(U32 TYPE = 2)]]
[[oxc::uniforms(U32 TYPE = 3)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void fixedPoint(U32 i : SV_DispatchThreadID) {

	#ifdef $$TYPE

		if($$TYPE == PROFILE_TYPE_F64)
			profileCameraRelative(
				fixedPointToDouble(profileCamera()),
				fixedPointToDouble(profileCameraStep()),
				fixedPointToDouble(profileObject(i))
			);

		else if($$TYPE == PROFILE_TYPE_I64)
			profileCameraRelative(
				fixedPointUnpack(profileCamera()), fixedPointUnpack(profileCameraStep()), fixedPointUnpack(profileObject(i))
			);

		else profileCameraRelative(profileCamera(), profileCameraStep(), profileObject(i));

	#endif
}

//Four triangles per loop step, each with its own closest hit, so the tests overlap instead of waiting on one another.
//Every triangle moves each step, so the part of the test that depends only on the ray and the edges stays in the loop,
// as it would in a traversal.

#define PROFILE_TRIANGLES 4

[[oxc::extension("16BitTypes", "F64", "I64")]]
[[oxc::uniforms(U32 TYPE = 0)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void rayTriangle(U32 i : SV_DispatchThreadID) {

	const F32x3 origin = F32x3((F32) (i & 1023), (F32) (i >> 10), -16) * (1 / 1024.f);
	const F32x3 dir = normalize(F32x3((F32) (i & 7) * 1e-3, 2e-3, 1));
	const F32x3 move = F32x3(_push.mul, _push.add, _push.mul) * 1e-3;

	F32x3 v0[PROFILE_TRIANGLES], e1[PROFILE_TRIANGLES], e2[PROFILE_TRIANGLES];
	F32 closest[PROFILE_TRIANGLES];

	[unroll]
	for(U32 k = 0; k < PROFILE_TRIANGLES; ++k) {
		v0[k] = F32x3(-1, -1, 1 + k);
		e1[k] = F32x3(2, 0, 0.25 * k);
		e2[k] = F32x3(0, 2, 0.125 * k);
		closest[k] = 1e30;
	}

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		[unroll]
		for(U32 k = 0; k < PROFILE_TRIANGLES; ++k) {

			v0[k] += move;
			e1[k] += move.zxy;
			e2[k] -= move.yzx;

			RayTriangleHit hit;
			const Bool isHit = intersectRayTriangleEdges(origin, dir, v0[k], e1[k], e2[k], 0, closest[k], hit);
			closest[k] = isHit ? hit.t : closest[k];
		}
	}

	F32 nearest = closest[0];

	[unroll]
	for(U32 k = 1; k < PROFILE_TRIANGLES; ++k)
		nearest = min(nearest, closest[k]);

	if(nearest == -1)
		profileOutput.Store<F32>(0, nearest);
}
