RWStructuredBuffer<uint> buf;

//The compile defines __OXC_EXT_I8 for a declared I8, so a missing or misnamed define fails the compile

#ifndef __OXC_EXT_I8
	#error I8 is declared but __OXC_EXT_I8 isn't defined
#endif

//An instruction that only asks for the SPIR-V Int8 capability (inline SPIR-V), which the entry has to declare with the I8
// extension; DXIL has no 8 bit scalar type, so the entry compiles to SPIR-V only.

[[vk::ext_capability(/* Int8 */ 39)]]
[[vk::ext_instruction(/* OpNop */ 0)]]
void Int8_nop();

[[oxc::extension("I8")]]
[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main(uint id : SV_DispatchThreadID) {
	Int8_nop();
	buf[id] = buf[id] + 1;
}
