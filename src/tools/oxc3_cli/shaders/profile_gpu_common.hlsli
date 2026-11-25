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

//tools/oxc3_cli/shaders/profile_gpu_common.hlsli
//
//What the `OxC3 profile gpu_*` kernels share: the push constants, the output buffer and the FMA chains.
//The harness binds registers by name: profileOutput (u0) here, and profileRead (t1), profileWork (u2) and
// profileScene (t3) in the files that use them.
//Their indices differ across t and u, since those share one SPIR-V binding namespace per space.
//A kernel run per type, operation or size is one entry with a uniform row per variant, which ProfileGpuKernel::uniforms
// picks; OxC3 requires every entry of a file to declare the same uniforms.
//An entry's extension line declares what any of its rows needs, and a row's binary keeps active only the extensions its
// code uses, so a row runs on a device without the others.
//A file whose entries share one extension line compiles once; one compiled under several keeps code that needs an
// extension behind its define.

#pragma once

#include "@types.hlsli"

//Mirrored by ProfileGpuPush.

struct ProfilePush {
	U32 iterations;      //Loop steps per thread, picked by the calibration
	U32 threads;         //Threads in the dispatch
	U32 run;             //The run of a measurement, 0 being the untimed one before the timed runs
	F32 mul;
	F32 add;
	U32 bufferMask;      //The work buffer's length in U32x4 minus one; the length is a power of two
	U32 seed;            //An integer operand the compiler can't see
	U32 check;           //Nonzero for the untimed run after the timed ones that checks a kernel's sums, if it has one
};

PUSH_CONSTANT ProfilePush _push;

RWByteAddressBuffer profileOutput : register(u0, space0);        //64 bytes, for a result nothing reads

#define PROFILE_CHAINS 8
#define PROFILE_ROUNDS 4

//The TYPE uniform, mirrored by PROFILE_GPU_TYPE_*.

#define PROFILE_TYPE_32 0        //F32, U32 or fixed point packed in U32x4
#define PROFILE_TYPE_16 1        //F16x2 or U16x2
#define PROFILE_TYPE_F64 2
#define PROFILE_TYPE_I64 3

//The FMA chains in any precision; T can be a vector, as F16x2 runs two halves per instruction like GPUs do.
//PROFILE_CHAINS independent chains hide an FMA's latency on every vendor, and PROFILE_ROUNDS rounds per loop step make
// the loop counter cost nothing next to them.
//The chains start spread apart so the compiler can't merge them; base has to fit T, so a caller scales the thread index
// before narrowing it.
//mul and add come from the push constants, so nothing folds, and 0.5 * x + 0.5 converges to 1, so no chain overflows
// or goes denormal.
//The caller stores the sum only when it equals a value the chains can't produce, so memory stays out of the timing yet
// the compiler can't drop the arithmetic.
//k goes through F32 because DXC's SPIR-V backend widens an integer to 64 bits before converting it to a double.

template<typename T>
T profileFma(T base, T spread, T mul, T add) {

	T a[PROFILE_CHAINS];

	[unroll]
	for(U32 k = 0; k < PROFILE_CHAINS; ++k)
		a[k] = base + spread * (T) (F32) k;

	[loop]
	for(U32 j = 0; j < _push.iterations; ++j) {

		[unroll]
		for(U32 r = 0; r < PROFILE_ROUNDS; ++r) {

			[unroll]
			for(U32 k = 0; k < PROFILE_CHAINS; ++k)
				a[k] = mad(a[k], mul, add);
		}
	}

	T sum = a[0];

	[unroll]
	for(U32 k = 1; k < PROFILE_CHAINS; ++k)
		sum += a[k];

	return sum;
}

//The fixed point kernels' camera sits a few hundred km out and steps a few cm per loop step, crossing 32 bits every run.
//Both are constants xored with the seed (0), so the compiler can't fold them.

U32x4 profileCamera() {
	return U32x4(0x9C400000u, 0x12345678u, 0x0BADF00Du, 0x00100001u) ^ _push.seed;
}

U32x4 profileCameraStep() {
	return U32x4(37, 1, 3, 0) ^ _push.seed;
}

U32x4 profileObject(U32 i) {
	return fixedPointAdd(profileCamera(), U32x4(i * 977, i * 131, i * 7, 0));
}

void profileStore(F32x3 sum) {
	if(sum.x == -1)
		profileOutput.Store<F32x3>(0, sum);
}
