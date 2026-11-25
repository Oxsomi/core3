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

struct PushConstant {
	U32x2 dims;
};

PUSH_CONSTANT PushConstant _pc;

[[oxc::stage("vertex")]]
F32x4 mainVS(F32x2 uv : TEXCOORD0) : SV_POSITION {
	return F32x4(uv * 2 - 1, 0, 1);
}

[shader("vertex")]
F32x4 mainVS1(F32x2 uv : TEXCOORD0) : SV_POSITION {
	return F32x4(uv * 2 - 1, 0, 1);
}

[[oxc::stage("pixel")]]
F32x4 mainPS(F32x4 pos : SV_POSITION) : SV_TARGET {
	return F32x4(pos.xy / _pc.dims, 0, 1);
}

[shader("pixel")]
F32x4 mainPS1(F32x4 pos : SV_POSITION) : SV_TARGET {
	return F32x4(pos.xy / _pc.dims, 0, 1);
}

UNKNOWN_FORMAT RWTexture2D<F32x4> _test;

[[oxc::stage("compute")]]
[numthreads(8, 8, 1)]
void mainCompute(U32x2 id : SV_DispatchThreadID) {

	if(any(id >= _pc.dims))
		return;

	_test[id] = F32x4(F32x2(id) / _pc.dims, 0, 1);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void mainCompute1(U32x2 id : SV_DispatchThreadID) {

	if(any(id >= _pc.dims))
		return;

	_test[id] = F32x4(F32x2(id) / _pc.dims, 0, 1);
}
