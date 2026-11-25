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

//graphics/test/shaders/test_brdf.hlsl
//
//Every BRDF term against its CPU twin; PRECISE picks the Precise forms.

#include "@types.hlsli"
#include "@brdf.hlsli"
#include "@tonemap.hlsli"

ByteAddressBuffer input;
RWByteAddressBuffer output;

struct BrdfPush {
	U32 count;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT BrdfPush _push;

//A define rather than a uniform: a uniform's dead branch is still in the source and can change how the other row compiles.

[[oxc::defines("PRECISE" = "0")]]
[[oxc::defines("PRECISE" = "1")]]
[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	if(i >= _push.count)
		return;

	const U32 at = i * 5 * 16;

	const F32x4 surface = input.Load<F32x4>(at);
	const F32x4 light = input.Load<F32x4>(at + 16);
	const F32x3 f0 = input.Load<F32x4>(at + 32).xyz;
	const F32x3 f90 = input.Load<F32x4>(at + 48).xyz;
	const F32x3 albedo = input.Load<F32x4>(at + 64).xyz;

	const U32 result = i * 4 * 16;

	#if $PRECISE

		const F32 alpha = brdfAlphaPrecise(surface.x, BRDF_MIN_ROUGHNESS);
		const F32 d = brdfDistanceGgxPrecise(surface.y, alpha);
		const F32 v = brdfVisibilitySmithGgxPrecise(surface.z, surface.w, alpha);
		const F32 falloff = brdfLightFalloffPrecise(light.y, light.z);

		output.Store<U32x4>(result, asuint(F32x4(alpha, d, v, falloff)));

		output.Store<U32x4>(
			result + 16, asuint(F32x4(brdfFresnelSchlickPrecise(f0, light.x), brdfSchlickWeightPrecise(light.x)))
		);

		output.Store<U32x4>(result + 32, asuint(F32x4(brdfFresnelSchlickF90Precise(f0, f90, light.x), 0)));
		output.Store<U32x4>(result + 48, asuint(F32x4(brdfLambertPrecise(albedo), luminance(albedo))));

	#else

		const F32 alpha = brdfAlpha(surface.x, BRDF_MIN_ROUGHNESS);
		const F32 d = brdfDistanceGgx(surface.y, alpha);
		const F32 v = brdfVisibilitySmithGgx(surface.z, surface.w, alpha);
		const F32 falloff = brdfLightFalloff(light.y, light.z);

		output.Store<U32x4>(result, asuint(F32x4(alpha, d, v, falloff)));

		output.Store<U32x4>(
			result + 16, asuint(F32x4(brdfFresnelSchlick(f0, light.x), brdfSchlickWeight(light.x)))
		);

		output.Store<U32x4>(result + 32, asuint(F32x4(brdfFresnelSchlickF90(f0, f90, light.x), 0)));
		output.Store<U32x4>(result + 48, asuint(F32x4(brdfLambert(albedo), luminance(albedo))));

	#endif
}
