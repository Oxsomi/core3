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

#include "@resources.hlsli"
#include "@buffer.hlsli"
#include "@extensions.hlsli"

//The 8 row shapes, SPIR-V alone: A of 8 x 16 F16 into an 8 x 16 F32 accumulator and A of 8 x 32 signed bytes into an
// 8 x 16 signed 32 bit accumulator, every op of both shapes spelled once so the compile checks each one's types.

struct CoopMatM8Push {
	U32 output;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT CoopMatM8Push _push;

groupshared float16_t CoopMatM8_a[8 * 16];
groupshared float16_t CoopMatM8_b[16 * 16];
groupshared F32 CoopMatM8_out[8 * 16];
groupshared U32 CoopMatM8_ai8[8 * 8];
groupshared U32 CoopMatM8_bi8[16 * 8];
groupshared I32 CoopMatM8_acc[8 * 16];

[[oxc::extension("CoopMat", "16BitTypes", "I8", "SubgroupOperations")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(32, 1, 1)]
void main(U32 threadId : SV_GroupIndex) {

	//The annotation parse runs without -spirv, where the 8 row F32 names don't exist

	#if defined(__spirv__) && defined(__OXC_EXT_COOPMAT) && defined(__OXC_EXT_I8)

		if(threadId < WaveGetLaneCount()) {

			oxc::CoopMatA8F16 a = OXC_COOPMAT_LOAD_A_8_F16(CoopMatM8_a, 0, 16);
			oxc::CoopMatB16F16 b = OXC_COOPMAT_LOAD_B_16_F16_COL(CoopMatM8_b, 0, 16);
			oxc::CoopMatAcc8F32 c = OXC_COOPMAT_SPLAT_ACC_8_F32(1.0f);
			c = OXC_COOPMAT_MUL_ADD_8_F32(a, b, c);
			OXC_COOPMAT_STORE_ACC_8_F32(CoopMatM8_out, 0, 16, c);

			oxc::CoopMatA8x32I8 ai = OXC_COOPMAT_LOAD_A_8X32_I8(CoopMatM8_ai8, 0, 8);
			oxc::CoopMatB32x16I8 bi = OXC_COOPMAT_LOAD_B_32X16_I8_COL(CoopMatM8_bi8, 0, 8);
			oxc::CoopMatAcc8I32 ci = OXC_COOPMAT_LOAD_ACC_8_I32(CoopMatM8_acc, 0, 16);
			ci = OXC_COOPMAT_MUL_ADD_8X32_I8(ai, bi, OXC_COOPMAT_SPLAT_ACC_8_I32(1));
			OXC_COOPMAT_STORE_ACC_8_I32(CoopMatM8_acc, 0, 16, ci);
			setAtUniform<I32>(_push.output, threadId << 2, OXC_COOPMAT_EXTRACT_ACC_8_I32(ci, 0));
		}

	#endif
}
