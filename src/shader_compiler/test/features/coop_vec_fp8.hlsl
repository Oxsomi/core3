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

#include "@extensions.hlsli"

OXC_COOPVEC_MATRIX_BUFFER(matBuf);
OXC_COOPVEC_VECTOR_BUFFER(ioBuf);

//SM6.10 cooperative vector, quantized: a 4x4 FP8 (e4m3) weight matrix * F16 vector -> F16 (FP8-weight LLM inference).
//DXIL uses dx::linalg Matrix<F8_E4M3FN>; SPIR-V uses the NV matmul with the FloatE4M3NV matrix interpretation.
//CoopFP8 gates the FP8 tier (not universally supported); CoopVec is the base (its capability carries the op).
[[oxc::extension("CoopVec", "CoopFP8", "16BitTypes")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main(uint id : SV_DispatchThreadID) {
	OXC_COOPVEC_MATVEC_FP8W_4X4_F16(matBuf, 0, ioBuf);
}
