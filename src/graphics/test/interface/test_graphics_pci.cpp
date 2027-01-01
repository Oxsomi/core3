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

//graphics/test/interface/test_graphics_pci.cpp

//69. PCI addresses (GraphicsDeviceInfo::pciSlot) and the ignore list (OXC3_GPU_IGNORE).
//Pure: no device, and the list is handed in as a string rather than read from the environment, so these always run.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/error.h"
	#include "types/base/string_read_helper.h"
	#include "types/container/string.h"
	#include "types/test/test.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/device_info_internal.h"
	#include "graphics/generic/pipeline.h"
	#include "graphics/generic/pipeline_layout.h"
	#include "graphics/generic/sampler.h"
	#include "types/container/ref_ptr.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::c;

static Bool TestPci_parses(const C8 *str, U64 expected) {
	U64 slot = U64_MAX;
	return GraphicsDeviceInfo_parsePciSlot(CharString_createRefCStrConst(str), &slot) && slot == expected;
}

static Bool TestPci_refused(const C8 *str) {
	U64 slot = 0x1234;
	return !GraphicsDeviceInfo_parsePciSlot(CharString_createRefCStrConst(str), &slot) && slot == 0x1234;
}

static Bool TestPci_formats(U64 slot, const C8 *expected) {

	C8 text[GRAPHICS_PCI_SLOT_CHARS];
	GraphicsDeviceInfo_formatPciSlot(slot, text);

	const CharString str = CharString_createRefCStrConst(text);
	return CharString_equalsCStringSensitive(&str, expected);
}

static Bool TestPci_listed(const C8 *list, U64 slot) {
	return GraphicsDeviceInfo_pciListContains(CharString_createRefCStrConst(list), slot);
}

static U64 TestPci_sentinelFrees = 0;

static void TestPci_sentinelFree(void *data, const void *alloc) {
	(void) data;
	(void) alloc;
	++TestPci_sentinelFrees;
}

// -- 69. PCI addresses and the ignore list (pure, no device) ---------------------

