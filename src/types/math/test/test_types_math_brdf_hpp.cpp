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

//types/math/test/test_types_math_brdf_hpp.cpp
//
//The inputs are asymmetric, so a swapped argument pair gives other bits.

#include "types/math/brdf.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
} }

using namespace oxc;

static_assert(std::is_same_v<decltype(brdfDistanceGgx(0.5f, 0.25f)), c::F32>, "F32 terms return F32");
static_assert(std::is_same_v<decltype(brdfDistanceGgx(F32x4(), F32x4())), F32x4>, "F32x4 terms return F32x4");
static_assert(std::is_same_v<decltype(brdfFresnelSchlick(F32x4(), 0.5f)), F32x4>, "rgba Fresnel returns F32x4");
static_assert(std::is_same_v<decltype(brdfFresnelSchlickLanes(F32x4(), F32x4())), F32x4>, "lane Fresnel returns F32x4");

static_assert(std::is_same_v<decltype(brdfFresnelDielectric(0.5f, 1.5f)), c::F32>, "F32 Fresnel returns F32");
static_assert(std::is_same_v<decltype(brdfFresnelDielectric(F32x4(), F32x4())), F32x4>, "lane Fresnel returns F32x4");
static_assert(std::is_same_v<decltype(brdfRefract(F32x4(), F32x4(), 0.5f, 1.5f)), F32x4>, "xyz refract returns F32x4");
static_assert(std::is_same_v<decltype(brdfRefractLanes(F32x4(), F32x4(), F32x4(), F32x4())), F32x4>, "lane refract");

//A forwarder against its C term, or a lane form against the F32 or rgba one: either may fuse a multiply and an add, so
// they agree to 8 ulps, and a sum that cancels to 2^-21.

static c::Bool Test_brdfNear(c::F32 a, c::F32 b) { return c::Test_ulps(a, b) <= 8; }
static c::Bool Test_brdfNearSum(c::F32 a, c::F32 b) { return Test_brdfNear(a, b) || c::F32_abs(a - b) <= 0x1p-21f; }

static c::Bool Test_brdfNear(const F32x4 &a, const F32x4 &b, c::Bool cancels = false) {

	c::Bool near = true;

	for(c::U8 i = 0; i < 4; ++i)
		near &= cancels ? Test_brdfNearSum(a[i], b[i]) : Test_brdfNear(a[i], b[i]);

	return near;
}

