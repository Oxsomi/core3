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

//A pixel shader writing more than one render target, plus a non-zero default semantic index.
//
//The corpus had neither, which is how a backend divergence stayed invisible: the SPIR-V path used to discard
// the index of a default semantic, recording SV_Target1 as 0 while DXIL recorded 1. The two backends then
// disagreed on outputSemanticNames and could not be combined into one oiSH.
//TEXCOORD1 on the input is here for the same reason and breaks the same way.

struct MRTOutput {
	float4 a : SV_Target0;
	float4 b : SV_Target1;
};

[[oxc::stage("pixel")]]
MRTOutput main(float4 p : SV_Position, float2 uv : TEXCOORD1) {
	MRTOutput o;
	o.a = float4(p.xy, 0.0, 1.0);
	o.b = float4(uv, 1.0, 1.0);
	return o;
}
