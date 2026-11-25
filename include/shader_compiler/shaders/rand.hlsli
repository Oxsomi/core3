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

//shader_compiler/shaders/rand.hlsli
//
//The PCG hash and what draws from it, bit for bit the twin of Random_pcgHash, Random_pcgSeed and Random_pcgFloat, which
// describe it.

#pragma once
#include "@types.hlsli"

U32 pcgHash(U32 v) {
	const U32 state = v * 747796405u + 2891336453u;
	const U32 word = ((state >> ((state >> 28) + 4)) ^ state) * 277803737u;
	return (word >> 22) ^ word;
}

U32 pcgSeed(U32 pixel, U32 sample, U32 bounce) {
	return pcgHash(pixel + pcgHash(sample + pcgHash(bounce)));
}

F32 pcgFloat(U32 hash) { return (F32) (hash >> 8) * (1.f / 16777216.f); }
