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

//UAV

RWByteAddressBuffer output1;
RWByteAddressBuffer output2;
RWByteAddressBuffer output3      : register(u0);
RWByteAddressBuffer output4      : register(space1);
RWByteAddressBuffer output5      : SEMA;
RWByteAddressBuffer output6;
RWByteAddressBuffer output7      : register(u1);
RWByteAddressBuffer output8[12]  : register(u3);
RWByteAddressBuffer output9[12];
RWByteAddressBuffer output10[33] : register(space1);
RWByteAddressBuffer output11[33] : register(space2);
RWByteAddressBuffer output12[33] : register(u0, space2);

//SRV

StructuredBuffer<float> test;
ByteAddressBuffer input13 : SEMA;
ByteAddressBuffer input14;
ByteAddressBuffer input15       : register(t0);
ByteAddressBuffer input16[12]   : register(t3);
ByteAddressBuffer input17[2]    : register(space1);
ByteAddressBuffer input18[12]   : register(t1, space1);
ByteAddressBuffer input19[3]    : register(space1);
ByteAddressBuffer input20       : register(space1);

//Sampler

SamplerState sampler0;
SamplerState sampler1;
SamplerState sampler2           : register(s0);
SamplerState sampler3           : register(space1);
SamplerState sampler4           : register(s0, space1);

//CBV

cbuffer test : register(b0) { float a; };
cbuffer test2 { float b; };
cbuffer test3 : register(space1) { float c; };
cbuffer test4 : register(space1) { float d; };

float e;

[[oxc::stage("compute")]]
[numthreads(16, 16, 1)]
void main(uint id : SV_DispatchThreadID) {
	output2.Store(id * 4, 1);       //Only use 1 output, but this won't result into output2 receiving wrong bindings
}
