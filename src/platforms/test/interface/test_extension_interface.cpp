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

//Pre-include the system headers the C headers below use, at global scope; they must not be
// pulled in for the first time inside a namespace, the discipline platforms/file.hpp documents.

#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //buffer_base.h's copies under MSVC, see file.hpp
#endif

//The C test framework carries an extern "C" guard, so it and the registry header are included
// inside oxc::c, where every C type the test names lives.

namespace oxc { namespace c {
	#include "platforms/extension.h"
	#include "types/base/allocator.h"
	#include "types/base/string_read.h"
	#include "types/test/test.h"
}}

//A failing allocator for the allocation-failure rows: every allocation through it fails with Out of memory.
//Static C linkage: the C list code calls it, and the bundles link every suite into one library.

typedef struct ExtFailAllocator {
	const oxc::c::Allocator *alloc;
} ExtFailAllocator;

extern "C" {

	static oxc::c::Bool ExtFail_alloc(void *allocator, oxc::c::U64 length, oxc::c::Buffer *output, oxc::c::Error *e_rr) {

		(void) allocator;
		(void) length;
		(void) output;

		if(e_rr)
			*e_rr = oxc::c::Error_outOfMemory(0, "ExtFail_alloc() injected allocation failure");

		return false;
	}

	static void ExtFail_free(void *allocator, oxc::c::Buffer buffer) {

		const oxc::c::Allocator *base = ((const ExtFailAllocator *) allocator)->alloc;
		base->free(base->ptr, buffer);
	}
}

//The load rows name their modules and pick their loader through the platform header on the include
// path, and they compile wherever SUPPORTS_DYNAMIC_LINKING does.

#if defined(SUPPORTS_DYNAMIC_LINKING)
	#include "extmod_platform.h"
#endif

