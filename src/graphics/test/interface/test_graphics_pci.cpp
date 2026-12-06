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

//This module owns no handles, so it needs nothing out of graphics.hpp; what it needs is the pre-include
//discipline that header performs, which every other converted module gets. It comes through
//test_graphics_shared.hpp first, the way test_graphics_format.cpp does, and the plain C headers below
//then land in oxc::c exactly as there.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/error.h"
	#include "types/base/string_read_helper.h"
	#include "types/container/string.h"
	#include "types/test/test.h"
	#include "graphics/generic/device_info.h"
	#include "test_graphics_shared.h"
} }

//Same namespace the C headers landed in, so the definitions here match the declarations in
//test_graphics_shared.h and the macros in those headers still expand to names that resolve.

using namespace oxc;

//Whether str parses to expected

static c::Bool TestPci_parses(const c::C8 *str, c::U64 expected) {
	c::U64 slot = c::U64_MAX;
	return c::GraphicsDeviceInfo_parsePciSlot(c::CharString_createRefCStrConst(str), &slot) && slot == expected;
}

//Whether str is refused, leaving the result as it was

static c::Bool TestPci_refused(const c::C8 *str) {
	c::U64 slot = 0x1234;
	return !c::GraphicsDeviceInfo_parsePciSlot(c::CharString_createRefCStrConst(str), &slot) && slot == 0x1234;
}

static c::Bool TestPci_formats(c::U64 slot, const c::C8 *expected) {

	c::C8 text[GRAPHICS_PCI_SLOT_CHARS];
	c::GraphicsDeviceInfo_formatPciSlot(slot, text);

	const c::CharString str = c::CharString_createRefCStrConst(text);
	return c::CharString_equalsCStringSensitive(&str, expected);
}

static c::Bool TestPci_listed(const c::C8 *list, c::U64 slot, c::CharString *invalid) {
	return c::GraphicsDeviceInfo_pciListContains(c::CharString_createRefCStrConst(list), slot, invalid);
}

// -- 69. PCI addresses and the ignore list (pure, no device) ---------------------

