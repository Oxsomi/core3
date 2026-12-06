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

//platforms/extension.h
//
//The extension registry: named, versioned tables of function pointers, registered at start-up
//or loaded from a shared library. It is the one way extensions reach the code that uses them,
//so an extension is data across the boundary: one ExtensionInfo describing one table, no C++
//and no linking against the user's binary.
//
//The boundary is plain C ABI. An interface kind (a decoder, an importer, a feature) defines the
//table's layout; the registry never reads through it, only the code that speaks that kind does.
//interfaceVersion belongs to the kind: it moves when the table's layout or contracts move, and
//a loader states the range it accepts. structSize guards the ExtensionInfo layout itself: a
//module built against a different platforms/extension.h is refused, not misread.
//
//A dynamic module exports exactly one symbol next to its data, and the registry looks for it:
//
//    EXPORT_SYMBOL const ExtensionInfo *OxcExtension_entry(const ExtensionHost *host);
//
//A module never links against core3 and never calls its functions directly: a shared library
//cannot resolve symbols of the executable that loads it (Windows DLLs have no import path back
//into the host .exe, and Linux only tolerates it by accident of visibility). Everything core3
//offers across the boundary arrives through the ExtensionHost table the registry hands to the
//entry call, so the module's only linkage is that pointer. Growing the table moves the host's
//structSize; a module checks it before using anything past what it was built against.
//
//The ExtensionInfo the entry returns lives in the module and must stay valid until the library
//closes; the registry keeps every library it loaded open until ExtensionRegistry_free.
//Statically registered tables must outlive the registry entry that names them.
//
//Thread safety: the registry is not thread safe. One owner thread registers, loads and reads,
//like the record store; a loaded module's own thread behaviour is the kind interface's contract,
//not the registry's.

#pragma once
#include "platforms/dynamic_library.h"
#include "types/container/list.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;

#define Extension_entrySymbol "OxcExtension_entry"

//What the host offers a module at its entry: the only core3 surface an extension may call.
//refCString wraps a literal C string in a CharString without any allocation (the same contract
//as CharString_createRefCStrConst); the reserved slots are NULL and carry future additions.

typedef struct ExtensionHost {

	U32 structSize;                                            //sizeof(ExtensionHost) as the host built it
	CharString (*refCString)(const C8 *str);
	void *reserved[2];
} ExtensionHost;

//One extension: what it is, which kind interface its table speaks, and what it can do.
//capabilities is searched, never called, so a data-only module (or a script host) can describe
//itself completely.

typedef struct ExtensionInfo {

	U32 structSize;                  //sizeof(ExtensionInfo) as this extension was built
	U32 interfaceVersion;            //the kind interface's version this table implements
	CharString name;                 //unique within a registry, e.g. "ffmpeg"
	CharString kind;                 //the interface kind, e.g. "decoder"
	CharString version;              //the extension's own release, for logs
	const CharString *capabilities;  //what it answers to, e.g. "audio/flac"; may be NULL with count 0
	U32 capabilityCount;
	const void *table;               //the kind's function table; opaque to the registry
	U32 tableSize;                   //sizeof that table as this extension was built
	void *reserved[2];               //must be NULL
} ExtensionInfo;

//One registered extension: its info, and the library that carries it when it was loaded.
//Entries live in creation order; a loaded library stays open until the registry frees, and its
//ExtensionInfo (and everything reachable from the table) dangles after that.

typedef struct ExtensionEntry {

	const ExtensionInfo *info;
	DynamicLibrary lib;              //NULL for a statically registered extension
} ExtensionEntry;

TList(ExtensionEntry);

//Only usable through ExtensionRegistry_create: a zero-initialised registry has a NULL alloc,
//and add/load crash in pushBack.

typedef struct ExtensionRegistry {

	ListExtensionEntry entries;
	const Allocator *alloc;
} ExtensionRegistry;

Bool ExtensionRegistry_create(ExtensionRegistry *reg, const Allocator *alloc, Error *e_rr);
void ExtensionRegistry_free(ExtensionRegistry *reg);

//Registers a compiled-in table. Validates the layout guard, a non-empty name and a non-null
//table, and refuses a duplicate name. The caller keeps the table and the info alive.

Bool ExtensionRegistry_add(ExtensionRegistry *reg, const ExtensionInfo *info, Error *e_rr);

//The load path needs a dynamic loader; platforms without one (web) keep only the static
//registry, as dynamic_library.h does with SUPPORTS_DYNAMIC_LINKING.

#ifdef SUPPORTS_DYNAMIC_LINKING

//Loads a shared library (DynamicLibrary_load semantics for path and isAppDir), finds
//Extension_entrySymbol, calls it, and registers what it returns. The path resolves through
//File_resolve: relative to the app folder with isAppDir, to the working directory without it, and
//an absolute path must be inside the folder it was given, since File_resolve refuses to leave it.
//A missing symbol, a structSize that is not sizeof(ExtensionInfo), or an interfaceVersion outside
//[minVersion, maxVersion] is refused, the version case as Error_outOfBounds with the found version
//in paramValue0 and the limit in paramValue1, and the library is closed again on any refusal.
//out may be NULL.

Bool ExtensionRegistry_load(ExtensionRegistry *reg, CharString path, Bool isAppDir, U32 minVersion,
	U32 maxVersion, const ExtensionInfo **out, Error *e_rr
);

//The same, from a bare library name (DynamicLibrary_loadSystem semantics); the way in when the
//libraries ride along in an apk. Path separators are refused and the name goes to the OS loader's
//whole search path as it is (LD_LIBRARY_PATH and the system directories on linux, LoadLibraryA's
//search order on windows), so any writable folder on those paths can supply the module.

Bool ExtensionRegistry_loadSystem(ExtensionRegistry *reg, CharString name, U32 minVersion, U32 maxVersion,
	const ExtensionInfo **out, Error *e_rr
);

#endif

U32 ExtensionRegistry_count(const ExtensionRegistry *reg);

//NULL out of bounds.

const ExtensionInfo *ExtensionRegistry_get(const ExtensionRegistry *reg, U32 index);

//The first entry with that name, or with that kind and one of that kind entry's capabilities
//exactly equal to capability; NULL when none matches.

const ExtensionInfo *ExtensionRegistry_findName(const ExtensionRegistry *reg, CharString name);
const ExtensionInfo *ExtensionRegistry_find(const ExtensionRegistry *reg, CharString kind, CharString capability);

#ifdef __cplusplus
	}
#endif
