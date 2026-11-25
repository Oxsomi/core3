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

//tools/oxc3_cli/shaders/profile_gpu_fill.hlsl
//
//Writes the whole work buffer before any `OxC3 profile gpu_*` kernel reads it, since nothing may read unwritten memory.
//Every U32x4 is hashed from its index, so no stretch is uniform for hardware that compresses uniform data to read faster.

#include "profile_gpu_common.hlsli"

RWByteAddressBuffer profileWork : register(u2, space0);

[shader("compute")]
[numthreads(256, 1, 1)]
void fillWork(U32 i : SV_DispatchThreadID) {
	[loop]
	for(U32 at = i; at <= _push.bufferMask; at += _push.threads) {
		const U32 h = at * 0x9E3779B9u;
		profileWork.Store<U32x4>(at << 4, U32x4(h, h ^ 0x85EBCA6Bu, ~h, h * 0xC2B2AE35u));
	}
}
