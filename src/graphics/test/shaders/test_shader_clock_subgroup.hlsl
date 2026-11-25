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

//graphics/test/shaders/test_shader_clock_subgroup.hlsl
//
//The subgroup clock, read on either side of a loop the host checks so it can't fold away.
//A read may move to where its result is used, so each is stored at once and a memory barrier holds it on its side.

#include "@extension.ShaderClock.hlsli"

RWByteAddressBuffer output;

[[oxc::extension("ShaderClockSubgroup")]]
[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32x3 id : SV_DispatchThreadID) {

	const U32 at = id.x * 32;

	output.Store2(at, oxc::ReadClockSubgroup());

	DeviceMemoryBarrier();

	U32 value = id.x;

	for(U32 i = 0; i < 20000 + (id.x & 3); ++i) {
		value = value * 1664525u + 1013904223u;
		output.Store(at + 20, value);
	}

	DeviceMemoryBarrier();

	output.Store2(at + 8, oxc::ReadClockSubgroup());
	output.Store(at + 16, value);
}
