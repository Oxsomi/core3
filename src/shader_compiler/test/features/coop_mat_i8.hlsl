#include "@resources.hlsli"
#include "@buffer.hlsli"
#include "@extensions.hlsli"

//The int8 shape of the cooperative matrix extension (16 x 16 x 32, signed bytes into signed 32 bit sums) and the read of
// a lane's components: SPIR-V's KHR ops on Workgroup pointers with an inline 8 bit OpTypeInt, which needs the I8
// extension (the SPIR-V Int8 capability); DXIL has no 8 bit scalar type, so the entry is SPIR-V only.
//The same source as graphics/test/shaders/test_caps_coop_mat_i8.hlsl, which GraphicsDevice/coopMatI8 executes.
//The annotation parse runs without -spirv, where extension.CoopMat.hlsli's int8 ops are scalar stand-ins that type check.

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
