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

//How fast a world position turns camera relative in each representation: doubles (F64), the unpacked U64x3 fixed
// point (I64) and the packed U32x4 fixed point (no extension), picked first fit in that order.
//Every permutation converts the same packed positions once, before the loop, so they differ only in the arithmetic inside it.
//The loop moves the camera each iteration so nothing hoists out, and the sum is stored once so memory doesn't bound it.
//The iteration count is read at run time so the loop can't be unrolled away.

#include "resource_bindings.hlsli"

//The loop every permutation runs, in the form T it converted the positions to.

template<typename T>
F32x3 cameraRelative(T camera, T step, T object, U32 iterations) {

	F32x3 sum = 0.xxx;

	[loop]
	for(U32 j = 0; j < iterations; ++j) {
		camera = fixedPointAdd(camera, step);
		sum += fixedPointToFloat(fixedPointSub(object, camera));
	}

	return sum;
}

[[oxc::extension("F64")]]
[[oxc::extension("I64")]]
[[oxc::extension()]]
[shader("compute")]
[numthreads(256, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	U32 input = _bindings.constantColorBuffer;
	U32 elements = bufferBytesUniform(input) / sizeof(U32x4);

	if(elements < 3 || i >= elements - 3)
		return;

	U32 iterations = getAtUniform<U32x4>(input, 0).x;
	U32x4 camera = getAtUniform<U32x4>(input, 16);
	U32x4 step = getAtUniform<U32x4>(input, 32);
	U32x4 object = getAtUniform<U32x4>(input, 48 + i * 16);

	TransformImprecise result;

	#if defined(__OXC_EXT_F64)
		result.pos = cameraRelative(
			fixedPointToDouble(camera), fixedPointToDouble(step), fixedPointToDouble(object), iterations
		);
	#elif defined(__OXC_EXT_I64)
		result.pos = cameraRelative(fixedPointUnpack(camera), fixedPointUnpack(step), fixedPointUnpack(object), iterations);
	#else
		result.pos = cameraRelative(camera, step, object, iterations);
	#endif

	setAtUniform(_bindings.constantColorBufferRW, i * (U32) sizeof(TransformImprecise), result);
}
