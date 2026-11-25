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
//The FMA, fixed point and software ray triangle kernels of `OxC3 profile gpu_*`, one entry each.
//An entry needing an extension keeps the attribute on itself and its body behind the extension's define, so every
// entry is visible to every permutation.

#include "profile_gpu_common.hlsli"

[shader("compute")]
[numthreads(256, 1, 1)]
void fmaF32(U32 i : SV_DispatchThreadID) {

	const F32 sum = profileFma<F32>((F32) i * 1e-9, 1e-9, _push.mul, _push.add);

	if(sum == -1)
		setAtUniform<F32>(_push.output, 0, sum);
}

[[oxc::extension("16BitTypes")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void fmaF16(U32 i : SV_DispatchThreadID) {

	#ifdef __OXC_EXT_16BITTYPES

		const F16x2 base = (F16x2) (F32x2((F32) i, (F32) (i + 1)) * 1e-3);
		const F16x2 sum = profileFma<F16x2>(base, (F16x2) 1e-3, (F16x2) _push.mul, (F16x2) _push.add);

		if(sum.x == (F16) -1)
			setAtUniform<F32>(_push.output, 0, (F32) sum.y);

	#endif
}

[[oxc::extension("F64")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void fmaF64(U32 i : SV_DispatchThreadID) {

	#ifdef __OXC_EXT_F64

		const F64 sum = profileFma<F64>((F64) ((F32) i * 1e-9), 1e-9, _push.mul, _push.add);

		if(sum == -1)
			setAtUniform<F32>(_push.output, 0, (F32) sum);

	#endif
}

//The entries stay visible to every permutation, so they can be found; only their bodies need the extension.

[[oxc::extension("F64")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void fixedPointF64(U32 i : SV_DispatchThreadID) {

	#ifdef __OXC_EXT_F64

		F64x3 camera = profileToDouble(_push.camera), step = profileToDouble(_push.step);
		F64x3 object = profileToDouble(profileObject(i));
		F32x3 sum = 0.xxx;

		[loop]
		for(U32 j = 0; j < _push.iterations; ++j) {
			camera += step;
			sum += (F32x3) (object - camera);
		}

		profileStore(sum);

	#endif
}

[[oxc::extension("I64")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void fixedPointI64(U32 i : SV_DispatchThreadID) {

	#ifdef __OXC_EXT_I64

		U64x3 camera = fixedPointUnpack(_push.camera), step = fixedPointUnpack(_push.step);
		U64x3 object = fixedPointUnpack(profileObject(i));
		F32x3 sum = 0.xxx;

		[loop]
		for(U32 j = 0; j < _push.iterations; ++j) {
			camera = fixedPointAdd(camera, step);
			sum += fixedPointToFloat(fixedPointSub(object, camera));
		}

		profileStore(sum);

	#endif
}

[shader("compute")]
[numthreads(256, 1, 1)]
void fixedPointPacked(U32 i : SV_DispatchThreadID) {

	U32x4 camera = _push.camera;
	U32x4 object = profileObject(i);
	F32x3 sum = 0.xxx;

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {
		camera = fixedPointPackedAdd(camera, _push.step);
		sum += fixedPointPackedToFloat(fixedPointPackedSub(object, camera));
	}

	profileStore(sum);
}

//Moller-Trumbore, four triangles per loop step with a closest hit each, so the tests overlap instead of waiting on
// one another. Every triangle moves each step, which keeps the half of the test that only depends on the ray and the
// edges inside the loop, where a traversal would have it.

#define PROFILE_TRIANGLES 4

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

			const F32x3 pvec = cross(dir, e2[k]);
			const F32 invDet = rcp(dot(e1[k], pvec));
			const F32x3 tvec = origin - v0[k];
			const F32 u = dot(tvec, pvec) * invDet;
			const F32x3 qvec = cross(tvec, e1[k]);
			const F32 v = dot(dir, qvec) * invDet;
			const F32 hitT = dot(e2[k], qvec) * invDet;

			const Bool hit = u >= 0 && v >= 0 && u + v <= 1 && hitT > 0 && hitT < closest[k];
			closest[k] = hit ? hitT : closest[k];
		}
	}

	F32 nearest = closest[0];

	[unroll]
	for(U32 k = 1; k < PROFILE_TRIANGLES; ++k)
		nearest = min(nearest, closest[k]);

	if(nearest == -1)
		setAtUniform<F32>(_push.output, 0, nearest);
}
