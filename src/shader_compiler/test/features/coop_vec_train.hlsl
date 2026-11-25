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

OXC_COOPVEC_VECTOR_BUFFER(vecBuf);       //activations (a / b / v)
OXC_COOPVEC_RWMATRIX_BUFFER(gradW);      //weight gradient (outer-product accumulate target)
OXC_COOPVEC_RWVECTOR_BUFFER(gradB);      //bias gradient (reduce-sum accumulate target)

//SM6.10 cooperative-vector training: the backward-pass accumulate ops (weight gradient via outer product, bias
//gradient via reduce-sum). DXIL uses dx::linalg OuterProduct + InterlockedAccumulate; SPIR-V uses the NV training
//ops (5290/5291, CooperativeVectorTrainingNV). Gated behind CoopVecTraining (a distinct device tier, D3D12 Tier 1.1).
[[oxc::extension("CoopVec", "CoopVecTraining", "16BitTypes")]]
[[oxc::model("6.10")]]
[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main(uint id : SV_DispatchThreadID) {
	OXC_COOPVEC_OUTER_PRODUCT_ACCUMULATE_4X4_F16(gradW, vecBuf);
	OXC_COOPVEC_REDUCE_SUM_ACCUMULATE_4_F16(gradB, vecBuf);
}
