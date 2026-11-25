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

//Packed 4 x 8 bit integer dot products: DXIL's Dot4AddI8Packed (shader model 6.4), SPIRV's OpSDot over
// PackedVectorFormat4x8Bit plus an integer add (SPV_KHR_integer_dot_product).
//The DotProduct and DotProductInput4x8BitPacked capabilities the SPIR-V declares map back to the shader extension.

[[oxc::extension("IntegerDot4x8")]]
[[oxc::model("6.5")]]
[[oxc::stage("compute")]]
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
	const uint a = buf[id.x * 3], b = buf[id.x * 3 + 1];
	buf[id.x * 3 + 2] = asuint(dot4add_i8packed(a, b, asint(buf[id.x * 3 + 2])));
}
