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

//formats/inflate/inflate.h

#pragma once

#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Error Error;

//Scalar one-shot DEFLATE decompressor: RFC 1951 (raw) and RFC 1950 (zlib wrapper). No allocator:
//everything is written into the caller's buffer. On failure false is returned with an optional Error
// (e_rr may be NULL), and *writtenOut still reports the bytes produced before the failure, which is
// what a chunked loader wants for a truncated but otherwise valid stream. A NULL src, dst or
// writtenOut is refused with EGenericError_NullPointer (the byte count cannot be reported through
// a NULL writtenOut, so the call fails before touching the output).

//Raw DEFLATE stream. Ends on the final block.
Bool Inflate_inflate(const U8 *src, U64 srcLen, U8 *dst, U64 dstCap, U64 *writtenOut, Error *e_rr);

//zlib stream (RFC 1950): 2-byte header (deflate method, no preset dictionary), one DEFLATE stream,
// Adler-32 of the uncompressed data as trailer. This is the form PNG IDAT data is in. The trailer is
// read right after the final block, on the byte boundary it ends on: junk between the stream end and
// the trailer is rejected, junk after the trailer is tolerated as unused data, matching zlib.
Bool Inflate_zlib(const U8 *src, U64 srcLen, U8 *dst, U64 dstCap, U64 *writtenOut, Error *e_rr);

#ifdef __cplusplus
	}
#endif
