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

//One extension line declares what any row uses, and each row's binary keeps active only what its specialized code uses.
//USE picks the extension a row's code uses, 0 for none.

RWByteAddressBuffer buf : register(u0);

[[oxc::extension("16BitTypes", "F64", "I64", "SubgroupArithmetic", "SubgroupOperations")]]
[[oxc::uniforms(U32 USE = 0)]]
[[oxc::uniforms(U32 USE = 1)]]
[[oxc::uniforms(U32 USE = 2)]]
[[oxc::uniforms(U32 USE = 3)]]
[[oxc::uniforms(U32 USE = 4)]]
[[oxc::uniforms(U32 USE = 5)]]
[shader("compute")]
[numthreads(64, 1, 1)]
void main(uint id : SV_DispatchThreadID) {

	uint v = buf.Load(id * 4);

	#ifdef $$USE

		if($$USE == 1)
			v = asuint((float) ((float16_t) asfloat(v) * (float16_t) 3));

		else if($$USE == 2)
			v = (uint) ((double) asfloat(v) * 3.0);

		else if($$USE == 3)
			v = (uint) (((uint64_t) v * 0x9E3779B97F4A7C15ull) >> 32);

		else if($$USE == 4)
			v = WaveActiveSum(v);

		else if($$USE == 5)
			v = WaveActiveAllTrue(v != 0) ? 1 : 0;

	#endif

	buf.Store(id * 4, v);
}
