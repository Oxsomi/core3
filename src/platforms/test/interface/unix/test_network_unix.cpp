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

//platforms/test/interface/unix/test_network_unix.cpp
//Registration TU for the unix build: runs the seven loopback network modules in this folder.

#include "platforms/network.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc;
using namespace oxc::c;

//Defined in test_network_interface.cpp and test_network_hpp.cpp, this folder.

extern "C" void Test_networkAddress(Test *t);
extern "C" void Test_networkTcp(Test *t);
extern "C" void Test_networkConnect(Test *t);
extern "C" void Test_networkUdp(Test *t);
extern "C" void Test_networkPoller(Test *t);
extern "C" void Test_networkContract(Test *t);
extern "C" void Test_networkHpp(Test *t);

extern "C" void Test_networkAll(Test *t) {

	Test_networkAddress(t);
	Test_networkTcp(t);
	Test_networkConnect(t);
	Test_networkUdp(t);
	Test_networkPoller(t);
	Test_networkContract(t);
	Test_networkHpp(t);
}
