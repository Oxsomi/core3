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
//Runs the C++ network wrapper end to end: endpoints, a TCP echo, a UDP round trip and the move semantics.

#include "test_network_loopback.hpp"

#include <utility>

#include <errno.h>
#include <fcntl.h>

extern "C" void Test_networkHpp(Test *t) {

	Test_setModule(t, "Network/Hpp");

	const Allocator *alloc = t->alloc;
	Error *e_rr = &t->err;

	net::Address endpoint = {};

	Test_assert(t, "parse v4", net::parse(StringView("127.0.0.1:1234").handle(), &endpoint, e_rr));
	Test_assert(t, "v4 shape", endpoint.family == EAddressFamily_IPv4 && endpoint.port == 1234);

	String text(*alloc);
	Test_assert(t, "toString", net::toString(&endpoint, alloc, &text.handle(), e_rr));
	Test_assert(t, "text", text == StringView("127.0.0.1:1234"));

	LoopbackPair pair;

	if(!Test_assert(t, "loopback pair", pair.open(t, IpAddress_v4(127, 0, 0, 1, 0))))
		return;

	net::Poller poller;
	U32 clientIndex = 0;
	U32 serverIndex = 0;

	if(!Test_assert(t, "watch both ends", poller.create(2, alloc, e_rr) &&
		poller.add(pair.client.raw()->handle, ESocketEvent_Read | ESocketEvent_Write, NULL, &clientIndex, e_rr) &&
		poller.add(pair.server.raw()->handle, ESocketEvent_Read, NULL, &serverIndex, e_rr)
	))
		return;

	const Buffer out = Buffer_createRefConst("ping", 4);
	U8 scratch[16]{};
	U8 back[16]{};

	if(!Test_assert(t, "server got ping",
		pair.transfer(t, pair.client, pair.server, out, Buffer_createRef(scratch, sizeof(scratch)))
	))
		return;

	Test_assert(t, "client got echo", pair.transfer(
		t, pair.server, pair.client, Buffer_createRefConst(scratch, 4), Buffer_createRef(back, sizeof(back))
	));

	Test_assert(t, "poller count", poller.count() == 2);
	Test_assert(t, "poller modify", poller.modify(clientIndex, ESocketEvent_Read, e_rr));
	Test_assert(t, "poller remove", poller.remove(clientIndex, e_rr) && poller.count() == 1);

	net::Udp a;
	net::Udp b;
	const net::Address any = IpAddress_v4(127, 0, 0, 1, 0);

	if(!Test_assert(t, "udp create a", a.create(&any, e_rr)))
		return;

	if(!Test_assert(t, "udp create b", b.create(&any, e_rr)))
		return;

	net::Address bAddress = {};

	if(!Test_assert(t, "udp b address", b.localAddress(&bAddress, e_rr) && bAddress.port != 0))
		return;

	net::Poller udpPoller;

	if(!Test_assert(t, "udp poller create", udpPoller.create(2, alloc, e_rr)))
		return;

	U32 bIndex = 0;

	if(!Test_assert(t, "poll udp b", udpPoller.add(b.raw()->handle, ESocketEvent_Read, NULL, &bIndex, e_rr)))
		return;

	const C8 datagram[] = "dgram";
	const Buffer outDatagram = Buffer_createRefConst(datagram, 5);

	if(!Test_assert(t, "udp send", a.sendTo(&outDatagram, &bAddress, e_rr)))
		return;

	U8 dscratch[16] = {};
	Buffer inD = Buffer_createRef(dscratch, sizeof(dscratch));
	net::Address sender = {};
	Bool truncated = false;
	Bool arrived = false;
	U64 received = 0;

	Bool udpPollOk = true;

	for(I32 attempt = 0; attempt < 100 && !arrived; ++attempt) {

		U32 readyCount = 0;
		udpPollOk = udpPoller.poll(SECOND, &readyCount, e_rr);

		if(!udpPollOk)
			break;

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

	net::Udp ballast;

	if(!Test_assert(t, "ballast create", ballast.create(&any, e_rr)))
		return;

	net::Udp dup;

	if(!Test_assert(t, "dup create 1", dup.create(&any, e_rr)))
		return;

	I64 oldFd = dup.raw()->handle;

	ballast.close();    //free the lower descriptor so the re-create cannot reuse oldFd

	if(!Test_assert(t, "dup create 2", dup.create(&any, e_rr)))
		return;

	I64 newFd = dup.raw()->handle;

	Test_assert(t, "dup fd changed", oldFd != newFd);
	Test_assert(t, "dup old fd closed", fcntl((int) oldFd, F_GETFD) == -1 && errno == EBADF);
	Test_assert(t, "dup new fd valid", fcntl((int) newFd, F_GETFD) != -1);

	{
		net::Udp holder;

		if(!Test_assert(t, "udp holder create", holder.create(&any, e_rr)))
			return;

		net::Address holderAddress = {};

		if(!Test_assert(t, "udp holder address", holder.localAddress(&holderAddress, e_rr) && holderAddress.port != 0))
			return;

		net::Udp moved = std::move(holder);    //holder's destructor now closes nothing

		const C8 ping[] = "x";
		const Buffer pingBuffer = Buffer_createRefConst(ping, 1);

		if(!Test_assert(t, "moved udp sends", moved.sendTo(&pingBuffer, &holderAddress, e_rr)))
			return;
	}
}
