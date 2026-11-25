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

#include "@types.hlsli"

typedef F32x4 F32x4a4[4];       //Should turn into F32x4[4]
typedef F32x4a4 F32x4a4a4[4];       //Should turn into name + array: F32x4a4[4], semantic: float4[4][4]
typedef F32x4a4a4 F32x4a4a4_2;      //Should turn into F32x4a4a4, semantic: float4[4][4]
typedef F32x4a4a4 F32x4a4a4a4[4];   //Should turn into name + array: F32x4a4a4[4], semantic: float4[4][4][4]

typedef F32x4 F32a4;            //Should turn into F32x4
typedef F32x4 F32a4a4[4];       //Should turn into F32x4[4]
typedef F32x4 F32a4a4a4[4][4];      //Should turn into F32x4[4][4]
typedef F32x4 F32a4a4a4a4[4][4][4]; //Should turn into F32x4[4][4][4]

[[oxc::stage("pixel")]]
F32x4 PSMain(F32x4 a : A) : SV_TARGET {
	return a;
}
