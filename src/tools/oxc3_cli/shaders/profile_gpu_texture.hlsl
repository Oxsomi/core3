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

//tools/oxc3_cli/shaders/profile_gpu_texture.hlsl
//
//The sampling kernel of `OxC3 profile gpu_texture`, for the rates the texture units filter and gather at.
//The draws have their own file: DXIL gathers a file's globals into one $Globals buffer, so one push constant block per file.

#include "@types.hlsli"

//Mirrored by ProfileGpuTexelPush.

struct TexelPush {
	U32 iterations;
	F32 uvScale;          //1 / the texture's side
	F32x2 step;           //In texels
};

PUSH_CONSTANT TexelPush _push;

Texture2D<F32x4> profileTexture : register(t0, space0);
SamplerState profileSampler : register(s1, space0);
RWByteAddressBuffer profileOutput : register(u2, space0);

//A group walks a 16 x 16 tile, neighboring threads on neighboring texels as in a pixel shader.
//Each sample moves the walk a fraction of a texel per axis, so bilinear filtering blends four texels.
//The GATHER row gathers the red channels of the four texels around each sample instead.
//The walk comes from push constants, so no sample can be hoisted or folded.
//The sum is only stored if positive texels can't produce it, and storing all four channels keeps each one in the fetch.

#define TEXEL_SAMPLES 8

F32x4 profileFetch(F32x2 uv) {
	#ifdef $$GATHER
		if($$GATHER)
			return profileTexture.GatherRed(profileSampler, uv);
	#endif
	return profileTexture.SampleLevel(profileSampler, uv, 0);
}

[[oxc::uniforms(U32 GATHER = 0)]]
[[oxc::uniforms(U32 GATHER = 1)]]
[shader("compute")]
[numthreads(256, 1, 1)]
void sampleTexture(U32 i : SV_GroupIndex, U32x3 group : SV_GroupID) {

	const U32x2 tile = U32x2(group.x & 15, (group.x >> 4) & 15) << 4;
	const F32x2 step = _push.step * _push.uvScale;

	F32x2 uv = (F32x2(tile + U32x2(i & 15, i >> 4)) + 0.25) * _push.uvScale;
	F32x4 sum = 0.xxxx;

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		[unroll]
		for(U32 k = 0; k < TEXEL_SAMPLES; ++k)
			sum += profileFetch(uv + step * (F32) k);

		uv += step * TEXEL_SAMPLES;
	}

	if(sum.x == -1)
		profileOutput.Store4(0, asuint(sum));
}
