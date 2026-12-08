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

//GroupNonUniformClustered has no oiSH extension, so a shader that declares it is refused whatever extension it declares.

RWStructuredBuffer<uint> buf;

[[vk::ext_capability(/* GroupNonUniformClustered */ 67)]]
[[vk::ext_instruction(/* OpGroupNonUniformIAdd */ 349)]]
uint op(uint scope, [[vk::ext_literal]] uint groupOperation, uint value, uint clusterSize);

[[oxc::extension("ShaderClockDevice")]]
[[oxc::model("6.5")]]
[[oxc::stage("compute")]]
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
	buf[id.x] = op(/* Subgroup */ 3, /* ClusteredReduce */ 3, buf[id.x], 4);
}