extern "C" void Test_graphicsPciAddresses(Test *t) {

	Test_setModule(t, "GraphicsDeviceInfo/pci");

	//domain << 16 | bus << 8 | device << 3 | function, from each of the three forms, hex digits in either case

	const U64 c6 = 0xC6 << 8;
	const U64 fields = ((U64) 1 << 16) | (0x03 << 8) | (0x1F << 3) | 7;
	const U64 wide = ((U64) 0x10000 << 16) | (0xE1 << 8);

	Test_assert(t, "parseFull", TestPci_parses("0000:c6:00.0", c6));
	Test_assert(t, "parseNoDomain", TestPci_parses("c6:00.0", c6));
	Test_assert(t, "parseUnderscores", TestPci_parses("0000_c6_00_0", c6));
	Test_assert(t, "parseUnderscoresNoDomain", TestPci_parses("c6_00_0", c6));
	Test_assert(t, "parseUpperCase", TestPci_parses("0000:C6:00.0", c6));
	Test_assert(t, "parseFields", TestPci_parses("0001:03:1f.7", fields) && TestPci_parses("0001_03_1F_7", fields));
	Test_assert(t, "parseWideDomain", TestPci_parses("10000:e1:00.0", wide));

	U64 slot = 0;
	Test_assert(t, "parseNullResult", !GraphicsDeviceInfo_parsePciSlot(CharString_createRefCStrConst("c6:00.0"), NULL));
	Test_assert(t, "parseNull", !GraphicsDeviceInfo_parsePciSlot(CharString_createNull(), &slot) && !slot);

	static const C8 *malformed[] = {
		"",
		"c6:00",
		"0000:00:c6:00.0",
		"000:c6:00.0",          //A domain is four digits or none
		"123456789:c6:00.0",    //A field is at most eight digits
		"0000:6:00.0",
		"0000:c6:000.0",
		"0000:c6:00.00",
		"0000:c6:00.8",
		"0000:c6:20.0",
		"0000.c6.00.0",
		"0000:c6_00_0",         //Every separator matches the first
		"0000:c6:00:0"
	};

	U64 accepted = U64_MAX;

	for(U64 i = 0; i < sizeof(malformed) / sizeof(malformed[0]) && accepted == U64_MAX; ++i)
		if(!TestPci_refused(malformed[i]))
			accepted = i;

	if(accepted != U64_MAX)
		Test_print(t, malformed[accepted]);

	Test_assert(t, "parseRefusesMalformed", accepted == U64_MAX);

	//Lower case with at least 4 domain digits, as sysfs names the device

	Test_assert(t, "formatFull", TestPci_formats(c6, "0000:c6:00.0"));
	Test_assert(t, "formatFields", TestPci_formats(fields, "0001:03:1f.7"));
	Test_assert(t, "formatWideDomain", TestPci_formats(wide, "10000:e1:00.0"));
	Test_assert(t, "formatUnknown", TestPci_formats(U64_MAX, "unknown"));

	//The list: commas, spaces around an entry and empty entries, any form per entry

	const C8 *list = " 0000:03:00.0, c6:00.0 ,,0000_87_00_0 ";
	CharString invalid = CharString_createRefCStrConst("not reset");

	Test_assert(t, "listNamesFirst", TestPci_listed(list, 0x0300));
	Test_assert(t, "listNamesNoDomain", TestPci_listed(list, c6));
	Test_assert(t, "listNamesUnderscores", TestPci_listed(list, 0x8700));
	Test_assert(t, "listSkipsOthers", !TestPci_listed(list, 0x0700));
	Test_assert(t, "listOtherDomain", !TestPci_listed(list, ((U64) 1 << 16) | 0x0300));
	Test_assert(t, "listOtherFunction", !TestPci_listed(list, 0x0301));
	Test_assert(t, "listNeverUnknown", !TestPci_listed(list, U64_MAX));
	Test_assert(t, "listEmpty", !TestPci_listed("", c6));
	Test_assert(t, "listNull", !GraphicsDeviceInfo_pciListContains(CharString_createNull(), c6));

	//An entry that isn't an address names nothing and the first such is reported, the others still count

	Test_assert(t, "listGarbageNamesOthers", TestPci_listed("pci-garbage, 0000:c6:00.0,also bad", c6));

	Test_assert(
		t, "listGarbageReported",
		GraphicsDeviceInfo_pciListFirstInvalid(
			CharString_createRefCStrConst("pci-garbage, 0000:c6:00.0,also bad"), &invalid
		) &&
		CharString_equalsCStringSensitive(&invalid, "pci-garbage")
	);

	Test_assert(t, "listGarbageNotNamed", !TestPci_listed("pci-garbage", c6));

	Test_assert(
		t, "listAllValid",
		!GraphicsDeviceInfo_pciListFirstInvalid(CharString_createRefCStrConst(list), NULL) &&
		!GraphicsDeviceInfo_pciListFirstInvalid(CharString_createNull(), NULL)
	);

	//The reasons of an adapter: the list decides a slot no machine has; an unknown slot is never ignored

	const U64 absent = ((U64) 0xFFFF << 16) | (0xFF << 8) | (0x1F << 3) | 7;
	const CharString absentList = CharString_createRefCStrConst("ffff:ff:1f.7");

	Test_assert(t, "ignoredByList", GraphicsDeviceInfo_findIgnored(absentList, absent) == EGraphicsDeviceIgnored_Env);
	Test_assert(t, "ignoredNotListed", !GraphicsDeviceInfo_findIgnored(absentList, absent - 1));
	Test_assert(t, "ignoredNeverUnknown", !GraphicsDeviceInfo_findIgnored(absentList, U64_MAX));

	const CharString envReason = CharString_createRefCStrConst(
		EGraphicsDeviceIgnored_reason(EGraphicsDeviceIgnored_Env)
	);

	const CharString envName = CharString_createRefCStrConst("OXC3_GPU_IGNORE");

	const CharString offBus = CharString_createRefCStrConst(
		EGraphicsDeviceIgnored_reason(EGraphicsDeviceIgnored_Unreachable)
	);

	const CharString vendor = CharString_createRefCStrConst("0xFFFF");

	Test_assert(
		t, "reasonsNamed",
		CharString_containsStringSensitive(&envReason, &envName, 0, 0) &&
		CharString_containsStringSensitive(&offBus, &vendor, 0, 0)
	);

	//The gate on an info marked ignored: refused with Unsupported, errorSubId 0 for the list and 1 for off the bus

	GraphicsDeviceInfo info{ .pciSlot = absent, .ignored = EGraphicsDeviceIgnored_Env };
	Error err = Error_none();

	Test_assert(
		t, "gateRefusesIgnored",
		!GraphicsDeviceInfo_checkUsable(&info, t->alloc, &err) &&
		err.genericError == EGenericError_UnsupportedOperation &&
		err.errorSubId == 0
	);

	info.ignored = EGraphicsDeviceIgnored_Unreachable;
	err = Error_none();

	Test_assert(
		t, "gateRefusesOffBus",
		!GraphicsDeviceInfo_checkUsable(&info, t->alloc, &err) &&
		err.genericError == EGenericError_UnsupportedOperation &&
		err.errorSubId == 1
	);

	//An adapter without an address isn't, whatever OXC3_GPU_IGNORE holds; a NULL info is an error

	info = GraphicsDeviceInfo{ .pciSlot = U64_MAX };
	err = Error_none();

	Test_assert(t, "gatePassesUnknown", GraphicsDeviceInfo_checkUsable(&info, t->alloc, &err));
	Test_assert(t, "gateNullInfo", !GraphicsDeviceInfo_checkUsable(NULL, t->alloc, NULL));

	//Failed createPipelineLayout/createSampler preserve live out-params; wrong-type device RefPtrs fail safely.
	TestPci_sentinelFrees = 0;

	struct TestPci_Sentinel { U64 bogusInstance, pad; };

	const RefPtrType sentinelType{
		.typeId = 0x7FFFFFFEu,
		.lengthAndAlignment = RefPtrType_pack(sizeof(TestPci_Sentinel), alignof(TestPci_Sentinel)),
		.alloc = t->alloc, .freeInvoke = TestPci_sentinelFree
	};
	c::RefPtr *sentinel = NULL;

	Test_assert(t, "createSentinel", RefPtr_create(&sentinelType, &sentinel, &err));

	if(sentinel) {

		RefPtr_data(sentinel, TestPci_Sentinel)->bogusInstance = (U64) 0x100;
		c::RefPtr *const saved = sentinel;
		PipelineLayoutRef *layoutOut = (PipelineLayoutRef*) sentinel;
		SamplerRef *samplerOut = (SamplerRef*) sentinel;
		SamplerInfo samplerInfo{};
		SHFile sh{};
		SHEntry shEntry{};
		PipelineRef *pipeOut = NULL;
		PipelineStage stage{};
		ListPipelineStage stages{};
		ListSHFile bins{};
		ListPipelineRaytracingGroup groups{};
		PipelineRaytracingInfo rtInfo{};
		Error errC = Error_none(), errR = Error_none();
		ListSHEntry_createRef(&shEntry, 1, &sh.entries, NULL);
		ListPipelineStage_createRef(&stage, 1, &stages, NULL);
		ListSHFile_createRef(&sh, 1, &bins, NULL);

		Test_assert(
			t, "createPreservesOutParamAndRejectsWrongDevType",
			!GraphicsDeviceRef_createPipelineLayout(NULL, NULL, NULL, &layoutOut, &err) &&
			layoutOut == (PipelineLayoutRef*) saved &&
			!GraphicsDeviceRef_createSampler(NULL, samplerInfo, false, NULL, NULL, &samplerOut, &err) &&
			samplerOut == (SamplerRef*) saved &&
			!TestPci_sentinelFrees && AtomicI64_load(&sentinel->refCount) == 1 &&
			!GraphicsDeviceRef_createPipelineCompute(
				(GraphicsDeviceRef*) sentinel, &sh, NULL, 0, NULL, EPipelineFlags_None, NULL, &pipeOut, &errC
			) && errC.genericError == EGenericError_InvalidParameter &&
			!GraphicsDeviceRef_createPipelineRaytracingExt(
				(GraphicsDeviceRef*) sentinel, &stages, &bins, &groups, &rtInfo, NULL, EPipelineFlags_None, NULL,
				&pipeOut, &errR
			) && errR.genericError == EGenericError_InvalidParameter && !pipeOut
		);

		RefPtr_dec(&sentinel);
		Test_assert(t, "sentinelFreedOnce", !sentinel && TestPci_sentinelFrees == 1);
	}
}
