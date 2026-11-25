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

#include "@resources.hlsli"

#if defined(__OXC_EXT_RAYTRACING)

	struct Payload {
		F32 t;
	};

	F32x4 test(U32x2 id, U32x2 dim) {

		RayDesc r = (RayDesc) 0;
		r.TMax = 1e6;
		r.Direction = float3(0, 0, -1);

		Payload payload;
		TraceRay(_tlasExt[0], RAY_FLAG_NONE, 0xFF, 0, 0, 0, r, payload);

		return F32x4(payload.t.xxx, 1);
	}

#else

	F32x4 test(U32x2 id, U32x2 dim) {
		return F32x4(F32x2(id) / dim, 0, 1);
	}

#endif

RWTexture2D<F32x4> _test;

#if !defined(__OXC_EXT_RAYTRACING) || defined(__OXC_PREPROCESS)

	[shader("compute")]
	[numthreads(16, 16, 1)]
	void mainCompute(U32x2 id : SV_DispatchThreadID) {

		U32x2 dim;
		_test.GetDimensions(dim.x, dim.y);

		if(any(id >= dim))
			return;

		_test[id] = test(id, dim);
	}

#endif

#if defined(__OXC_EXT_RAYTRACING) || defined(__OXC_PREPROCESS)

[shader("raygeneration")]
void mainRaygen() {

	U32x2 id = DispatchRaysIndex().xy;
	U32x2 dim = DispatchRaysDimensions().xy;

	if(any(id >= dim))
		return;

	_test[id] = test(id, dim);
}

#endif
