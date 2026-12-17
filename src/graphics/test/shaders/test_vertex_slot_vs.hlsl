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

//Fullscreen triangle: position from slot 0, color from slot 2, slot 1 empty. The color input pins its
// SPIR-V location so it lands on the layout's attribute 2.

struct DepthLayerOutput {
	F32x4 pos : SV_POSITION;
	F32x4 color : TEXCOORD0;
};

[shader("vertex")]
DepthLayerOutput main(
	[[vk::location(0)]] F32x2 pos : TEXCOORD0,
	[[vk::location(2)]] F32x4 color : TEXCOORD2
) {
	DepthLayerOutput output;
	output.pos = F32x4(pos.x, pos.y, 0, 1);
	output.color = color;
	return output;
}