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

//tools/oxc3_cli/shaders/profile_gpu_overhead_draw.hlsl
//
//The empty draw of `OxC3 profile gpu_overhead`: a triangle without area, which the rasterizer drops after shading its corners.
//Only push constants say it has no area, so the draw can't be dropped.

#include "@types.hlsli"

//Mirrored by ProfileGpuOverheadDrawPush.

struct OverheadDrawPush {
	F32 scale;         //0, which puts every corner of the triangle on the same point
	U32x3 padding;
};

PUSH_CONSTANT OverheadDrawPush _push;

[shader("vertex")]
F32x4 emptyDrawVertex(U32 id : SV_VertexID) : SV_POSITION {
	const U32 corner = id % 3;
	return F32x4(F32x2(corner == 1 ? 1 : 0, corner == 2 ? 1 : 0) * _push.scale, 0, 1);
}

[shader("pixel")]
F32x4 emptyDrawPixel(F32x4 pos : SV_POSITION) : SV_TARGET {
	return F32x4(1, 1, 1, 1);
}
