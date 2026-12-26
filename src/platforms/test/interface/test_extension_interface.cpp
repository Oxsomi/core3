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

//platforms/test/interface/test_extension_interface.cpp
//The extension registry test: static registration and search, the add and load refusals, and the failing-allocator paths.

#include "types/container/string.hpp"

namespace oxc { namespace c {
	#include "platforms/extension.h"
	#include "types/base/allocator.h"
	#include "types/base/string_read.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" Bool Test_extensionFailAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr);

#if defined(SUPPORTS_DYNAMIC_LINKING)
	#include "extmod_platform.h"
#endif

static void Ext_testAddRefused(
	Test *test,
	const C8 *name,
	ExtensionRegistry *reg,
	const ExtensionInfo *info,
	EGenericError genericError,
	U32 paramId,
	U32 errorSubId
) {

	Error err = Error_none();
	const Bool refused = !ExtensionRegistry_add(reg, info, &err);
	Test_assert(test, name, refused && err.genericError == genericError &&
		err.paramId == paramId && err.errorSubId == errorSubId
	);
}

extern "C" void Test_extension(Test *test) {

	using namespace oxc;

	Test_setModule(test, "Extension");

	Error *e_rr = &test->err;
	const Allocator *alloc = test->alloc;

	ExtensionRegistry reg = {};
	Test_assert(test, "create", ExtensionRegistry_create(&reg, alloc, e_rr));
	Test_assert(test, "empty", ExtensionRegistry_count(&reg) == 0);

	{
		ExtensionRegistry probe = {};
		Error err = Error_none();

		Test_assert(
			test, "create null reg", !ExtensionRegistry_create(nullptr, alloc, &err) &&
			err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
		);

		err = Error_none();

		Test_assert(
			test, "create null alloc", !ExtensionRegistry_create(&probe, nullptr, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 1 && !err.errorSubId && !probe.alloc
		);

		Allocator missing = *alloc;
		missing.alloc = nullptr;
		err = Error_none();

		Test_assert(
			test, "create missing allocation", !ExtensionRegistry_create(&probe, &missing, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 1 && !err.errorSubId && !probe.alloc
		);

		missing = *alloc;
		missing.free = nullptr;
		err = Error_none();

		Test_assert(
			test, "create missing free", !ExtensionRegistry_create(&probe, &missing, &err) &&
			err.genericError == EGenericError_NullPointer && err.paramId == 1 && !err.errorSubId && !probe.alloc
		);

		Ext_testAddRefused(test, "add null reg refused", NULL, NULL, EGenericError_NullPointer, 0, 0);

		#if defined(SUPPORTS_DYNAMIC_LINKING)
			err = Error_none();

			Test_assert(
				test, "load null reg", !ExtensionRegistry_load(NULL, StringView("x").handle(), true, 1, 1, NULL, &err) &&
				err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
			);

			err = Error_none();

			Test_assert(
				test, "system null reg", !ExtensionRegistry_loadSystem(NULL, StringView("x").handle(), 1, 1, NULL, &err) &&
				err.genericError == EGenericError_NullPointer && !err.paramId && !err.errorSubId
			);

			err = Error_none();

			Test_assert(
				test, "uninitialized registry", !EXT_LOAD(&probe, EXT_TEST_GOOD_NAME, 1, 1, NULL, &err) &&
				err.genericError == EGenericError_InvalidState && !err.paramId && err.errorSubId == 1
			);

			err = Error_none();

			Test_assert(
				test, "inverted range", !ExtensionRegistry_load(&reg, StringView("x").handle(), true, 2, 1, NULL, &err) &&
				err.genericError == EGenericError_InvalidParameter && err.paramId == 3 && !err.errorSubId
			);
		#endif

		Test_assert(test, "count null", ExtensionRegistry_count(NULL) == 0);
		Test_assert(test, "get null", ExtensionRegistry_get(NULL, 0) == NULL);
		Test_assert(test, "findName null", ExtensionRegistry_findName(NULL,
			StringView("static.test").handle()
		) == NULL);
		Test_assert(test, "find null", ExtensionRegistry_find(NULL,
			StringView("test").handle(), StringView("run").handle()
		) == NULL);

		Ext_testAddRefused(test, "add null info refused", &reg, NULL, EGenericError_NullPointer, 1, 0);
	}

	const CharString runCap = StringView("run").handle();

	U8 staticTable[8] = {};

	ExtensionInfo staticInfo = {
		.structSize = sizeof(ExtensionInfo),
		.interfaceVersion = 1,
		.name = StringView("static.test").handle(),
		.kind = StringView("test").handle(),
		.version = StringView("0.1").handle(),
		.capabilities = &runCap,
		.capabilityCount = 1,
		.table = staticTable,
		.tableSize = sizeof(staticTable),
	};

	Test_assert(test, "add static", ExtensionRegistry_add(&reg, &staticInfo, e_rr));
	Test_assert(test, "count one", ExtensionRegistry_count(&reg) == 1);
	Test_assert(test, "get", ExtensionRegistry_get(&reg, 0) == &staticInfo);
	Test_assert(test, "get past end", ExtensionRegistry_get(&reg, 1) == NULL);

	Test_assert(test, "find name",
		ExtensionRegistry_findName(&reg, StringView("static.test").handle()) == &staticInfo
	);

	Test_assert(test, "find capability", ExtensionRegistry_find(&reg,
		StringView("test").handle(), StringView("run").handle()
	) == &staticInfo);
	Test_assert(test, "find other capability", ExtensionRegistry_find(&reg,
		StringView("test").handle(), StringView("fly").handle()
	) == NULL);
	Test_assert(test, "find other kind", ExtensionRegistry_find(&reg,
		StringView("other").handle(), StringView("run").handle()
	) == NULL);

	Test_assert(test, "find empty kind or capability",
		ExtensionRegistry_find(&reg, StringView().handle(), StringView("run").handle()) == NULL &&
		ExtensionRegistry_find(&reg, StringView("test").handle(), StringView().handle()) == NULL
	);

	Test_assert(test, "findName empty", ExtensionRegistry_findName(&reg,
		StringView().handle()
	) == NULL);

	ExtensionRegistry blank{};
	Ext_testAddRefused(test, "uninitialised registry refused", &blank, &staticInfo, EGenericError_InvalidState, 0, 1);
	Test_assert(test, "blank registry stays empty", ExtensionRegistry_count(&blank) == 0);

	{
		Ext_testAddRefused(test, "duplicate refused", &reg, &staticInfo, EGenericError_InvalidState, 0, 0);

		ExtensionInfo wrongLayout = staticInfo;
		wrongLayout.name = StringView("static.wronglayout").handle();
		wrongLayout.structSize = sizeof(ExtensionInfo) - 8;
		Ext_testAddRefused(test, "wrong layout refused", &reg, &wrongLayout, EGenericError_InvalidParameter, 1, 0);

		ExtensionInfo reservedSet = staticInfo;
		reservedSet.name = StringView("static.reserved").handle();
		reservedSet.reserved[0] = &staticTable;
		Ext_testAddRefused(test, "reserved refused", &reg, &reservedSet, EGenericError_InvalidParameter, 1, 1);

		ExtensionInfo reserved1Set = staticInfo;
		reserved1Set.name = StringView("static.reserved1").handle();
		reserved1Set.reserved[1] = &staticTable;
		Ext_testAddRefused(test, "reserved[1] refused", &reg, &reserved1Set, EGenericError_InvalidParameter, 1, 1);

		ExtensionInfo noTable = staticInfo;
		noTable.name = StringView("static.notable").handle();
		noTable.table = NULL;
		noTable.tableSize = 0;
		Ext_testAddRefused(test, "no table refused", &reg, &noTable, EGenericError_InvalidParameter, 1, 2);

		ExtensionInfo zeroTableSize = staticInfo;
		zeroTableSize.name = StringView("static.zerotablesize").handle();
		zeroTableSize.tableSize = 0;
		Ext_testAddRefused(test, "zero table size refused", &reg, &zeroTableSize, EGenericError_InvalidParameter, 1, 2);

		ExtensionInfo emptyName = staticInfo;
		emptyName.name = StringView().handle();
		Ext_testAddRefused(test, "empty name refused", &reg, &emptyName, EGenericError_InvalidParameter, 1, 3);

		ExtensionInfo emptyKind = staticInfo;
		emptyKind.name = StringView("static.emptykind").handle();
		emptyKind.kind = StringView().handle();
		Ext_testAddRefused(test, "empty kind refused", &reg, &emptyKind, EGenericError_InvalidParameter, 1, 4);

		ExtensionInfo capsNoCount = staticInfo;
		capsNoCount.name = StringView("static.capsnocount").handle();
		capsNoCount.capabilityCount = 0;
		Ext_testAddRefused(test, "capabilities without count refused", &reg, &capsNoCount,
			EGenericError_InvalidParameter, 1, 5
		);

		ExtensionInfo countNoCaps = staticInfo;
		countNoCaps.name = StringView("static.countnocaps").handle();
		countNoCaps.capabilities = NULL;
		Ext_testAddRefused(test, "count without capabilities refused", &reg, &countNoCaps,
			EGenericError_InvalidParameter, 1, 5
		);

		Test_assert(test, "still one after all refusals", ExtensionRegistry_count(&reg) == 1);
	}

	{
		ExtensionRegistry reg2 = {};

		Test_assert(test, "create null e_rr", ExtensionRegistry_create(&reg2, alloc, NULL));
		Test_assert(test, "add null e_rr", ExtensionRegistry_add(&reg2, &staticInfo, NULL));
		Test_assert(test, "add dup null e_rr refused", !ExtensionRegistry_add(&reg2, &staticInfo, NULL));

		ExtensionRegistry_free(&reg2);
	}

	#if defined(SUPPORTS_DYNAMIC_LINKING)

		const ExtensionInfo *loaded = NULL;
		Test_assert(test, "load good", EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 1, 1, &loaded, e_rr));
		Test_assert(test, "loaded info", loaded && loaded->interfaceVersion == 1 &&
			StringView(loaded->name) == StringView("ext.good")
		);

		Test_assert(test, "count two", ExtensionRegistry_count(&reg) == 2);
		Test_assert(test, "loaded capability", ExtensionRegistry_find(&reg,
			StringView("test").handle(), StringView("read").handle()
		) == loaded);

		{
			Error err = Error_none();
			const ExtensionInfo *never = NULL;

			Test_assert(test, "load bad refused", !EXT_LOAD(&reg, EXT_TEST_BAD_NAME, 1, 1, &never, &err));
			Test_assert(test, "bad is out of bounds",
				err.genericError == EGenericError_OutOfBounds && !err.paramId && !err.errorSubId
			);

			Test_assert(test, "bad carries versions", err.paramValue0 == 9999 && err.paramValue1 == 1);
			Test_assert(test, "bad not registered",
				ExtensionRegistry_findName(&reg, StringView("ext.bad").handle()) == NULL
			);

			Test_assert(test, "bad not out param", never == NULL);

			err = Error_none();
			Test_assert(test, "good out of range refused", !EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 2, 4, NULL, &err));
			Test_assert(test, "range error versions", err.genericError == EGenericError_OutOfBounds &&
				!err.paramId && !err.errorSubId && err.paramValue0 == 1 && err.paramValue1 == 2
			);
		}

		{
			Error err = Error_none();
			const ExtensionInfo *noEntryOut = NULL;

			Test_assert(test, "no entry symbol refused", !EXT_LOAD(&reg, EXT_TEST_DUMMY_NAME, 1, 1, &noEntryOut, &err));
			Test_assert(test, "no entry symbol reports an error",
				err.genericError == Ext_loaderError && !err.paramId && !err.errorSubId
			);

			Test_assert(test, "no entry symbol out untouched", noEntryOut == NULL);
			Test_assert(test, "still two after no entry symbol", ExtensionRegistry_count(&reg) == 2);
		}

		{
			Error err = Error_none();
			const ExtensionInfo *missingOut = NULL;

			Test_assert(test, "missing path refused", !EXT_LOAD(&reg, "no_such_extension_module_xyz", 1, 1, &missingOut, &err));
			Test_assert(test, "missing path reports an error",
				err.genericError == Ext_loaderError && !err.paramId && !err.errorSubId
			);

			Test_assert(test, "missing path out untouched", missingOut == NULL);
			Test_assert(test, "still two after missing path", ExtensionRegistry_count(&reg) == 2);
		}

		{
			Error err = Error_none();
			const ExtensionInfo *dupOut = NULL;

			Test_assert(test, "load good twice refused", !EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 1, 1, &dupOut, &err));
			Test_assert(test, "duplicate load is invalid state", err.genericError == EGenericError_InvalidState &&
				err.paramId == 0 && err.errorSubId == 0
			);

			Test_assert(test, "duplicate load out untouched", dupOut == NULL);
			Test_assert(test, "still two after duplicate load", ExtensionRegistry_count(&reg) == 2);
		}

