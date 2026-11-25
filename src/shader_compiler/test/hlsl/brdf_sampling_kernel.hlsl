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

//shader_compiler/test/hlsl/brdf_sampling_kernel.hlsl
//
//The boundary, sampling and basis terms of the BRDF, and the lane operations behind the sampling.

#include "@brdf.hlsli"
RWStructuredBuffer<F32> o; StructuredBuffer<F32> i; RWStructuredBuffer<F32x4> oc; RWStructuredBuffer<F32x3> o3;

[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main() {
	F32 a = i[0], b = i[1], c = i[2], d = i[3];
	F32x3 f3 = F32x3(i[4], i[5], i[6]);
	F32x4 lanes = F32x4(a, b, c, d);

	o[0] = brdfRefractCosine(a, b); o[1] = brdfFresnelDielectric(a, b);
	o[2] = brdfCosineHemisphereX(a, b); o[3] = brdfCosineHemisphereY(a, b); o[4] = brdfCosineHemisphereZ(a);
	o[5] = brdfCosineHemispherePdf(a); o[6] = brdfBasisSign(c); o[7] = brdfBasisA(c);
	o[8] = brdfBasisBitangentX(a, b, c); o[9] = brdfBasisBitangentY(b, c); o[10] = brdfBasisBitangentZ(b);
	o[11] = brdfBasisTangentX(a, c); o[12] = brdfBasisTangentY(a, b, c); o[13] = brdfBasisTangentZ(a, c);
	o[14] = laneFast_sinTurn(a); o[15] = laneFast_cosTurn(a); o[16] = lane_sinTurn(a); o[17] = lane_cosTurn(a);
	o3[0] = brdfRefract(f3, f3, a, b); oc[0] = brdfRefract(lanes, lanes, lanes, lanes);
	oc[1] = brdfRefractCosine(lanes, lanes); oc[2] = brdfFresnelDielectric(lanes, lanes);
	oc[3] = brdfCosineHemisphereX(lanes, lanes); oc[4] = brdfBasisTangentY(lanes, lanes, lanes);
}
