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

//A ray generation and a miss entry under a uniform: each row links the library on its own, on both backends, and the
//uniform's value is no entrypoint of it. Driven by test_shader_compiler_stages.c.

struct Payload { float4 color; };

RaytracingAccelerationStructure scene;
RWStructuredBuffer<float4> output;

[[oxc::uniforms(U32 scale = 1)]]
[[oxc::uniforms(U32 scale = 2)]]
[shader("raygeneration")]
void main() {

	uint2 id = DispatchRaysIndex().xy;
	uint2 dim = DispatchRaysDimensions().xy;

	RayDesc ray;
	ray.Origin = float3(id, 0);
	ray.Direction = float3(0, 0, 1);
	ray.TMin = 0.0;
	ray.TMax = 1e6;

	Payload payload;
	payload.color = float4(0, 0, 0, 0);
	TraceRay(scene, RAY_FLAG_NONE, 0xFF, 0, 0, 0, ray, payload);

	float scale = 1;

	#ifdef $$scale
		scale = $$scale;
	#endif

	output[id.y * dim.x + id.x] = payload.color * scale;
}

[[oxc::uniforms(U32 scale = 1)]]
[[oxc::uniforms(U32 scale = 2)]]
[shader("miss")]
void mainMiss(inout Payload payload) {
	payload.color = float4(1, 1, 1, 1);
}
