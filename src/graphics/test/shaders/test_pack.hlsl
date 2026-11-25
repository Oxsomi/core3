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

//graphics/test/shaders/test_pack.hlsl
//
//The float, unorm and shared exponent packers against their CPU twins.
//The octahedral and normal packers have an entry of their own: one with both crashes a software adapter under GPU based
// validation.

#include "@types.hlsli"
#include "@pack.hlsli"

ByteAddressBuffer input;
RWByteAddressBuffer output;

struct PackPush {
	U32 count;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT PackPush _push;

template<typename T>
void put(U32 word, T value) {
	output.Store<T>(word * 4, value);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	if(i >= _push.count)
		return;

	const U32 at = i * 64;

	const F32x4 v = input.Load<F32x4>(at);
	const U32x4 w = input.Load<U32x4>(at + 16);
	const U32x4 bits = input.Load<U32x4>(at + 32);

	const U32 result = i * 48;

	put(result + 0, packF16(v.x));
	put(result + 1, unpackF16(w.x));
	put(result + 2, packF16x2(v.xy));
	put(result + 3, unpackF16x2(w.y));
	put(result + 5, packUnorm4x8(v));
	put(result + 6, unpackUnorm4x8(w.z));
	put(result + 10, packF21x3(v.xyz));
	put(result + 12, unpackF21x3(U32x2(w.x, w.w)));
	put(result + 15, packF21x3Stochastic(v.xyz, bits.xyz));
	put(result + 17, packRGB9E5(v.xyz));
	put(result + 18, unpackRGB9E5(w.y));
	put(result + 21, packRGB10A2(v));
	put(result + 22, unpackRGB10A2(w.z));
}
