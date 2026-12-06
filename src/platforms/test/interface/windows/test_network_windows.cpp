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

//platforms/test/interface/windows/test_network_windows.cpp
//The windows side: the single stub refuses every call, so this TU pins the stub contract.

#include "platforms/network.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc;
using namespace oxc::c;

//The shared headers are self-contained: the wrapper and test.h above re-include as no-ops.
#include "../test_network_address.h"
#include "../test_network_stub_shared.h"

extern "C" void Test_networkAll(Test *t) {
	//parse/toString are generic now, so the address rows run on windows as well; then the stub rows.
	Test_networkAddressRows(t);
	Test_networkStubContract(t, "Network/Windows");
}
