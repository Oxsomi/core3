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

//samples/compute_readback/shaders/compute.hlsl
//
//Fills a U32 buffer with id * 3 + 1 so the readback check can prove the dispatch really ran. The
// buffer is bindless: its write handle rides in a push constant and the shader writes through it.

#include "@resources.hlsli"
#include "@buffer.hlsli"

//The handle and the value each thread stores are all the shader needs; one scalar block, no array,
// so the push constant size is exactly what is declared.
struct WritePush {
	U32 output;        //Bindless write handle of the output buffer
	U32 padding0;
};

PUSH_CONSTANT WritePush _push;

[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {
	setAtUniform(_push.output, i << 2, i * 3 + 1);
}
