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

//graphics/test/shaders/test_mat_inverse.hlsl
//
//F32x4x4_inverse against its CPU twin.
//The result starts as 1 to 16, so a refused inverse shows it left it alone.

#include "@types.hlsli"
#include "@mat.hlsli"

ByteAddressBuffer input;
RWByteAddressBuffer output;

struct MatInversePush {
	U32 count;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT MatInversePush _push;

[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	if(i >= _push.count)
		return;

	const U32 at = i * 4 * 16;

	const F32x4x4 m = input.Load<F32x4x4>(at);

	F32x4x4 inv = F32x4x4(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16);

	const Bool ok = F32x4x4_inverse(m, inv);

	const U32 result0 = i * 5 * 16;

	output.Store<F32x4x4>(result0, inv);
	output.Store<U32x4>(result0 + 64, U32x4(ok ? 1 : 0, 0, 0, 0));
}
