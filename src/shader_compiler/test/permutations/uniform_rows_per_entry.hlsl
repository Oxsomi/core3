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

//Two entrypoints of one compilation unit with the same uniform but rows of their own: one library compile, linked once
//per entry and row, each binary carrying its own entry's value. Driven by test_shader_compiler_permutations.c.

RWByteAddressBuffer o : register(u0);

[[oxc::uniforms(U32 fmt = 0)]]
[[oxc::uniforms(U32 fmt = 1)]]
[[oxc::uniforms(U32 fmt = 2)]]
[shader("compute")]
[numthreads(1, 1, 1)]
void mainWide() {
	#ifdef $$fmt
		o.Store(0, $$fmt);
	#endif
}

[[oxc::uniforms(U32 fmt = 3)]]
[[oxc::uniforms(U32 fmt = 5)]]
[shader("compute")]
[numthreads(1, 1, 1)]
void mainDeep() {
	#ifdef $$fmt
		o.Store(4, $$fmt);
	#endif
}
