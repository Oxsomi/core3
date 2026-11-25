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

RWByteAddressBuffer output1;
RWByteAddressBuffer output2;
RWByteAddressBuffer output3 : register(u0);
RWByteAddressBuffer output4 : register(space1);
RWByteAddressBuffer output5 : SEMA;
RWByteAddressBuffer output6;
RWByteAddressBuffer output7 : register(u1);
RWByteAddressBuffer output8[12] : register(u3);
RWByteAddressBuffer output9[12];
RWByteAddressBuffer output10[33] : register(space1);
RWByteAddressBuffer output11[33] : register(space2);
RWByteAddressBuffer output12[33] : register(u0, space2);
StructuredBuffer<float> test;

[[oxc::stage("compute")]]
[numthreads(16, 16, 1)]
void main(uint id : SV_DispatchThreadID) {
	output2.Store<uint>(id * 4, 1);
}
