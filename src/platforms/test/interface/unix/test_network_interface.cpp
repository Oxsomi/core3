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

//platforms/test/interface/unix/test_network_interface.cpp

#include "test_network_loopback.hpp"

#include <errno.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../test_network_address.h"

extern "C" void Test_networkAddress(Test *t) {
	Test_networkAddressRows(t);
}

static void tcpRoundTrip(Test *t, IpAddress bindAddress) {

	LoopbackPair pair;

	if(!Test_assert(t, "connected pair", pair.open(t, bindAddress)))
		return;

	const C8 message[] = "hello core3 loopback";
	const Buffer out = Buffer_createRefConst(message, sizeof(message));
	U8 in[64]{};
	U8 back[64]{};

	if(!Test_assert(t, "server payload",
		pair.transfer(t, pair.client, pair.server, out, Buffer_createRef(in, sizeof(in)))
	))
		return;

	const Buffer echo = Buffer_createRefConst(in, sizeof(message));

	if(!Test_assert(t, "client echo",
		pair.transfer(t, pair.server, pair.client, echo, Buffer_createRef(back, sizeof(back)))
	))
		return;

	IpAddress remote{};
	IpAddress local{};
	Test_assert(t, "addresses agree", pair.client.remoteAddress(&remote, &t->err) &&
		pair.server.localAddress(&local, &t->err) && _sameAddress(&remote, &local)
	);

	pair.client.close();
	Bool closed = false;
	U64 drained = 999;
	Test_assert(t, "orderly close", pair.wait(t, pair.server.raw()->handle, ESocketEvent_Read) &&
		pair.server.receive(Buffer_createRef(in, sizeof(in)), &drained, &closed, &t->err) && closed && !drained
	);
}

extern "C" void Test_networkTcp(Test *t) {

	Test_setModule(t, "Network/Tcp");

	IpAddress v4 = IpAddress_v4(127, 0, 0, 1, 0);
	tcpRoundTrip(t, v4);

	IpAddress v6 = { .family = EAddressFamily_IPv6, .port = 0 };
	v6.bytes[15] = 1;    //::1

	Test_setModule(t, "Network/Tcp/V6ONLY");

	IpAddress v6any = { .family = EAddressFamily_IPv6, .port = 0 };    //all-zero bytes = [::]

	net::Listener v6ListenerOwner;
	TcpListener &v6Listener = *v6ListenerOwner.raw();
	Error v6Err = Error_none();
	Bool v6ListenerCreated = TcpListener_create(&v6Listener, &v6any, 1, &v6Err);

	if (
		!v6ListenerCreated &&
		v6Err.genericError == EGenericError_PlatformError &&
		(v6Err.paramValue0 == (U64) EAFNOSUPPORT || v6Err.paramValue0 == (U64) EADDRNOTAVAIL)
	) {
		Test_print(t, "IPv6 unavailable (EAFNOSUPPORT/EADDRNOTAVAIL), skipping V6ONLY rows");
	}

	else {

		Test_assert(t, "v6only v6 wildcard listener", v6ListenerCreated);
		if(!v6ListenerCreated)
			return;

		IpAddress v6Port = { .family = EAddressFamily_IPv6, .port = 0 };

		if(!Test_assert(t, "v6only v6 addr", TcpListener_localAddress(&v6Listener, &v6Port, &t->err)))
			return;

		if(!Test_assert(t, "v6only port found", v6Port.port != 0))
			return;

		IpAddress v4any = IpAddress_v4(0, 0, 0, 0, v6Port.port);
		net::Listener v4ListenerOwner;
		TcpListener &v4Listener = *v4ListenerOwner.raw();

		if(!Test_assert(t, "v6only v4 listener same port", TcpListener_create(&v4Listener, &v4any, 1, &t->err)))
			return;

		TcpListener_close(&v4Listener);
		TcpListener_close(&v6Listener);

		Test_setModule(t, "Network/Tcp/IPv6");
		tcpRoundTrip(t, v6);
	}
}

