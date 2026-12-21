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

RWStructuredBuffer<uint> buf;

//The compile defines __OXC_EXT_I8 for a declared I8, so a missing or misnamed define fails the compile

#ifndef __OXC_EXT_I8
	#error I8 is declared but __OXC_EXT_I8 isn't defined
#endif

//An instruction that only asks for the SPIR-V Int8 capability (inline SPIR-V), which the entry has to declare with the I8
// extension; DXIL has no 8 bit scalar type, so the entry compiles to SPIR-V only.

[[vk::ext_capability(/* Int8 */ 39)]]
[[vk::ext_instruction(/* OpNop */ 0)]]
void Int8_nop();

[[oxc::extension("I8")]]
[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main(uint id : SV_DispatchThreadID) {
	Int8_nop();
	buf[id] = buf[id] + 1;
}
