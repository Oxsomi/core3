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
//Runs platforms/network.hpp end to end: endpoints, a TCP echo, a UDP round trip and the move semantics.

#include "platforms/network.hpp"

#include <utility>

//Unix-only system headers for the re-create row at the end: errno/EBADF for the closed-descriptor
// check and fcntl/F_GETFD for the probe itself. The C++ wrapper above stays the first include.
#include <errno.h>
#include <fcntl.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_networkHpp(Test *t) {

	using namespace oxc;

	Test_setModule(t, "Network/Hpp");

	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	// -- endpoints

	net::Address endpoint = {};

	Test_assert(t, "parse v4", net::parse(CharString_createRefCStrConst("127.0.0.1:1234"), &endpoint, e_rr));
	Test_assert(t, "v4 shape", endpoint.family == EAddressFamily_IPv4 && endpoint.port == 1234);

	CharString text = CharString_createNull();
	Test_assert(t, "toString", net::toString(&endpoint, alloc, &text, e_rr));
	Test_assert(t, "text", CharString_equalsCString(&text, "127.0.0.1:1234", EStringCase_Sensitive));
	CharString_free(&text, alloc);

	// -- TCP echo over the wrappers

	net::Listener listener;
	const net::Address bind = IpAddress_v4(127, 0, 0, 1, 0);

	Test_assert(t, "listener create", listener.create(&bind, 4, e_rr));

	net::Address bound = {};
	Test_assert(t, "listener port", listener.localAddress(&bound, e_rr) && bound.port != 0);

	net::Tcp client;
	Test_assert(t, "client connect", client.connect(&bound, e_rr));

	if(client.connecting()) {

		//finishConnect only settles once the socket is writable: wait for Write between attempts.

		net::Poller connectPoller;
		Test_assert(t, "connect poller create", connectPoller.create(1, alloc, e_rr));

		U32 connectIndex = 0;
		Test_assert(t, "poll client connect", connectPoller.add(
			client.raw()->handle, ESocketEvent_Write, NULL, &connectIndex, e_rr
		));

		Bool connectPollOk = true;

		for(I32 attempt = 0; attempt < 100 && client.connecting(); ++attempt) {

			U32 readyCount = 0;
			connectPollOk &= connectPoller.poll(SECOND, &readyCount, e_rr);

			if(readyCount && (connectPoller.entry(connectIndex).ready & ESocketEvent_Write)) {

				if(client.finishConnect(e_rr))
					break;

				if(!net::isWouldBlock(e_rr))
					break;
			}
		}
		Test_assert(t, "connect wait poll", connectPollOk);
	}

	Test_assert(t, "client connected", !client.connecting());

	net::Tcp server;
	Bool accepted = false;

	//The pending connection is waited for through a poller: the listener turns readable the
	// moment the kernel finished the handshake, so no sleep is needed.

	net::Poller acceptPoller;
	Test_assert(t, "accept poller create", acceptPoller.create(2, alloc, e_rr));

	U32 listenerIndex = 0;
	Test_assert(t, "poll listener", acceptPoller.add(
		listener.raw()->handle, ESocketEvent_Read, NULL, &listenerIndex, e_rr
	));

	Bool acceptPollOk = true;

	for(I32 attempt = 0; attempt < 100 && !accepted; ++attempt) {

		U32 readyCount = 0;
		acceptPollOk &= acceptPoller.poll(SECOND, &readyCount, e_rr);

		if(readyCount && (acceptPoller.entry(listenerIndex).ready & ESocketEvent_Read)) {

			Error err = Error_none();

			if(listener.accept(&server, &err))
				accepted = true;
			else if(!net::isWouldBlock(&err))
				break;
		}
	}

	Test_assert(t, "accept poll", acceptPollOk);
	Test_assert(t, "accepted", accepted);

	net::Poller poller;
	Test_assert(t, "poller create", poller.create(4, alloc, e_rr));

	U32 clientIndex = 0;
	U32 serverIndex = 0;
	Test_assert(t, "poll client",
		poller.add(client.raw()->handle, ESocketEvent_Read | ESocketEvent_Write, NULL, &clientIndex, e_rr)
	);

	Test_assert(t, "poll server", poller.add(server.raw()->handle, ESocketEvent_Read, NULL, &serverIndex, e_rr));

	const C8 message[] = "ping";
	U64 sent = 0;
	const Buffer out = Buffer_createRefConst(message, 4);
	Test_assert(t, "client send", client.send(&out, &sent, e_rr) && sent == 4);

	U8 scratch[16] = {};
	Buffer in = Buffer_createRef(scratch, sizeof(scratch));
	Bool peerClosed = false;
	Bool gotPing = false;
	U64 received = 0;

	Bool pollWaitOk = true;

	for(I32 attempt = 0; attempt < 100 && !gotPing; ++attempt) {

		U32 readyCount = 0;
		pollWaitOk &= poller.poll(SECOND, &readyCount, e_rr);

		if(readyCount && (poller.entry(serverIndex).ready & ESocketEvent_Read))
			gotPing = server.receive(in, &received, &peerClosed, e_rr) && received == 4;
	}

	Test_assert(t, "poll wait", pollWaitOk);
	Test_assert(t, "server got ping", gotPing && scratch[0] == 'p');

	//dst is passed by value, so in keeps its 16-byte capacity; the echo sends only the received bytes.

	Buffer echoIn = Buffer_createRef(scratch, received);
	Test_assert(t, "server echoes", server.send(&echoIn, &sent, e_rr) && sent == 4);

	Buffer back = Buffer_createRef(scratch, sizeof(scratch));
	Bool gotEcho = false;
	received = 0;

	Bool pollWaitEchoOk = true;

	for(I32 attempt = 0; attempt < 100 && !gotEcho; ++attempt) {

		U32 readyCount = 0;
		pollWaitEchoOk &= poller.poll(SECOND, &readyCount, e_rr);

		if(readyCount && (poller.entry(clientIndex).ready & ESocketEvent_Read))
			gotEcho = client.receive(back, &received, &peerClosed, e_rr) && received == 4;
	}

	Test_assert(t, "poll wait echo", pollWaitEchoOk);
	Test_assert(t, "client got echo", gotEcho && scratch[0] == 'p');

	Test_assert(t, "poller count", poller.count() == 2);
	Test_assert(t, "poller modify", poller.modify(clientIndex, ESocketEvent_Read, e_rr));
	Test_assert(t, "poller remove", poller.remove(clientIndex, e_rr) && poller.count() == 1);

	// -- UDP datagram round trip

	net::Udp a;
	net::Udp b;
	const net::Address any = IpAddress_v4(127, 0, 0, 1, 0);

	Test_assert(t, "udp create a", a.create(&any, e_rr));
	Test_assert(t, "udp create b", b.create(&any, e_rr));

	net::Address bAddress = {};
	Test_assert(t, "udp b address", b.localAddress(&bAddress, e_rr) && bAddress.port != 0);

	//The datagram arrival is waited for on its own poller: the queue is watched through poll,
	// not slept on.

	net::Poller udpPoller;
	Test_assert(t, "udp poller create", udpPoller.create(2, alloc, e_rr));

	U32 bIndex = 0;
	Test_assert(t, "poll udp b", udpPoller.add(b.raw()->handle, ESocketEvent_Read, NULL, &bIndex, e_rr));

	const C8 datagram[] = "dgram";
	const Buffer outDatagram = Buffer_createRefConst(datagram, 5);
	Test_assert(t, "udp send", a.sendTo(&outDatagram, &bAddress, e_rr));

	U8 dscratch[16] = {};
	Buffer inD = Buffer_createRef(dscratch, sizeof(dscratch));
	net::Address sender = {};
	Bool truncated = false;
	Bool arrived = false;
	received = 0;

	Bool udpPollOk = true;

	for(I32 attempt = 0; attempt < 100 && !arrived; ++attempt) {

		U32 readyCount = 0;
		udpPollOk &= udpPoller.poll(SECOND, &readyCount, e_rr);

		if(readyCount && (udpPoller.entry(bIndex).ready & ESocketEvent_Read)) {

			Error err = Error_none();

			if(b.receiveFrom(inD, &received, &sender, &truncated, &err))
				arrived = true;
			else if(!net::isWouldBlock(&err))
				break;
		}
	}

	Test_assert(t, "udp poll", udpPollOk);
	Test_assert(t, "udp arrived", arrived && received == 5 && dscratch[0] == 'd' && !truncated);

	// -- item 7: creating twice on one wrapper closes the first descriptor; a ballast socket keeps
	// the descriptor numbering unambiguous for the fcntl probe.

	net::Udp ballast;
	Test_assert(t, "ballast create", ballast.create(&any, e_rr));

	net::Udp dup;
	Test_assert(t, "dup create 1", dup.create(&any, e_rr));
	I64 oldFd = dup.raw()->handle;

	ballast.close();    //free the lower descriptor so the re-create cannot reuse oldFd

	Test_assert(t, "dup create 2", dup.create(&any, e_rr));
	I64 newFd = dup.raw()->handle;

	Test_assert(t, "dup fd changed", oldFd != newFd);
	Test_assert(t, "dup old fd closed", fcntl((int) oldFd, F_GETFD) == -1 && errno == EBADF);
	Test_assert(t, "dup new fd valid", fcntl((int) newFd, F_GETFD) != -1);

	// -- moves: the moved-from object must not close the live handle

	{
		net::Udp holder;
		Test_assert(t, "udp holder create", holder.create(&any, e_rr));

		net::Address holderAddress = {};
		Test_assert(t, "udp holder address", holder.localAddress(&holderAddress, e_rr) && holderAddress.port != 0);

		net::Udp moved = std::move(holder);    //holder's destructor now closes nothing

		const C8 ping[] = "x";
		const Buffer pingBuffer = Buffer_createRefConst(ping, 1);
		Test_assert(t, "moved udp sends", moved.sendTo(&pingBuffer, &holderAddress, e_rr));
	}
}
