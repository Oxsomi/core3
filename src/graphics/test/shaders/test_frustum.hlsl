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

//graphics/test/shaders/test_frustum.hlsl
//
//The frustum planes, jitter and frustum tests against their CPU twins.

#include "@types.hlsli"
#include "@camera.hlsli"
#include "@frustum.hlsli"

ByteAddressBuffer input;
RWByteAddressBuffer output;

struct FrustumPush {
	U32 count;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT FrustumPush _push;

F32x4 readRow(U32 at) { return input.Load<F32x4>(at); }

void writeRow(U32 at, F32x4 row) { output.Store<U32x4>(at, asuint(row)); }

[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	if(i >= _push.count)
		return;

	const U32 at = i * 18 * 16;
	const U32 result = i * 16 * 16;

	const F32x4x4 m = input.Load<F32x4x4>(at);
	const F32x4 jitter = readRow(at + 64);
	const F32x4 size = readRow(at + 80);

	const FrustumF32 f = F32x4x4_frustumPlanes(m);
	const F32x4x4 ndc = F32x4x4_jitter(m, jitter.x, jitter.y);
	const F32x4x4 pixels = F32x4x4_jitterPixels(m, jitter.z, jitter.w, size.x, size.y);

	[unroll]
	for(U32 j = 0; j < 6; ++j)
		writeRow(result + j * 16, f.planes[j]);

	output.Store<F32x4x4>(result + 96, ndc);
	output.Store<F32x4x4>(result + 160, pixels);

	U32x4 boxes, spheres;

	[unroll]
	for(U32 j = 0; j < 4; ++j) {
		boxes[j] = FrustumF32_intersectAABB(f, readRow(at + 96 + j * 32).xyz, readRow(at + 112 + j * 32).xyz) ? 1 : 0;
		spheres[j] = FrustumF32_intersectSphere(f, readRow(at + 224 + j * 16)) ? 1 : 0;
	}

	output.Store<U32x4>(result + 224, boxes);
	output.Store<U32x4>(result + 240, spheres);
}
