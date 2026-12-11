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

//Fullscreen triangle with y flipped into uv.

struct VideoFrameVarying {
	F32x4 pos : SV_POSITION;
	F32x2 uv : TEXCOORD0;
};

[shader("vertex")]
VideoFrameVarying main(U32 id : SV_VertexID) {

	U32 corner = id % 3;

	VideoFrameVarying output;
	output.pos = F32x4(corner == 1 ? 3 : -1, corner == 2 ? 3 : -1, 0, 1);
	output.uv = F32x2((output.pos.x + 1) * 0.5, (1 - output.pos.y) * 0.5);
	return output;
}
