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

//shader_compiler/shaders/brdf.hlsli
//
//The BRDF terms as templates over the float type, so F16 (16BitTypes) shades with the same code given
// BRDF_MIN_ROUGHNESS_F16; the CPU twin states the rules and tolerances.
//A color term takes the color type and the float type: brdfFresnelSchlick(F32x3, F32), or (F32x4, F32x4) for four lanes.
//The terms take plain operators, which the GPU may fuse.

#pragma once
#include "@types.hlsli"
#include "@lane.hlsli"
#include "@f32_const.h"
#include "@brdf_const.h"
#include "@brdf.gen.hlsli"

//One sample's direction and frame whole: mul(sample, brdfBasis(n)) is the sample around n, the frame's rows tangent,
// bitangent and n.

template<typename T>
vector<T, 3> brdfCosineHemisphere(T u1, T u2) {
	return vector<T, 3>(brdfCosineHemisphereX(u1, u2), brdfCosineHemisphereY(u1, u2), brdfCosineHemisphereZ(u1));
}

template<typename T>
matrix<T, 3, 3> brdfBasis(vector<T, 3> n) {
	return matrix<T, 3, 3>(
		brdfBasisTangentX(n.x, n.z), brdfBasisTangentY(n.x, n.y, n.z), brdfBasisTangentZ(n.x, n.z),
		brdfBasisBitangentX(n.x, n.y, n.z), brdfBasisBitangentY(n.y, n.z), brdfBasisBitangentZ(n.y),
		n
	);
}
