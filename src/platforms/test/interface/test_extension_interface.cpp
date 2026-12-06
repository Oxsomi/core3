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
//
//The extension registry: static tables register and answer to name, kind and capability; a test
//library loads through its entry symbol; a module whose interface version is outside the accepted
//range is refused with the found version and the limit in the error. Every refusal row carries its
//own name so it reaches the check it targets and asserts the error kind the check reports; a
//failing allocator drives the pushBack failure path of add and of the registration inside a load;
//a failed load leaves the registry unchanged and out untouched. The static rows need no loader and
//run on every platform; only the load rows sit behind SUPPORTS_DYNAMIC_LINKING, the build feature
//macro, never a platform #if. The module file names and the load-vs-loadSystem choice come from the
//platform header CMake picked (test/interface/<platform>/extmod_platform.h), so this file holds no
//platform branches.

//Pre-include the system headers the C headers below use, at global scope; they must not be
//pulled in for the first time inside a namespace, the discipline platforms/file.hpp documents.

#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //buffer_base.h's copies under MSVC, see file.hpp
#endif

//The C test framework carries an extern "C" guard, so it is included inside oxc::c, as the
//suite's other C++ TUs do. The registry header joins it there, so every C type the test names -
//Allocator, Error, CharString, ExtensionInfo - lives in oxc::c.

namespace oxc { namespace c {
	#include "platforms/extension.h"
	#include "types/base/allocator.h"
	#include "types/base/string_read.h"
	#include "types/test/test.h"
}}

//A failing allocator for the allocation-failure rows: every allocation through it fails with
//Out of memory, driving ExtensionRegistry_add and the registration inside a load down their
//pushBack failure path. The free forwards to the wrapped allocator, as the suite's other
//failing allocators do. C linkage: the C list code calls these through C function pointers.
//Static: the web and android bundles link every suite into one library, where a global name of
//this shape would collide with another suite's. They sit outside the loader guard because the
//add rows run on every platform.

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

//The load rows name their modules and pick their loader through the platform header CMake put on
//the include path (test/interface/<platform>/extmod_platform.h); it defines EXT_TEST_GOOD_NAME,
//EXT_TEST_BAD_NAME, EXT_TEST_DUMMY_NAME and EXT_LOAD. Only the load rows use it, and they compile
//wherever SUPPORTS_DYNAMIC_LINKING does; web has no loader and compiles the static rows only.

#if defined(SUPPORTS_DYNAMIC_LINKING)
	#include "extmod_platform.h"
#endif

