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

//Capability execution shader: the 8 row F32 accumulator cooperative matrix shape from groupshared memory.
//Which GraphicsDevice/coopMatM8 dispatches where a device reports EGraphicsFeatures2_CoopMatF32AccM8.

#include "@resources.hlsli"
#include "@buffer.hlsli"
#include "@extensions.hlsli"

struct CoopMatM8Push {
	U32 input;         //Bindless read handle: A then B, 32 x 32 F32 values each
	U32 output;        //Bindless write handle: the 20 x 20 F32 tile, the guard words, the reported and the counted lanes
	U32 padding0, padding1;
};

PUSH_CONSTANT CoopMatM8Push _push;

static const U32 CoopMatM8_side = 32;
static const U32 CoopMatM8_outSide = 20;
static const U32 CoopMatM8_guard = 32;
static const U32 CoopMatM8_threads = 128;

groupshared float16_t CoopMatM8_a[CoopMatM8_side * CoopMatM8_side];
groupshared float16_t CoopMatM8_b[CoopMatM8_side * CoopMatM8_side];
groupshared F32 CoopMatM8_out[CoopMatM8_outSide * CoopMatM8_outSide + CoopMatM8_guard];

[[oxc::extension("CoopMat", "16BitTypes", "SubgroupArithmetic", "SubgroupOperations")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(128, 1, 1)]
void main(U32 threadId : SV_GroupIndex) {

	for(U32 i = threadId; i < CoopMatM8_side * CoopMatM8_side; i += CoopMatM8_threads) {
		CoopMatM8_a[i] = (float16_t) getAtUniform<F32>(_push.input, i << 2);
		CoopMatM8_b[i] = (float16_t) getAtUniform<F32>(_push.input, (CoopMatM8_side * CoopMatM8_side + i) << 2);
	}

	for(U32 i = threadId; i < CoopMatM8_outSide * CoopMatM8_outSide + CoopMatM8_guard; i += CoopMatM8_threads)
		CoopMatM8_out[i] = -1;

	GroupMemoryBarrierWithGroupSync();

	#if defined(__spirv__) && defined(__OXC_EXT_COOPMAT)

		if(threadId < WaveGetLaneCount()) {

			const U32 fragment = 8 * CoopMatM8_side + 8;
			oxc::CoopMatA8F16 a = OXC_COOPMAT_LOAD_A_8_F16(CoopMatM8_a, fragment, CoopMatM8_side);
			oxc::CoopMatB16F16 b = OXC_COOPMAT_LOAD_B_16_F16_COL(CoopMatM8_b, fragment, CoopMatM8_side);
			oxc::CoopMatAcc8F32 c = OXC_COOPMAT_SPLAT_ACC_8_F32(2049.0f);
			c = OXC_COOPMAT_MUL_ADD_8_F32(a, b, c);
			OXC_COOPMAT_STORE_ACC_8_F32(CoopMatM8_out, 2 * CoopMatM8_outSide + 4, CoopMatM8_outSide, c);

			const U32 counted = WaveActiveCountBits(true);

			if(!threadId) {
				const U32 at = (CoopMatM8_outSide * CoopMatM8_outSide + CoopMatM8_guard) << 2;
				setAtUniform<U32>(_push.output, at, WaveGetLaneCount());
				setAtUniform<U32>(_push.output, at + 4, counted);
			}
		}

	#endif

	GroupMemoryBarrierWithGroupSync();

	for(U32 i = threadId; i < CoopMatM8_outSide * CoopMatM8_outSide + CoopMatM8_guard; i += CoopMatM8_threads)
		setAtUniform<F32>(_push.output, i << 2, CoopMatM8_out[i]);
}
