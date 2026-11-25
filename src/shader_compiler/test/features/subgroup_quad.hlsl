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

//SubgroupOperations rides along for the DXIL variant: any wave intrinsic sets the one generic WAVE_OPS
// reflection flag, which maps to SubgroupOperations and has to be declared for processDXIL to accept it.

//A pixel shader is where quad ops need NOTHING but the quad capability: the 2x2 is implicit in the stage,
// so this isolates SubgroupQuad from ComputeDeriv (see subgroup_quad_compute.hlsl for the other half).

[[oxc::extension("SubgroupQuad", "SubgroupOperations")]]
[[oxc::model("6.5")]]
[[oxc::stage("pixel")]]
float4 main(float4 pos : SV_Position) : SV_Target {
	float v = pos.x + pos.y;
	return float4(QuadReadAcrossX(v), QuadReadAcrossY(v), QuadReadAcrossDiagonal(v), 1);   //OpGroupNonUniformQuadSwap
}
