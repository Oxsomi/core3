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

//types/math/brdf.h

//The terms of a microfacet BRDF over a float lane type, a point light's falloff, the reflectance and refraction of a
// dielectric boundary, and cosine weighted hemisphere sampling with its orthonormal basis.
//They are written once, as a lane source, so both sides take the same operations in the same order.
//
//Cosines noh, nol, nov and voh are clamped to [0, 1], and the terms take alpha (brdfAlpha) rather than perceptual roughness.
//brdfFresnelDielectric, brdfRefractCosine and brdfRefract take cosI in [0, 1] and eta, the refractive index of the side
// the light enters over that of the side it leaves.
//A sampled or basis frame direction is x tangent + y bitangent + z n.
//A NaN input is a caller error.
//
//Against the HLSL terms, which a GPU may fuse and whose divisions, roots, sin and cos it rounds its own way:
//
//  Exact        alpha, the Schlick weight and Lambert while no intermediate is subnormal; the density, the basis sign,
//               bitangent z and tangent z up to the sign of a zero.
//  1 ulp        both Schlick Fresnel forms.
//  6 ulps       brdfBasisA, the bitangent x, the tangent y and the sample z.
//  8 ulps       D and V.
//  2^-20        of 1 / (distance2 + 1), the falloff.
//  2^-21        absolute: the dielectric Fresnel, the refracted direction and cosine, the bitangent y and the tangent x.
//  2^-16        absolute: the sample x and y, sinTurn and cosTurn.
//
//Against the exact value, the dielectric Fresnel and the refracted cosine are within 2^-21 for eta of 1 or more, and up to
// 6e-6 at eta 0.5 and 8e-5 at eta 0.2.
//There is no rsqrt or pow: neither has a counterpart that rounds alike on the other side.
//
//F32 takes one sample, with the color terms and brdfRefract on an rgba or xyz F32x4 as F32x4_brdf*.
//F32x4 takes four samples in SoA form, with the color terms and brdfRefract one channel per call as F32x4_brdf*Lanes.
//A lane agrees with the F32 term on its sample to 8 ulps, or 2^-21 where a sum cancels, as a compiler may fuse either.
//One sample's direction and frame come whole too: F32x4x4_transformDirection(F32x4x4_brdfBasis(n), sample) is the sample
// around n.

#pragma once
#include "types/math/vec4f.h"
#include "types/math/mat.h"
#include "types/math/lane.h"
#include "types/shared/f32_const.h"
#include "types/shared/brdf_const.h"

