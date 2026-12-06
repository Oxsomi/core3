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

//platforms/generic/extension.c

#include "platforms/extension.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/container/list_impl.h"
#include "types/base/string_read.h"

TListImpl(ExtensionEntry);

Bool ExtensionRegistry_create(ExtensionRegistry *reg, const Allocator *alloc, Error *e_rr) {

	if(!reg || !alloc) {
		if(e_rr)
			*e_rr = Error_nullPointer(!reg ? 0 : 1, "ExtensionRegistry_create()::reg and alloc are required");

		return false;
	}

	*reg = (ExtensionRegistry) { .entries = { { 0 } }, .alloc = alloc };
	return true;
}

void ExtensionRegistry_free(ExtensionRegistry *reg) {

	if(!reg)
		return;

	#ifdef SUPPORTS_DYNAMIC_LINKING

	//Close the libraries last: their ExtensionInfo lived inside them.
	for(U64 i = 0; i < reg->entries.length; ++i)
		if(ListExtensionEntry_ptrConst(reg->entries, i)->lib)
			DynamicLibrary_free(ListExtensionEntry_ptrConst(reg->entries, i)->lib);

	#endif

	ListExtensionEntry_free(&reg->entries, reg->alloc);
	*reg = (ExtensionRegistry) { 0 };
}

Bool ExtensionRegistry_add(ExtensionRegistry *reg, const ExtensionInfo *info, Error *e_rr) {

	if(!reg || !info) {
		if(e_rr)
			*e_rr = Error_nullPointer(!reg ? 0 : 1, "ExtensionRegistry_add()::reg and info are required");

		return false;
	}

	if(info->structSize != sizeof(ExtensionInfo)) {
		if(e_rr)
			*e_rr = Error_invalidState(0, "ExtensionRegistry_add()::structSize is not sizeof(ExtensionInfo), "
				"the extension was built against a different platforms/extension.h"
			);

		return false;
	}

	if(info->reserved[0] || info->reserved[1]) {
		if(e_rr)
			*e_rr = Error_invalidState(0, "ExtensionRegistry_add()::reserved must be NULL");

		return false;
	}

	if(!info->table || !info->tableSize) {
		if(e_rr)
			*e_rr = Error_invalidParameter(0, 0, "ExtensionRegistry_add()::table and tableSize are required");

		return false;
	}

	if(CharString_isEmpty(info->name)) {
		if(e_rr)
			*e_rr = Error_invalidParameter(0, 0, "ExtensionRegistry_add()::name is required");

		return false;
	}

	if(CharString_isEmpty(info->kind)) {
		if(e_rr)
			*e_rr = Error_invalidParameter(0, 0, "ExtensionRegistry_add()::kind is required");

		return false;
	}

	if((info->capabilities == NULL) != (info->capabilityCount == 0)) {
		if(e_rr)
			*e_rr = Error_invalidParameter(0, 0, "ExtensionRegistry_add()::capabilities and capabilityCount disagree");

		return false;
	}

	if(ExtensionRegistry_findName(reg, info->name)) {
		if(e_rr)
			*e_rr = Error_invalidState(0, "ExtensionRegistry_add()::an extension with this name is already registered");

		return false;
	}

	const ExtensionEntry entry = { .info = info, .lib = NULL };
	return ListExtensionEntry_pushBack(&reg->entries, entry, reg->alloc, e_rr);
}

//The load path needs a dynamic loader: on platforms without one (web) the registry stays
// static, and the DynamicLibrary calls below would have no declarations to compile against.

#ifdef SUPPORTS_DYNAMIC_LINKING

//The host table handed to every module entry. A module's only route to core3 is this table:
//linking or host-export assumptions break where a DLL cannot bind to the loading executable.
static CharString _hostRefCString(const C8 *str) {

	return CharString_createRefCStrConst(str);
}

static const ExtensionHost _extensionHost = {
	.structSize = sizeof(ExtensionHost),
	.refCString = _hostRefCString,
	.reserved = { NULL, NULL },
};