extern "C" void Test_extension(oxc::c::Test *test) {

	using namespace oxc;

	Test_setModule(test, "Extension");

	c::Error *e_rr = &test->err;
	const c::Allocator *alloc = test->alloc;

	//The registry starts empty; create fills in the list and remembers the allocator.
	c::ExtensionRegistry reg;
	Test_assert(test, "create", c::ExtensionRegistry_create(&reg, alloc, e_rr));
	Test_assert(test, "empty", c::ExtensionRegistry_count(&reg) == 0);

	// -- null guards: every pointer argument the functions check, one row each

	{
		c::ExtensionRegistry probe;
		c::Error err = c::Error_none();

		//The refusal rows use a local Error, never e_rr: Test_assert2 fails an assert whose
		//value is true but which left an error on the test, and these errors are expected.
		Test_assert(test, "create null reg refused", !c::ExtensionRegistry_create(NULL, alloc, &err));
		Test_assert(test, "create null alloc refused", !c::ExtensionRegistry_create(&probe, NULL, &err));
		Test_assert(test, "add null reg refused", !c::ExtensionRegistry_add(NULL, NULL, &err));

		//The load rows need a loader; the guard is the build feature macro, not a platform #if.

		#if defined(SUPPORTS_DYNAMIC_LINKING)

		Test_assert(test, "load null reg refused", !c::ExtensionRegistry_load(
			NULL, c::CharString_createRefCStrConst("x"), true, 1, 1, NULL, &err
		));

		Test_assert(test, "loadSystem null reg refused", !c::ExtensionRegistry_loadSystem(
			NULL, c::CharString_createRefCStrConst("x"), 1, 1, NULL, &err
		));

		#endif

		Test_assert(test, "count null", c::ExtensionRegistry_count(NULL) == 0);
		Test_assert(test, "get null", c::ExtensionRegistry_get(NULL, 0) == NULL);
		Test_assert(test, "findName null", c::ExtensionRegistry_findName(NULL,
			c::CharString_createRefCStrConst("static.test")
		) == NULL);
		Test_assert(test, "find null", c::ExtensionRegistry_find(NULL,
			c::CharString_createRefCStrConst("test"), c::CharString_createRefCStrConst("run")
		) == NULL);

		Test_assert(test, "add null info refused", !c::ExtensionRegistry_add(&reg, NULL, &err));
	}

	// -- static registration

	//The static table the rows below register and search: one capability, a small table.
	static c::CharString runCap = c::CharString_createRefCStrConst("run");

	static c::U8 staticTable[8];

	c::ExtensionInfo staticInfo = {
		.structSize = sizeof(c::ExtensionInfo),
		.interfaceVersion = 1,
		.name = c::CharString_createRefCStrConst("static.test"),
		.kind = c::CharString_createRefCStrConst("test"),
		.version = c::CharString_createRefCStrConst("0.1"),
		.capabilities = &runCap,
		.capabilityCount = 1,
		.table = staticTable,
		.tableSize = sizeof(staticTable),
	};

	//Add succeeds and the entry sits at index 0; get one past the end is NULL.
	Test_assert(test, "add static", c::ExtensionRegistry_add(&reg, &staticInfo, e_rr));
	Test_assert(test, "count one", c::ExtensionRegistry_count(&reg) == 1);
	Test_assert(test, "get", c::ExtensionRegistry_get(&reg, 0) == &staticInfo);
	Test_assert(test, "get past end", c::ExtensionRegistry_get(&reg, 1) == NULL);

	//findName answers to the registered name.
	Test_assert(test, "find name",
		c::ExtensionRegistry_findName(&reg, c::CharString_createRefCStrConst("static.test")) == &staticInfo
	);

	//find answers to the kind and to one of the entry's capabilities; another capability or kind
	//finds nothing.
	Test_assert(test, "find capability", c::ExtensionRegistry_find(&reg,
		c::CharString_createRefCStrConst("test"), c::CharString_createRefCStrConst("run")
	) == &staticInfo);
	Test_assert(test, "find other capability", c::ExtensionRegistry_find(&reg,
		c::CharString_createRefCStrConst("test"), c::CharString_createRefCStrConst("fly")
	) == NULL);
	Test_assert(test, "find other kind", c::ExtensionRegistry_find(&reg,
		c::CharString_createRefCStrConst("other"), c::CharString_createRefCStrConst("run")
	) == NULL);

	//An empty kind or capability short-circuits find the same way; one row, one early return.
	Test_assert(test, "find empty kind or capability",
		c::ExtensionRegistry_find(&reg, c::CharString_createNull(), c::CharString_createRefCStrConst("run")) == NULL &&
		c::ExtensionRegistry_find(&reg, c::CharString_createRefCStrConst("test"), c::CharString_createNull()) == NULL
	);

	//findName with an empty name finds nothing.
	Test_assert(test, "findName empty", c::ExtensionRegistry_findName(&reg,
		c::CharString_createNull()
	) == NULL);

	// -- add() refusals: each row carries its own name so it reaches the check it targets, and
	//each one asserts the error kind the check reports. The block ends with one count row: no
	//refusal added an entry.
	{
		c::Error err = c::Error_none();

		//A duplicate name is refused.
		err = c::Error_none();
		Test_assert(test, "duplicate refused", !c::ExtensionRegistry_add(&reg, &staticInfo, &err));
		Test_assert(test, "duplicate is invalid state", err.genericError == c::EGenericError_InvalidState);

		//A table whose layout guard is wrong: built against a different platforms/extension.h.
		c::ExtensionInfo wrongLayout = staticInfo;
		wrongLayout.name = c::CharString_createRefCStrConst("static.wronglayout");
		wrongLayout.structSize = sizeof(c::ExtensionInfo) - 8;

		err = c::Error_none();
		Test_assert(test, "wrong layout refused", !c::ExtensionRegistry_add(&reg, &wrongLayout, &err));
		Test_assert(test, "wrong layout is invalid state", err.genericError == c::EGenericError_InvalidState);

		//A reserved slot is set: the reserved fields must stay NULL.
		c::ExtensionInfo reservedSet = staticInfo;
		reservedSet.name = c::CharString_createRefCStrConst("static.reserved");
		reservedSet.reserved[0] = &staticTable;

		err = c::Error_none();
		Test_assert(test, "reserved refused", !c::ExtensionRegistry_add(&reg, &reservedSet, &err));
		Test_assert(test, "reserved is invalid state", err.genericError == c::EGenericError_InvalidState);

		//The second reserved slot is checked too.
		c::ExtensionInfo reserved1Set = staticInfo;
		reserved1Set.name = c::CharString_createRefCStrConst("static.reserved1");
		reserved1Set.reserved[1] = &staticTable;

		err = c::Error_none();
		Test_assert(test, "reserved[1] refused", !c::ExtensionRegistry_add(&reg, &reserved1Set, &err));
		Test_assert(test, "reserved[1] is invalid state", err.genericError == c::EGenericError_InvalidState);

		//A table without a size: the registry cannot tell how much of it is valid.
		c::ExtensionInfo noTable = staticInfo;
		noTable.name = c::CharString_createRefCStrConst("static.notable");
		noTable.table = NULL;
		noTable.tableSize = 0;

		err = c::Error_none();
		Test_assert(test, "no table refused", !c::ExtensionRegistry_add(&reg, &noTable, &err));
		Test_assert(test, "no table is invalid parameter", err.genericError == c::EGenericError_InvalidParameter);

		//A table with a size of zero reaches the same check through the other half.
		c::ExtensionInfo zeroTableSize = staticInfo;
		zeroTableSize.name = c::CharString_createRefCStrConst("static.zerotablesize");
		zeroTableSize.tableSize = 0;

		err = c::Error_none();
		Test_assert(test, "zero table size refused", !c::ExtensionRegistry_add(&reg, &zeroTableSize, &err));
		Test_assert(test, "zero table size is invalid parameter", err.genericError == c::EGenericError_InvalidParameter);

		//An empty name: the registry keys extensions by name.
		c::ExtensionInfo emptyName = staticInfo;
		emptyName.name = c::CharString_createNull();

		err = c::Error_none();
		Test_assert(test, "empty name refused", !c::ExtensionRegistry_add(&reg, &emptyName, &err));
		Test_assert(test, "empty name is invalid parameter", err.genericError == c::EGenericError_InvalidParameter);

		//An empty kind: the kind is what find answers to.
		c::ExtensionInfo emptyKind = staticInfo;
		emptyKind.name = c::CharString_createRefCStrConst("static.emptykind");
		emptyKind.kind = c::CharString_createNull();

		err = c::Error_none();
		Test_assert(test, "empty kind refused", !c::ExtensionRegistry_add(&reg, &emptyKind, &err));
		Test_assert(test, "empty kind is invalid parameter", err.genericError == c::EGenericError_InvalidParameter);

		//Capabilities without a count: the pointer says yes, the count says no.
		c::ExtensionInfo capsNoCount = staticInfo;
		capsNoCount.name = c::CharString_createRefCStrConst("static.capsnocount");
		capsNoCount.capabilityCount = 0;

		err = c::Error_none();
		Test_assert(test, "capabilities without count refused", !c::ExtensionRegistry_add(&reg, &capsNoCount, &err));
		Test_assert(test, "capabilities without count is invalid parameter",
			err.genericError == c::EGenericError_InvalidParameter
		);

		//A count without capabilities: the count says yes, the pointer says no.
		c::ExtensionInfo countNoCaps = staticInfo;
		countNoCaps.name = c::CharString_createRefCStrConst("static.countnocaps");
		countNoCaps.capabilities = NULL;

		err = c::Error_none();
		Test_assert(test, "count without capabilities refused", !c::ExtensionRegistry_add(&reg, &countNoCaps, &err));
		Test_assert(test, "count without capabilities is invalid parameter",
			err.genericError == c::EGenericError_InvalidParameter
		);

		//No refusal above added an entry: the registry still holds the single static one.
		Test_assert(test, "still one after all refusals", c::ExtensionRegistry_count(&reg) == 1);
	}

	//A success row with e_rr NULL, on its own registry: the add succeeds and the duplicate is
	//refused with e_rr NULL too, which must not dereference it.
	{
		c::ExtensionRegistry reg2;

		Test_assert(test, "create null e_rr", c::ExtensionRegistry_create(&reg2, alloc, NULL));
		Test_assert(test, "add null e_rr", c::ExtensionRegistry_add(&reg2, &staticInfo, NULL));
		Test_assert(test, "add dup null e_rr refused", !c::ExtensionRegistry_add(&reg2, &staticInfo, NULL));

		c::ExtensionRegistry_free(&reg2);
	}

	#if defined(SUPPORTS_DYNAMIC_LINKING)

	// -- loading modules: every row here needs a loader, so it compiles only where one exists;
	//SUPPORTS_DYNAMIC_LINKING is the build feature macro dynamic_library.h defines, never a
	//platform #if.

	//The good module loads and registers; its info answers to find by name and capability.
	const c::ExtensionInfo *loaded = NULL;
	Test_assert(test, "load good", EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 1, 1, &loaded, e_rr));
	Test_assert(test, "loaded info", loaded && loaded->interfaceVersion == 1 &&
		c::CharString_equalsCString(&loaded->name, "ext.good", c::EStringCase_Sensitive)
	);

	Test_assert(test, "count two", c::ExtensionRegistry_count(&reg) == 2);
	Test_assert(test, "loaded capability", c::ExtensionRegistry_find(&reg,
		c::CharString_createRefCStrConst("test"), c::CharString_createRefCStrConst("read")
	) == loaded);

	//The bad module: interfaceVersion 9999, outside every range the test speaks. The error
	//carries the found version and the limit so a log says which was which.
	{
		c::Error err = c::Error_none();
		const c::ExtensionInfo *never = NULL;

		Test_assert(test, "load bad refused", !EXT_LOAD(&reg, EXT_TEST_BAD_NAME, 1, 1, &never, &err));
		Test_assert(test, "bad is out of bounds", err.genericError == c::EGenericError_OutOfBounds);
		Test_assert(test, "bad carries versions", err.paramValue0 == 9999 && err.paramValue1 == 1);
		Test_assert(test, "bad not registered",
			c::ExtensionRegistry_findName(&reg, c::CharString_createRefCStrConst("ext.bad")) == NULL
		);

		Test_assert(test, "bad not out param", never == NULL);

		//The good module outside the range the loader speaks: 1 is below the minimum, and the
		//error names the limit it broke - the minimum, not the maximum.
		err = c::Error_none();
		Test_assert(test, "good out of range refused", !EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 2, 4, NULL, &err));
		Test_assert(test, "range error versions", err.genericError == c::EGenericError_OutOfBounds &&
			err.paramValue0 == 1 && err.paramValue1 == 2
		);
	}

	//The dummy library has no entry symbol: the loader opens it but finds no symbol, refuses with the
	//platform loader's error (InvalidState from dlsym, PlatformError from GetProcAddress), and writes
	//nothing to out.
	{
		c::Error err = c::Error_none();
		const c::ExtensionInfo *noEntryOut = NULL;

		Test_assert(test, "no entry symbol refused", !EXT_LOAD(&reg, EXT_TEST_DUMMY_NAME, 1, 1, &noEntryOut, &err));
		Test_assert(test, "no entry symbol reports an error", err.genericError != c::EGenericError_None);
		Test_assert(test, "no entry symbol out untouched", noEntryOut == NULL);
		Test_assert(test, "still two after no entry symbol", c::ExtensionRegistry_count(&reg) == 2);
	}

	//A missing path is refused by the loader before anything opens (InvalidState from dlopen,
	//PlatformError from LoadLibrary): nothing registers and out stays untouched.
	{
		c::Error err = c::Error_none();
		const c::ExtensionInfo *missingOut = NULL;

		Test_assert(test, "missing path refused", !EXT_LOAD(&reg, "no_such_extension_module_xyz", 1, 1, &missingOut, &err));
		Test_assert(test, "missing path reports an error", err.genericError != c::EGenericError_None);
		Test_assert(test, "missing path out untouched", missingOut == NULL);
		Test_assert(test, "still two after missing path", c::ExtensionRegistry_count(&reg) == 2);
	}

	//Loading the same good module again: the second library opens, but add refuses the duplicate
	//name, and the refusal path closes the second handle again - the count is what the test can
	//see of that.
	{
		c::Error err = c::Error_none();
		const c::ExtensionInfo *dupOut = NULL;

		Test_assert(test, "load good twice refused", !EXT_LOAD(&reg, EXT_TEST_GOOD_NAME, 1, 1, &dupOut, &err));
		Test_assert(test, "duplicate load is invalid state", err.genericError == c::EGenericError_InvalidState);
		Test_assert(test, "duplicate load out untouched", dupOut == NULL);
		Test_assert(test, "still two after duplicate load", c::ExtensionRegistry_count(&reg) == 2);
	}

	#endif

	// -- allocation failure: a failing allocator drives the pushBack failure path of add and of
	//the registration inside a load.
	{
		ExtFailAllocator state = { .alloc = alloc };
		const c::Allocator failAlloc = { .ptr = &state, .alloc = ExtFail_alloc, .free = ExtFail_free };
		c::ExtensionRegistry failReg;
		c::Error err = c::Error_none();

		//Create only stores the allocator; the first add reaches pushBack and fails there.
		Test_assert(test, "create fail alloc", c::ExtensionRegistry_create(&failReg, &failAlloc, e_rr));

		err = c::Error_none();
		Test_assert(test, "add under failing alloc refused", !c::ExtensionRegistry_add(&failReg, &staticInfo, &err));
		Test_assert(test, "add failure is out of memory", err.genericError == c::EGenericError_OutOfMemory);
		Test_assert(test, "count zero after add failure", c::ExtensionRegistry_count(&failReg) == 0);

		#if defined(SUPPORTS_DYNAMIC_LINKING)

		//A load opens the library and its entry answers, but the registration fails the same
		//way: nothing registers and out stays untouched.
		const c::ExtensionInfo *failOut = NULL;

		err = c::Error_none();
		Test_assert(test, "load under failing alloc refused", !EXT_LOAD(&failReg, EXT_TEST_GOOD_NAME, 1, 1, &failOut, &err));
		Test_assert(test, "load failure is out of memory", err.genericError == c::EGenericError_OutOfMemory);
		Test_assert(test, "count zero after load failure", c::ExtensionRegistry_count(&failReg) == 0);
		Test_assert(test, "load failure out untouched", failOut == NULL);

		#endif

		c::ExtensionRegistry_free(&failReg);
	}

	c::ExtensionRegistry_free(&reg);
	Test_assert(test, "freed empty", c::ExtensionRegistry_count(&reg) == 0);
}
