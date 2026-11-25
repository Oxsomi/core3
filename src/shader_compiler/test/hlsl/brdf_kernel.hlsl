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

//shader_compiler/test/hlsl/brdf_kernel.hlsl
//
//Every BRDF term.

#include "@brdf.hlsli"

RWStructuredBuffer<F32> o;
StructuredBuffer<F32> i;
RWStructuredBuffer<F32x4> oc;
RWStructuredBuffer<F32x3> o3;

[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main() {
	F32 a = i[0];
	F32 b = i[1];
	F32 c = i[2];
	F32 d = i[3];
	F32x4 f0 = F32x4(i[4], i[5], i[6], i[7]);
	F32x3 f3 = f0.xyz;
	F32x4 lanes = F32x4(a, b, c, d);

	F32 al = brdfAlpha(a, BRDF_MIN_ROUGHNESS);
	o[0] = brdfDistanceGgx(b, al);
	o[1] = brdfVisibilitySmithGgx(b, c, al);
	o[2] = brdfSchlickWeight(d);
	o[3] = brdfLightFalloff(c, d);
	oc[0] = brdfFresnelSchlick(f0, d);
	oc[1] = brdfLambert(f0);
	o3[0] = brdfFresnelSchlickF90(f3, F32x3(1, 0.5, 0.25), d);
	o3[1] = brdfLambert(f3);
	oc[2] = brdfFresnelSchlick(f0, lanes);
	oc[3] = brdfDistanceGgx(lanes, lanes);
	oc[4] = brdfVisibilitySmithGgx(lanes, lanes, lanes);
	oc[5] = brdfLightFalloff(lanes, lanes);
	oc[6] = brdfAlpha(lanes, lanes);
}
