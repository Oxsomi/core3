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

//tools/oxc3_cli/shader_sources/profile_gpu_pipeline.hlsl
//
//Compiled at runtime by `OxC3 profile gpu_pipeline` and `gpu_rtpipeline`: eight point lights shading a surface, as a
// deferred lighting compute pass or as a ray traced closest hit, so the driver compiles what an application's would.
//PROFILE_RAYTRACING selects the ray tracing stages instead of the compute entry, since they compile as a library and a
// file is compiled whole for each of its entries.

#include "@types.hlsli"
#include "@math.hlsli"
#include "@pack.hlsli"
#include "@tonemap.hlsli"
#include "@brdf.hlsli"

struct PipelineLight {
	F32x3 position;
	F32 radius;
	F32x3 color;
	U32 padding;
};

//256 bytes, since a constant buffer's descriptor is a multiple of 256 bytes and has to match the reflected size.

struct PipelineCamera {
	F32x4x4 clipToWorld;
	F32x3 position;
	F32 exposure;
	F32x4 padding[11];
};

RWByteAddressBuffer pipelineOutput : register(u0, space0);                   //U32 per pixel, RGBA8 display encoded
StructuredBuffer<PipelineLight> pipelineLights : register(t1, space0);
ConstantBuffer<PipelineCamera> pipelineCamera : register(b2, space0);
Texture2D<F32x4> pipelineAlbedo : register(t3, space0);                      //Albedo and roughness

//PROFILE_SALT, which the host changes every compile, is the mantissa of a factor every result is scaled by,
// so no shader cache or pipeline cache holds an earlier compile of this code.

static const U32 PIPELINE_LIGHTS = 8;
static const F32 PIPELINE_SALT = asfloat(0x3F800000u | ((U32) PROFILE_SALT & 0x7FFFFFu));

F32x3 pipelineWorld(F32x2 ndc, F32 depth) {
	const F32x4 world = mul(F32x4(ndc, depth, 1), pipelineCamera.clipToWorld);
	return world.xyz / world.w;
}

//GGX specular with Smith visibility and Schlick Fresnel over a Lambert diffuse, per light, with a falloff that reaches
// zero at the light's radius: the BRDF terms, which the CPU twins compute alike.

F32x3 pipelineShade(F32x3 albedo, F32 roughness, F32 metallic, F32x3 position, F32x3 normal, F32x3 view) {

	const F32x3 f0 = lerp((F32x3) 0.04, albedo, metallic);
	const F32x3 diffuse = brdfLambert(albedo * (1 - metallic));
	const F32 alpha = brdfAlpha(roughness, BRDF_MIN_ROUGHNESS);
	const F32 nov = saturate(dot(normal, view)) + 1e-5;

	F32x3 result = 0;

	[unroll]
	for(U32 i = 0; i < PIPELINE_LIGHTS; ++i) {

		const PipelineLight light = pipelineLights[i];

		const F32x3 toLight = light.position - position;
		const F32 distance2 = dot(toLight, toLight);
		const F32x3 l = toLight * rsqrt(distance2);
		const F32x3 h = normalize(l + view);

		const F32 nol = saturate(dot(normal, l));
		const F32 noh = saturate(dot(normal, h));
		const F32 voh = saturate(dot(view, h));

		const F32 specular = brdfDistanceGgx(noh, alpha) * brdfVisibilitySmithGgx(nol, nov, alpha);
		const F32x3 fresnel = brdfFresnelSchlick(f0, voh);

		const F32 falloff = brdfLightFalloff(distance2, light.radius);
		result += lerp(diffuse, specular.xxx, fresnel) * light.color * (nol * falloff);
	}

	return result * PIPELINE_SALT;
}

//AgX's result is already display encoded, so it's packed as it is.

U32 pipelinePack(F32x3 color, F32 exposure) {
	return packUnorm4x8(F32x4(tonemapAgX(color * exposure), 1));
}

#ifndef PROFILE_RAYTRACING

	//The rest of the G-buffer, per pixel: the normal (packOct32), the depth, the metallic factor (packUnorm4x8's x) and
	// the emission (packRGB9E5).

	StructuredBuffer<U32x4> pipelineGBuffer : register(t4, space0);

	[shader("compute")]
	[numthreads(8, 8, 1)]
	void lighting(U32x2 pixel : SV_DispatchThreadID) {

		U32x2 xy;
		pipelineAlbedo.GetDimensions(xy.x, xy.y);

		if(any(pixel >= xy))
			return;

		const U32 index = pixel.y * xy.x + pixel.x;
		const F32x4 albedoRoughness = pipelineAlbedo.Load(I32x3(pixel, 0));
		const U32x4 gbuffer = pipelineGBuffer[index];

		const F32x2 ndc = (pixel + 0.5) / F32x2(xy) * F32x2(2, -2) + F32x2(-1, 1);
		const F32x3 position = pipelineWorld(ndc, asfloat(gbuffer.y));

		const F32x3 color = pipelineShade(
			albedoRoughness.rgb, albedoRoughness.a, unpackUnorm4x8(gbuffer.z).x,
			position, unpackOct32(gbuffer.x), normalize(pipelineCamera.position - position)
		) + unpackRGB9E5(gbuffer.w);

		pipelineOutput.Store(index * sizeof(U32), pipelinePack(color, pipelineCamera.exposure));
	}

