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

//types/math/brdf.hpp
//
//Forwarders over the C BRDF terms for oxc::F32x4. The terms overload on their lane type: F32 is one sample, oxc::F32x4 four.
//The color and direction terms don't, since a color or direction and a lane are both an F32x4: brdfFresnelSchlick and
// brdfRefract take one sample, brdfFresnelSchlickLanes and brdfRefractLanes one channel of four.

#pragma once
#include "types/math/vec4f.hpp"
#include "types/math/mat.hpp"

namespace oxc {

	namespace c {
		#include "types/math/brdf.h"
	}

	using c::BRDF_MIN_ROUGHNESS;
	using c::BRDF_MIN_ROUGHNESS_F16;
	using c::BRDF_VISIBILITY_EPSILON;
	using c::BRDF_FRESNEL_MIN_COSINE;

	//One sample

	[[nodiscard]] inline c::F32 brdfAlpha(c::F32 roughness, c::F32 minRoughness) noexcept {
		return c::F32_brdfAlpha(roughness, minRoughness);
	}

	[[nodiscard]] inline c::F32 brdfDistanceGgx(c::F32 noh, c::F32 alpha) noexcept {
		return c::F32_brdfDistanceGgx(noh, alpha);
	}

	[[nodiscard]] inline c::F32 brdfVisibilitySmithGgx(c::F32 nol, c::F32 nov, c::F32 alpha) noexcept {
		return c::F32_brdfVisibilitySmithGgx(nol, nov, alpha);
	}

	[[nodiscard]] inline c::F32 brdfSchlickWeight(c::F32 voh) noexcept { return c::F32_brdfSchlickWeight(voh); }

	[[nodiscard]] inline c::F32 brdfLightFalloff(c::F32 distance2, c::F32 radius) noexcept {
		return c::F32_brdfLightFalloff(distance2, radius);
	}

	[[nodiscard]] inline F32x4 brdfFresnelSchlickF90(const F32x4 &f0, const F32x4 &f90, c::F32 voh) noexcept {
		return c::F32x4_brdfFresnelSchlickF90(f0.handle(), f90.handle(), voh);
	}

	[[nodiscard]] inline F32x4 brdfFresnelSchlick(const F32x4 &f0, c::F32 voh) noexcept {
		return c::F32x4_brdfFresnelSchlick(f0.handle(), voh);
	}

	[[nodiscard]] inline F32x4 brdfLambert(const F32x4 &albedo) noexcept { return c::F32x4_brdfLambert(albedo.handle()); }

	[[nodiscard]] inline c::F32 brdfRefractCosine(c::F32 cosI, c::F32 eta) noexcept {
		return c::F32_brdfRefractCosine(cosI, eta);
	}

	[[nodiscard]] inline c::F32 brdfFresnelDielectric(c::F32 cosI, c::F32 eta) noexcept {
		return c::F32_brdfFresnelDielectric(cosI, eta);
	}

	[[nodiscard]] inline c::F32 brdfCosineHemisphereX(c::F32 u1, c::F32 u2) noexcept {
		return c::F32_brdfCosineHemisphereX(u1, u2);
	}

	[[nodiscard]] inline c::F32 brdfCosineHemisphereY(c::F32 u1, c::F32 u2) noexcept {
		return c::F32_brdfCosineHemisphereY(u1, u2);
	}

	[[nodiscard]] inline c::F32 brdfCosineHemisphereZ(c::F32 u1) noexcept { return c::F32_brdfCosineHemisphereZ(u1); }

	[[nodiscard]] inline c::F32 brdfCosineHemispherePdf(c::F32 cosine) noexcept {
		return c::F32_brdfCosineHemispherePdf(cosine);
	}

	[[nodiscard]] inline c::F32 brdfBasisSign(c::F32 nz) noexcept { return c::F32_brdfBasisSign(nz); }

	[[nodiscard]] inline c::F32 brdfBasisA(c::F32 nz) noexcept { return c::F32_brdfBasisA(nz); }

	[[nodiscard]] inline c::F32 brdfBasisBitangentX(c::F32 nx, c::F32 ny, c::F32 nz) noexcept {
		return c::F32_brdfBasisBitangentX(nx, ny, nz);
	}

	[[nodiscard]] inline c::F32 brdfBasisBitangentY(c::F32 ny, c::F32 nz) noexcept {
		return c::F32_brdfBasisBitangentY(ny, nz);
	}

	[[nodiscard]] inline c::F32 brdfBasisBitangentZ(c::F32 ny) noexcept { return c::F32_brdfBasisBitangentZ(ny); }

	[[nodiscard]] inline c::F32 brdfBasisTangentX(c::F32 nx, c::F32 nz) noexcept { return c::F32_brdfBasisTangentX(nx, nz); }

	[[nodiscard]] inline c::F32 brdfBasisTangentY(c::F32 nx, c::F32 ny, c::F32 nz) noexcept {
		return c::F32_brdfBasisTangentY(nx, ny, nz);
	}

	[[nodiscard]] inline c::F32 brdfBasisTangentZ(c::F32 nx, c::F32 nz) noexcept { return c::F32_brdfBasisTangentZ(nx, nz); }

	[[nodiscard]] inline F32x4 brdfRefract(const F32x4 &wi, const F32x4 &n, c::F32 cosI, c::F32 eta) noexcept {
		return c::F32x4_brdfRefract(wi.handle(), n.handle(), cosI, eta);
	}

	[[nodiscard]] inline F32x4 brdfCosineHemisphere(c::F32 u1, c::F32 u2) noexcept {
		return c::F32x4_brdfCosineHemisphere(u1, u2);
	}

