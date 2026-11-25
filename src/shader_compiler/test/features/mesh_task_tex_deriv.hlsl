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

Texture2D<float4> tex;
SamplerState samp;

struct Vertex { float4 pos : SV_Position; };

[[oxc::extension("MeshTaskTexDeriv")]]
[[oxc::model("6.6")]]
[[oxc::stage("mesh")]]
[outputtopology("triangle")]
[numthreads(2, 2, 1)]
void main(out vertices Vertex verts[3], out indices uint3 tris[1]) {
	SetMeshOutputCounts(3, 1);
	verts[0].pos = tex.Sample(samp, float2(0.5, 0.5)); // implicit tex derivative in mesh stage
	verts[1].pos = float4(0, 0, 0, 1);
	verts[2].pos = float4(0, 0, 0, 1);
	tris[0] = uint3(0, 1, 2);
}
