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

//oxcDisableBinary() under a condition no specialization folds, a value read at run time: every binary keeps the call,
//so every one is dropped and nothing is written. Driven by test_shader_compiler_permutations.c.

#include "@variants.hlsli"

RWByteAddressBuffer o : register(u0);

[[oxc::uniforms(U32 MODE = 0)]]
[[oxc::uniforms(U32 MODE = 1)]]
[shader("compute")]
[numthreads(1, 1, 1)]
void main() {

	if(o.Load(0) == 7)
		oxcDisableBinary();

	#ifdef $$MODE
		o.Store(4, $$MODE);
	#endif
}
