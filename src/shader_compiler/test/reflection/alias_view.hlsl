#include "@resources.hlsli"

//A second view over a bindless array: a storage buffer of words declared on the binding of _rwBuffer (set 1, binding 4),
// the way a cooperative matrix load takes an element of a buffer as its pointer.
//Both are the same descriptors, so the SPIR-V reflects one register for the binding.

[[vk::binding(4, 1)]] RWStructuredBuffer<U32> _rwWords[131072];

struct AliasPush {
	U32 handle;
	U32 padding0, padding1, padding2;
};

PUSH_CONSTANT AliasPush _push;

[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main() {
	rwBuffer(_push.handle).Store(0, 1);
	_rwWords[NonUniformResourceIndex(_push.handle & ResourceId_mask)][1] = 2;
}
