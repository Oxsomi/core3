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

struct [raypayload] Payload {
	float3 color : write(caller, closesthit, miss) : read(caller);
	float  hitT  : write(caller, closesthit, miss) : read(caller);
};

RaytracingAccelerationStructure tlas;
RWStructuredBuffer<float4> outBuf;

[[oxc::extension("PAQ")]]
[[oxc::model("6.6")]]
[shader("raygeneration")]
void mainRaygen() {
	RayDesc ray = { float3(0, 0, 0), 0, float3(0, 0, -1), 1e6 };
	Payload payload;
	payload.color = float3(0, 0, 0);
	payload.hitT = -1;
	TraceRay(tlas, RAY_FLAG_NONE, 0xFF, 0, 0, 0, ray, payload);
	outBuf[0] = float4(payload.color, payload.hitT);
}

[[oxc::extension("PAQ")]]
[[oxc::model("6.6")]]
[shader("closesthit")]
void mainClosestHit(inout Payload payload, BuiltInTriangleIntersectionAttributes attr) {
	payload.color = float3(1, 1, 1);
	payload.hitT = RayTCurrent();
}
