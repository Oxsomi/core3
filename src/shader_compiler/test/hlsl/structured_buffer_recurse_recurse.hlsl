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

#include "@resources.hlsli"

RWStructuredBuffer<F32> _test;

struct Test2 {
	F32 _a;
	F32 _b;
	F32 _c;
	F32 _d;
};

struct Test1 {
	F32 _a;
	F32 _b;
	F32 _c;
	F32 _d;
	Test2 _e;
};

struct Test {
	Test1 _test1;
	U32 _id;
};

StructuredBuffer<Test> _buf;

[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void mainCompute() {
	_test[0] = _buf[0]._test1._a * _buf[0]._test1._b + _buf[0]._test1._c / _buf[0]._test1._d;
}