	[[nodiscard]] inline F32x4x4 brdfBasis(const F32x4 &n) noexcept { return c::F32x4x4_brdfBasis(n.handle()); }

	//Four samples, one per lane

	[[nodiscard]] inline F32x4 brdfAlpha(const F32x4 &roughness, const F32x4 &minRoughness) noexcept {
		return c::F32x4_brdfAlpha(roughness.handle(), minRoughness.handle());
	}

	[[nodiscard]] inline F32x4 brdfDistanceGgx(const F32x4 &noh, const F32x4 &alpha) noexcept {
		return c::F32x4_brdfDistanceGgx(noh.handle(), alpha.handle());
	}

	[[nodiscard]] inline F32x4 brdfVisibilitySmithGgx(const F32x4 &nol, const F32x4 &nov, const F32x4 &alpha) noexcept {
		return c::F32x4_brdfVisibilitySmithGgx(nol.handle(), nov.handle(), alpha.handle());
	}

	[[nodiscard]] inline F32x4 brdfSchlickWeight(const F32x4 &voh) noexcept { return c::F32x4_brdfSchlickWeight(voh.handle()); }

	[[nodiscard]] inline F32x4 brdfLightFalloff(const F32x4 &distance2, const F32x4 &radius) noexcept {
		return c::F32x4_brdfLightFalloff(distance2.handle(), radius.handle());
	}

	[[nodiscard]] inline F32x4 brdfFresnelSchlickF90Lanes(const F32x4 &f0, const F32x4 &f90, const F32x4 &voh) noexcept {
		return c::F32x4_brdfFresnelSchlickF90Lanes(f0.handle(), f90.handle(), voh.handle());
	}

	[[nodiscard]] inline F32x4 brdfFresnelSchlickLanes(const F32x4 &f0, const F32x4 &voh) noexcept {
		return c::F32x4_brdfFresnelSchlickLanes(f0.handle(), voh.handle());
	}

	[[nodiscard]] inline F32x4 brdfLambertLanes(const F32x4 &albedo) noexcept {
		return c::F32x4_brdfLambertLanes(albedo.handle());
	}

	[[nodiscard]] inline F32x4 brdfRefractCosine(const F32x4 &cosI, const F32x4 &eta) noexcept {
		return c::F32x4_brdfRefractCosine(cosI.handle(), eta.handle());
	}

	[[nodiscard]] inline F32x4 brdfFresnelDielectric(const F32x4 &cosI, const F32x4 &eta) noexcept {
		return c::F32x4_brdfFresnelDielectric(cosI.handle(), eta.handle());
	}

	[[nodiscard]] inline F32x4 brdfCosineHemisphereX(const F32x4 &u1, const F32x4 &u2) noexcept {
		return c::F32x4_brdfCosineHemisphereX(u1.handle(), u2.handle());
	}

	[[nodiscard]] inline F32x4 brdfCosineHemisphereY(const F32x4 &u1, const F32x4 &u2) noexcept {
		return c::F32x4_brdfCosineHemisphereY(u1.handle(), u2.handle());
	}

	[[nodiscard]] inline F32x4 brdfCosineHemisphereZ(const F32x4 &u1) noexcept {
		return c::F32x4_brdfCosineHemisphereZ(u1.handle());
	}

	[[nodiscard]] inline F32x4 brdfCosineHemispherePdf(const F32x4 &cosine) noexcept {
		return c::F32x4_brdfCosineHemispherePdf(cosine.handle());
	}

	[[nodiscard]] inline F32x4 brdfBasisSign(const F32x4 &nz) noexcept { return c::F32x4_brdfBasisSign(nz.handle()); }

	[[nodiscard]] inline F32x4 brdfBasisA(const F32x4 &nz) noexcept { return c::F32x4_brdfBasisA(nz.handle()); }

	[[nodiscard]] inline F32x4 brdfBasisBitangentX(const F32x4 &nx, const F32x4 &ny, const F32x4 &nz) noexcept {
		return c::F32x4_brdfBasisBitangentX(nx.handle(), ny.handle(), nz.handle());
	}

	[[nodiscard]] inline F32x4 brdfBasisBitangentY(const F32x4 &ny, const F32x4 &nz) noexcept {
		return c::F32x4_brdfBasisBitangentY(ny.handle(), nz.handle());
	}

	[[nodiscard]] inline F32x4 brdfBasisBitangentZ(const F32x4 &ny) noexcept {
		return c::F32x4_brdfBasisBitangentZ(ny.handle());
	}

	[[nodiscard]] inline F32x4 brdfBasisTangentX(const F32x4 &nx, const F32x4 &nz) noexcept {
		return c::F32x4_brdfBasisTangentX(nx.handle(), nz.handle());
	}

	[[nodiscard]] inline F32x4 brdfBasisTangentY(const F32x4 &nx, const F32x4 &ny, const F32x4 &nz) noexcept {
		return c::F32x4_brdfBasisTangentY(nx.handle(), ny.handle(), nz.handle());
	}

	[[nodiscard]] inline F32x4 brdfBasisTangentZ(const F32x4 &nx, const F32x4 &nz) noexcept {
		return c::F32x4_brdfBasisTangentZ(nx.handle(), nz.handle());
	}

	[[nodiscard]] inline F32x4 brdfRefractLanes(const F32x4 &wi, const F32x4 &n, const F32x4 &cosI, const F32x4 &eta) noexcept {
		return c::F32x4_brdfRefractLanes(wi.handle(), n.handle(), cosI.handle(), eta.handle());
	}
}
