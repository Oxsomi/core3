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


#include "@types.hlsli"
#include "@color.hlsli"

//One 4:2:0 frame in two textures (R8 luma, RG8 chroma at half size).

struct VideoFramePush {
	U32 matrix;
	U32 range;
	U32 pad0;
	U32 pad1;
};

PUSH_CONSTANT VideoFramePush constants;

Texture2D<F32x4> yPlane : register(t0, space0);
Texture2D<F32x4> uvPlane : register(t1, space0);
SamplerState samp : register(s2, space0);

struct VideoFrameVarying {
	F32x4 pos : SV_POSITION;
	F32x2 uv : TEXCOORD0;
};

[shader("pixel")]
F32x4 main(VideoFrameVarying input) : SV_TARGET {

	F32x3 ycbcr = F32x3(
		yPlane.SampleLevel(samp, input.uv, 0).r,
		uvPlane.SampleLevel(samp, input.uv, 0).rg
	);

	return F32x4(
		ycbcrToRgb(ycbcr, (EColorMatrix) constants.matrix, (EColorRange) constants.range),
		1
	);
}