	#endif

	{
		Allocator failAlloc = *alloc;
		failAlloc.alloc = Test_extensionFailAlloc;
		ExtensionRegistry failReg = {};

		Test_assert(test, "create fail alloc", ExtensionRegistry_create(&failReg, &failAlloc, e_rr));

		Ext_testAddRefused(test, "add under failing alloc refused", &failReg, &staticInfo, EGenericError_OutOfMemory, 0, 0);
		Test_assert(test, "count zero after add failure", ExtensionRegistry_count(&failReg) == 0);

		#if defined(SUPPORTS_DYNAMIC_LINKING)

			const ExtensionInfo *failOut = NULL;

			Error err = Error_none();
			Test_assert(test, "load allocation failure", !EXT_LOAD(&failReg, EXT_TEST_GOOD_NAME, 1, 1, &failOut, &err));
			Test_assert(test, "load failure is out of memory", err.genericError == EGenericError_OutOfMemory &&
				err.paramId == 0 && err.errorSubId == 0
			);

			Test_assert(test, "count zero after load failure", ExtensionRegistry_count(&failReg) == 0);
			Test_assert(test, "load failure out untouched", failOut == NULL);

		#endif

		ExtensionRegistry_free(&failReg);
	}

	ExtensionRegistry_free(&reg);
	Test_assert(test, "freed empty", ExtensionRegistry_count(&reg) == 0);
}
