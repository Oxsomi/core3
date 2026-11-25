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

RaytracingAccelerationStructure tlas;
RWStructuredBuffer<float> buf;

struct [raypayload] Payload {
	float t : read(caller) : write(caller, miss);
};

//Library form: a raygen tracing with the OMM ray flag through TraceRay.
//It has no ray query, so it only declares the capabilities and carries no OpacityMicromapIdKHR execution mode.

[[oxc::extension("RayMicromapOpacity")]]
[[oxc::model("6.9")]]
[shader("raygeneration")]
void main() {

	oxc::EnableOpacityMicromap();

	RayDesc r; r.Origin = float3(0, 0, 0); r.Direction = float3(0, 0, 1); r.TMin = 0; r.TMax = 1e30f;
	Payload p; p.t = 1;
	TraceRay(tlas, RAY_FLAG_FORCE_OMM_2_STATE, 0xFF, 0, 1, 0, r, p);
	buf[0] = p.t;
}
