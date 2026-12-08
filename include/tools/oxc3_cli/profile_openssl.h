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

//tools/oxc3_cli/profile_openssl.h
//
//Reads the table `openssl speed` prints, for the rates `profile openssl` compares with OxC3's.

#pragma once
#include "types/container/string.h"
#include "types/base/error.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Called for each block size of each algorithm row openssl speed prints, with its rate in bytes a second
typedef Bool (*ProfileOpenSSLRowFunc)(const CharString *name, U64 blockBytes, F64 bytesPerSecond, void *user, Error *e_rr);

Bool ProfileOpenSSL_parse(CharString text, ProfileOpenSSLRowFunc callback, void *user, Error *e_rr);

#ifdef __cplusplus
	}
#endif
