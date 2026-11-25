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

//Extensions OxC3 doesn't recognize, compiled and never run: a rasterizer ordered view, which DXIL marks with a
// requirement flag and SPIR-V with SPV_EXT_fragment_shader_interlock and its capability, none of which oiSH has an
// extension for.
//unsafe_extension_refused.hlsl is the same shader without the marker, which has to fail on both backends.

RasterizerOrderedTexture2D<float4> rov;

[[oxc::extension("UnsafeExtensionExecution")]]
[[oxc::stage("pixel")]]
float4 main(float4 pos : SV_Position) : SV_Target {
	const uint2 at = uint2(pos.xy);
	const float4 previous = rov[at];
	rov[at] = previous + 1;
	return previous;
}
