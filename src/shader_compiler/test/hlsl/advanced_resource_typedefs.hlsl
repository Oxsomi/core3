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

typedef float f32;

typedef RWByteAddressBuffer rwbab;
typedef ByteAddressBuffer bab;
typedef StructuredBuffer<float> sbuffloat;
typedef StructuredBuffer<f32> sbuffloat32;
typedef Texture2D texx;
typedef Texture2D<float> texxf;
typedef Texture2D<f32> texxf32;
typedef TextureCube texxc;
typedef TextureCube<float> texxfc;
typedef TextureCube<f32> texxf32c;
typedef SamplerState smp;

RWByteAddressBuffer output;
rwbab output1;

StructuredBuffer<float> test;
sbuffloat test1;
StructuredBuffer<f32> test2;
sbuffloat32 test3;

ByteAddressBuffer input;
bab input1;

Texture2D tex;
Texture2D<float> tex2;
Texture2D<f32> tex3;
texx tex4;
texxf tex5;
texxf32 tex6;

TextureCube texc;
TextureCube<float> tex2c;
TextureCube<f32> tex3c;
texxc tex4c;
texxfc tex5c;
texxf32c tex6c;

SamplerState sampler0;
smp sampler1;

[[oxc::stage("compute")]]
[numthreads(16, 16, 1)]
void main() { }
