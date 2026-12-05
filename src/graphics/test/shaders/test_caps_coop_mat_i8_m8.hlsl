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

//Capability execution shader: the 8 row int8 cooperative matrix shape from groupshared memory
// (EGraphicsFeatures2_CoopMatI8M8), which GraphicsDevice/coopMatI8M8 dispatches where a device reports the bit.
//The input buffer holds A (8 rows of 32 signed bytes, row major) and then B as 16 rows of 32 signed bytes, row n holding
// column n of B, both packed four to a word.
//The group stages both in groupshared memory at a row stride of 12 words (48 bytes), the first subgroup multiplies them
// (8 x 32 by 32 x 16) into an 8 x 16 accumulator splat to 1000000 and stores the result to a 20 wide tile at row 2 and
// column 4 (element 44, a multiple of 16 bytes), whose other elements keep the -1 the group filled.
//The same subgroup then loads an 8 x 16 matrix of the accumulator type whose element (r, c) holds 16 r + c and writes each
// lane's first 8 components out, which says which element each component of each lane holds.
//Words past the tile: word 400 the subgroup size WaveGetLaneCount answers, word 401 the lanes WaveActiveCountBits counts
// in the first subgroup (what the hardware runs), then lane l's component e at word 402 + 8 l + e.
//The ops are SPIR-V only, and the stand-ins off SPIR-V only have to type check for the annotation parse.

#include "@resources.hlsli"
#include "@buffer.hlsli"
#include "@extensions.hlsli"

struct CoopMatI8M8Push {
	U32 input;
	U32 output;
	U32 padding0, padding1;
};

PUSH_CONSTANT CoopMatI8M8Push _push;

static const U32 CoopMatI8M8_stride = 12;
static const U32 CoopMatI8M8_outSide = 20;
static const U32 CoopMatI8M8_threads = 128;

groupshared U32 CoopMatI8M8_a[8 * CoopMatI8M8_stride];
groupshared U32 CoopMatI8M8_b[16 * CoopMatI8M8_stride];
groupshared I32 CoopMatI8M8_out[CoopMatI8M8_outSide * CoopMatI8M8_outSide];
groupshared I32 CoopMatI8M8_index[128];

[[oxc::extension("CoopMat", "16BitTypes", "I8", "SubgroupOperations")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(128, 1, 1)]
void main(U32 threadId : SV_GroupIndex) {

	//8 rows of 8 words each for A, 16 for B

	for(U32 i = threadId; i < 8 * 8; i += CoopMatI8M8_threads)
		CoopMatI8M8_a[(i >> 3) * CoopMatI8M8_stride + (i & 7)] = getAtUniform<U32>(_push.input, i << 2);

	for(U32 i = threadId; i < 16 * 8; i += CoopMatI8M8_threads)
		CoopMatI8M8_b[(i >> 3) * CoopMatI8M8_stride + (i & 7)] = getAtUniform<U32>(_push.input, (8 * 8 + i) << 2);

	for(U32 i = threadId; i < CoopMatI8M8_outSide * CoopMatI8M8_outSide; i += CoopMatI8M8_threads)
		CoopMatI8M8_out[i] = -1;

	for(U32 i = threadId; i < 128; i += CoopMatI8M8_threads)
		CoopMatI8M8_index[i] = (I32) i;

	GroupMemoryBarrierWithGroupSync();

	#if defined(__spirv__) && defined(__OXC_EXT_I8)

		if(threadId < WaveGetLaneCount()) {

			oxc::CoopMatA8x32I8 a = OXC_COOPMAT_LOAD_A_8X32_I8(CoopMatI8M8_a, 0, CoopMatI8M8_stride);
			oxc::CoopMatB32x16I8 b = OXC_COOPMAT_LOAD_B_32X16_I8_COL(CoopMatI8M8_b, 0, CoopMatI8M8_stride);
			oxc::CoopMatAcc8I32 c = OXC_COOPMAT_SPLAT_ACC_8_I32(1000000);

			c = OXC_COOPMAT_MUL_ADD_8X32_I8(a, b, c);
			OXC_COOPMAT_STORE_ACC_8_I32(CoopMatI8M8_out, 2 * CoopMatI8M8_outSide + 4, CoopMatI8M8_outSide, c);

			//Which element each component holds: up to 8 components a lane (128 elements over at least 16 lanes)

			oxc::CoopMatAcc8I32 index = OXC_COOPMAT_LOAD_ACC_8_I32(CoopMatI8M8_index, 0, 16);
			const U32 lanes = WaveGetLaneCount(), components = 128 / lanes;
			const U32 at = (CoopMatI8M8_outSide * CoopMatI8M8_outSide + 2 + threadId * 8) << 2;
			const U32 counted = WaveActiveCountBits(true);

			if(!threadId) {
				setAtUniform<I32>(_push.output, (CoopMatI8M8_outSide * CoopMatI8M8_outSide) << 2, (I32) lanes);
				setAtUniform<I32>(_push.output, (CoopMatI8M8_outSide * CoopMatI8M8_outSide + 1) << 2, (I32) counted);
			}

			if(components >= 1) setAtUniform<I32>(_push.output, at, OXC_COOPMAT_EXTRACT_ACC_8_I32(index, 0));
			if(components >= 2) setAtUniform<I32>(_push.output, at + 4, OXC_COOPMAT_EXTRACT_ACC_8_I32(index, 1));
			if(components >= 3) setAtUniform<I32>(_push.output, at + 8, OXC_COOPMAT_EXTRACT_ACC_8_I32(index, 2));
			if(components >= 4) setAtUniform<I32>(_push.output, at + 12, OXC_COOPMAT_EXTRACT_ACC_8_I32(index, 3));
			if(components >= 5) setAtUniform<I32>(_push.output, at + 16, OXC_COOPMAT_EXTRACT_ACC_8_I32(index, 4));
			if(components >= 6) setAtUniform<I32>(_push.output, at + 20, OXC_COOPMAT_EXTRACT_ACC_8_I32(index, 5));
			if(components >= 7) setAtUniform<I32>(_push.output, at + 24, OXC_COOPMAT_EXTRACT_ACC_8_I32(index, 6));
			if(components >= 8) setAtUniform<I32>(_push.output, at + 28, OXC_COOPMAT_EXTRACT_ACC_8_I32(index, 7));
		}

	#endif

	GroupMemoryBarrierWithGroupSync();

	for(U32 i = threadId; i < CoopMatI8M8_outSide * CoopMatI8M8_outSide; i += CoopMatI8M8_threads)
		setAtUniform<I32>(_push.output, i << 2, CoopMatI8M8_out[i]);
}