#else

	struct PipelinePayload {
		F32x3 color;
		F32 distance;
	};

	//Every instance's albedo and roughness lie in one atlas, so the closest hit reads one texture whatever it hits.

	struct PipelineMaterial {
		F32x2 atlasOffset;   //Where the instance's part of the atlas starts, in uv
		F32 atlasScale;      //How much of the atlas it covers
		U32 vertexOffset;    //Where the instance's vertices start in pipelineGeometry, in bytes
		F32 metallic;
		U32 emission;        //packRGB9E5
		U32x2 padding;
	};

	//pipelineGeometry holds U32x3 indices per triangle, then every instance's U32x2 vertices (normal, uv).

	RaytracingAccelerationStructure pipelineScene : register(t5, space0);
	ByteAddressBuffer pipelineGeometry : register(t6, space0);
	StructuredBuffer<PipelineMaterial> pipelineMaterials : register(t7, space0);

	[shader("raygeneration")]
	void raygen() {

		const U32x2 pixel = DispatchRaysIndex().xy;
		const U32x2 size = DispatchRaysDimensions().xy;

		const F32x2 ndc = (pixel + 0.5) / F32x2(size) * F32x2(2, -2) + F32x2(-1, 1);

		RayDesc ray;
		ray.Origin = pipelineCamera.position;
		ray.Direction = normalize(pipelineWorld(ndc, 1) - pipelineCamera.position);
		ray.TMin = 0;
		ray.TMax = 1e6;

		PipelinePayload payload;
		payload.color = 0;
		payload.distance = 0;

		TraceRay(pipelineScene, RAY_FLAG_NONE, 0xFF, 0, 0, 0, ray, payload);

		const U32 index = pixel.y * size.x + pixel.x;
		pipelineOutput.Store(index * sizeof(U32), pipelinePack(payload.color, pipelineCamera.exposure * PIPELINE_SALT));
	}

	[shader("miss")]
	void miss(inout PipelinePayload payload) {
		const F32 up = saturate(WorldRayDirection().y);
		payload.color = lerp(F32x3(0.8, 0.85, 0.9), F32x3(0.2, 0.4, 0.9), up) * PIPELINE_SALT;
		payload.distance = -1;
	}

	[shader("closesthit")]
	void closestHit(inout PipelinePayload payload, BuiltInTriangleIntersectionAttributes attr) {

		const PipelineMaterial material = pipelineMaterials[InstanceID()];
		const U32x3 indices = pipelineGeometry.Load3(PrimitiveIndex() * sizeof(U32x3));

		const U32x2 v0 = pipelineGeometry.Load2(material.vertexOffset + indices.x * sizeof(U32x2));
		const U32x2 v1 = pipelineGeometry.Load2(material.vertexOffset + indices.y * sizeof(U32x2));
		const U32x2 v2 = pipelineGeometry.Load2(material.vertexOffset + indices.z * sizeof(U32x2));

		const F32x2 bary = attr.barycentrics;
		const F32x3 localNormal = interpolateBary(unpackOct32(v0.x), unpackOct32(v1.x), unpackOct32(v2.x), bary);
		const F32x3 normal = normalize(mul((F32x3x3) ObjectToWorld3x4(), localNormal));
		const F32x2 uv = interpolateBary(unpackF16x2(v0.y), unpackF16x2(v1.y), unpackF16x2(v2.y), bary);

		U32x2 xy;
		pipelineAlbedo.GetDimensions(xy.x, xy.y);

		const F32x2 atlasUv = material.atlasOffset + frac(uv) * material.atlasScale;
		const F32x4 albedoRoughness = pipelineAlbedo.Load(I32x3(atlasUv * F32x2(xy), 0));

		const F32x3 position = WorldRayOrigin() + WorldRayDirection() * RayTCurrent();

		payload.color = pipelineShade(
			albedoRoughness.rgb, albedoRoughness.a, material.metallic, position, normal, -WorldRayDirection()
		) + unpackRGB9E5(material.emission);

		payload.distance = RayTCurrent();
	}

#endif
