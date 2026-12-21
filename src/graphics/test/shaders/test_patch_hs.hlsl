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

//Every tessellation factor is 1, so the domain stage sees exactly the control points that came in

struct PatchPoint {
	F32x4 pos : TEXCOORD0;
};

struct PatchFactors {
	F32 edges[3] : SV_TessFactor;
	F32 inside   : SV_InsideTessFactor;
};

PatchFactors patchFactors(InputPatch<PatchPoint, 3> patch) {

	PatchFactors factors;
	factors.edges[0] = 1;
	factors.edges[1] = 1;
	factors.edges[2] = 1;
	factors.inside = 1;
	return factors;
}

[[oxc::stage("hull")]]
[domain("tri")]
[partitioning("integer")]
[outputtopology("triangle_cw")]
[outputcontrolpoints(3)]
[patchconstantfunc("patchFactors")]
PatchPoint main(InputPatch<PatchPoint, 3> patch, U32 id : SV_OutputControlPointID) {
	return patch[id];
}
