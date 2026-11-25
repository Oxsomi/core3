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

//types/base/sin_cos_const.h
//
//The constants of F32_sin, F32_cos, F32_sincos, F32_tan and their F32x4 twins, one literal each so both forms reduce alike.
//CPU only; include after F32 exists.
//The S and C terms are the polynomials of the Cephes sinf and cosf on r in about [-pi/4, pi/4].
//TINY is 2^-12 and LIMIT is 2^19.

#pragma once

static const F32 F32_SINCOS_TWO_OVER_PI = 6.3661975e-01f;
static const F32 F32_SINCOS_NEG_HALF_PI_1 = -1.5707964e+00f;
static const F32 F32_SINCOS_NEG_HALF_PI_2 = 4.3711388e-08f;
static const F32 F32_SINCOS_NEG_HALF_PI_3 = 1.7151245e-15f;
static const F32 F32_SINCOS_S1 = -1.6666655e-01f;
static const F32 F32_SINCOS_S2 = 8.3321612e-03f;
static const F32 F32_SINCOS_S3 = -1.9515296e-04f;
static const F32 F32_SINCOS_C1 = 4.1666646e-02f;
static const F32 F32_SINCOS_C2 = -1.3887316e-03f;
static const F32 F32_SINCOS_C3 = 2.4433157e-05f;
static const F32 F32_SINCOS_TINY = 2.4414062e-04f;
static const F32 F32_SINCOS_LIMIT = 5.24288e+05f;
