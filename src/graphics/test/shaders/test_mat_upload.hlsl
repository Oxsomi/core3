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

//A C F32x4x4 read through a cbuffer, a structured buffer and a ByteAddressBuffer, applied as mul(v, M).
//The CPU compares it with F32x4x4_transformPoint; a packing that differs from the C layout shows as the transposed result.
//Includes no bindless headers.

cbuffer matUploadConstants : register(b0, space0) {
	F32x4x4 cbufferMatrix;
	F32x4 probe;
};

struct MatUploadElement {
	F32x4 tag;
	F32x4x4 transform;
};

StructuredBuffer<MatUploadElement> matUploadStructured : register(t1, space0);   //The matrix is element 1
ByteAddressBuffer matUploadRaw : register(t2, space0);
RWByteAddressBuffer matUploadOutput : register(u3, space0);

[shader("compute")]
[numthreads(1, 1, 1)]
void main() {
	matUploadOutput.Store<F32x4>(0, mul(probe, cbufferMatrix));
	matUploadOutput.Store<F32x4>(16, mul(probe, matUploadStructured[1].transform));
	matUploadOutput.Store<F32x4>(32, mul(probe, matUploadRaw.Load<F32x4x4>(0)));
}
