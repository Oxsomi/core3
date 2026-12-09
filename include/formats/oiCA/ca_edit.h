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

//formats/oiCA/ca_edit.h

#pragma once
#include "formats/oiCA/ca_file.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Rename a file.
//Moves name if not a ref, otherwise copies.
Bool CAFile_rename(CAFile *caFile, CAHandle fileHandle, const Allocator *alloc, CharString *name, Error *e_rr);

//Moves a file or a folder into another folder; moving into the current parent is a no-op.
//A folder can't be moved into itself or one of its descendants; the destination must not already hold the name.
Bool CAFile_move(CAFile *caFile, CAHandle fileHandle, CAHandle newParent, const Allocator *alloc, Error *e_rr);

//Adding/removing

//Adds a file or folder to parent and returns its handle, or CAHandle_Invalid on failure.
//The name must be an owned string; it is moved into the archive on success and left untouched on failure.
CAHandle CAFile_add(
	CAFile *caFile, CAHandle parent, CharString *name, Ns time, Bool isFile, const Allocator *alloc, Error *e_rr
);

static inline CAHandle CAFile_addFile(
CAFile *caFile, CAHandle parent, CharString *name, Ns time, const Allocator *alloc, Error *e_rr
) {
	return CAFile_add(caFile, parent, name, time, true, alloc, e_rr);
}

static inline CAHandle CAFile_addFolder(
	CAFile *caFile, CAHandle parent, CharString *name, const Allocator *alloc, Error *e_rr
) {
	return CAFile_add(caFile, parent, name, 0, false, alloc, e_rr);
}

//Removes a file; only file handles are accepted, the root and invalid handles are refused.
Bool CAFile_removeFile(CAFile *caFile, CAHandle fileHandle, const Allocator *alloc, Error *e_rr);

//Removes the folder and everything inside it; only non-root folder handles are accepted.
Bool CAFile_removeFolder(CAFile *caFile, CAHandle fileHandle, const Allocator *alloc, Error *e_rr);

//Removes a file or an empty folder; a non-empty folder is refused, use CAFile_removeFolder for it.
Bool CAFile_remove(CAFile *caFile, CAHandle fileHandle, const Allocator *alloc, Error *e_rr);

#ifdef __cplusplus
	}
#endif
