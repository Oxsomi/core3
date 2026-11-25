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

//extension_order.hlsl in one lib compile: both entrypoints land in the same binaries, one for each extension line,
// and each entrypoint keeps the order it wrote its own lines in.
//Driven by test_shader_compiler_permutations.c.

RWStructuredBuffer<float> o;
struct Payload { float v; };

[[oxc::extension("16BitTypes", "I64")]]
[[oxc::extension("I64")]]
[shader("raygeneration")]
void rayRichFirst() { o[0] = 1; }

[[oxc::extension("I64")]]
[[oxc::extension("16BitTypes", "I64")]]
[shader("miss")]
void missBaseFirst(inout Payload p) { p.v = 0; }
