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

#include "@types.hlsli"

//Launches one mesh group that gets the value from the constant buffer
//The payload is two words: DXC's library link refuses one of a single word as larger than declared (8 against 4)

struct Params { U32 leftHalf; };

struct Payload { U32 leftHalf; U32 padding; };

ConstantBuffer<Params> params;

groupshared Payload payload;

[shader("amplification")]
[numthreads(1, 1, 1)]
void main() {
	payload.leftHalf = params.leftHalf;
	payload.padding = 0;
	DispatchMesh(1, 1, 1, payload);
}
