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

//Capability execution shader: fixed point positions in each form a device can run them in, on the same inputs.
//The cases reach past 2^32, cross zero, carry and borrow between the halves and wrap at 42 bits.
//i is 0 for the one thread dispatched, mixed in so nothing folds to a constant at compile time.

#include "@types.hlsli"

RWByteAddressBuffer output;

//The form the arithmetic runs in: unpacked where the device has I64, packed otherwise.

#ifdef __OXC_EXT_I64
	U64x3 toForm(U32x4 packed) { return fixedPointUnpack(packed); }
	U32x4 fromFloat(F32x3 v) { return fixedPointPack(fixedPointFromFloat(v)); }
#else
	U32x4 toForm(U32x4 packed) { return packed; }
	U32x4 fromFloat(F32x3 v) { return fixedPointPackedFromFloat(v); }
#endif

F32x3 add(U32x4 a, U32x4 b) { return fixedPointToFloat(fixedPointAdd(toForm(a), toForm(b))); }
F32x3 subtract(U32x4 a, U32x4 b) { return fixedPointToFloat(fixedPointSub(toForm(a), toForm(b))); }

[[oxc::extension("I64")]]
[[oxc::extension("F64")]]
[[oxc::extension()]]
[shader("compute")]
[numthreads(1, 1, 1)]
void main(U32 i : SV_DispatchThreadID) {

	F32x3 first = subtract(U32x4(i, 5, 5 + i, 0x140000), U32x4(1, i, 0xFFFFFFFDu, 0x3FF00000));

	F32x3 second = subtract(U32x4(0xFFFFFFFFu - i, i, 7, 0xC01FF), U32x4(0xFFFFFFFFu, 0, 7 + i, 0xFFF));

	//z is 2^32 + 2^31 + 257, where the halves round to 2^32 + 2^31 and converting the value once would round up.

	F32x3 sum = add(U32x4(5 + i, i, 0xFFFFFFFFu - i, 0x7FC01), U32x4(0xFFFFFFFDu - i, i, 0x80000102u + i, 0x7FF));

	//-123456.96875 cm is -1975311.5 units and 3/64 cm is 0.75 of one: truncated to -1975311 and 0, not floored or rounded.

	U32x4 packed = fromFloat(F32x3(-123456.96875, 68719476736.f, 0.046875) + (F32) i);

	output.Store<U32x4>(0, U32x4(asuint(first), asuint(second.x)));
	output.Store<U32x4>(16, U32x4(asuint(second.y), asuint(sum)));
	output.Store<U32x4>(32, packed);

	#ifdef __OXC_EXT_F64

		F64x3 d = fixedPointToDouble(U32x4(5 + i, 0xFFFFFFFFu - i, i, 0x200FFD00));

		U32x3 low, high;
		asuint(d, low, high);

		output.Store<U32x4>(48, U32x4(low.x, high.x, low.y, high.y));
		output.Store<U32x2>(64, U32x2(low.z, high.z));

	#endif
}
