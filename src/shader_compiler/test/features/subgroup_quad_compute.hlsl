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

//The same quad ops in COMPUTE, which is a strictly larger requirement than the pixel form.
//A quad is implicit in a pixel shader but not in a compute one, so DXC also emits a derivative group
// execution mode to say what the 2x2 is, and the shader needs ComputeDeriv on top of SubgroupQuad.
//Declaring only one of the two is what makes this fail, which is why both extensions exist separately.

//numthreads picks which mode DXC emits: X divisible by 4 with Y and Z of 1 gives the linear rules,
// X and Y both divisible by 2 gives the quad rules. Any other shape is invalid.

RWStructuredBuffer<float> _buf;

[[oxc::extension("SubgroupQuad", "ComputeDeriv", "SubgroupOperations")]]
[[oxc::model("6.6")]]
[[oxc::stage("compute")]]
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
	float v = (float) (id.x + id.y);
	_buf[id.x + id.y * 8] = QuadReadAcrossX(v) + QuadReadAcrossY(v);
}
