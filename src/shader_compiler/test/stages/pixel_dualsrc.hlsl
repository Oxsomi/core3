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

//Dual source blending's two outputs: both sit at LOCATION 0 on SPIR-V, told apart by the Index decoration
// the DUAL_SRC_TARGET1 macro applies, while DXIL reads the plain SV_Target1 as src1.
//The reflection has to land both backends on the same slots (0 and 1) or the two binaries can never merge
// into one oiSH, which is exactly what the combine test checks.

struct DualSrcOutput {
	DUAL_SRC_TARGET0 float4 src0 : SV_Target0;
	DUAL_SRC_TARGET1 float4 src1 : SV_Target1;
};

[[oxc::stage("pixel")]]
DualSrcOutput main(float4 p : SV_Position) {
	DualSrcOutput o;
	o.src0 = float4(p.xy, 0.0, 1.0);
	o.src1 = float4(0.5, 0.5, 0.5, 0.5);
	return o;
}
