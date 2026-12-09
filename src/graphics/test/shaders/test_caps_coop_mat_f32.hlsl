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

//Capability execution shader: the F32 accumulator cooperative matrix shape from groupshared memory.
//Which GraphicsDevice/coopMat dispatches where a device reports EGraphicsFeatures2_CoopMatF32Acc.

#include "@resources.hlsli"
#include "@buffer.hlsli"
#include "@extensions.hlsli"

//Per dispatch data this shader reads, declared as a push constant (scalars, as test_caps_subgroup.hlsl explains)

struct CoopMatPush {
	U32 input;         //Bindless read handle: A then B, 32 x 32 F32 values each
	U32 output;        //Bindless write handle: the 20 x 20 F32 tile and the guard words
	U32 padding0, padding1;
};

PUSH_CONSTANT CoopMatPush _push;

static const U32 CoopMat_side = 32;
static const U32 CoopMat_outSide = 20;
static const U32 CoopMat_guard = 32;
static const U32 CoopMat_threads = 128;

groupshared float16_t CoopMat_a[CoopMat_side * CoopMat_side];
groupshared float16_t CoopMat_b[CoopMat_side * CoopMat_side];
groupshared F32 CoopMat_out[CoopMat_outSide * CoopMat_outSide + CoopMat_guard];

[[oxc::extension("CoopMat", "16BitTypes", "SubgroupArithmetic", "SubgroupOperations")]]
[[oxc::model("6.10")]]
[shader("compute")]
[numthreads(128, 1, 1)]
void main(U32 threadId : SV_GroupIndex) {

	for(U32 i = threadId; i < CoopMat_side * CoopMat_side; i += CoopMat_threads) {
		CoopMat_a[i] = (float16_t) getAtUniform<F32>(_push.input, i << 2);
		CoopMat_b[i] = (float16_t) getAtUniform<F32>(_push.input, (CoopMat_side * CoopMat_side + i) << 2);
	}

	for(U32 i = threadId; i < CoopMat_outSide * CoopMat_outSide + CoopMat_guard; i += CoopMat_threads)
		CoopMat_out[i] = -1;

	GroupMemoryBarrierWithGroupSync();

	#ifdef __OXC_EXT_COOPMAT

		if(threadId < WaveGetLaneCount()) {
			const U32 fragment = 8 * CoopMat_side + 8;
			oxc::CoopMatA16F16 a = OXC_COOPMAT_LOAD_A_16_F16(CoopMat_a, fragment, CoopMat_side);
			oxc::CoopMatB16F16 b = OXC_COOPMAT_LOAD_B_16_F16_COL(CoopMat_b, fragment, CoopMat_side);
			oxc::CoopMatAcc16F32 c = OXC_COOPMAT_SPLAT_ACC_16_F32(2049.0f);
			c = OXC_COOPMAT_MUL_ADD_16_F32(a, b, c);
			OXC_COOPMAT_STORE_ACC_16_F32(CoopMat_out, 2 * CoopMat_outSide + 4, CoopMat_outSide, c);
		}

	#endif

	GroupMemoryBarrierWithGroupSync();

	for(U32 i = threadId; i < CoopMat_outSide * CoopMat_outSide + CoopMat_guard; i += CoopMat_threads)
		setAtUniform<F32>(_push.output, i << 2, CoopMat_out[i]);
}