//The entry symbol, the guards, and the move of the library handle into the entry: shared by both
// load paths, so a module is checked identically however it was opened.
static Bool _registerLoaded(ExtensionRegistry *reg, DynamicLibrary lib, U32 minVersion, U32 maxVersion,
	const ExtensionInfo **out, Error *e_rr
) {

	Bool s_uccess = true;
	const ExtensionInfo *(*entry)(const ExtensionHost *) = NULL;

	gotoIfError3(clean, DynamicLibrary_loadSymbol(lib, CharString_createRefCStrConst(Extension_entrySymbol),
		(void **) &entry, e_rr
	));

	if(!entry)
		retError(clean, Error_invalidState(0, "_registerLoaded()::the entry symbol resolved to null"));

	const ExtensionInfo *info = entry(&_extensionHost);

	if(!info)
		retError(clean, Error_invalidState(0, "_registerLoaded()::the entry symbol returned no ExtensionInfo"));

	//The kind interface the loader speaks is what the range is about; a module outside it is
	// refused with the found version and the limit it broke, so a log says which was which.

	if(info->interfaceVersion < minVersion)
		retError(clean, Error_outOfBounds(0, info->interfaceVersion, minVersion,
			"_registerLoaded()::the extension's interfaceVersion is below the accepted range"
		));

	if(info->interfaceVersion > maxVersion)
		retError(clean, Error_outOfBounds(0, info->interfaceVersion, maxVersion,
			"_registerLoaded()::the extension's interfaceVersion is above the accepted range"
		));

	gotoIfError3(clean, ExtensionRegistry_add(reg, info, e_rr));

	//From here the registry owns the library: it must stay open as long as the registry names
	// the extension, so the handle moves into the entry.
	ListExtensionEntry_ptr(reg->entries, reg->entries.length - 1)->lib = lib;
	lib = NULL;

	if(out)
		*out = info;

clean:
	if(!s_uccess && lib)
		DynamicLibrary_free(lib);

	return s_uccess;
}

Bool ExtensionRegistry_load(ExtensionRegistry *reg, CharString path, Bool isAppDir, U32 minVersion,
	U32 maxVersion, const ExtensionInfo **out, Error *e_rr
) {

	if(!reg) {
		if(e_rr)
			*e_rr = Error_nullPointer(0, "ExtensionRegistry_load()::reg is required");

		return false;
	}

	DynamicLibrary lib = NULL;

	if(!DynamicLibrary_load(path, isAppDir, &lib, e_rr))
		return false;

	return _registerLoaded(reg, lib, minVersion, maxVersion, out, e_rr);
}

Bool ExtensionRegistry_loadSystem(ExtensionRegistry *reg, CharString name, U32 minVersion, U32 maxVersion,
	const ExtensionInfo **out, Error *e_rr
) {

	if(!reg) {
		if(e_rr)
			*e_rr = Error_nullPointer(0, "ExtensionRegistry_loadSystem()::reg is required");

		return false;
	}

	DynamicLibrary lib = NULL;

	if(!DynamicLibrary_loadSystem(name, &lib, e_rr))
		return false;

	return _registerLoaded(reg, lib, minVersion, maxVersion, out, e_rr);
}

#endif

U32 ExtensionRegistry_count(const ExtensionRegistry *reg) {

	return reg ? (U32) reg->entries.length : 0;
}

const ExtensionInfo *ExtensionRegistry_get(const ExtensionRegistry *reg, U32 index) {

	if(!reg || index >= reg->entries.length)
		return NULL;

	return ListExtensionEntry_ptrConst(reg->entries, index)->info;
}

const ExtensionInfo *ExtensionRegistry_findName(const ExtensionRegistry *reg, CharString name) {

	if(!reg || CharString_isEmpty(name))
		return NULL;

	for(U64 i = 0; i < reg->entries.length; ++i)
		if(CharString_equalsString(&ListExtensionEntry_ptrConst(reg->entries, i)->info->name, &name,
			EStringCase_Sensitive
		))
			return ListExtensionEntry_ptrConst(reg->entries, i)->info;

	return NULL;
}

const ExtensionInfo *ExtensionRegistry_find(const ExtensionRegistry *reg, CharString kind, CharString capability) {

	if(!reg || CharString_isEmpty(kind) || CharString_isEmpty(capability))
		return NULL;

	for(U64 i = 0; i < reg->entries.length; ++i) {

		const ExtensionInfo *info = ListExtensionEntry_ptrConst(reg->entries, i)->info;

		if(!CharString_equalsString(&info->kind, &kind, EStringCase_Sensitive))
			continue;

		for(U32 c = 0; c < info->capabilityCount; ++c)
			if(CharString_equalsString(&info->capabilities[c], &capability, EStringCase_Sensitive))
				return info;
	}

	return NULL;
}
