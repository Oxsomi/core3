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

//Binaries dropped after their link (@variants.hlsli): of three uniform rows, the one with MODE 2 still calls
//oxcDisableBinary() once specialized, so two binaries are kept, neither listing the marker's register.
//Driven by test_shader_compiler_permutations.c.

#include "@variants.hlsli"

RWByteAddressBuffer o : register(u0);

[[oxc::uniforms(U32 MODE = 0)]]
[[oxc::uniforms(U32 MODE = 1)]]
[[oxc::uniforms(U32 MODE = 2)]]
[shader("compute")]
[numthreads(1, 1, 1)]
void main() {

	#ifdef $$MODE

		if($$MODE == 2)
			oxcDisableBinary();

		o.Store(0, $$MODE);

	#endif
}
