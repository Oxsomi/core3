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

//types/math/brdf.lane.hlsli
//
//The BRDF terms, written once over T, a float lane, and V, a color or direction. lane_gen.py makes the C and HLSL terms of
// them, every operation in the order written here.

//Perceptual roughness to alpha, roughness below minRoughness taken as minRoughness.

T brdfAlpha(T roughness, T minRoughness) {
	return pow2(max(roughness, minRoughness));
}

//GGX distribution (Walter et al. 2007): alpha^2 / (pi (noh^2 (alpha^2 - 1) + 1)^2).
//The textbook form cancels as noh nears 1, so the base is written as (1 - noh) (1 + noh) + (noh alpha)^2.
//Dividing before squaring keeps F16 in range.

T brdfDistanceGgx(T noh, T alpha) {
	T base = (1 - noh) * (1 + noh) + pow2(noh * alpha);
	return pow2(alpha / base) * INV_PI;
}

//Height correlated Smith GGX visibility G2 / (4 nol nov), Heitz 2014 in the form of Lagarde and de Rousiers 2014.

T brdfVisibilitySmithGgx(T nol, T nov, T alpha) {

	T alphaSq = pow2(alpha);
	T oneMinusAlphaSq = 1 - alphaSq;

	T viewTerm = nol * sqrt(pow2(nov) * oneMinusAlphaSq + alphaSq);
	T lightTerm = nov * sqrt(pow2(nol) * oneMinusAlphaSq + alphaSq);

	return 0.5 / (viewTerm + lightTerm + BRDF_VISIBILITY_EPSILON);
}

//Schlick 1994: (1 - voh)^5 in three multiplies.

T brdfSchlickWeight(T voh) {
	T x = 1 - voh;
	return pow2(pow2(x)) * x;
}

//Schlick Fresnel per channel, f0 the reflectance at normal incidence and f90 at grazing.

V brdfFresnelSchlickF90(V f0, V f90, T voh) {
	return f0 + (f90 - f0) * brdfSchlickWeight(voh);
}

//The same with f90 = 1.

V brdfFresnelSchlick(V f0, T voh) {
	return brdfFresnelSchlickF90(f0, V(1), voh);
}

//Lambert diffuse per channel, a product with 1 / pi rounded to F32.

V brdfLambert(V albedo) {
	return albedo * INV_PI;
}

//Inverse square falloff windowed to zero at the light's radius (Karis 2013), distance2 the squared distance.

T brdfLightFalloff(T distance2, T radius) {
	T window = max(1 - pow2(distance2 / pow2(radius)), 0);
	return pow2(window) / (distance2 + 1);
}

//The refracted cosine by Snell's law, 0 where no refracted ray exists (total internal reflection and the critical angle).
// cos(t)^2 is (cosI^2 + (eta - 1) (eta + 1)) / eta^2: 1 - sin(t)^2 rounds a small cosI^2 away at eta near 1.

T brdfRefractCosine(T cosI, T eta) {
	return sqrt(max((pow2(cosI) + (eta - 1) * (eta + 1)) / pow2(eta), 0));
}

//The exact unpolarized reflectance of a dielectric boundary, the mean of the squared s and p amplitudes.
//It is 1 for total internal reflection and at cosI 0, which is raised to BRDF_FRESNEL_MIN_COSINE so the divisions stay finite.

T brdfFresnelDielectric(T cosI, T eta) {

	T cosT = brdfRefractCosine(cosI, eta);
	T cosIn = max(cosI, BRDF_FRESNEL_MIN_COSINE);

	T etaCosT = eta * cosT;
	T etaCosI = eta * cosIn;

	T rs = (cosIn - etaCosT) / (cosIn + etaCosT);
	T rp = (etaCosI - cosT) / (etaCosI + cosT);

	return (pow2(rs) + pow2(rp)) * 0.5;
}

//The refracted direction, with wi toward where the light came from, n the unit normal on its side and cosI their dot product.
//Where there is none (brdfRefractCosine is 0) it is the mirror direction.

V brdfRefract(V wi, V n, T cosI, T eta) {

	T cosT = brdfRefractCosine(cosI, eta);
	T refracts = 0 < cosT;
	T invEta = 1 / eta;

	T wiWeight = select(refracts, -invEta, -1);
	T nWeight = select(refracts, cosI * invEta - cosT, 2 * cosI);

	return wi * wiWeight + n * nWeight;
}

//A cosine weighted direction around +z by Malley's method.
//The angle is 2 pi (u2 - 1/2), the usual 2 pi u2 turned half a turn.

T brdfCosineHemisphereX(T u1, T u2) {
	return sqrt(u1) * cosTurn(u2 - 0.5);
}

T brdfCosineHemisphereY(T u1, T u2) {
	return sqrt(u1) * sinTurn(u2 - 0.5);
}

T brdfCosineHemisphereZ(T u1) {
	return sqrt(1 - u1);
}

//The density of a sampled direction over solid angle, from its cosine.

T brdfCosineHemispherePdf(T cosine) {
	return cosine * INV_PI;
}

//The branchless orthonormal basis of a unit normal (Duff et al. 2017), with the sign of nz 1 for -0.

T brdfBasisSign(T nz) {
	return select(nz < 0, -1, 1);
}

T brdfBasisA(T nz) {
	return -1 / (brdfBasisSign(nz) + nz);
}

T brdfBasisBitangentX(T nx, T ny, T nz) {
	return nx * ny * brdfBasisA(nz);
}

T brdfBasisBitangentY(T ny, T nz) {
	return brdfBasisSign(nz) + pow2(ny) * brdfBasisA(nz);
}

T brdfBasisBitangentZ(T ny) {
	return -ny;
}

T brdfBasisTangentX(T nx, T nz) {
	return 1 + brdfBasisSign(nz) * pow2(nx) * brdfBasisA(nz);
}

T brdfBasisTangentY(T nx, T ny, T nz) {
	return brdfBasisSign(nz) * brdfBasisBitangentX(nx, ny, nz);
}

T brdfBasisTangentZ(T nx, T nz) {
	return -brdfBasisSign(nz) * nx;
}
