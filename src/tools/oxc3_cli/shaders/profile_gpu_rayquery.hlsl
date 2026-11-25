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

//tools/oxc3_cli/shaders/profile_gpu_rayquery.hlsl
//
//The closest hit ray queries of `OxC3 profile gpu_rayquery`, scattered over the scene so a ray walks the TLAS into a BLAS.
//Its own file: a file compiles whole for each entry, so its shader model 6.5 would hold every other kernel to 6.5 too.

#include "profile_gpu_common.hlsli"

#ifdef __OXC_EXT_RAYQUERY
	RaytracingAccelerationStructure profileScene : register(t3, space0);
#endif

[[oxc::extension("RayQuery")]]
[[oxc::model("6.5")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void rayQuery(U32 i : SV_DispatchThreadID) {

	#ifdef __OXC_EXT_RAYQUERY

		U32 hits = 0;
		F32 distance = 0;

		[loop]
		for(U32 j = 0; j < _push.iterations; ++j) {

			//R2 low discrepancy steps (the plastic number's inverse powers), so neighbouring rays land far apart.
			//The steps are 0.32 fixed point, whose wrap is the exact fraction at any index.
			//A float product loses fraction bits as the index grows and sends most rays to a few origins.

			const U32 n = i * _push.iterations + j;
			const F32x2 p = F32x2(U32x2(n * 0xC13FA9A9u, n * 0x91E10DA5u) >> 8) * (4096.f / 16777216.f);

			RayDesc ray;
			ray.Origin = F32x3(p, -1);
			ray.Direction = normalize(F32x3(0.01, 0.02, 1));
			ray.TMin = 0;
			ray.TMax = 16;

			RayQuery<RAY_FLAG_FORCE_OPAQUE> query;
			query.TraceRayInline(profileScene, RAY_FLAG_NONE, 0xFF, ray);
			query.Proceed();

			if(query.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
				++hits;
				distance += query.CommittedRayT();
			}
		}

		if(distance == -1)
			profileOutput.Store<U32>(0, hits);

	#endif
}
