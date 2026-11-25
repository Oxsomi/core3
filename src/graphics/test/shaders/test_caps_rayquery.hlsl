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

//Capability execution shader: inline raytracing (RayQuery) from a compute shader.
//
//This is the inline counterpart to test_rays.hlsl, which uses a real raytracing pipeline.
//RayQuery is a separate capability from RayPipeline, and a device can have either without the other,
// so the two need separate coverage rather than one standing in for the other.

#include "@types.hlsli"
#include "@intersect.hlsli"

RWByteAddressBuffer output;
RaytracingAccelerationStructure scene;

//Four rays against a TLAS holding TWO instances of the same triangle, the second translated +2 along X.
//Thread 0 aims into instance 0 and must hit, thread 1 aims into instance 1 and must hit, thread 2 aims away
// from both and must miss, and thread 3 aims into instance 0 from the other side and must hit.
//Thread 1 is the one that matters most: it only hits if the SECOND instance has its own acceleration structure reference.
//
//A hit also writes the face the hardware committed and the face intersectRayTriangle reports for the same ray.
//The triangle's cross(v1 - v0, v2 - v0) is +Z, so threads 0 and 1 meet its back face and thread 3 its front:
// the helper has to call front the face the hardware does, as the CPU twin claims.

[[oxc::extension("RayQuery")]]
[[oxc::model("6.5")]]
[shader("compute")]
[numthreads(4, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	if(i >= 4)
		return;

	RayDesc ray;
	ray.TMin = 0;
	ray.TMax = 10;

	//Threads 0 and 1 aim at them from z = -1 along +Z, so they differ only in which instance can answer.

	const F32 x = i == 1 ? 2 : 0;

	ray.Origin = F32x3(x + 0.25f, 0.25f, i == 3 ? 1 : -1);

	//Thread 2 fires along -Z, away from both instances, and thread 3 back down at instance 0 from z = 1.

	ray.Direction = F32x3(0, 0, i >= 2 ? -1 : 1);

	RayQuery<RAY_FLAG_FORCE_OPAQUE> query;
	query.TraceRayInline(scene, RAY_FLAG_NONE, 0xFF, ray);
	query.Proceed();

	const Bool hit = query.CommittedStatus() == COMMITTED_TRIANGLE_HIT;

	RayTriangleHit helper;
	const Bool helperHit = intersectRayTriangle(
		ray.Origin, ray.Direction, F32x3(x, 0, 0), F32x3(x + 1, 0, 0), F32x3(x, 1, 0), ray.TMin, ray.TMax, helper
	);

	U32 face = 0;

	if(hit)
		face = (U32) query.CommittedTriangleFrontFace() | ((U32) helper.frontFace << 1) | ((U32) helperHit << 2);

	output.Store<U32>(i << 2, hit ? 1 : 0);
	output.Store<U32>(16 + (i << 2), face);
}