extern "C" void Test_networkConnect(Test *t) {

	Test_setModule(t, "Network/Connect");

	const IpAddress loopback = IpAddress_v4(127, 0, 0, 1, 0);
	net::Listener finder;
	IpAddress closed{};

	if(!Test_assert(t, "find closed port", finder.create(&loopback, 1, &t->err) &&
		finder.localAddress(&closed, &t->err) && closed.port
	))
		return;

	finder.close();
	net::Tcp socket;
	Error err = Error_none();

	if(socket.connect(&closed, &err)) {

		for(U32 i = 0; i < 10 && socket.connecting(); ++i) {

			const U32 mask = ESocketEvent_Read | ESocketEvent_Write;

			if(!LoopbackPair::wait(t, socket.raw()->handle, mask)) {
				Test_assert(t, "refusal readiness", false);
				return;
			}

			err = Error_none();

			if(socket.finishConnect(&err) || !net::isWouldBlock(&err))
				break;
		}

		if(!Test_assert(t, "asynchronous refusal", socket.raw()->failed &&
			networkError(err, EGenericError_PlatformError, 0, 1) && err.paramValue0 == ECONNREFUSED
		))
			return;

		err = Error_none();
		Test_assert(t, "failed second finish",
			!socket.finishConnect(&err) && networkError(err, EGenericError_InvalidState)
		);

		U8 byte = 0;
		const Buffer buffer = Buffer_createRef(&byte, 1);
		U64 bytes = 999;
		Bool peer = true;
		err = Error_none();
		Test_assert(t, "failed receive", !socket.receive(buffer, &bytes, &peer, &err) &&
			networkError(err, EGenericError_InvalidState) && bytes == 999 && peer
		);

		err = Error_none();
		Test_assert(t, "failed send", !socket.send(&buffer, &bytes, &err) &&
			networkError(err, EGenericError_InvalidState) && !bytes
		);
	}

	else Test_assert(t, "synchronous refusal",
		networkError(err, EGenericError_PlatformError) && err.paramValue0 == ECONNREFUSED
	);

	if(!Test_assert(t, "still listener", finder.create(&loopback, 1, &t->err)))
		return;

	TcpSocket fake = { .handle = finder.raw()->handle, .connecting = true };
	err = Error_none();
	Test_assert(t, "pending connect", !TcpSocket_finishConnect(&fake, &err) && Error_isWouldBlock(&err) &&
		networkError(err, EGenericError_PlatformError) && fake.connecting && !fake.failed
	);
}

