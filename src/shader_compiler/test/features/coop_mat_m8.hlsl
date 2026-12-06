#include "@resources.hlsli"
#include "@buffer.hlsli"
#include "@extensions.hlsli"

//The 8 row shapes of the cooperative matrix extension, SPIR-V alone (DXIL has no device that reports them, and the int8
// component is an inline 8 bit OpTypeInt): A of 8 x 16 F16 into an 8 x 16 F32 accumulator (EGraphicsFeatures2_CoopMatF32AccM8)
// and A of 8 x 32 signed bytes into an 8 x 16 signed 32 bit accumulator (EGraphicsFeatures2_CoopMatI8M8), each with the
// 16 x 16 and 32 x 16 B of the 16 row shapes.
//Every op of both shapes is spelled once, so the compile checks each one's types and operands.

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
