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

//types/math/mat.c

#include "types/math/mat.h"
#include "types/math/quat.h"
#include "types/math/vec4f_swizzle.h"
#include "types/base/mathf.h"

#define MAT_T F32
#define MAT_VEC F32x4
#define MAT_TYPE F32x4x4
#define MAT_QUAT QuatF32
#define MAT_NAME(x) F32x4x4_##x
#define MAT_VEC_NAME(x) F32x4_##x
#define MAT_T_NAME(x) F32_##x
#define MAT_QUAT_NAME(x) QuatF32_##x
#include "types/math/mat_impl.inc.h"
