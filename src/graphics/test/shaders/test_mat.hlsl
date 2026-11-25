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

//graphics/test/shaders/test_mat.hlsl
//
//The matrix builders against their CPU twins.

#include "@types.hlsli"
#include "@mat.hlsli"
#include "@camera.hlsli"

ByteAddressBuffer input;
RWByteAddressBuffer output;

struct MatPush {
	U32 count;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT MatPush _push;

void writeRow(U32 at, F32x4 row) { output.Store<U32x4>(at, asuint(row)); }

[shader("compute")]
[numthreads(64, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	if(i >= _push.count)
		return;

	const U32 at = i * 7 * 16;

	const F32x3 euler = input.Load<F32x4>(at).xyz;
	const F32x3 position = input.Load<F32x4>(at + 16).xyz;
	const F32x3 scale = input.Load<F32x4>(at + 32).xyz;
	const F32x3 eye = input.Load<F32x4>(at + 48).xyz;
	const F32x3 center = input.Load<F32x4>(at + 64).xyz;
	const F32x4 probe = F32x4(input.Load<F32x4>(at + 80).xyz, 1);
	const F32x4 proj = input.Load<F32x4>(at + 96);

	const F32x4x4 rotate = F32x4x4_rotate(euler);
	const F32x4x4 view = F32x4x4_view(position, euler);
	const F32x4x4 srt = F32x4x4_transformSRT(scale, euler, position);
	const F32x4x4 look = F32x4x4_lookAt(eye, center, F32x3(0, 1, 0));

	const U32 result = i * 33 * 16;
	const F32x4 origin = F32x4(0, 0, 0, 1);

	output.Store<F32x4x4>(result, rotate);
	output.Store<F32x4x4>(result + 64, view);
	output.Store<F32x4x4>(result + 128, srt);
	output.Store<F32x4x4>(result + 192, look);
	output.Store<F32x4x4>(result + 256, F32x4x4_perspective(proj.x, proj.y, proj.z, proj.w));
	output.Store<F32x4x4>(result + 320, F32x4x4_perspective(proj.x, proj.y, proj.z, asfloat(0x7F800000)));

	writeRow(result + 384, mul(origin, rotate));
	writeRow(result + 400, mul(probe, rotate));
	writeRow(result + 416, mul(origin, view));
	writeRow(result + 432, mul(probe, view));
	writeRow(result + 448, mul(F32x4(position, 1), view));
	writeRow(result + 464, mul(origin, srt));
	writeRow(result + 480, mul(probe, srt));
	writeRow(result + 496, mul(origin, look));
	writeRow(result + 512, mul(probe, look));
}
