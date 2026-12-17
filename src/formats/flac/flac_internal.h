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

//formats/flac/flac_internal.h
//Shared internals of the FLAC framing: the CRC-8 and CRC-16 the format defines.

#pragma once
#include "formats/flac/flac.h"
#include "types/base/buffer_base.h"

#ifdef __cplusplus
	extern "C" {
#endif

//CRC-8 (poly 0x07) over frame headers and CRC-16 (poly 0x8005) over frame footers, both init 0.
U8 Flac_crc8(const U8 *data, U64 length);

//Incremental CRC-16: fold bytes in order and read the running value, so the frame scan carries one state.
typedef struct FlacCrc16State {
	U16 crc;
} FlacCrc16State;

void Flac_crc16StateInit(FlacCrc16State *state);
void Flac_crc16StateUpdate(FlacCrc16State *state, const U8 *data, U64 length);

#ifdef __cplusplus
	}
#endif
