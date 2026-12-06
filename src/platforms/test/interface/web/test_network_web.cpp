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

//platforms/test/interface/web/test_network_web.cpp
//
//The web side of the network tests. Emscripten emulates sockets over WebSockets: there is no
//loopback TCP/UDP under node, so webnetwork.c refuses every call the way wnetwork.c does on
//windows. Instead of the unix loopback exchanges (test/interface/unix/) this TU pins the stub
//contract: the rows live in test_network_stub_shared.h, shared with the windows stub
//(test/interface/windows/), and this TU calls them with the module name Network/Web.

#include "platforms/network.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc;

//The shared header is self-contained: the wrapper and test.h above re-include as no-ops.
#include "../test_network_stub_shared.h"

extern "C" void Test_networkAll(c::Test *t) {
	Test_networkStubContract(t, "Network/Web");
}