extern "C" void Test_brdfHpp(c::Test *t) {

	Test_setModule(t, "brdfHpp");

	const c::F32 roughness[4] = { 0.1f, 0.3f, 0.6f, 1 };
	const c::F32 noh[4] = { 0.99f, 0.8f, 0.5f, 0.2f };
	const c::F32 nol[4] = { 0.9f, 0.7f, 0.4f, 0.05f };
	const c::F32 nov[4] = { 0.3f, 0.6f, 0.95f, 0.15f };
	const c::F32 voh[4] = { 0.1f, 0.35f, 0.7f, 0.97f };
	const c::F32 d2[4] = { 0.5f, 3, 11, 90 };
	const c::F32 radius[4] = { 2, 4, 6, 16 };

	const F32x4 f0(0.04f, 0.5f, 0.95f, 0.25f), f90(1, 0.5f, 0.75f, 1), albedo(0.18f, 0.5f, 0.75f, 0);

	const F32x4 roughnessL(roughness[0], roughness[1], roughness[2], roughness[3]);
	const F32x4 nohL(noh[0], noh[1], noh[2], noh[3]), nolL(nol[0], nol[1], nol[2], nol[3]);
	const F32x4 novL(nov[0], nov[1], nov[2], nov[3]), vohL(voh[0], voh[1], voh[2], voh[3]), d2L(d2[0], d2[1], d2[2], d2[3]);
	const F32x4 radiusL(radius[0], radius[1], radius[2], radius[3]);
	const F32x4 minL(BRDF_MIN_ROUGHNESS);

	c::Bool oneSample = true;

	for(c::U8 i = 0; i < 4; ++i) {

		const c::F32 alpha = c::F32_brdfAlpha(roughness[i], c::BRDF_MIN_ROUGHNESS);

		oneSample &= Test_brdfNear(brdfAlpha(roughness[i], BRDF_MIN_ROUGHNESS), alpha);
		oneSample &= Test_brdfNear(brdfDistanceGgx(noh[i], alpha), c::F32_brdfDistanceGgx(noh[i], alpha));

		oneSample &= Test_brdfNear(
			brdfVisibilitySmithGgx(nol[i], nov[i], alpha), c::F32_brdfVisibilitySmithGgx(nol[i], nov[i], alpha)
		);

		oneSample &= Test_brdfNear(brdfSchlickWeight(voh[i]), c::F32_brdfSchlickWeight(voh[i]));
		oneSample &= Test_brdfNear(brdfLightFalloff(d2[i], radius[i]), c::F32_brdfLightFalloff(d2[i], radius[i]));

		oneSample &= Test_brdfNear(brdfFresnelSchlick(f0, voh[i]), c::F32x4_brdfFresnelSchlick(f0.handle(), voh[i]));

		oneSample &= Test_brdfNear(
			brdfFresnelSchlickF90(f0, f90, voh[i]), c::F32x4_brdfFresnelSchlickF90(f0.handle(), f90.handle(), voh[i])
		);
	}

	oneSample &= Test_brdfNearSum(
		brdfFresnelDielectric(BRDF_FRESNEL_MIN_COSINE, 1.5f), c::F32_brdfFresnelDielectric(c::BRDF_FRESNEL_MIN_COSINE, 1.5f)
	);

	oneSample &= Test_brdfNear(brdfLambert(albedo), c::F32x4_brdfLambert(albedo.handle()));
	Test_assert(t, "F32 forwarders give the C terms", oneSample);

	const F32x4 alphaL = brdfAlpha(roughnessL, minL);

	c::Bool lanes = true;

	for(c::U8 i = 0; i < 4; ++i) {

		const c::F32 alpha = brdfAlpha(roughness[i], BRDF_MIN_ROUGHNESS);

		lanes &= Test_brdfNear(alphaL[i], alpha);
		lanes &= Test_brdfNear(brdfDistanceGgx(nohL, alphaL)[i], brdfDistanceGgx(noh[i], alpha));
		lanes &= Test_brdfNear(brdfVisibilitySmithGgx(nolL, novL, alphaL)[i], brdfVisibilitySmithGgx(nol[i], nov[i], alpha));
		lanes &= Test_brdfNear(brdfSchlickWeight(vohL)[i], brdfSchlickWeight(voh[i]));
		lanes &= Test_brdfNear(brdfLightFalloff(d2L, radiusL)[i], brdfLightFalloff(d2[i], radius[i]));
	}

	Test_assert(t, "F32x4 forwarders give the lane of the F32 term", lanes);

	const F32x4 lanesF0 = brdfFresnelSchlickLanes(F32x4(f0[0]), vohL);
	const F32x4 lanesF90 = brdfFresnelSchlickF90Lanes(F32x4(f0[0]), F32x4(f90[0]), vohL);

	c::Bool color = true;

	for(c::U8 i = 0; i < 4; ++i) {
		color &= Test_brdfNear(lanesF0[i], brdfFresnelSchlick(f0, voh[i])[0]);
		color &= Test_brdfNear(lanesF90[i], brdfFresnelSchlickF90(f0, f90, voh[i])[0]);
	}

	const F32x4 lambert = brdfLambertLanes(F32x4(albedo[1]));

	for(c::U8 i = 0; i < 4; ++i)
		color &= Test_brdfNear(lambert[i], brdfLambert(albedo)[1]);

	Test_assert(t, "the lane and rgba color forms agree on a channel", color);

	const c::F32 cosI[4] = { 0.9f, 0.6f, 0.3f, 0.1f }, eta[4] = { 1.5f, 1.33f, 0.75f, 2 };
	const c::F32 u1[4] = { 0.1f, 0.3f, 0.6f, 0.9f }, u2[4] = { 0.7f, 0.2f, 0.45f, 0.8f };
	const c::F32 nx[4] = { 0.36f, -0.48f, 0.6f, 0 }, ny[4] = { 0.48f, 0.6f, 0, 0.6f }, nz[4] = { 0.8f, 0.64f, -0.8f, -0.8f };

	const F32x4 cosIL(cosI[0], cosI[1], cosI[2], cosI[3]), etaL(eta[0], eta[1], eta[2], eta[3]);
	const F32x4 u1L(u1[0], u1[1], u1[2], u1[3]), u2L(u2[0], u2[1], u2[2], u2[3]);
	const F32x4 nxL(nx[0], nx[1], nx[2], nx[3]), nyL(ny[0], ny[1], ny[2], ny[3]), nzL(nz[0], nz[1], nz[2], nz[3]);

	c::Bool terms = true;

	for(c::U8 i = 0; i < 4; ++i) {

		terms &= Test_brdfNearSum(brdfRefractCosine(cosI[i], eta[i]), c::F32_brdfRefractCosine(cosI[i], eta[i]));
		terms &= Test_brdfNearSum(brdfFresnelDielectric(cosI[i], eta[i]), c::F32_brdfFresnelDielectric(cosI[i], eta[i]));
		terms &= Test_brdfNear(brdfCosineHemisphereX(u1[i], u2[i]), c::F32_brdfCosineHemisphereX(u1[i], u2[i]));
		terms &= Test_brdfNear(brdfCosineHemisphereY(u1[i], u2[i]), c::F32_brdfCosineHemisphereY(u1[i], u2[i]));
		terms &= Test_brdfNear(brdfCosineHemisphereZ(u1[i]), c::F32_brdfCosineHemisphereZ(u1[i]));
		terms &= Test_brdfNear(brdfCosineHemispherePdf(u1[i]), c::F32_brdfCosineHemispherePdf(u1[i]));
		terms &= Test_brdfNear(brdfBasisSign(nz[i]), c::F32_brdfBasisSign(nz[i]));
		terms &= Test_brdfNear(brdfBasisA(nz[i]), c::F32_brdfBasisA(nz[i]));
		terms &= Test_brdfNear(brdfBasisBitangentX(nx[i], ny[i], nz[i]), c::F32_brdfBasisBitangentX(nx[i], ny[i], nz[i]));
		terms &= Test_brdfNearSum(brdfBasisBitangentY(ny[i], nz[i]), c::F32_brdfBasisBitangentY(ny[i], nz[i]));
		terms &= Test_brdfNear(brdfBasisBitangentZ(ny[i]), c::F32_brdfBasisBitangentZ(ny[i]));
		terms &= Test_brdfNearSum(brdfBasisTangentX(nx[i], nz[i]), c::F32_brdfBasisTangentX(nx[i], nz[i]));
		terms &= Test_brdfNear(brdfBasisTangentY(nx[i], ny[i], nz[i]), c::F32_brdfBasisTangentY(nx[i], ny[i], nz[i]));
		terms &= Test_brdfNear(brdfBasisTangentZ(nx[i], nz[i]), c::F32_brdfBasisTangentZ(nx[i], nz[i]));

		const F32x4 n(nx[i], ny[i], nz[i], 0);
		const F32x4x4 frame = brdfBasis(n);
		const c::F32x4x4 frameC = c::F32x4x4_brdfBasis(n.handle());

		terms &= Test_brdfNear(brdfCosineHemisphere(u1[i], u2[i]), c::F32x4_brdfCosineHemisphere(u1[i], u2[i]));

		for(c::U8 r = 0; r < 4; ++r)
			terms &= Test_brdfNear(frame[r], frameC.v[r], true);

		terms &= Test_brdfNearSum(brdfRefractCosine(cosIL, etaL)[i], brdfRefractCosine(cosI[i], eta[i]));
		terms &= Test_brdfNearSum(brdfFresnelDielectric(cosIL, etaL)[i], brdfFresnelDielectric(cosI[i], eta[i]));
		terms &= Test_brdfNear(brdfCosineHemisphereX(u1L, u2L)[i], brdfCosineHemisphereX(u1[i], u2[i]));
		terms &= Test_brdfNear(brdfCosineHemisphereY(u1L, u2L)[i], brdfCosineHemisphereY(u1[i], u2[i]));
		terms &= Test_brdfNear(brdfCosineHemisphereZ(u1L)[i], brdfCosineHemisphereZ(u1[i]));
		terms &= Test_brdfNear(brdfCosineHemispherePdf(u1L)[i], brdfCosineHemispherePdf(u1[i]));
		terms &= Test_brdfNear(brdfBasisSign(nzL)[i], brdfBasisSign(nz[i]));
		terms &= Test_brdfNear(brdfBasisA(nzL)[i], brdfBasisA(nz[i]));
		terms &= Test_brdfNear(brdfBasisBitangentX(nxL, nyL, nzL)[i], brdfBasisBitangentX(nx[i], ny[i], nz[i]));
		terms &= Test_brdfNearSum(brdfBasisBitangentY(nyL, nzL)[i], brdfBasisBitangentY(ny[i], nz[i]));
		terms &= Test_brdfNear(brdfBasisBitangentZ(nyL)[i], brdfBasisBitangentZ(ny[i]));
		terms &= Test_brdfNearSum(brdfBasisTangentX(nxL, nzL)[i], brdfBasisTangentX(nx[i], nz[i]));
		terms &= Test_brdfNear(brdfBasisTangentY(nxL, nyL, nzL)[i], brdfBasisTangentY(nx[i], ny[i], nz[i]));
		terms &= Test_brdfNear(brdfBasisTangentZ(nxL, nzL)[i], brdfBasisTangentZ(nx[i], nz[i]));
	}

	Test_assert(t, "the boundary, sampling and basis forwarders give the C terms", terms);

	const F32x4 wi(0.36f, 0.48f, 0.8f, 0), normal(0, 0.6f, 0.8f, 0);
	c::Bool refract = true;

	for(c::U8 i = 0; i < 4; ++i) {

		const F32x4 got = brdfRefract(wi, normal, cosI[i], eta[i]);

		refract &= Test_brdfNear(got, c::F32x4_brdfRefract(wi.handle(), normal.handle(), cosI[i], eta[i]), true);

		for(c::U8 j = 0; j < 3; ++j) {
			const F32x4 channel = brdfRefractLanes(F32x4(wi[j]), F32x4(normal[j]), cosIL, etaL);
			refract &= Test_brdfNearSum(channel[i], brdfRefract(wi, normal, cosI[i], eta[i])[j]);
		}
	}

	Test_assert(t, "the refract forwarders give the C term and agree on a channel", refract);

	Test_assert(
		t, "the boundary arguments are told apart",
		!Test_brdfNear(brdfFresnelDielectric(cosI[1], eta[1]), brdfFresnelDielectric(eta[1], cosI[1])) &&
		!Test_brdfNear(brdfRefractCosine(cosI[1], eta[1]), brdfRefractCosine(eta[1], cosI[1])) &&
		!Test_brdfNear(brdfCosineHemisphereX(u1[1], u2[1]), brdfCosineHemisphereX(u2[1], u1[1])) &&
		!Test_brdfNear(brdfBasisTangentY(nx[1], ny[1], nz[1]), brdfBasisTangentY(nz[1], ny[1], nx[1])) &&
		!Test_brdfNear(brdfBasisBitangentY(ny[1], nz[1]), brdfBasisBitangentY(nz[1], ny[1])) &&
		!Test_brdfNear(brdfRefract(wi, normal, cosI[1], eta[1]), brdfRefract(normal, wi, cosI[1], eta[1])) &&
		!Test_brdfNear(brdfRefract(wi, normal, cosI[1], eta[1]), brdfRefract(wi, normal, eta[1], cosI[1]))
	);

	//V is symmetric in nol and nov, so the swaps are of the pairs that aren't

	Test_assert(
		t, "the arguments are told apart",
		!Test_brdfNear(brdfLightFalloff(d2[1], radius[1]), brdfLightFalloff(radius[1], d2[1])) &&
		!Test_brdfNear(brdfFresnelSchlickF90(f0, f90, voh[1]), brdfFresnelSchlickF90(f90, f0, voh[1])) &&
		!Test_brdfNear(brdfVisibilitySmithGgx(nol[1], nov[1], 0.1f), brdfVisibilitySmithGgx(nol[1], 0.1f, nov[1])) &&
		!Test_brdfNear(brdfDistanceGgx(noh[1], 0.5f), brdfDistanceGgx(0.5f, noh[1]))
	);
}
