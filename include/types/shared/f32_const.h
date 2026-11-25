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

//types/shared/f32_const.h
//
//F32 constants as one literal each, read by C, C++ and HLSL alike so no side derives its own rounding.
//Include after F32 exists.

#pragma once

static const F32 F32_E = 2.718281828459045f;
static const F32 F32_PI = 3.141592653589793f;
static const F32 F32_TWO_PI = 6.283185307179586f;
static const F32 F32_INV_PI = 0.3183098861837907f;
static const F32 F32_DEG_TO_RAD = 0.017453292519943295f;
static const F32 F32_RAD_TO_DEG = 57.29577951308232f;
