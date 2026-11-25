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

//An entry's binaries keep the order its extension lines were written in, since GraphicsDeviceRef_getFirstShaderEntry
// takes the first one the device can run and that order is the author's preference.
//mainRichFirst lists the larger extension set first and mainBaseFirst the smaller one first,
// so neither order can come out of sorting by the extension mask.
//The uniforms multiply against the extension lines: extension lines vary fastest, uniform sets slowest.
//Driven by test_shader_compiler_permutations.c.

[[oxc::uniforms(U32 Mode = 0)]]
[[oxc::uniforms(U32 Mode = 1)]]
[[oxc::extension("16BitTypes", "I64")]]
[[oxc::extension("I64")]]
[shader("compute")]
[numthreads(1, 1, 1)]
void mainRichFirst() {}

[[oxc::uniforms(U32 Mode = 0)]]
[[oxc::uniforms(U32 Mode = 1)]]
[[oxc::extension("I64")]]
[[oxc::extension("16BitTypes", "I64")]]
[shader("compute")]
[numthreads(1, 1, 1)]
void mainBaseFirst() {}
