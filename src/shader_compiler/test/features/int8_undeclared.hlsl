RWStructuredBuffer<uint> buf;

//The same instruction as the declared variant, whose entry doesn't declare the I8 extension: the compile is refused

[[vk::ext_capability(/* Int8 */ 39)]]
[[vk::ext_instruction(/* OpNop */ 0)]]
void Int8_nop();

[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main(uint id : SV_DispatchThreadID) {
	Int8_nop();
	buf[id] = buf[id] + 1;
}
