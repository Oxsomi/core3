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

//tools/oxc3_cli/shaders/profile_gpu_texture_fill.hlsl
//
//The fill rate draws of `OxC3 profile gpu_texture`.

#include "@types.hlsli"

//Mirrored by ProfileGpuFillPush.

struct FillPush {
	F32x4 color;          //Alpha 0.5, so blending mixes rather than replaces
};

PUSH_CONSTANT FillPush _push;

//A triangle covering the target from the vertex id alone; every instance is another layer over it.

[shader("vertex")]
F32x4 fillVertex(U32 id : SV_VertexID) : SV_POSITION {
	return F32x4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}

//The color comes from push constants, so nothing about the write is known before the draw.
//A pixel that may be discarded can't hide earlier layers, so hidden surface removal still shades and writes every layer.
//The alpha is never negative, so nothing is discarded.

[shader("pixel")]
F32x4 fillPixel(F32x4 position : SV_POSITION) : SV_TARGET {

	if(_push.color.a < 0)
		discard;

	return _push.color;
}
