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

//Uniform values at run time: every scalar type written back as a word, in two rows the interface test tells apart by
//value. It finds each row's binary with its values spelled otherwise than written here, dispatches it and checks the
//words (test_graphics_caps_exec.cpp). The 16 bit line is taken where the device has 16 bit types.

#include "@types.hlsli"

RWByteAddressBuffer output;

[[oxc::uniforms(
	U32 big = 300, I32 neg = -70000, F32 f = 0.123456789, I16 s16 = -2, I8 s8 = -1,
	F16 h = 1.5, U16 u16 = 65535, U8 u8 = 255, B1 b = true
)]]
[[oxc::uniforms(
	U32 big = 4000000000, I32 neg = 70000, F32 f = -2.5, I16 s16 = 32767, I8 s8 = -128,
	F16 h = -0.25, U16 u16 = 0, U8 u8 = 1, B1 b = false
)]]
[[oxc::extension("16BitTypes")]]
[[oxc::extension()]]
[shader("compute")]
[numthreads(1, 1, 1)]
void main() {
	#ifdef $$big
		output.Store<U32x4>(0, U32x4($$big, asuint((I32) $$neg), asuint($$f), asuint((I32) $$s16)));
		output.Store<U32x4>(16, U32x4(asuint((I32) $$s8), asuint((F32) $$h), (U32) $$u16, (U32) $$u8));
		output.Store<U32>(32, $$b ? 7u : 9u);
	#endif
}
