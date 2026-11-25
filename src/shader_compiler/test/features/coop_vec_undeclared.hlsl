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

//coop_vec.hlsl's matrix vector multiply without declaring CoopVec or CoopMat.
//DXIL reports the linear algebra it uses, so this has to fail to compile.

#include <dx/linalg.h>

ByteAddressBuffer matBuf;
RWStructuredBuffer<half4> ioBuf;

[[oxc::extension("16BitTypes")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main() {
	using namespace dx::linalg;
	using MatrixT = Matrix<ComponentType::F16, 4, 4, MatrixUse::A, MatrixScope::Thread>;
	MatrixT mat = MatrixT::Load<MatrixLayoutEnum::ColMajor>(matBuf, 0, 8);
	ioBuf[0] = Multiply<half>(mat, ioBuf[0]);
}