extern "C" void Test_networkUdp(Test *t) {

	Test_setModule(t, "Network/Udp/IPv4");

	const Allocator *alloc = t->alloc;

	IpAddress any = IpAddress_v4(127, 0, 0, 1, 0);
	net::Udp aOwner;
	UdpSocket &a = *aOwner.raw();
	net::Udp bOwner;
	UdpSocket &b = *bOwner.raw();

	if(!Test_assert(t, "create a", UdpSocket_create(&a, &any, &t->err)))
		return;

	if(!Test_assert(t, "create b", UdpSocket_create(&b, &any, &t->err)))
		return;

	Error nullErr = Error_none();
	Test_assert(t, "sendTo NULL data fails", !UdpSocket_sendTo(&a, NULL, &any, &nullErr) &&
		networkError(nullErr, EGenericError_NullPointer, 1)
	);

	IpAddress aAddr = { .family = EAddressFamily_IPv4, .port = 0 };
	IpAddress bAddr = { .family = EAddressFamily_IPv4, .port = 0 };

	if(!Test_assert(t, "a address", UdpSocket_localAddress(&a, &aAddr, &t->err)))
		return;

	if(!Test_assert(t, "b address", UdpSocket_localAddress(&b, &bAddr, &t->err)))
		return;

	Test_assert(t, "distinct ports", aAddr.port != bAddr.port);

	net::Poller pollerOwner;
	SocketPoller &poller = *pollerOwner.raw();

	if(!Test_assert(t, "poller create", SocketPoller_create(&poller, 4, alloc, &t->err)))
		return;

	U32 bIndex = 0;

	if(!Test_assert(t, "poll b", SocketPoller_add(
		&poller, b.handle, ESocketEvent_Read, NULL, &bIndex, &t->err
	)))
		return;

	Ns start = Time_now();
	U32 ready = 0;

	if(!Test_assert(t, "udp poll timeout", SocketPoller_poll(&poller, 20 * MS, &ready, &t->err)))
		return;

	Test_assert(t, "timeout ready zero", ready == 0);
	Test_assert(t, "timeout waited", Time_now() - start >= 10 * MS);

	const C8 first[] = "ping";
	const C8 second[] = "pong";
	Buffer d1 = Buffer_createRefConst(first, sizeof(first));
	Buffer d2 = Buffer_createRefConst(second, sizeof(second));

	if(!Test_assert(t, "send 1", UdpSocket_sendTo(&a, &d1, &bAddr, &t->err)))
		return;

	if(!Test_assert(t, "send 2", UdpSocket_sendTo(&a, &d2, &bAddr, &t->err)))
		return;

	U8 in[16];
	IpAddress sender = { .family = EAddressFamily_IPv4, .port = 0 };
	Bool truncated = false;
	U64 received = 0;

	ready = 0;

	if(!Test_assert(t, "poll datagram 1", SocketPoller_poll(&poller, SECOND, &ready, &t->err)))
		return;

	Test_assert(t, "b ready", ready == 1);
	Buffer r1 = Buffer_createRef(in, sizeof(in));

	if(!Test_assert(t, "receive 1", UdpSocket_receiveFrom(&b, r1, &received, &sender, &truncated, &t->err)))
		return;

	Test_assert(t, "datagram 1 bytes", received == sizeof(first) && !truncated);
	Test_assert(t, "datagram 1 payload",
		Buffer_eq(Buffer_createRef(in, received), Buffer_createRefConst(first, sizeof(first)))
	);

	Test_assert(t, "sender is a", sender.port == aAddr.port);

	r1 = Buffer_createRef(in, sizeof(in));
	received = 0;

	if(!Test_assert(t, "poll datagram 2", SocketPoller_poll(&poller, SECOND, &ready, &t->err)))
		return;

	if(!Test_assert(t, "receive 2", UdpSocket_receiveFrom(&b, r1, &received, &sender, &truncated, &t->err)))
		return;

	Test_assert(t, "datagram 2 payload", received == sizeof(second) &&
		Buffer_eq(Buffer_createRef(in, received), Buffer_createRefConst(second, sizeof(second)))
	);

	const C8 longDatagram[] = "0123456789abcdef0123456789abcdef";
	Buffer d3 = Buffer_createRefConst(longDatagram, sizeof(longDatagram));

	if(!Test_assert(t, "send big", UdpSocket_sendTo(&a, &d3, &bAddr, &t->err)))
		return;

	U8 small[4];
	r1 = Buffer_createRef(small, sizeof(small));
	received = 0;

	if(!Test_assert(t, "poll big", SocketPoller_poll(&poller, SECOND, &ready, &t->err)))
		return;

	if(!Test_assert(t, "receive clipped", UdpSocket_receiveFrom(&b, r1, &received, &sender, &truncated, &t->err)))
		return;

	Test_assert(t, "clipped length", received == sizeof(small));
	Test_assert(t, "truncated reported", truncated);

	const C8 exact[] = "1234";    //4 chars, 5 bytes on the wire with the NUL
	Buffer d4 = Buffer_createRefConst(exact, sizeof(exact));

	if(!Test_assert(t, "send exact", UdpSocket_sendTo(&a, &d4, &bAddr, &t->err)))
		return;

	U8 exactIn[5];
	r1 = Buffer_createRef(exactIn, sizeof(exactIn));
	received = 0;

	if(!Test_assert(t, "poll exact", SocketPoller_poll(&poller, SECOND, &ready, &t->err)))
		return;

	if(!Test_assert(t, "receive exact", UdpSocket_receiveFrom(&b, r1, &received, &sender, &truncated, &t->err)))
		return;

	Test_assert(t, "exact length", received == sizeof(exact));
	Test_assert(t, "exact not truncated", !truncated);
	Test_assert(t, "exact payload",
		Buffer_eq(Buffer_createRef(exactIn, received), Buffer_createRefConst(exact, sizeof(exact)))
	);

	Test_setModule(t, "Network/Udp/IPv6");

	IpAddress v6 = { .family = EAddressFamily_IPv6, .port = 0 };
	v6.bytes[15] = 1;
	net::Udp v6aOwner;
	UdpSocket &v6a = *v6aOwner.raw();
	net::Udp v6bOwner;
	UdpSocket &v6b = *v6bOwner.raw();

	Error v6Err = Error_none();
	const Bool v6Created = UdpSocket_create(&v6a, &v6, &v6Err);

	if (
		!v6Created &&
		v6Err.genericError == EGenericError_PlatformError &&
		(v6Err.paramValue0 == (U64) EAFNOSUPPORT || v6Err.paramValue0 == (U64) EADDRNOTAVAIL)
	) {
		Test_print(t, "IPv6 loopback unavailable (EAFNOSUPPORT/EADDRNOTAVAIL), skipping IPv6 UDP rows");
	}

	else Test_assert(t, "v6 create a", v6Created);

	if(v6Created) {

		if(!Test_assert(t, "v6 create b", UdpSocket_create(&v6b, &v6, &t->err)))
			return;

		IpAddress v6bAddr = { .family = EAddressFamily_IPv6, .port = 0 };

		if(!Test_assert(t, "v6 b address", UdpSocket_localAddress(&v6b, &v6bAddr, &t->err)))
			return;

		const C8 v6Message[] = "v6 loopback";
		Buffer v6d = Buffer_createRefConst(v6Message, sizeof(v6Message));

		if(!Test_assert(t, "v6 send", UdpSocket_sendTo(&v6a, &v6d, &v6bAddr, &t->err)))
			return;

		U32 v6bIndex = 0;

		if(!Test_assert(t, "v6 poll add", SocketPoller_add(
			&poller, v6b.handle, ESocketEvent_Read, NULL, &v6bIndex, &t->err
		)))
			return;

		U32 v6Ready = 0;

		if(!Test_assert(t, "v6 datagram ready", SocketPoller_poll(&poller, SECOND, &v6Ready, &t->err) &&
			v6Ready && (poller.entries[v6bIndex].ready & ESocketEvent_Read)
		))
			return;

		U8 v6In[32];
		Buffer v6r = Buffer_createRef(v6In, sizeof(v6In));
		U64 v6Received = 0;
		truncated = false;
		Error v6RecvErr = Error_none();

		if(!Test_assert(t, "v6 receive",
			UdpSocket_receiveFrom(&v6b, v6r, &v6Received, &sender, &truncated, &v6RecvErr)
		))
			return;

		Test_assert(t, "v6 payload", v6Received == sizeof(v6Message) &&
			Buffer_eq(Buffer_createRef(v6In, v6Received), Buffer_createRefConst(v6Message, sizeof(v6Message)))
		);
	}
}
