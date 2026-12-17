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

//platforms/test/extmod/ext_good.c

//A well-formed extension module for the registry test: interfaceVersion 1, one capability.

#include "platforms/extension.h"

static CharString capabilities[] = { { { 0 }, 0, 0 } };
static const U8 tableSlot[16] = { 0 };

static ExtensionInfo info;
static Bool filled = false;

EXPORT_SYMBOL const ExtensionInfo *OxcExtension_entry(const ExtensionHost *host) {

	if(!host || host->structSize != sizeof(ExtensionHost) || !host->refCString)
		return NULL;

	if(!filled) {

		capabilities[0] = host->refCString("read");
		info = (ExtensionInfo) {
			.structSize = sizeof(ExtensionInfo),
			.interfaceVersion = 1,
			.name = host->refCString("ext.good"),
			.kind = host->refCString("test"),
			.version = host->refCString("1.0"),
			.capabilities = capabilities,
			.capabilityCount = 1,
			.table = tableSlot,
			.tableSize = sizeof(tableSlot),
		};

		filled = true;
	}

	return &info;
}