extern "C" void Test_extension(oxc::c::Test *test) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(test, "Extension");

	Error *e_rr = &test->err;
	const Allocator *alloc = test->alloc;

	//The registry starts empty; create fills in the list and remembers the allocator.
	ExtensionRegistry reg;
	Test_assert(test, "create", ExtensionRegistry_create(&reg, alloc, e_rr));
	Test_assert(test, "empty", ExtensionRegistry_count(&reg) == 0);

	// -- null guards: every pointer argument the functions check, one row each

	{
		ExtensionRegistry probe;
		Error err = Error_none();

		//The refusal rows use a local Error, never e_rr: Test_assert2 fails an assert whose
		// value is true but which left an error on the test, and these errors are expected.
		Test_assert(test, "create null reg refused", !ExtensionRegistry_create(NULL, alloc, &err));
		Test_assert(test, "create null alloc refused", !ExtensionRegistry_create(&probe, NULL, &err));
		Test_assert(test, "add null reg refused", !ExtensionRegistry_add(NULL, NULL, &err));

		//The load rows need a loader; the guard is the build feature macro, not a platform #if.

		#if defined(SUPPORTS_DYNAMIC_LINKING)

		Test_assert(test, "load null reg refused", !ExtensionRegistry_load(
			NULL, CharString_createRefCStrConst("x"), true, 1, 1, NULL, &err
		));

		Test_assert(test, "loadSystem null reg refused", !ExtensionRegistry_loadSystem(
			NULL, CharString_createRefCStrConst("x"), 1, 1, NULL, &err
		));

		#endif

		Test_assert(test, "count null", ExtensionRegistry_count(NULL) == 0);
		Test_assert(test, "get null", ExtensionRegistry_get(NULL, 0) == NULL);
		Test_assert(test, "findName null", ExtensionRegistry_findName(NULL,
			CharString_createRefCStrConst("static.test")
		) == NULL);
		Test_assert(test, "find null", ExtensionRegistry_find(NULL,
			CharString_createRefCStrConst("test"), CharString_createRefCStrConst("run")
		) == NULL);

		Test_assert(test, "add null info refused", !ExtensionRegistry_add(&reg, NULL, &err));
	}

	// -- static registration

	//The static table the rows below register and search: one capability, a small table.
	static CharString runCap = CharString_createRefCStrConst("run");

	static U8 staticTable[8];

	ExtensionInfo staticInfo = {
		.structSize = sizeof(ExtensionInfo),
		.interfaceVersion = 1,
		.name = CharString_createRefCStrConst("static.test"),
		.kind = CharString_createRefCStrConst("test"),
		.version = CharString_createRefCStrConst("0.1"),
		.capabilities = &runCap,
		.capabilityCount = 1,
		.table = staticTable,
		.tableSize = sizeof(staticTable),
	};

	//Add succeeds and the entry sits at index 0; get one past the end is NULL.
	Test_assert(test, "add static", ExtensionRegistry_add(&reg, &staticInfo, e_rr));
	Test_assert(test, "count one", ExtensionRegistry_count(&reg) == 1);
	Test_assert(test, "get", ExtensionRegistry_get(&reg, 0) == &staticInfo);
	Test_assert(test, "get past end", ExtensionRegistry_get(&reg, 1) == NULL);

	//findName answers to the registered name.
	Test_assert(test, "find name",
		ExtensionRegistry_findName(&reg, CharString_createRefCStrConst("static.test")) == &staticInfo
	);

	//find answers to the kind and to one of the entry's capabilities; another capability or kind
	// finds nothing.
	Test_assert(test, "find capability", ExtensionRegistry_find(&reg,
		CharString_createRefCStrConst("test"), CharString_createRefCStrConst("run")
	) == &staticInfo);
	Test_assert(test, "find other capability", ExtensionRegistry_find(&reg,
		CharString_createRefCStrConst("test"), CharString_createRefCStrConst("fly")
	) == NULL);
	Test_assert(test, "find other kind", ExtensionRegistry_find(&reg,
		CharString_createRefCStrConst("other"), CharString_createRefCStrConst("run")
	) == NULL);

	//An empty kind or capability short-circuits find the same way; one row, one early return.
	Test_assert(test, "find empty kind or capability",
		ExtensionRegistry_find(&reg, CharString_createNull(), CharString_createRefCStrConst("run")) == NULL &&
		ExtensionRegistry_find(&reg, CharString_createRefCStrConst("test"), CharString_createNull()) == NULL
	);

	//findName with an empty name finds nothing.
	Test_assert(test, "findName empty", ExtensionRegistry_findName(&reg,
		CharString_createNull()
	) == NULL);

	// -- add() refusals: each row carries its own name so it reaches the check it targets and asserts
	//  the error kind the check reports; the block ends with one count row.
	{
		Error err = Error_none();

		//A duplicate name is refused.
		err = Error_none();
		Test_assert(test, "duplicate refused", !ExtensionRegistry_add(&reg, &staticInfo, &err));
		Test_assert(test, "duplicate is invalid state", err.genericError == EGenericError_InvalidState);

		//A table whose layout guard is wrong: built against a different platforms/extension.h.
		ExtensionInfo wrongLayout = staticInfo;
		wrongLayout.name = CharString_createRefCStrConst("static.wronglayout");
		wrongLayout.structSize = sizeof(ExtensionInfo) - 8;

		err = Error_none();
		Test_assert(test, "wrong layout refused", !ExtensionRegistry_add(&reg, &wrongLayout, &err));
		Test_assert(test, "wrong layout is invalid state", err.genericError == EGenericError_InvalidState);

		//A reserved slot is set: the reserved fields must stay NULL.
		ExtensionInfo reservedSet = staticInfo;
		reservedSet.name = CharString_createRefCStrConst("static.reserved");
		reservedSet.reserved[0] = &staticTable;

		err = Error_none();
		Test_assert(test, "reserved refused", !ExtensionRegistry_add(&reg, &reservedSet, &err));
		Test_assert(test, "reserved is invalid state", err.genericError == EGenericError_InvalidState);

		//The second reserved slot is checked too.
		ExtensionInfo reserved1Set = staticInfo;
		reserved1Set.name = CharString_createRefCStrConst("static.reserved1");
		reserved1Set.reserved[1] = &staticTable;

		err = Error_none();
		Test_assert(test, "reserved[1] refused", !ExtensionRegistry_add(&reg, &reserved1Set, &err));
		Test_assert(test, "reserved[1] is invalid state", err.genericError == EGenericError_InvalidState);

		//A table without a size: the registry cannot tell how much of it is valid.
		ExtensionInfo noTable = staticInfo;
		noTable.name = CharString_createRefCStrConst("static.notable");
		noTable.table = NULL;
		noTable.tableSize = 0;

		err = Error_none();
		Test_assert(test, "no table refused", !ExtensionRegistry_add(&reg, &noTable, &err));
		Test_assert(test, "no table is invalid parameter", err.genericError == EGenericError_InvalidParameter);

		//A table with a size of zero reaches the same check through the other half.
		ExtensionInfo zeroTableSize = staticInfo;
		zeroTableSize.name = CharString_createRefCStrConst("static.zerotablesize");
		zeroTableSize.tableSize = 0;

		err = Error_none();
		Test_assert(test, "zero table size refused", !ExtensionRegistry_add(&reg, &zeroTableSize, &err));
		Test_assert(test, "zero table size is invalid parameter", err.genericError == EGenericError_InvalidParameter);

		//An empty name: the registry keys extensions by name.
		ExtensionInfo emptyName = staticInfo;
		emptyName.name = CharString_createNull();

		err = Error_none();
		Test_assert(test, "empty name refused", !ExtensionRegistry_add(&reg, &emptyName, &err));
		Test_assert(test, "empty name is invalid parameter", err.genericError == EGenericError_InvalidParameter);

		//An empty kind: the kind is what find answers to.
		ExtensionInfo emptyKind = staticInfo;
		emptyKind.name = CharString_createRefCStrConst("static.emptykind");
		emptyKind.kind = CharString_createNull();

		err = Error_none();
		Test_assert(test, "empty kind refused", !ExtensionRegistry_add(&reg, &emptyKind, &err));
		Test_assert(test, "empty kind is invalid parameter", err.genericError == EGenericError_InvalidParameter);

		//Capabilities without a count: the pointer says yes, the count says no.
		ExtensionInfo capsNoCount = staticInfo;
		capsNoCount.name = CharString_createRefCStrConst("static.capsnocount");
		capsNoCount.capabilityCount = 0;

		err = Error_none();
		Test_assert(test, "capabilities without count refused", !ExtensionRegistry_add(&reg, &capsNoCount, &err));
		Test_assert(test, "capabilities without count is invalid parameter",
			err.genericError == EGenericError_InvalidParameter
		);

		//A count without capabilities: the count says yes, the pointer says no.
		ExtensionInfo countNoCaps = staticInfo;
		countNoCaps.name = CharString_createRefCStrConst("static.countnocaps");
		countNoCaps.capabilities = NULL;

		err = Error_none();
		Test_assert(test, "count without capabilities refused", !ExtensionRegistry_add(&reg, &countNoCaps, &err));
		Test_assert(test, "count without capabilities is invalid parameter",
			err.genericError == EGenericError_InvalidParameter
		);

		//No refusal above added an entry: the registry still holds the single static one.
		Test_assert(test, "still one after all refusals", ExtensionRegistry_count(&reg) == 1);
	}

	//A success row with e_rr NULL, on its own registry: the add succeeds and the duplicate is
	// refused with e_rr NULL too, which must not dereference it.
	{
		ExtensionRegistry reg2;

		Test_assert(test, "create null e_rr", ExtensionRegistry_create(&reg2, alloc, NULL));
		Test_assert(test, "add null e_rr", ExtensionRegistry_add(&reg2, &staticInfo, NULL));
		Test_assert(test, "add dup null e_rr refused", !ExtensionRegistry_add(&reg2, &staticInfo, NULL));

		ExtensionRegistry_free(&reg2);
	}

	#if defined(SUPPORTS_DYNAMIC_LINKING)

	// -- loading modules: every row here needs a loader, so it compiles only where one exists.

	//The good module loads and registers; its info answers to find by name and capability.
	const ExtensionInfo *loaded = NULL;
	Test_assert(test, "load good", EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 1, 1, &loaded, e_rr));
	Test_assert(test, "loaded info", loaded && loaded->interfaceVersion == 1 &&
		CharString_equalsCString(&loaded->name, "ext.good", EStringCase_Sensitive)
	);

	Test_assert(test, "count two", ExtensionRegistry_count(&reg) == 2);
	Test_assert(test, "loaded capability", ExtensionRegistry_find(&reg,
		CharString_createRefCStrConst("test"), CharString_createRefCStrConst("read")
	) == loaded);

	//The bad module: interfaceVersion 9999, outside every range the test speaks. The error
	// carries the found version and the limit so a log says which was which.
	{
		Error err = Error_none();
		const ExtensionInfo *never = NULL;

		Test_assert(test, "load bad refused", !EXT_LOAD(&reg, EXT_TEST_BAD_NAME, 1, 1, &never, &err));
		Test_assert(test, "bad is out of bounds", err.genericError == EGenericError_OutOfBounds);
		Test_assert(test, "bad carries versions", err.paramValue0 == 9999 && err.paramValue1 == 1);
		Test_assert(test, "bad not registered",
			ExtensionRegistry_findName(&reg, CharString_createRefCStrConst("ext.bad")) == NULL
		);

		Test_assert(test, "bad not out param", never == NULL);

		//The good module outside the range the loader speaks: 1 is below the minimum, and the
		// error names the limit it broke - the minimum, not the maximum.
		err = Error_none();
		Test_assert(test, "good out of range refused", !EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 2, 4, NULL, &err));
		Test_assert(test, "range error versions", err.genericError == EGenericError_OutOfBounds &&
			err.paramValue0 == 1 && err.paramValue1 == 2
		);
	}

	//The dummy library has no entry symbol: the loader opens it, finds no symbol, refuses with the
	// platform loader's error and writes nothing to out.
	{
		Error err = Error_none();
		const ExtensionInfo *noEntryOut = NULL;

		Test_assert(test, "no entry symbol refused", !EXT_LOAD(&reg, EXT_TEST_DUMMY_NAME, 1, 1, &noEntryOut, &err));
		Test_assert(test, "no entry symbol reports an error", err.genericError != EGenericError_None);
		Test_assert(test, "no entry symbol out untouched", noEntryOut == NULL);
		Test_assert(test, "still two after no entry symbol", ExtensionRegistry_count(&reg) == 2);
	}

	//A missing path is refused by the loader before anything opens (InvalidState from dlopen,
	// PlatformError from LoadLibrary): nothing registers and out stays untouched.
	{
		Error err = Error_none();
		const ExtensionInfo *missingOut = NULL;

		Test_assert(test, "missing path refused", !EXT_LOAD(&reg, "no_such_extension_module_xyz", 1, 1, &missingOut, &err));
		Test_assert(test, "missing path reports an error", err.genericError != EGenericError_None);
		Test_assert(test, "missing path out untouched", missingOut == NULL);
		Test_assert(test, "still two after missing path", ExtensionRegistry_count(&reg) == 2);
	}

	//Loading the same good module again: the second library opens, but add refuses the duplicate name.
	{
		Error err = Error_none();
		const ExtensionInfo *dupOut = NULL;

		Test_assert(test, "load good twice refused", !EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 1, 1, &dupOut, &err));
		Test_assert(test, "duplicate load is invalid state", err.genericError == EGenericError_InvalidState);
		Test_assert(test, "duplicate load out untouched", dupOut == NULL);
		Test_assert(test, "still two after duplicate load", ExtensionRegistry_count(&reg) == 2);
	}

	#endif

	// -- allocation failure: a failing allocator drives the pushBack failure path of add and of
	//  the registration inside a load.
	{
		ExtFailAllocator state = { .alloc = alloc };
		const Allocator failAlloc = { .ptr = &state, .alloc = ExtFail_alloc, .free = ExtFail_free };
		ExtensionRegistry failReg;
		Error err = Error_none();

		//Create only stores the allocator; the first add reaches pushBack and fails there.
		Test_assert(test, "create fail alloc", ExtensionRegistry_create(&failReg, &failAlloc, e_rr));

		err = Error_none();
		Test_assert(test, "add under failing alloc refused", !ExtensionRegistry_add(&failReg, &staticInfo, &err));
		Test_assert(test, "add failure is out of memory", err.genericError == EGenericError_OutOfMemory);
		Test_assert(test, "count zero after add failure", ExtensionRegistry_count(&failReg) == 0);

		#if defined(SUPPORTS_DYNAMIC_LINKING)

		//A load opens the library and its entry answers, but the registration fails the same
		// way: nothing registers and out stays untouched.
		const ExtensionInfo *failOut = NULL;

		err = Error_none();
		Test_assert(test, "load under failing alloc refused", !EXT_LOAD(&failReg, EXT_TEST_GOOD_NAME, 1, 1, &failOut, &err));
		Test_assert(test, "load failure is out of memory", err.genericError == EGenericError_OutOfMemory);
		Test_assert(test, "count zero after load failure", ExtensionRegistry_count(&failReg) == 0);
		Test_assert(test, "load failure out untouched", failOut == NULL);

		#endif

		ExtensionRegistry_free(&failReg);
	}

	ExtensionRegistry_free(&reg);
	Test_assert(test, "freed empty", ExtensionRegistry_count(&reg) == 0);
}
