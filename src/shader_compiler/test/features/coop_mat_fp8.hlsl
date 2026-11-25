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

OXC_COOPMAT_INPUT_BUFFER_FP8(bufA);
OXC_COOPMAT_INPUT_BUFFER_FP8(bufB);
OXC_COOPMAT_OUTPUT_BUFFER(bufOut);

//SM6.10 cooperative matrix, quantized: a 16x16x16 FP8 (e4m3) GEMM with F16 accumulator (cross-vendor FP8 GEMM).
//DXIL uses dx::linalg Matrix<F8_E4M3FN, Wave>.
//SPIR-V uses SPV_KHR_cooperative_matrix + SPV_EXT_float8 (Float8CooperativeMatrixEXT).
[[oxc::extension("CoopMat", "CoopFP8", "16BitTypes")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(32, 1, 1)]
void main() {
	OXC_COOPMAT_GEMM_FP8_16(bufA, bufB, bufOut);
}
