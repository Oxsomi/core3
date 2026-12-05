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

//Capability execution shader: the int8 cooperative matrix shape from groupshared memory (EGraphicsFeatures2_CoopMatI8),
// which GraphicsDevice/coopMatI8 dispatches where a device reports the bit.
//The input buffer holds A (16 rows of 32 signed bytes, row major) and then B as 16 rows of 32 signed bytes, row n holding
// column n of B (the column major layout a weight tile of rows of k has), both packed four to a word.
//The group stages both in groupshared memory at a row stride of 12 words (48 bytes), the first subgroup multiplies them
// into an accumulator splat to 1000000 and stores the result to a 20 wide tile at row 2 and column 4 (element 44, a
// multiple of 16 bytes), whose other elements keep the -1 the group filled.
//The same subgroup then loads a 16 x 16 matrix of the accumulator type whose element (r, c) holds 16 r + c and writes each
// lane's first 8 components out (lane l's component e at word 401 + 8 l + e, its lane count at word 400), which says which
// element each component of each lane holds.
//The annotation parse runs without -spirv, where extension.CoopMat.hlsli's int8 ops are scalar stand-ins that type check.

#include "@resources.hlsli"
#include "@buffer.hlsli"
#include "@extensions.hlsli"

struct CoopMatI8Push {
	U32 input;
	U32 output;
	U32 padding0, padding1;
};

PUSH_CONSTANT CoopMatI8Push _push;

static const U32 CoopMatI8_stride = 12;
static const U32 CoopMatI8_outSide = 20;
static const U32 CoopMatI8_threads = 128;

groupshared U32 CoopMatI8_a[16 * CoopMatI8_stride];
groupshared U32 CoopMatI8_b[16 * CoopMatI8_stride];
groupshared I32 CoopMatI8_out[CoopMatI8_outSide * CoopMatI8_outSide];
groupshared I32 CoopMatI8_index[256];

[[oxc::extension("CoopMat", "16BitTypes", "I8", "SubgroupOperations")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(128, 1, 1)]
void main(U32 threadId : SV_GroupIndex) {

	//16 rows of 8 words each for A then B

	for(U32 i = threadId; i < 16 * 8; i += CoopMatI8_threads) {
		CoopMatI8_a[(i >> 3) * CoopMatI8_stride + (i & 7)] = getAtUniform<U32>(_push.input, i << 2);
		CoopMatI8_b[(i >> 3) * CoopMatI8_stride + (i & 7)] = getAtUniform<U32>(_push.input, (16 * 8 + i) << 2);
	}

	for(U32 i = threadId; i < CoopMatI8_outSide * CoopMatI8_outSide; i += CoopMatI8_threads)
		CoopMatI8_out[i] = -1;

	for(U32 i = threadId; i < 256; i += CoopMatI8_threads)
		CoopMatI8_index[i] = (I32) i;

	GroupMemoryBarrierWithGroupSync();

	#ifdef __OXC_EXT_I8

		//The first subgroup alone, in a branch uniform over it, since a whole subgroup executes every cooperative op

		if(threadId < WaveGetLaneCount()) {

			oxc::CoopMatA16x32I8 a = OXC_COOPMAT_LOAD_A_16X32_I8(CoopMatI8_a, 0, CoopMatI8_stride);
			oxc::CoopMatB32x16I8 b = OXC_COOPMAT_LOAD_B_32X16_I8_COL(CoopMatI8_b, 0, CoopMatI8_stride);
			oxc::CoopMatAcc16I32 c = OXC_COOPMAT_SPLAT_ACC_16_I32(1000000);

			c = OXC_COOPMAT_MUL_ADD_16X32_I8(a, b, c);
			OXC_COOPMAT_STORE_ACC_16_I32(CoopMatI8_out, 2 * CoopMatI8_outSide + 4, CoopMatI8_outSide, c);

			//Which element each component holds: up to 8 components a lane (256 elements over at least 32 lanes)

			oxc::CoopMatAcc16I32 index = OXC_COOPMAT_LOAD_ACC_16_I32(CoopMatI8_index, 0, 16);
			const U32 lanes = WaveGetLaneCount(), components = 256 / lanes;
			const U32 at = (CoopMatI8_outSide * CoopMatI8_outSide + 1 + threadId * 8) << 2;

			if(!threadId)
				setAtUniform<I32>(_push.output, (CoopMatI8_outSide * CoopMatI8_outSide) << 2, (I32) lanes);

			if(components >= 1) setAtUniform<I32>(_push.output, at, OXC_COOPMAT_EXTRACT_ACC_16_I32(index, 0));
			if(components >= 2) setAtUniform<I32>(_push.output, at + 4, OXC_COOPMAT_EXTRACT_ACC_16_I32(index, 1));
			if(components >= 3) setAtUniform<I32>(_push.output, at + 8, OXC_COOPMAT_EXTRACT_ACC_16_I32(index, 2));
			if(components >= 4) setAtUniform<I32>(_push.output, at + 12, OXC_COOPMAT_EXTRACT_ACC_16_I32(index, 3));
			if(components >= 5) setAtUniform<I32>(_push.output, at + 16, OXC_COOPMAT_EXTRACT_ACC_16_I32(index, 4));
			if(components >= 6) setAtUniform<I32>(_push.output, at + 20, OXC_COOPMAT_EXTRACT_ACC_16_I32(index, 5));
			if(components >= 7) setAtUniform<I32>(_push.output, at + 24, OXC_COOPMAT_EXTRACT_ACC_16_I32(index, 6));
			if(components >= 8) setAtUniform<I32>(_push.output, at + 28, OXC_COOPMAT_EXTRACT_ACC_16_I32(index, 7));
		}

	#endif

	GroupMemoryBarrierWithGroupSync();

	for(U32 i = threadId; i < CoopMatI8_outSide * CoopMatI8_outSide; i += CoopMatI8_threads)
		setAtUniform<I32>(_push.output, i << 2, CoopMatI8_out[i]);
}