extern "C" void Test_graphicsPciAddresses(oxc::c::Test *t) {

	c::Test_setModule(t, "GraphicsDeviceInfo/pci");

	//domain << 16 | bus << 8 | device << 3 | function, from each of the three forms, hex digits in either case

	const c::U64 c6 = 0xC6 << 8;
	const c::U64 fields = ((c::U64) 1 << 16) | (0x03 << 8) | (0x1F << 3) | 7;
	const c::U64 wide = ((c::U64) 0x10000 << 16) | (0xE1 << 8);

	Test_assert(t, "parseFull", TestPci_parses("0000:c6:00.0", c6));
	Test_assert(t, "parseNoDomain", TestPci_parses("c6:00.0", c6));
	Test_assert(t, "parseUnderscores", TestPci_parses("0000_c6_00_0", c6));
	Test_assert(t, "parseUnderscoresNoDomain", TestPci_parses("c6_00_0", c6));
	Test_assert(t, "parseUpperCase", TestPci_parses("0000:C6:00.0", c6));
	Test_assert(t, "parseFields", TestPci_parses("0001:03:1f.7", fields) && TestPci_parses("0001_03_1F_7", fields));
	Test_assert(t, "parseWideDomain", TestPci_parses("10000:e1:00.0", wide));

	c::U64 slot = 0;
	Test_assert(t, "parseNullResult", !c::GraphicsDeviceInfo_parsePciSlot(c::CharString_createRefCStrConst("c6:00.0"), NULL));
	Test_assert(t, "parseNull", !c::GraphicsDeviceInfo_parsePciSlot(c::CharString_createNull(), &slot) && !slot);

	//One row per distinct refusal, so a failure names the rule that broke: an empty input, too few or too many
	// fields, a field with the wrong digit count, a field past its value range, and the three separator rules

	static const c::C8 *malformed[] = {
		"",                  //Empty: there is no field to parse
		"c6:00",             //Two fields: at least three are required
		"0000:00:c6:00.0",   //Five fields: one separator too many
		"000:c6:00.0",       //Three digit domain: a domain is four digits or nothing
		"123456789:c6:00.0", //Nine digit domain: a field is at most eight digits
		"0000:6:00.0",       //One digit bus: the bus is two digits
		"0000:c6:0.0",       //One digit device: the device is two digits
		"0000:c6:000.0",     //Three digit device: the device is two digits
		"0000:c6:00.00",     //Two digit function: the function is one digit
		"0000:c6:00.8",      //Function 8: only 0 to 7 exist
		"0000:c6:20.0",      //Device 0x20: only up to 0x1F exist
		"0000.c6.00.0",      //Dot separators: only ':' and '_' separate fields
		"0000:c6_00_0",      //Mixed separators: every separator matches the first
		"0000:c6:00:0"       //Last separator is ':' where the form needs '.'
	};

	c::U64 accepted = c::U64_MAX;

	for(c::U64 i = 0; i < sizeof(malformed) / sizeof(malformed[0]) && accepted == c::U64_MAX; ++i)
		if(!TestPci_refused(malformed[i]))
			accepted = i;

	if(accepted != c::U64_MAX)
		c::Test_print(t, malformed[accepted]);        //The one that was taken for an address

	Test_assert(t, "parseRefusesMalformed", accepted == c::U64_MAX);

	//Lower case with a domain of at least 4 digits, as sysfs names the device, and every form back to the same slot

	Test_assert(t, "formatFull", TestPci_formats(c6, "0000:c6:00.0"));
	Test_assert(t, "formatFields", TestPci_formats(fields, "0001:03:1f.7"));
	Test_assert(t, "formatWideDomain", TestPci_formats(wide, "10000:e1:00.0"));
	Test_assert(t, "formatUnknown", TestPci_formats(c::U64_MAX, "unknown"));

	//The list: commas, spaces around an entry and empty entries, any form per entry

	const c::C8 *list = " 0000:03:00.0, c6:00.0 ,,0000_87_00_0 ";
	c::CharString invalid = c::CharString_createRefCStrConst("not reset");

	Test_assert(t, "listNamesFirst", TestPci_listed(list, 0x0300, &invalid) && !invalid.ptr);
	Test_assert(t, "listNamesNoDomain", TestPci_listed(list, c6, NULL));
	Test_assert(t, "listNamesUnderscores", TestPci_listed(list, 0x8700, NULL));
	Test_assert(t, "listSkipsOthers", !TestPci_listed(list, 0x0700, NULL));
	Test_assert(t, "listOtherDomain", !TestPci_listed(list, ((c::U64) 1 << 16) | 0x0300, NULL));
	Test_assert(t, "listOtherFunction", !TestPci_listed(list, 0x0301, NULL));
	Test_assert(t, "listNeverUnknown", !TestPci_listed(list, c::U64_MAX, NULL));
	Test_assert(t, "listEmpty", !TestPci_listed("", c6, &invalid) && !invalid.ptr);

	Test_assert(
		t, "listNull", !c::GraphicsDeviceInfo_pciListContains(c::CharString_createNull(), c6, &invalid) && !invalid.ptr
	);

	//An entry that isn't an address names nothing and the first such is handed back, the others still count

	Test_assert(
		t, "listGarbageReported",
		TestPci_listed("pci-garbage, 0000:c6:00.0,also bad", c6, &invalid) &&
		c::CharString_equalsCStringSensitive(&invalid, "pci-garbage")
	);

	Test_assert(t, "listGarbageOnly", !TestPci_listed("pci-garbage", c6, &invalid) && invalid.ptr);

	//The reasons of an adapter: the list's own on a slot no machine has, so its config space can't be read and only the
	// list decides; an unknown slot is never ignored, as nothing can name it

	const c::U64 absent = ((c::U64) 0xFFFF << 16) | (0xFF << 8) | (0x1F << 3) | 7;
	const c::CharString absentList = c::CharString_createRefCStrConst("ffff:ff:1f.7");

	Test_assert(t, "ignoredByList", c::GraphicsDeviceInfo_findIgnored(absentList, absent) == c::EGraphicsDeviceIgnored_Env);
	Test_assert(t, "ignoredNotListed", !c::GraphicsDeviceInfo_findIgnored(absentList, absent - 1));
	Test_assert(t, "ignoredNeverUnknown", !c::GraphicsDeviceInfo_findIgnored(absentList, c::U64_MAX));

	const c::CharString envReason = c::CharString_createRefCStrConst(
		c::EGraphicsDeviceIgnored_reason(c::EGraphicsDeviceIgnored_Env)
	);

	const c::CharString envName = c::CharString_createRefCStrConst("OXC3_GPU_IGNORE");

	const c::CharString offBus = c::CharString_createRefCStrConst(
		c::EGraphicsDeviceIgnored_reason(c::EGraphicsDeviceIgnored_Unreachable)
	);

	const c::CharString vendor = c::CharString_createRefCStrConst("0xFFFF");

	Test_assert(
		t, "reasonsNamed",
		c::CharString_containsStringSensitive(&envReason, &envName, 0, 0) &&
		c::CharString_containsStringSensitive(&offBus, &vendor, 0, 0)
	);

	//The gate itself, on an info marked ignored: refused with Unsupported, the slot and the reasons in the error

	c::GraphicsDeviceInfo info{ .pciSlot = absent, .ignored = c::EGraphicsDeviceIgnored_Env };
	c::Error err = c::Error_none();

	Test_assert(
		t, "gateRefusesIgnored",
		!c::GraphicsDeviceInfo_checkUsable(&info, t->alloc, &err) &&
		err.genericError == c::EGenericError_UnsupportedOperation &&
		err.paramValue0 == absent && err.paramValue1 == (c::U64) c::EGraphicsDeviceIgnored_Env
	);

	//An adapter without an address isn't, whatever OXC3_GPU_IGNORE holds; a NULL info is an error

	info = c::GraphicsDeviceInfo{ .pciSlot = c::U64_MAX };
	err = c::Error_none();

	Test_assert(t, "gatePassesUnknown", c::GraphicsDeviceInfo_checkUsable(&info, t->alloc, &err));
	Test_assert(t, "gateNullInfo", !c::GraphicsDeviceInfo_checkUsable(NULL, t->alloc, NULL));
}
