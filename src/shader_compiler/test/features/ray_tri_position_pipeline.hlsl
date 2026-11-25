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

#include "@extensions.hlsli"

RWStructuredBuffer<float> buf;

struct [raypayload] Payload {
	float3 color : read(caller) : write(caller, closesthit);
};

//Ray-pipeline (closesthit) form of position fetch, reading the current hit triangle's object-space vertices.
[[oxc::extension("RayTriPosition")]]
[[oxc::model("6.10")]]
[shader("closesthit")]
void main(inout Payload payload, in BuiltInTriangleIntersectionAttributes attr) {
	oxc::TrianglePositions p = oxc::HitTrianglePositions();
	payload.color = p.p0 + p.p1 + p.p2 + float3(attr.barycentrics, 0);
	buf[0] = p.p0.x + p.p1.y + p.p2.z;
}
