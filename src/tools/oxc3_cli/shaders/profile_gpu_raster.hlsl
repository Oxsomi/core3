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

//tools/oxc3_cli/shaders/profile_gpu_raster.hlsl
//
//The vertex shader of `OxC3 profile gpu_raster`'s depth only shadow map pass.
//An instance puts the tile mesh on one tile, and each layer of instances covers the map nearer than the layer before, so
// every sample passes the depth test and is written.

#include "@types.hlsli"

//Mirrors ProfileGpuRasterPush.

struct ProfileRasterPush {
	F32 tileScale;        //A tile's side in clip space; the mesh's x and y run from 0 to 1 across it
	F32 depthStep;
	F32 heightScale;      //Under a step, so a layer stays behind the next however it slopes
	U32 tileShift;        //log2 of the tiles along a side of the map
};

PUSH_CONSTANT ProfileRasterPush _push;

[shader("vertex")]
F32x4 shadowDepth(F32x3 pos : TEXCOORD0, U32 instance : SV_InstanceID) : SV_POSITION {

	const U32 side = 1u << _push.tileShift;
	const U32 tile = instance & (side * side - 1);
	const U32 layer = instance >> (_push.tileShift * 2);

	const F32x2 corner = F32x2((F32) (tile & (side - 1)), (F32) (tile >> _push.tileShift)) * _push.tileScale - 1;
	const F32 depth = (F32) (layer + 1) * _push.depthStep + pos.z * _push.heightScale;

	return F32x4(corner + pos.xy * _push.tileScale, depth, 1);
}
