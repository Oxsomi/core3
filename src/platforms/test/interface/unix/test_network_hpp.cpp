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

//platforms/test/interface/unix/test_network_hpp.cpp
//
//Runs platforms/network.hpp end to end: endpoints through parse and toString, a TCP echo over
//Listener, Tcp and Poller, a UDP datagram round trip, and the move semantics that keep handles
//owned by exactly one place. Every wait runs through a Poller, never a sleep.

#include "platforms/network.hpp"

#include <utility>

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the
//wrapper, which already pulled its C header dependencies in there (test_platforms_file_hpp.cpp
//does the same).

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

extern "C" void Test_networkHpp(oxc::c::Test *t) {

	using namespace oxc;

	Test_setModule(t, "Network/Hpp");

	const c::Allocator *alloc = t->alloc;
	c::Error *e_rr = &t->err;

	// -- endpoints

	net::Address endpoint = {};

	Test_assert(t, "parse v4", net::parse(c::CharString_createRefCStrConst("127.0.0.1:1234"), &endpoint, e_rr));
	Test_assert(t, "v4 shape", endpoint.family == c::EAddressFamily_IPv4 && endpoint.port == 1234);

	c::CharString text = c::CharString_createNull();
	Test_assert(t, "toString", net::toString(&endpoint, alloc, &text, e_rr));
	Test_assert(t, "text", c::CharString_equalsCString(&text, "127.0.0.1:1234", c::EStringCase_Sensitive));
	c::CharString_free(&text, alloc);

	// -- TCP echo over the wrappers

	net::Listener listener;
	const net::Address bind = c::IpAddress_v4(127, 0, 0, 1, 0);

	Test_assert(t, "listener create", listener.create(&bind, 4, e_rr));

	net::Address bound = {};
	Test_assert(t, "listener port", listener.localAddress(&bound, e_rr) && bound.port != 0);

	net::Tcp client;
	Test_assert(t, "client connect", client.connect(&bound, e_rr));

	if(client.connecting()) {

		for(c::I32 attempt = 0; attempt < 100 && client.connecting(); ++attempt) {

			if(client.finishConnect(e_rr))
				break;

			if(!net::isWouldBlock(e_rr))
				break;
		}
	}

	Test_assert(t, "client connected", !client.connecting());

	net::Tcp server;
	c::Bool accepted = false;

	//The pending connection is waited for through a poller: the listener turns readable the
	//moment the kernel finished the handshake, so no sleep is needed.

	net::Poller acceptPoller;
	Test_assert(t, "accept poller create", acceptPoller.create(2, alloc, e_rr));

	c::U32 listenerIndex = 0;
	Test_assert(t, "poll listener", acceptPoller.add(
		listener.raw()->handle, c::ESocketEvent_Read, NULL, &listenerIndex, e_rr
	));

	for(c::I32 attempt = 0; attempt < 100 && !accepted; ++attempt) {

		c::U32 readyCount = 0;
		Test_assert(t, "accept poll", acceptPoller.poll(c::SECOND, &readyCount, e_rr));

		if(readyCount && (acceptPoller.entry(listenerIndex).ready & c::ESocketEvent_Read)) {

			c::Error err = c::Error_none();

			if(listener.accept(server.raw(), &err))
				accepted = true;
			else if(!net::isWouldBlock(&err))
				break;
		}
	}

	Test_assert(t, "accepted", accepted);

	net::Poller poller;
	Test_assert(t, "poller create", poller.create(4, alloc, e_rr));

	c::U32 clientIndex = 0;
	c::U32 serverIndex = 0;
	Test_assert(t, "poll client",
		poller.add(client.raw()->handle, c::ESocketEvent_Read | c::ESocketEvent_Write, NULL, &clientIndex, e_rr)
	);

	Test_assert(t, "poll server", poller.add(server.raw()->handle, c::ESocketEvent_Read, NULL, &serverIndex, e_rr));

	const c::C8 message[] = "ping";
	c::U64 sent = 0;
	const c::Buffer out = c::Buffer_createRefConst(message, 4);
	Test_assert(t, "client send", client.send(&out, &sent, e_rr) && sent == 4);

	c::U8 scratch[16] = {};
	c::Buffer in = c::Buffer_createRef(scratch, sizeof(scratch));
	c::Bool peerClosed = false;
	c::Bool gotPing = false;

	for(c::I32 attempt = 0; attempt < 100 && !gotPing; ++attempt) {

		c::U32 readyCount = 0;
		Test_assert(t, "poll wait", poller.poll(c::SECOND, &readyCount, e_rr));

		if(readyCount && (poller.entry(serverIndex).ready & c::ESocketEvent_Read))
			gotPing = server.receive(&in, &peerClosed, e_rr) && c::Buffer_length(in) == 4;
	}

	Test_assert(t, "server got ping", gotPing && scratch[0] == 'p');

	Test_assert(t, "server echoes", server.send(&in, &sent, e_rr) && sent == 4);

	c::Buffer back = c::Buffer_createRef(scratch, sizeof(scratch));
	c::Bool gotEcho = false;

	for(c::I32 attempt = 0; attempt < 100 && !gotEcho; ++attempt) {

		c::U32 readyCount = 0;
		Test_assert(t, "poll wait echo", poller.poll(c::SECOND, &readyCount, e_rr));

		if(readyCount && (poller.entry(clientIndex).ready & c::ESocketEvent_Read))
			gotEcho = client.receive(&back, &peerClosed, e_rr) && c::Buffer_length(back) == 4;
	}

	Test_assert(t, "client got echo", gotEcho && scratch[0] == 'p');

	Test_assert(t, "poller count", poller.count() == 2);
	Test_assert(t, "poller modify", poller.modify(clientIndex, c::ESocketEvent_Read, e_rr));
	Test_assert(t, "poller remove", poller.remove(clientIndex, e_rr) && poller.count() == 1);

	// -- UDP datagram round trip

	net::Udp a;
	net::Udp b;
	const net::Address any = c::IpAddress_v4(127, 0, 0, 1, 0);

	Test_assert(t, "udp create a", a.create(&any, e_rr));
	Test_assert(t, "udp create b", b.create(&any, e_rr));

	net::Address bAddress = {};
	Test_assert(t, "udp b address", b.localAddress(&bAddress, e_rr) && bAddress.port != 0);

	//The datagram arrival is waited for on its own poller: the queue is watched through poll,
	//not slept on.

	net::Poller udpPoller;
	Test_assert(t, "udp poller create", udpPoller.create(2, alloc, e_rr));

	c::U32 bIndex = 0;
	Test_assert(t, "poll udp b", udpPoller.add(b.raw()->handle, c::ESocketEvent_Read, NULL, &bIndex, e_rr));

	const c::C8 datagram[] = "dgram";
	const c::Buffer outDatagram = c::Buffer_createRefConst(datagram, 5);
	Test_assert(t, "udp send", a.sendTo(&outDatagram, &bAddress, e_rr));

	c::U8 dscratch[16] = {};
	c::Buffer inD = c::Buffer_createRef(dscratch, sizeof(dscratch));
	net::Address sender = {};
	c::Bool truncated = false;
	c::Bool arrived = false;

	for(c::I32 attempt = 0; attempt < 100 && !arrived; ++attempt) {

		c::U32 readyCount = 0;
		Test_assert(t, "udp poll", udpPoller.poll(c::SECOND, &readyCount, e_rr));

		if(readyCount && (udpPoller.entry(bIndex).ready & c::ESocketEvent_Read)) {

			c::Error err = c::Error_none();

			if(b.receiveFrom(&inD, &sender, &truncated, &err))
				arrived = true;
			else if(!net::isWouldBlock(&err))
				break;
		}
	}

	Test_assert(t, "udp arrived", arrived && c::Buffer_length(inD) == 5 && dscratch[0] == 'd' && !truncated);

	// -- moves: the moved-from object must not close the live handle

	{
		net::Udp holder;
		Test_assert(t, "udp holder create", holder.create(&any, e_rr));

		net::Address holderAddress = {};
		Test_assert(t, "udp holder address", holder.localAddress(&holderAddress, e_rr) && holderAddress.port != 0);

		net::Udp moved = std::move(holder);    //holder's destructor now closes nothing

		const c::C8 ping[] = "x";
		const c::Buffer pingBuffer = c::Buffer_createRefConst(ping, 1);
		Test_assert(t, "moved udp sends", moved.sendTo(&pingBuffer, &holderAddress, e_rr));
	}
}
