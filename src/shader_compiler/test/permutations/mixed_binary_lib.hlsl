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

//Three RT entrypoints in one shared lib compile, each restricted to a different backend set via oxc::binary.
//The driver must filter per entrypoint at link time: raygen = both; miss = spv only; closesthit = dxil only.
//So SPIRV keeps {mainRaygen, mainMiss}, DXIL keeps {mainRaygen, mainCH}.

RWStructuredBuffer<float> o;
struct Payload { float v; };

[shader("raygeneration")]
void mainRaygen() { o[0] = 1; }

[[oxc::binary("spv")]]
[shader("miss")]
void mainMiss(inout Payload p) { p.v = 0; }

[[oxc::binary("dxil")]]
[shader("closesthit")]
void mainCH(inout Payload p, BuiltInTriangleIntersectionAttributes a) { p.v = 1; }
