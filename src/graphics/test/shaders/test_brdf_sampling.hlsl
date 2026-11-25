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

//graphics/test/shaders/test_brdf_sampling.hlsl
//
//The dielectric Fresnel, refraction, cosine hemisphere sampling and basis terms against their CPU twins; PRECISE picks
// the Precise forms.

#include "@types.hlsli"
#include "@brdf.hlsli"

ByteAddressBuffer input;
RWByteAddressBuffer output;

struct BrdfSamplingPush {
	U32 count;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT BrdfSamplingPush _push;

//A define rather than a uniform: a uniform's dead branch is still in the source and can change how the other row compiles.

[[oxc::defines("PRECISE" = "0")]]
[[oxc::defines("PRECISE" = "1")]]
[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	if(i >= _push.count)
		return;

	const U32 at = i * 3 * 16;

	const F32x4 boundary = input.Load<F32x4>(at);
	const F32x3 n = input.Load<F32x4>(at + 16).xyz;
	const F32x3 wi = input.Load<F32x4>(at + 32).xyz;

	const F32 cosI = boundary.x, eta = boundary.y, u1 = boundary.z, u2 = boundary.w;
	const U32 result = i * 5 * 16;

	#if $PRECISE

		const F32x3 sample = brdfCosineHemispherePrecise(u1, u2);
		const F32x3x3 frame = brdfBasisPrecise(n);

		output.Store<U32x4>(result, asuint(F32x4(
			brdfRefractCosinePrecise(cosI, eta), brdfFresnelDielectricPrecise(cosI, eta), sample.xy
		)));

		output.Store<U32x4>(result + 16, asuint(F32x4(
			sample.z, brdfCosineHemispherePdfPrecise(cosI), brdfBasisSignPrecise(n.z), brdfBasisAPrecise(n.z)
		)));

		output.Store<U32x4>(result + 32, asuint(F32x4(frame[1], frame[0].x)));
		output.Store<U32x4>(result + 48, asuint(F32x4(frame[0].yz, lane_sinTurn(u2 - 0.5), lane_cosTurn(u2 - 0.5))));
		output.Store<U32x4>(result + 64, asuint(F32x4(brdfRefractPrecise(wi, n, cosI, eta), 0)));

	#else

		const F32x3 sample = brdfCosineHemisphere(u1, u2);
		const F32x3x3 frame = brdfBasis(n);

		output.Store<U32x4>(result, asuint(F32x4(brdfRefractCosine(cosI, eta), brdfFresnelDielectric(cosI, eta), sample.xy)));

		output.Store<U32x4>(result + 16, asuint(F32x4(
			sample.z, brdfCosineHemispherePdf(cosI), brdfBasisSign(n.z), brdfBasisA(n.z)
		)));

		output.Store<U32x4>(result + 32, asuint(F32x4(frame[1], frame[0].x)));
		output.Store<U32x4>(result + 48, asuint(F32x4(frame[0].yz, laneFast_sinTurn(u2 - 0.5), laneFast_cosTurn(u2 - 0.5))));
		output.Store<U32x4>(result + 64, asuint(F32x4(brdfRefract(wi, n, cosI, eta), 0)));

	#endif
}
