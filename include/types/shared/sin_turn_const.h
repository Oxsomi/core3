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

//types/shared/sin_turn_const.h
//
//The coefficients of the odd polynomial both sides evaluate for sinTurn and cosTurn, as one literal each.
//sin(2 pi f) is f (C1 + z (C3 + z (C5 + z (C7 + z C9)))) with z = f f, on f in [-1/4, 1/4].
//Each is a minimax fit moved to the F32 that minimizes the error as evaluated, with the polynomial exactly 1 at f = 1/4.
//Include after F32 exists.

#pragma once

static const F32 F32_SIN_TURN_C1 = 6.28318501f;
static const F32 F32_SIN_TURN_C3 = -41.3416519f;
static const F32 F32_SIN_TURN_C5 = 81.6009979f;
static const F32 F32_SIN_TURN_C7 = -76.5497818f;
static const F32 F32_SIN_TURN_C9 = 39.536705f;
