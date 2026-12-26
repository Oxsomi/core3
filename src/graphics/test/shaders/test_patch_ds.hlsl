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

//Factors are 1, so the barycentric mix of the three clip space corners lands back on those corners

struct PatchPoint {
	F32x4 pos : TEXCOORD0;
};

struct PatchFactors {
	F32 edges[3] : SV_TessFactor;
	F32 inside   : SV_InsideTessFactor;
};

[[oxc::stage("domain")]]
[domain("tri")]
F32x4 main(
	PatchFactors factors,
	F32x3 location : SV_DomainLocation,
	const OutputPatch<PatchPoint, 3> patch
) : SV_Position {
	return patch[0].pos * location.x + patch[1].pos * location.y + patch[2].pos * location.z;
}
