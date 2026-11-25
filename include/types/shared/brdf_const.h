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

//types/shared/brdf_const.h
//
//The BRDF's constants, read by C, C++ and HLSL alike. Include after F32 exists.

#pragma once

//Smallest perceptual roughness: below it a point light's highlight is a spike no pixel resolves.

static const F32 BRDF_MIN_ROUGHNESS = 0.045f;

//F16's minimum: alpha^2 stays a normal F16 (0.089^4 is just over 2^-14).

static const F32 BRDF_MIN_ROUGHNESS_F16 = 0.089f;

//Keeps V finite at nol = nov = 0. Subnormal in F16, so an F16 caller skips lights with nol = 0.

static const F32 BRDF_VISIBILITY_EPSILON = 1e-5f;

//The smallest cosine the dielectric Fresnel divides by, so a grazing ray gives 1 rather than 0 / 0. 0 in F16.

static const F32 BRDF_FRESNEL_MIN_COSINE = 1e-20f;
