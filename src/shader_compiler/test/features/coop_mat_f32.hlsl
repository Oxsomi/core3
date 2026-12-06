#include "@resources.hlsli"
#include "@buffer.hlsli"
#include "@extensions.hlsli"

//The F32 accumulator shape of the cooperative matrix extension (16 x 16 x 16, F16 A and B, F32 sums), loaded from and
// stored to groupshared memory with an element offset and a row stride: DXIL's dx::linalg Matrix<F32, Accumulator>
// with its groupshared Load and Store, SPIR-V's KHR ops on Workgroup pointers.
//The same source as graphics/test/shaders/test_caps_coop_mat_f32.hlsl, which GraphicsDevice/coopMat executes: A and B
// are staged from a bindless buffer as F16, the fragment is taken at row 8 and column 8 of a 32 wide tile, and the sums
// land at row 2 and column 4 of a 20 wide F32 tile (element 44, a multiple of 16 bytes, the alignment the cooperative
// loads and stores need) before they leave through the output buffer.
//The ops are only spelled where the extension is on: the annotation discovery precompile runs without it.

struct CoopMatPush {
	U32 input;
	U32 output;
	U32 padding0, padding1;
};

PUSH_CONSTANT CoopMatPush _push;

static const U32 CoopMat_side = 32;
static const U32 CoopMat_outSide = 20;
static const U32 CoopMat_threads = 128;

groupshared float16_t CoopMat_a[CoopMat_side * CoopMat_side];
groupshared float16_t CoopMat_b[CoopMat_side * CoopMat_side];
groupshared F32 CoopMat_out[CoopMat_outSide * CoopMat_outSide];

[[oxc::extension("CoopMat", "16BitTypes", "SubgroupArithmetic", "SubgroupOperations")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(128, 1, 1)]
void main(U32 threadId : SV_GroupIndex) {

	for(U32 i = threadId; i < CoopMat_side * CoopMat_side; i += CoopMat_threads) {
		CoopMat_a[i] = (float16_t) getAtUniform<F32>(_push.input, i << 2);
		CoopMat_b[i] = (float16_t) getAtUniform<F32>(_push.input, (CoopMat_side * CoopMat_side + i) << 2);
	}

	for(U32 i = threadId; i < CoopMat_outSide * CoopMat_outSide; i += CoopMat_threads)
		CoopMat_out[i] = -1;

	GroupMemoryBarrierWithGroupSync();

	#ifdef __OXC_EXT_COOPMAT

		//The first subgroup alone, in a branch uniform over it, since a whole subgroup executes every cooperative op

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

	for(U32 i = threadId; i < CoopMat_outSide * CoopMat_outSide; i += CoopMat_threads)
		setAtUniform<F32>(_push.output, i << 2, CoopMat_out[i]);
}
