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

//types/math/quat.c

#include "types/math/quat.h"
#include "types/math/vec4f_swizzle.h"
#include "types/base/error.h"
#include "types/base/mathf.h"

#define QUAT_T F32
#define QUAT_VEC F32x4
#define QUAT_TYPE QuatF32
#define QUAT_NAME(x) QuatF32_##x
#define QUAT_VEC_NAME(x) F32x4_##x
#define QUAT_T_NAME(x) F32_##x
#define QUAT_LITERAL(x) x##f
#include "types/math/quat_impl.inc.h"
