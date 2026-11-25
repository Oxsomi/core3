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

//tools/oxc3_cli/shaders/profile_gpu_int.hlsl
//
//The kernels of `OxC3 profile gpu_int`, one template instance per operation and type.
//Wrapping integer math is associative, so chains stepping by a loop invariant operand as the FMA kernels do would fold:
// four adds of x are one add of 4x.
//So each chain takes the next one as its second operand, a ring the compiler can't shorten in which seven of a round's
// eight operations still don't wait on each other.

#include "profile_gpu_common.hlsli"

#define PROFILE_INT_ADD 0
#define PROFILE_INT_MUL 1
#define PROFILE_INT_MAD 2
#define PROFILE_INT_BITS 3

//Two 32 bit operands as the kernel's type, the overload picked by an unused value of that type.
//64 bit takes both as halves, so neither half is known, and packed 16 bit one per lane, so the lanes differ.

U32 profileIntOperand(U32x2 v, U32 type) {
	return v.x;
}

#ifdef __OXC_EXT_I64

	U64 profileIntOperand(U32x2 v, U64 type) {
		return ((U64) v.y << 32) | v.x;
	}

#endif

#ifdef __OXC_EXT_16BITTYPES

	U16x2 profileIntOperand(U32x2 v, U16x2 type) {
		return (U16x2) v;
	}

#endif

//One step of a chain, with the next chain's value as its second operand.

template<typename T, U32 Op>
T profileIntStep(T x, T next, T add, T shift, T mask) {

	if(Op == PROFILE_INT_ADD)
		return x + next;

	if(Op == PROFILE_INT_MUL)
		return x * next;

	if(Op == PROFILE_INT_MAD)
		return mad(x, next, add);

	return (x ^ (next << shift)) & mask;
}

//The chains start odd and a multiply add adds an even value, so a product never collapses to zero.
//The shift stays below 8, inside every type's width.
//The sum is stored only when it's zero in every lane, at most about once in 2^32 runs, so memory stays out of the timing
// yet the compiler can't drop the arithmetic.

template<typename T, U32 Op>
void profileInt(U32 i) {

	const U32 seed = _push.seed;
	const T zero = (T) 0;

	const T base = profileIntOperand((U32x2(i, i * 0x9E3779B9u) ^ seed) | 1, zero);
	const T add = profileIntOperand(seed.xx << 1, zero);
	const T shift = (T) ((seed >> 29) | 1);
	const T mask = profileIntOperand(seed.xx, zero);

	T a[PROFILE_CHAINS];

	[unroll]
	for(U32 k = 0; k < PROFILE_CHAINS; ++k)
		a[k] = base + (T) (k * 2);

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		[unroll]
		for(U32 r = 0; r < PROFILE_ROUNDS; ++r) {

			[unroll]
			for(U32 k = 0; k < PROFILE_CHAINS; ++k)
				a[k] = profileIntStep<T, Op>(a[k], a[(k + 1) % PROFILE_CHAINS], add, shift, mask);
		}
	}

	T sum = a[0];

	[unroll]
	for(U32 k = 1; k < PROFILE_CHAINS; ++k)
		sum += a[k];

	if(all(sum == zero))
		profileOutput.Store<T>(0, sum);
}

//32 bit

[shader("compute")]
[numthreads(256, 1, 1)]
void intAddU32(U32 i : SV_DispatchThreadID) {
	profileInt<U32, PROFILE_INT_ADD>(i);
}

[shader("compute")]
[numthreads(256, 1, 1)]
void intMulU32(U32 i : SV_DispatchThreadID) {
	profileInt<U32, PROFILE_INT_MUL>(i);
}

[shader("compute")]
[numthreads(256, 1, 1)]
void intMadU32(U32 i : SV_DispatchThreadID) {
	profileInt<U32, PROFILE_INT_MAD>(i);
}

[shader("compute")]
[numthreads(256, 1, 1)]
void intBitsU32(U32 i : SV_DispatchThreadID) {
	profileInt<U32, PROFILE_INT_BITS>(i);
}

//64 bit

[[oxc::extension("I64")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void intAddU64(U32 i : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_I64
		profileInt<U64, PROFILE_INT_ADD>(i);
	#endif
}

[[oxc::extension("I64")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void intMulU64(U32 i : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_I64
		profileInt<U64, PROFILE_INT_MUL>(i);
	#endif
}

[[oxc::extension("I64")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void intMadU64(U32 i : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_I64
		profileInt<U64, PROFILE_INT_MAD>(i);
	#endif
}

[[oxc::extension("I64")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void intBitsU64(U32 i : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_I64
		profileInt<U64, PROFILE_INT_BITS>(i);
	#endif
}

//Packed 16 bit, two lanes per operation

[[oxc::extension("16BitTypes")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void intAddU16(U32 i : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_16BITTYPES
		profileInt<U16x2, PROFILE_INT_ADD>(i);
	#endif
}

[[oxc::extension("16BitTypes")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void intMulU16(U32 i : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_16BITTYPES
		profileInt<U16x2, PROFILE_INT_MUL>(i);
	#endif
}

[[oxc::extension("16BitTypes")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void intMadU16(U32 i : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_16BITTYPES
		profileInt<U16x2, PROFILE_INT_MAD>(i);
	#endif
}

[[oxc::extension("16BitTypes")]]
[shader("compute")]
[numthreads(256, 1, 1)]
void intBitsU16(U32 i : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_16BITTYPES
		profileInt<U16x2, PROFILE_INT_BITS>(i);
	#endif
}
