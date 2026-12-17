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

//The task pipeline's mesh stage: reads the payload and draws the LEFT half; a lost payload draws it all.
//Deliberately includes NO bindless headers.

struct Payload { U32 half; };

struct MeshVertex { F32x4 pos : SV_Position; };

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(1, 1, 1)]
void main(in payload Payload p, out vertices MeshVertex verts[4], out indices U32x3 tris[2]) {

	SetMeshOutputCounts(4, 2);

	const F32 right = p.half ? 0 : 1;

	verts[0].pos = F32x4(-1, -1, 0, 1);
	verts[1].pos = F32x4(right, -1, 0, 1);
	verts[2].pos = F32x4(right, 1, 0, 1);
	verts[3].pos = F32x4(-1, 1, 0, 1);
	tris[0] = U32x3(0, 1, 2);
	tris[1] = U32x3(0, 2, 3);
}
