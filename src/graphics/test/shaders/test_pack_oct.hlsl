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

//graphics/test/shaders/test_pack_oct.hlsl
//
//The octahedral and normal packers against their CPU twins, on the cases of the other pack entry.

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
	const F32x4 uv = input.Load<F32x4>(at + 48);

	const U32 result = i * 48;

	put(result + 26, packOct12(v.xyz));
	put(result + 27, packOct18(v.xyz));
	put(result + 28, packOct32(v.xyz));
	put(result + 29, unpackOct12(w.w));
	put(result + 32, unpackOct18(w.x));
	put(result + 35, unpackOct32(w.y));
	put(result + 38, packOctUnorm16(v.xyz));
	put(result + 40, unpackOctUnorm16(uv.xy));
	put(result + 43, packNormal17(v.xyz));
	put(result + 44, unpackNormal17(w.z));
}
