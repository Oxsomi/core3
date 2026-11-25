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

//graphics/test/shaders/test_intersect.hlsl
//
//intersectRayTriangle against its CPU twin.

#include "@types.hlsli"
#include "@intersect.hlsli"

ByteAddressBuffer input;
RWByteAddressBuffer output;

struct IntersectPush {
	U32 count;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT IntersectPush _push;

[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	if(i >= _push.count)
		return;

	const U32 at = i * 5 * 16;

	const F32x4 origin = input.Load<F32x4>(at);
	const F32x4 dir = input.Load<F32x4>(at + 16);
	const F32x3 v0 = input.Load<F32x4>(at + 32).xyz;
	const F32x3 v1 = input.Load<F32x4>(at + 48).xyz;
	const F32x3 v2 = input.Load<F32x4>(at + 64).xyz;

	RayTriangleHit hit;
	const Bool isHit = intersectRayTriangle(origin.xyz, dir.xyz, v0, v1, v2, origin.w, dir.w, hit);

	const U32 flags = (U32) isHit | ((U32) hit.frontFace << 1);
	output.Store<U32x4>(i * 16, U32x4(flags, asuint(hit.t), asuint(hit.barycentrics)));
}
