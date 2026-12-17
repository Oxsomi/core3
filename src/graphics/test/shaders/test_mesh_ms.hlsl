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

//A mesh stage emitting one fullscreen triangle counter clockwise: no input assembly, no descriptors.
//Deliberately includes NO bindless headers.

struct MeshVertex { F32x4 pos : SV_Position; };

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(1, 1, 1)]
void main(out vertices MeshVertex verts[3], out indices U32x3 tris[1]) {
	SetMeshOutputCounts(3, 1);
	verts[0].pos = F32x4(-1, -1, 0, 1);
	verts[1].pos = F32x4(3, -1, 0, 1);
	verts[2].pos = F32x4(-1, 3, 0, 1);
	tris[0] = U32x3(0, 1, 2);
}