#ifdef __cplusplus
	extern "C" {
#endif

//F32: one sample

static inline F32 F32_brdfAlpha(F32 roughness, F32 minRoughness);
static inline F32 F32_brdfDistanceGgx(F32 noh, F32 alpha);
static inline F32 F32_brdfVisibilitySmithGgx(F32 nol, F32 nov, F32 alpha);
static inline F32 F32_brdfSchlickWeight(F32 voh);
static inline F32 F32_brdfLightFalloff(F32 distance2, F32 radius);
static inline F32 F32_brdfRefractCosine(F32 cosI, F32 eta);
static inline F32 F32_brdfFresnelDielectric(F32 cosI, F32 eta);
static inline F32 F32_brdfCosineHemisphereX(F32 u1, F32 u2);
static inline F32 F32_brdfCosineHemisphereY(F32 u1, F32 u2);
static inline F32 F32_brdfCosineHemisphereZ(F32 u1);
static inline F32 F32_brdfCosineHemispherePdf(F32 cosine);
static inline F32 F32_brdfBasisSign(F32 nz);
static inline F32 F32_brdfBasisA(F32 nz);
static inline F32 F32_brdfBasisBitangentX(F32 nx, F32 ny, F32 nz);
static inline F32 F32_brdfBasisBitangentY(F32 ny, F32 nz);
static inline F32 F32_brdfBasisBitangentZ(F32 ny);
static inline F32 F32_brdfBasisTangentX(F32 nx, F32 nz);
static inline F32 F32_brdfBasisTangentY(F32 nx, F32 ny, F32 nz);
static inline F32 F32_brdfBasisTangentZ(F32 nx, F32 nz);

static inline F32x4 F32x4_brdfFresnelSchlickF90(F32x4 f0, F32x4 f90, F32 voh);
static inline F32x4 F32x4_brdfFresnelSchlick(F32x4 f0, F32 voh);
static inline F32x4 F32x4_brdfLambert(F32x4 albedo);
static inline F32x4 F32x4_brdfRefract(F32x4 wi, F32x4 n, F32 cosI, F32 eta);

static inline F32x4 F32x4_brdfCosineHemisphere(F32 u1, F32 u2);
static inline F32x4x4 F32x4x4_brdfBasis(F32x4 n);

//F32x4: four samples in SoA form

static inline F32x4 F32x4_brdfAlpha(F32x4 roughness, F32x4 minRoughness);
static inline F32x4 F32x4_brdfDistanceGgx(F32x4 noh, F32x4 alpha);
static inline F32x4 F32x4_brdfVisibilitySmithGgx(F32x4 nol, F32x4 nov, F32x4 alpha);
static inline F32x4 F32x4_brdfSchlickWeight(F32x4 voh);
static inline F32x4 F32x4_brdfLightFalloff(F32x4 distance2, F32x4 radius);
static inline F32x4 F32x4_brdfRefractCosine(F32x4 cosI, F32x4 eta);
static inline F32x4 F32x4_brdfFresnelDielectric(F32x4 cosI, F32x4 eta);
static inline F32x4 F32x4_brdfCosineHemisphereX(F32x4 u1, F32x4 u2);
static inline F32x4 F32x4_brdfCosineHemisphereY(F32x4 u1, F32x4 u2);
static inline F32x4 F32x4_brdfCosineHemisphereZ(F32x4 u1);
static inline F32x4 F32x4_brdfCosineHemispherePdf(F32x4 cosine);
static inline F32x4 F32x4_brdfBasisSign(F32x4 nz);
static inline F32x4 F32x4_brdfBasisA(F32x4 nz);
static inline F32x4 F32x4_brdfBasisBitangentX(F32x4 nx, F32x4 ny, F32x4 nz);
static inline F32x4 F32x4_brdfBasisBitangentY(F32x4 ny, F32x4 nz);
static inline F32x4 F32x4_brdfBasisBitangentZ(F32x4 ny);
static inline F32x4 F32x4_brdfBasisTangentX(F32x4 nx, F32x4 nz);
static inline F32x4 F32x4_brdfBasisTangentY(F32x4 nx, F32x4 ny, F32x4 nz);
static inline F32x4 F32x4_brdfBasisTangentZ(F32x4 nx, F32x4 nz);

static inline F32x4 F32x4_brdfFresnelSchlickF90Lanes(F32x4 f0, F32x4 f90, F32x4 voh);
static inline F32x4 F32x4_brdfFresnelSchlickLanes(F32x4 f0, F32x4 voh);
static inline F32x4 F32x4_brdfLambertLanes(F32x4 albedo);
static inline F32x4 F32x4_brdfRefractLanes(F32x4 wi, F32x4 n, F32x4 cosI, F32x4 eta);

#include "types/math/brdf.gen.inc.h"

static inline F32x4 F32x4_brdfCosineHemisphere(F32 u1, F32 u2) {
	return F32x4_create3(F32_brdfCosineHemisphereX(u1, u2), F32_brdfCosineHemisphereY(u1, u2), F32_brdfCosineHemisphereZ(u1));
}

//Rows tangent, bitangent and n

static inline F32x4x4 F32x4x4_brdfBasis(F32x4 n) {

	const F32 nx = F32x4_x(n), ny = F32x4_y(n), nz = F32x4_z(n);
	const F32 tx = F32_brdfBasisTangentX(nx, nz), ty = F32_brdfBasisTangentY(nx, ny, nz), tz = F32_brdfBasisTangentZ(nx, nz);
	const F32 bx = F32_brdfBasisBitangentX(nx, ny, nz), by = F32_brdfBasisBitangentY(ny, nz), bz = F32_brdfBasisBitangentZ(ny);

	F32x4x4 frame;
	frame.v[0] = F32x4_create3(tx, ty, tz);
	frame.v[1] = F32x4_create3(bx, by, bz);
	frame.v[2] = F32x4_create3(nx, ny, nz);
	frame.v[3] = F32x4_create4(0, 0, 0, 1);
	return frame;
}

#ifdef __cplusplus
	}
#endif
