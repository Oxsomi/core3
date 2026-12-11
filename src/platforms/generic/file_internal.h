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

//platforms/generic/file_internal.h

#pragma once
#include "platforms/file.h"
#include "platforms/platform.h"
#include "formats/oiCA/ca_file.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Reads [offset, offset + length) of a resolved entry into buf.
Bool File_readVirtualRange(
	const CAFile *caFile,
	CAHandle handle,
	U64 offset,
	U64 length,
	Buffer buf,
	const Allocator *alloc,
	Error *e_rr
);

//Finds the section a // path lives in and the entry path below it.
Bool File_resolveVirtual(
	const CharString *loc,
	CharString *subPath,
	const VirtualSection **section,
	const Allocator *alloc,
	Error *e_rr
);

//Opens a read only stream over one entry of a loaded section.
Bool File_openStreamVirtual(
	const CharString *loc,
	const RefPtrType *streamType,
	StreamRef **output,
	const Allocator *alloc,
	Error *e_rr
);

//The ref ptr type a virtual stream is allocated as.
RefPtrType FileVirtualStream_makeType(const Allocator *alloc);

#ifdef __cplusplus
	}
#endif
