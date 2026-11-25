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

//Two standalone stages in one file; only the vertex one enables 16BitTypes. Exactly one of the two produced
//binaries may carry that extension bit (per-entrypoint extension isolation).

[[oxc::extension("16BitTypes")]]
[[oxc::model("6.6")]]
[[oxc::stage("vertex")]]
float4 mainA(uint i : SV_VertexID) : SV_Position { half h = (half) i; return h.xxxx; }

[[oxc::stage("pixel")]]
float4 mainB() : SV_Target { return 1; }
