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
//Network interface tests, all on loopback: TCP and UDP over IPv4 and IPv6, the poll loop and the WouldBlock contract.

#include "platforms/network.hpp"

//Unix-only system headers for the platform-specific rows below.
#include <errno.h>
#include <sys/socket.h>
#include <unistd.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/time.h"
	#include "types/base/string_read.h"
}}

using namespace oxc;
using namespace oxc::c;

//Shared address rows and OOM allocator helpers, also used by this TU's poller out-of-memory rows.
#include "../test_network_address.h"

//Drives a non-blocking connect to completion through the poll loop.
static void _finishConnect(Test *t, TcpSocket *socket, SocketPoller *poller, U32 pollIndex) {

	Bool connectPollOk = true;
	Bool finishConnectOk = true;

	for(I32 attempt = 0; attempt < 100 && socket->connecting; ++attempt) {

		U32 ready = 0;
		connectPollOk &= SocketPoller_poll(poller, SECOND, &ready, &t->err);

		//finishConnect must only run once the socket is writable; earlier it is still in progress.
		if(poller->entries[pollIndex].ready & ESocketEvent_Write)
			finishConnectOk &= TcpSocket_finishConnect(socket, &t->err);
	}

	Test_assert(t, "connect poll", connectPollOk);
	Test_assert(t, "finish connect", finishConnectOk);
	Test_assert(t, "connected", !socket->connecting);
}

//The address rows themselves live in the shared header (test_network_address.h); this is the
// extern "C" entry point test_network_unix.cpp calls for them.
extern "C" void Test_networkAddress(Test *t) {
	Test_networkAddressRows(t);
}

//One loopback TCP exchange; family decides v4 or v6.
static void _tcpRoundTrip(Test *t, IpAddress bindAddress) {

	const Allocator *alloc = t->alloc;

	TcpListener listener = { .handle = 0 };
	Test_assert(t, "listener create", TcpListener_create(&listener, &bindAddress, 8, &t->err));

	IpAddress bound = { .family = bindAddress.family, .port = 0 };
	Test_assert(t, "listener address", TcpListener_localAddress(&listener, &bound, &t->err));
	Test_assert(t, "ephemeral port", bound.port != 0);

	//Accept with nothing pending must say WouldBlock, not fail and not wait.

	TcpSocket early = { .handle = 0 };
	Error err = Error_none();
	Test_assert(t, "accept empty", !TcpListener_accept(&listener, &early, &err));
	Test_assert(t, "accept would block", Error_isWouldBlock(&err));

	SocketPoller poller = { .alloc = NULL };
	Test_assert(t, "poller create", SocketPoller_create(&poller, 8, alloc, &t->err));

	U32 listenerIndex = 0;
	Test_assert(t, "poll listener", SocketPoller_add(
		&poller, listener.handle, ESocketEvent_Read, NULL, &listenerIndex, &t->err
	));

	//Connect: loopback usually completes instantly, but the code path must handle in-progress too.

	TcpSocket client = { .handle = 0 };
	Test_assert(t, "connect", TcpSocket_connect(&client, &bound, &t->err));

	U32 clientIndex = 0;
	Test_assert(t, "poll client", SocketPoller_add(
		&poller, client.handle, ESocketEvent_Read | ESocketEvent_Write, NULL, &clientIndex, &t->err
	));

	_finishConnect(t, &client, &poller, clientIndex);

	//The client is Read-only from here: a connected socket always reports POLLOUT, so keeping Write
	// would make every wait below return at once.
	Test_assert(t, "client read-only", SocketPoller_modify(
		&poller, clientIndex, ESocketEvent_Read, &t->err
	));

	TcpSocket server = { .handle = 0 };

	Bool listenerPollOk = true;
	Bool acceptWouldBlockOk = true;

	for(I32 attempt = 0; attempt < 100; ++attempt) {

		U32 ready = 0;
		listenerPollOk &= SocketPoller_poll(&poller, SECOND, &ready, &t->err);

		err = Error_none();
		if(TcpListener_accept(&listener, &server, &err))
			break;
		acceptWouldBlockOk &= Error_isWouldBlock(&err);
	}

	Test_assert(t, "listener poll", listenerPollOk);
	Test_assert(t, "accept still would block", acceptWouldBlockOk);
	Test_assert(t, "accepted", server.handle > 0);

	U32 serverIndex = 0;
	Test_assert(t, "poll server", SocketPoller_add(
		&poller, server.handle, ESocketEvent_Read, NULL, &serverIndex, &t->err
	));

	//Client to server.

	const C8 message[] = "hello core3 loopback";
	Buffer out = Buffer_createRefConst(message, sizeof(message));
	U64 sent = 0;
	Test_assert(t, "send", TcpSocket_send(&client, &out, &sent, &t->err));
	Test_assert(t, "all sent", sent == sizeof(message));

	U8 in[64];
	Buffer recv = Buffer_createRef(in, sizeof(in));
	U64 received = 0;
	Bool peerClosed = false;

	Bool serverPollOk = true;
	Bool serverRecvWouldBlockOk = true;

	for(I32 attempt = 0; attempt < 100; ++attempt) {

		U32 ready = 0;
		serverPollOk &= SocketPoller_poll(&poller, SECOND, &ready, &t->err);

		err = Error_none();
		if(TcpSocket_receive(&server, recv, &received, &peerClosed, &err))
			break;
		serverRecvWouldBlockOk &= Error_isWouldBlock(&err);
	}

	Test_assert(t, "server poll", serverPollOk);
	Test_assert(t, "receive would block", serverRecvWouldBlockOk);
	Test_assert(t, "server got all", received == sizeof(message));
	Test_assert(t, "server payload", Buffer_eq(
		Buffer_createRef(in, received), Buffer_createRefConst(message, sizeof(message))
	));

	//Server echoes back.

	Buffer echo = Buffer_createRef(in, received);
	sent = 0;
	Test_assert(t, "echo", TcpSocket_send(&server, &echo, &sent, &t->err));
	Test_assert(t, "echo sent", sent == sizeof(message));

	Buffer backBuf = Buffer_createRef(in, sizeof(in));
	peerClosed = false;
	received = 0;

	Bool clientPollOk = true;
	Bool clientRecvWouldBlockOk = true;

	for(I32 attempt = 0; attempt < 100; ++attempt) {

		U32 ready = 0;
		clientPollOk &= SocketPoller_poll(&poller, SECOND, &ready, &t->err);

		err = Error_none();
		if(TcpSocket_receive(&client, backBuf, &received, &peerClosed, &err))
			break;
		clientRecvWouldBlockOk &= Error_isWouldBlock(&err);
	}

	Test_assert(t, "client poll", clientPollOk);
	Test_assert(t, "client receive would block", clientRecvWouldBlockOk);
	Test_assert(t, "client got echo", received == sizeof(message));

	//Remote addresses match on both ends.

	IpAddress clientRemote = { .family = bindAddress.family, .port = 0 };
	IpAddress serverLocal = { .family = bindAddress.family, .port = 0 };
	Test_assert(t, "client remote", TcpSocket_remoteAddress(&client, &clientRemote, &t->err));
	Test_assert(t, "server local", TcpSocket_localAddress(&server, &serverLocal, &t->err));
	Test_assert(t, "addresses agree", clientRemote.port == serverLocal.port);

	//Close the client: the server sees the orderly close as a readable event with zero bytes.

	TcpSocket_close(&client);

	Bool sawClose = false;
	Bool closePollOk = true;
	Bool closeWouldBlockOk = true;
	U64 drained = 0;

	for(I32 attempt = 0; attempt < 100 && !sawClose; ++attempt) {

		U32 ready = 0;
		closePollOk &= SocketPoller_poll(&poller, SECOND, &ready, &t->err);
		Buffer drain = Buffer_createRef(in, sizeof(in));

		err = Error_none();
		if(TcpSocket_receive(&server, drain, &drained, &sawClose, &err))
			continue;
		closeWouldBlockOk &= Error_isWouldBlock(&err);
	}

	Test_assert(t, "close poll", closePollOk);
	Test_assert(t, "close would block", closeWouldBlockOk);
	Test_assert(t, "peer close seen", sawClose);

	TcpSocket_close(&server);
	TcpSocket_close(&early);
	SocketPoller_free(&poller);
	TcpListener_close(&listener);
}

extern "C" void Test_networkTcp(Test *t) {

	Test_setModule(t, "Network/Tcp");

	IpAddress v4 = IpAddress_v4(127, 0, 0, 1, 0);
	_tcpRoundTrip(t, v4);

	Test_setModule(t, "Network/Tcp/IPv6");

	IpAddress v6 = { .family = EAddressFamily_IPv6, .port = 0 };
	v6.bytes[15] = 1;    //::1
	_tcpRoundTrip(t, v6);

	//Item 5: V6ONLY. Binding [::]:P and then 0.0.0.0:P both succeed; without IPV6_V6ONLY the
	// dual-stack bind would hold the port for both families.

	Test_setModule(t, "Network/Tcp/V6ONLY");

	IpAddress v6any = { .family = EAddressFamily_IPv6, .port = 0 };    //all-zero bytes = [::]

	TcpListener v6Listener = { .handle = 0 };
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

		//Read the port the IPv6 wildcard got, then bind 0.0.0.0 to that same port.

		IpAddress v6Port = { .family = EAddressFamily_IPv6, .port = 0 };
		Test_assert(t, "v6only v6 addr", TcpListener_localAddress(&v6Listener, &v6Port, &t->err));
		Test_assert(t, "v6only port found", v6Port.port != 0);

		IpAddress v4any = IpAddress_v4(0, 0, 0, 0, v6Port.port);
		TcpListener v4Listener = { .handle = 0 };
		Test_assert(t, "v6only v4 listener same port", TcpListener_create(&v4Listener, &v4any, 1, &t->err));

		TcpListener_close(&v4Listener);
		TcpListener_close(&v6Listener);
	}
}

//The connect half of the contract on loopback: a connect to a closed port resolves to a real
// refusal, never a hang and never dressed up as WouldBlock.

extern "C" void Test_networkConnect(Test *t) {

	Test_setModule(t, "Network/Connect");

	//Find a port nothing listens on: bind one, read the port back, close it again.

	const IpAddress loopback = IpAddress_v4(127, 0, 0, 1, 0);

	TcpListener finder = { .handle = 0 };
	Test_assert(t, "finder create", TcpListener_create(&finder, &loopback, 1, &t->err));

	IpAddress closed = { .family = EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "finder address", TcpListener_localAddress(&finder, &closed, &t->err));
	TcpListener_close(&finder);

	Test_assert(t, "port found", closed.port != 0);

	TcpSocket socket = { .handle = 0 };
	Error err = Error_none();

	if(Test_assert(t, "connect started", TcpSocket_connect(&socket, &closed, &err))) {

		//In progress: it has to resolve to a refusal through the poll loop, and poll has to
		// report the writability the refusal arrives with.

		SocketPoller poller = { .alloc = NULL };
		Test_assert(t, "poller create", SocketPoller_create(&poller, 1, t->alloc, &t->err));

		U32 index = 0;
		Test_assert(t, "poll add", SocketPoller_add(
			&poller, socket.handle, ESocketEvent_Read | ESocketEvent_Write, NULL, &index, &t->err
		));

		Bool refused = false;
		Bool sawWrite = false;
		Bool sawError = false;
		Bool connectPollOk = true;

		for(I32 attempt = 0; attempt < 100 && !refused; ++attempt) {

			U32 readyCount = 0;
			connectPollOk &= SocketPoller_poll(&poller, SECOND, &readyCount, &t->err);

			if(poller.entries[index].ready & ESocketEvent_Write)
				sawWrite = true;
			if(poller.entries[index].ready & ESocketEvent_Error)
				sawError = true;

			err = Error_none();

			if(TcpSocket_finishConnect(&socket, &err)) {

				//A closed port cannot complete a connect; if it ever does, something else is
				// listening on that port and this is no longer the refusal under test.
				Test_assert(t, "closed port stays closed", false);
				refused = true;
			}
			else if(!Error_isWouldBlock(&err))
				refused = true;    //A real error: the refusal, not dressed up as WouldBlock.

			//A WouldBlock here means the connect is still in flight; poll again.
		}

		Test_assert(t, "connect poll", connectPollOk);
		Test_assert(t, "connect refused", refused);

		//A refusal arrives as write readiness on Linux, but BSD/macOS can report a refused connect
		// as POLLHUP/POLLERR without POLLOUT, so the readiness this row requires is Write or Error.
		Test_assert(t, "refusal readiness observed", sawWrite || sawError);

		//Item 4: a refused connect leaves the socket marked failed: a second finishConnect, send and
		// receive all fail, never a clean success.

		err = Error_none();
		Test_assert(t, "failed second finishConnect refused", !TcpSocket_finishConnect(&socket, &err));

		U8 failedIn[16];
		Buffer failedDst = Buffer_createRef(failedIn, sizeof(failedIn));
		U64 failedReceived = 999;
		Bool failedPeerClosed = true;
		err = Error_none();
		Test_assert(t, "failed receive refused",
			!TcpSocket_receive(&socket, failedDst, &failedReceived, &failedPeerClosed, &err)
		);

		const C8 failedByte[] = "x";
		Buffer failedOut = Buffer_createRefConst(failedByte, sizeof(failedByte));
		U64 failedSent = 0;
		err = Error_none();
		Test_assert(t, "failed send refused", !TcpSocket_send(&socket, &failedOut, &failedSent, &err));

		SocketPoller_free(&poller);
	}
	else {
		//The platform refused the connect synchronously: the same outcome arrived early, and
		// still not a WouldBlock.
		Test_assert(t, "sync refusal is not would block", !Error_isWouldBlock(&err));
	}

	//finishConnect on a handle that is not write-ready yet: a listening socket is never
	// POLLOUT-ready, so the ready == 0 branch must answer WouldBlock; only the listener is closed.

	{
		TcpListener stillListener = { .handle = 0 };
		Test_assert(t, "still listener", TcpListener_create(&stillListener, &loopback, 1, &t->err));

		TcpSocket fake = { .handle = stillListener.handle, .connecting = true };
		err = Error_none();
		Test_assert(t, "still finishConnect refused", !TcpSocket_finishConnect(&fake, &err));
		Test_assert(t, "still kind would block", Error_isWouldBlock(&err));
		Test_assert(t, "still connecting stays", fake.connecting);
		Test_assert(t, "still failed false", !fake.failed);

		TcpListener_close(&stillListener);
	}

	TcpSocket_close(&socket);
}

extern "C" void Test_networkUdp(Test *t) {

	Test_setModule(t, "Network/Udp/IPv4");

	const Allocator *alloc = t->alloc;

	IpAddress any = IpAddress_v4(127, 0, 0, 1, 0);
	UdpSocket a = { .handle = 0 };
	UdpSocket b = { .handle = 0 };
	Test_assert(t, "create a", UdpSocket_create(&a, &any, &t->err));
	Test_assert(t, "create b", UdpSocket_create(&b, &any, &t->err));

	Error nullErr = Error_none();
	Test_assert(t, "sendTo NULL data fails", !UdpSocket_sendTo(&a, NULL, &any, &nullErr));

	IpAddress aAddr = { .family = EAddressFamily_IPv4, .port = 0 };
	IpAddress bAddr = { .family = EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "a address", UdpSocket_localAddress(&a, &aAddr, &t->err));
	Test_assert(t, "b address", UdpSocket_localAddress(&b, &bAddr, &t->err));
	Test_assert(t, "distinct ports", aAddr.port != bAddr.port);

	SocketPoller poller = { .alloc = NULL };
	Test_assert(t, "poller create", SocketPoller_create(&poller, 4, alloc, &t->err));
	U32 bIndex = 0;
	Test_assert(t, "poll b", SocketPoller_add(
		&poller, b.handle, ESocketEvent_Read, NULL, &bIndex, &t->err
	));

	//Nothing sent yet: the poll must time out with zero ready.

	Ns start = Time_now();
	U32 ready = 0;
	Test_assert(t, "udp poll timeout", SocketPoller_poll(&poller, 20 * MS, &ready, &t->err));
	Test_assert(t, "timeout ready zero", ready == 0);
	Test_assert(t, "timeout waited", Time_now() - start >= 10 * MS);

	//Two datagrams in, they come out as two, in order, with the right sender.

	const C8 first[] = "ping";
	const C8 second[] = "pong";
	Buffer d1 = Buffer_createRefConst(first, sizeof(first));
	Buffer d2 = Buffer_createRefConst(second, sizeof(second));
	Test_assert(t, "send 1", UdpSocket_sendTo(&a, &d1, &bAddr, &t->err));
	Test_assert(t, "send 2", UdpSocket_sendTo(&a, &d2, &bAddr, &t->err));

	U8 in[16];
	IpAddress sender = { .family = EAddressFamily_IPv4, .port = 0 };
	Bool truncated = false;
	U64 received = 0;

	ready = 0;
	Test_assert(t, "poll datagram 1", SocketPoller_poll(&poller, SECOND, &ready, &t->err));
	Test_assert(t, "b ready", ready == 1);
	Buffer r1 = Buffer_createRef(in, sizeof(in));
	Test_assert(t, "receive 1", UdpSocket_receiveFrom(&b, r1, &received, &sender, &truncated, &t->err));
	Test_assert(t, "datagram 1 bytes", received == sizeof(first) && !truncated);
	Test_assert(t, "datagram 1 payload",
		Buffer_eq(Buffer_createRef(in, received), Buffer_createRefConst(first, sizeof(first)))
	);

	Test_assert(t, "sender is a", sender.port == aAddr.port);

	r1 = Buffer_createRef(in, sizeof(in));
	received = 0;
	Test_assert(t, "poll datagram 2", SocketPoller_poll(&poller, SECOND, &ready, &t->err));
	Test_assert(t, "receive 2", UdpSocket_receiveFrom(&b, r1, &received, &sender, &truncated, &t->err));
	Test_assert(t, "datagram 2 payload", received == sizeof(second) &&
		Buffer_eq(Buffer_createRef(in, received), Buffer_createRefConst(second, sizeof(second)))
	);

	//A datagram bigger than the capacity is clipped and says so.

	const C8 longDatagram[] = "0123456789abcdef0123456789abcdef";
	Buffer d3 = Buffer_createRefConst(longDatagram, sizeof(longDatagram));
	Test_assert(t, "send big", UdpSocket_sendTo(&a, &d3, &bAddr, &t->err));

	U8 small[4];
	r1 = Buffer_createRef(small, sizeof(small));
	received = 0;
	Test_assert(t, "poll big", SocketPoller_poll(&poller, SECOND, &ready, &t->err));
	Test_assert(t, "receive clipped", UdpSocket_receiveFrom(&b, r1, &received, &sender, &truncated, &t->err));
	Test_assert(t, "clipped length", received == sizeof(small));
	Test_assert(t, "truncated reported", truncated);

	//Exact fit: a datagram the size of the capacity arrives whole and is not marked truncated.
	//The clipped row above only proves the over-capacity side of the boundary.

	const C8 exact[] = "1234";    //4 chars, 5 bytes on the wire with the NUL
	Buffer d4 = Buffer_createRefConst(exact, sizeof(exact));
	Test_assert(t, "send exact", UdpSocket_sendTo(&a, &d4, &bAddr, &t->err));

	U8 exactIn[5];
	r1 = Buffer_createRef(exactIn, sizeof(exactIn));
	received = 0;
	Test_assert(t, "poll exact", SocketPoller_poll(&poller, SECOND, &ready, &t->err));
	Test_assert(t, "receive exact", UdpSocket_receiveFrom(&b, r1, &received, &sender, &truncated, &t->err));
	Test_assert(t, "exact length", received == sizeof(exact));
	Test_assert(t, "exact not truncated", !truncated);
	Test_assert(t, "exact payload",
		Buffer_eq(Buffer_createRef(exactIn, received), Buffer_createRefConst(exact, sizeof(exact)))
	);

	//IPv6 loopback datagram; skipped with one log line if the platform has no IPv6 (owner rule).

	Test_setModule(t, "Network/Udp/IPv6");

	IpAddress v6 = { .family = EAddressFamily_IPv6, .port = 0 };
	v6.bytes[15] = 1;
	UdpSocket v6a = { .handle = 0 };
	UdpSocket v6b = { .handle = 0 };

	Error v6Err = Error_none();
	const Bool v6Created = UdpSocket_create(&v6a, &v6, &v6Err);

	if (
		!v6Created &&
		v6Err.genericError == EGenericError_PlatformError &&
		(v6Err.paramValue0 == (U64) EAFNOSUPPORT || v6Err.paramValue0 == (U64) EADDRNOTAVAIL)
	) {

		Test_print(t, "IPv6 loopback unavailable (EAFNOSUPPORT/EADDRNOTAVAIL), skipping IPv6 UDP rows");
	}
	else {
		Test_assert(t, "v6 create a", v6Created);
	}

	if(v6Created) {

		Test_assert(t, "v6 create b", UdpSocket_create(&v6b, &v6, &t->err));

		IpAddress v6bAddr = { .family = EAddressFamily_IPv6, .port = 0 };
		Test_assert(t, "v6 b address", UdpSocket_localAddress(&v6b, &v6bAddr, &t->err));

		const C8 v6Message[] = "v6 loopback";
		Buffer v6d = Buffer_createRefConst(v6Message, sizeof(v6Message));
		Test_assert(t, "v6 send", UdpSocket_sendTo(&v6a, &v6d, &v6bAddr, &t->err));

		U32 v6bIndex = 0;
		Test_assert(t, "v6 poll add", SocketPoller_add(
			&poller, v6b.handle, ESocketEvent_Read, NULL, &v6bIndex, &t->err
		));

		U32 v6Ready = 0;
		Bool v6Read = false;
		Bool v6PollOk = true;

		for(I32 attempt = 0; attempt < 100 && !v6Read; ++attempt) {

			v6PollOk &= SocketPoller_poll(&poller, SECOND, &v6Ready, &t->err);
			if(v6Ready)
				v6Read = true;
		}
		Test_assert(t, "v6 poll", v6PollOk);
		Test_assert(t, "v6 datagram ready", v6Read);

		U8 v6In[32];
		Buffer v6r = Buffer_createRef(v6In, sizeof(v6In));
		U64 v6Received = 0;
		truncated = false;
		Error v6RecvErr = Error_none();
		Test_assert(t, "v6 receive",
			UdpSocket_receiveFrom(&v6b, v6r, &v6Received, &sender, &truncated, &v6RecvErr)
		);

		Test_assert(t, "v6 payload", v6Received == sizeof(v6Message) &&
			Buffer_eq(Buffer_createRef(v6In, v6Received), Buffer_createRefConst(v6Message, sizeof(v6Message)))
		);
	}

	UdpSocket_close(&a);
	UdpSocket_close(&b);
	UdpSocket_close(&v6a);
	UdpSocket_close(&v6b);
	SocketPoller_free(&poller);
}

extern "C" void Test_networkPoller(Test *t) {

	Test_setModule(t, "Network/Poller");

	const Allocator *alloc = t->alloc;

	IpAddress any = IpAddress_v4(127, 0, 0, 1, 0);
	UdpSocket a = { .handle = 0 };
	UdpSocket b = { .handle = 0 };
	UdpSocket cc = { .handle = 0 };
	Test_assert(t, "socket a", UdpSocket_create(&a, &any, &t->err));
	Test_assert(t, "socket b", UdpSocket_create(&b, &any, &t->err));
	Test_assert(t, "socket cc", UdpSocket_create(&cc, &any, &t->err));

	SocketPoller poller = { .alloc = NULL };
	Test_assert(t, "create", SocketPoller_create(&poller, 3, alloc, &t->err));

	U32 indexA = 0;
	U32 indexB = 0;
	U32 indexC = 0;
	Test_assert(t, "add a", SocketPoller_add(
		&poller, a.handle, ESocketEvent_Read, NULL, &indexA, &t->err
	));

	Test_assert(t, "add b", SocketPoller_add(
		&poller, b.handle, ESocketEvent_Read, NULL, &indexB, &t->err
	));

	Test_assert(t, "add cc", SocketPoller_add(
		&poller, cc.handle, ESocketEvent_Read, NULL, &indexC, &t->err
	));

	//An add past the capacity is refused while the poller is full.

	U32 dup = 0;
	Error err = Error_none();
	Test_assert(t, "add over capacity fails",
		!SocketPoller_add(&poller, 12345, ESocketEvent_Read, NULL, &dup, &err)
	);

	//Swap removal: removing the first entry moves the last one into its place, so the entry at
	// zero is the one that moved and the middle one keeps its slot.

	Test_assert(t, "remove a", SocketPoller_remove(&poller, indexA, &t->err));
	Test_assert(t, "count after remove", poller.count == 2);
	Test_assert(t, "cc moved to zero", poller.entries[0].handle == cc.handle);
	Test_assert(t, "b kept one", poller.entries[1].handle == b.handle);
	Test_assert(t, "remove out of bounds fails", !SocketPoller_remove(&poller, 2, &err));

	//Adding an already-registered handle is refused with AlreadyDefined; the poller has room,
	// so the refusal is the already-registered check, not the capacity check.

	U32 regIndex = 12345;
	err = Error_none();
	Test_assert(t, "add registered handle fails",
		!SocketPoller_add(&poller, b.handle, ESocketEvent_Read, NULL, &regIndex, &err)
	);

	Test_assert(t, "add registered handle kind", err.genericError == EGenericError_AlreadyDefined);
	Test_assert(t, "add registered handle count unchanged", poller.count == 2);
	Test_assert(t, "add registered handle index untouched", regIndex == 12345);

	Test_assert(t, "modify cc", SocketPoller_modify(
		&poller, 0, ESocketEvent_Read | ESocketEvent_Write, &t->err
	));

	Test_assert(t, "modify out of bounds fails", !SocketPoller_modify(&poller, 2, ESocketEvent_Read, &err));

	//The entry at zero went through the modify test, so put it back read-only.
	Test_assert(t, "modify cc read only", SocketPoller_modify(
		&poller, 0, ESocketEvent_Read, &t->err
	));

	//Timeout conversion: 0 returns at once; 1 ns still rounds up to a millisecond wait; a huge
	// finite timeout on a ready socket returns at once instead of clamping to block forever.

	U32 ready = 0;
	Ns start = Time_now();

	Test_assert(t, "poll zero timeout", SocketPoller_poll(&poller, 0, &ready, &t->err));

	//A generous upper bound: the point is that a zero-timeout poll returns at once, not blocks.
	Test_assert(t, "zero timeout at once", Time_now() - start < SECOND);
	Test_assert(t, "zero timeout ready zero", ready == 0);

	Test_assert(t, "poll 1ns timeout", SocketPoller_poll(&poller, 1, &ready, &t->err));
	Test_assert(t, "1ns timeout ready zero", ready == 0);

	//Make b ready with a probe datagram and wait until it really is, so the huge-timeout poll
	// below cannot be waiting on a socket that is not ready.

	IpAddress bAddr = { .family = EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "b address", UdpSocket_localAddress(&b, &bAddr, &t->err));

	const C8 probe[] = "ready";
	Buffer probeBuf = Buffer_createRefConst(probe, sizeof(probe));
	Test_assert(t, "probe send", UdpSocket_sendTo(&a, &probeBuf, &bAddr, &t->err));

	Bool probePollOk = true;

	for(I32 attempt = 0; attempt < 100; ++attempt) {

		probePollOk &= SocketPoller_poll(&poller, SECOND, &ready, &t->err);
		if(ready)
			break;
	}
	Test_assert(t, "probe poll", probePollOk);
	Test_assert(t, "probe arrived", ready == 1);

	start = Time_now();
	Test_assert(t, "poll huge timeout", SocketPoller_poll(&poller, (U64) 1 << 62, &ready, &t->err));

	//A generous upper bound: a huge finite timeout is not clamped to "block forever".
	Test_assert(t, "huge timeout at once", Time_now() - start < SECOND);
	Test_assert(t, "huge timeout ready one", ready == 1);

	//Read-only readiness: the probe's entry at index one asked for Read only, so the readable
	// socket reports Read and not Write, even though the UDP socket is also writable.

	Test_assert(t, "read only reports read", poller.entries[1].ready & ESocketEvent_Read);
	Test_assert(t, "read only not write", !(poller.entries[1].ready & ESocketEvent_Write));

	//Drain the probe so the POLLNVAL poll below counts only the closed descriptor.

	U8 drain[16];
	Buffer drainBuf = Buffer_createRef(drain, sizeof(drain));
	IpAddress drainSender = { .family = EAddressFamily_IPv4, .port = 0 };
	Bool drainTruncated = false;
	U64 drainReceived = 0;
	Test_assert(t, "drain probe", UdpSocket_receiveFrom(
		&b, drainBuf, &drainReceived, &drainSender, &drainTruncated, &t->err
	));

	//With the probe drained nothing is readable: a zero-timeout poll reports nothing and clears the Read flag that
	// the poll above left on the probe's entry, since every poll starts from empty readiness.

	Test_assert(t, "drained poll", SocketPoller_poll(&poller, 0, &ready, &t->err));
	Test_assert(t, "drained ready none", ready == 0 && !poller.entries[1].ready);

	//SocketPoller_create under a failing allocator: the entry alloc fails and the poller is left
	// zeroed, so there is nothing allocated and nothing to free.

	const Allocator oom = { .ptr = (void *) alloc, .alloc = _failAlloc, .free = _failFree };
	SocketPoller oomPoller = { .alloc = NULL };
	err = Error_none();
	Test_assert(t, "create oom fails", !SocketPoller_create(&oomPoller, 4, &oom, &err));
	Test_assert(t, "create oom kind", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "create oom zeroed", oomPoller.entries == NULL && oomPoller.count == 0);

	//Scratch growth under a failing allocator: a second entry forces a re-growth whose
	// free-then-null leaves no dangling handle for the failed alloc to double-free.

	SocketPoller growPoller = { .alloc = NULL };
	Test_assert(t, "grow poller create", SocketPoller_create(&growPoller, 2, alloc, &t->err));

	U32 growIndex = 0;
	Test_assert(t, "grow add", SocketPoller_add(
		&growPoller, a.handle, ESocketEvent_Read, NULL, &growIndex, &t->err
	));

	//A real poll allocates the scratch for that one entry, so the failing poll below runs the
	// free-then-null growth path rather than a first alloc from null.
	Test_assert(t, "grow prime poll", SocketPoller_poll(&growPoller, 0, &ready, &t->err));

	Test_assert(t, "grow add second", SocketPoller_add(
		&growPoller, b.handle, ESocketEvent_Read, NULL, &growIndex, &t->err
	));

	growPoller.alloc = &oom;
	err = Error_none();
	Test_assert(t, "grow oom fails", !SocketPoller_poll(&growPoller, 0, &ready, &err));
	Test_assert(t, "grow oom kind", err.genericError == EGenericError_OutOfMemory);
	Test_assert(t, "grow oom scratch null", growPoller.scratch.ptr == NULL);

	//A mutant that skips the nulling leaves the handle dangling; clearing it before the free
	// keeps the failed row from taking the process down with a second free.
	growPoller.scratch = Buffer_createNull();
	growPoller.alloc = alloc;
	SocketPoller_free(&growPoller);

	//A registered descriptor that is closed under the poller reports POLLNVAL as the Error flag,
	// not readability, so the entry has to be seen as errored.

	Test_assert(t, "add a for nval", SocketPoller_add(
		&poller, a.handle, ESocketEvent_Read, NULL, &indexA, &t->err
	));

	UdpSocket_close(&a);

	err = Error_none();
	Test_assert(t, "nval poll", SocketPoller_poll(&poller, 0, &ready, &err));
	Test_assert(t, "nval ready one", ready == 1);
	Test_assert(t, "nval error flag", poller.entries[indexA].ready & ESocketEvent_Error);
	Test_assert(t, "nval not read", !(poller.entries[indexA].ready & ESocketEvent_Read));

	//Add of an already-closed handle (now 0) is refused.

	Test_assert(t, "add closed handle fails",
		!SocketPoller_add(&poller, a.handle, ESocketEvent_Read, NULL, &dup, &err)
	);

	//POLLHUP rows (item 2): a POLLHUP-only entry is never counted ready with ready == 0.

	//A pipe whose write end is closed reports POLLHUP; registered for Read the POLLHUP-only mapping
	// gives it Read, and it is counted.

	{
		int pipeFds[2];
		Test_assert(t, "pipe create", pipe(pipeFds) == 0);
		Test_assert(t, "pipe close write", close(pipeFds[1]) == 0);

		SocketPoller hupPoller = { .alloc = NULL };
		Test_assert(t, "hup poller create", SocketPoller_create(&hupPoller, 1, alloc, &t->err));

		U32 pipeIndex = 0;
		Test_assert(t, "hup add pipe", SocketPoller_add(
			&hupPoller, pipeFds[0], ESocketEvent_Read, NULL, &pipeIndex, &t->err
		));

		U32 hupReady = 0;
		Test_assert(t, "hup pipe poll", SocketPoller_poll(&hupPoller, 0, &hupReady, &t->err));
		Test_assert(t, "hup pipe ready one", hupReady == 1);
		Test_assert(t, "hup pipe read flag", hupPoller.entries[pipeIndex].ready & ESocketEvent_Read);

		U32 hupNonzero = 0;

		for(U32 i = 0; i < hupPoller.count; ++i)
			if(hupPoller.entries[i].ready)
				hupNonzero += 1;
		Test_assert(t, "hup pipe readyCount matches", hupReady == hupNonzero);

		close(pipeFds[0]);
		SocketPoller_free(&hupPoller);
	}

	//The same POLLHUP for a Write-only waiter: the mapping must give it Error, never Read and
	// never the silent ready == 0.

	{
		int pipeFds[2];
		Test_assert(t, "hupw pipe create", pipe(pipeFds) == 0);
		Test_assert(t, "hupw pipe close write", close(pipeFds[1]) == 0);

		SocketPoller hupWPoller = { .alloc = NULL };
		Test_assert(t, "hupw poller create", SocketPoller_create(&hupWPoller, 1, alloc, &t->err));

		U32 pipeWIndex = 0;
		Test_assert(t, "hupw add pipe", SocketPoller_add(
			&hupWPoller, pipeFds[0], ESocketEvent_Write, NULL, &pipeWIndex, &t->err
		));

		U32 hupWReady = 0;
		Test_assert(t, "hupw pipe poll", SocketPoller_poll(&hupWPoller, 0, &hupWReady, &t->err));
		Test_assert(t, "hupw pipe ready one", hupWReady == 1);
		Test_assert(t, "hupw pipe error flag", hupWPoller.entries[pipeWIndex].ready & ESocketEvent_Error);
		Test_assert(t, "hupw pipe not read", !(hupWPoller.entries[pipeWIndex].ready & ESocketEvent_Read));

		U32 hupWNonzero = 0;

		for(U32 i = 0; i < hupWPoller.count; ++i)
			if(hupWPoller.entries[i].ready)
				hupWNonzero += 1;
		Test_assert(t, "hupw pipe readyCount matches", hupWReady == hupWNonzero);

		close(pipeFds[0]);
		SocketPoller_free(&hupWPoller);
	}

	//A TCP peer closed with a byte still unread resets the connection; the reset's POLLERR must
	// surface as the Error flag, never as ready == 0.

	{
		const IpAddress rstAddress = IpAddress_v4(127, 0, 0, 1, 0);

		TcpListener rstListener = { .handle = 0 };
		Test_assert(t, "rst listener", TcpListener_create(&rstListener, &rstAddress, 1, &t->err));

		IpAddress rstBound = { .family = EAddressFamily_IPv4, .port = 0 };
		Test_assert(t, "rst listener addr", TcpListener_localAddress(&rstListener, &rstBound, &t->err));

		SocketPoller rstPoller = { .alloc = NULL };
		Test_assert(t, "rst poller create", SocketPoller_create(&rstPoller, 4, alloc, &t->err));

		U32 rstListenerIndex = 0;
		Test_assert(t, "rst poll listener", SocketPoller_add(
			&rstPoller, rstListener.handle, ESocketEvent_Read, NULL, &rstListenerIndex, &t->err
		));

		TcpSocket rstClient = { .handle = 0 };
		Test_assert(t, "rst connect", TcpSocket_connect(&rstClient, &rstBound, &t->err));

		U32 rstClientIndex = 0;
		Test_assert(t, "rst poll client", SocketPoller_add(
			&rstPoller, rstClient.handle, ESocketEvent_Read | ESocketEvent_Write, NULL, &rstClientIndex, &t->err
		));

		_finishConnect(t, &rstClient, &rstPoller, rstClientIndex);

		//Read-only from here: a connected socket is always writable, so Write would spin every wait.
		Test_assert(t, "rst client read-only", SocketPoller_modify(
			&rstPoller, rstClientIndex, ESocketEvent_Read, &t->err
		));

		TcpSocket rstServer = { .handle = 0 };
		Bool rstListenerPollOk = true;

		for(I32 attempt = 0; attempt < 100; ++attempt) {

			U32 rstReady = 0;
			rstListenerPollOk &= SocketPoller_poll(&rstPoller, SECOND, &rstReady, &t->err);
			err = Error_none();
			if(TcpListener_accept(&rstListener, &rstServer, &err))
				break;
		}
		Test_assert(t, "rst listener poll", rstListenerPollOk);
		Test_assert(t, "rst accepted", rstServer.handle > 0);

		const C8 rstByte[] = "x";
		Buffer rstOut = Buffer_createRefConst(rstByte, sizeof(rstByte));
		U64 rstSent = 0;
		Test_assert(t, "rst send", TcpSocket_send(&rstClient, &rstOut, &rstSent, &t->err));

		U32 rstServerIndex = 0;
		Test_assert(t, "rst poll server", SocketPoller_add(
			&rstPoller, rstServer.handle, ESocketEvent_Read, NULL, &rstServerIndex, &t->err
		));

		U32 rstServerReady = 0;
		Bool rstByteArrived = false;
		Bool rstServerPollOk = true;

		for(I32 attempt = 0; attempt < 100 && !rstByteArrived; ++attempt) {

			rstServerPollOk &= SocketPoller_poll(&rstPoller, SECOND, &rstServerReady, &t->err);
			if(rstPoller.entries[rstServerIndex].ready & ESocketEvent_Read)
				rstByteArrived = true;
		}
		Test_assert(t, "rst server poll", rstServerPollOk);
		Test_assert(t, "rst byte arrived", rstByteArrived);

		TcpSocket_close(&rstServer);    //closed with the byte unread, so the kernel resets

		//Wait for the reset on a fresh poller with the client Read-only: the poll really blocks until
		// the reset makes the client readable or errored.
		SocketPoller rstWoPoller = { .alloc = NULL };
		Test_assert(t, "rst wo poller create", SocketPoller_create(&rstWoPoller, 1, alloc, &t->err));

		U32 rstWoIndex = 0;
		Test_assert(t, "rst wo add", SocketPoller_add(
			&rstWoPoller, rstClient.handle, ESocketEvent_Read, NULL, &rstWoIndex, &t->err
		));

		Bool rstErrored = false;
		Bool rstWoPollOk = true;

		for(I32 attempt = 0; attempt < 100 && !rstErrored; ++attempt) {

			U32 rstWoReady = 0;
			rstWoPollOk &= SocketPoller_poll(&rstWoPoller, SECOND, &rstWoReady, &t->err);
			if(rstWoPoller.entries[rstWoIndex].ready & ESocketEvent_Error)
				rstErrored = true;
		}
		Test_assert(t, "rst wo poll", rstWoPollOk);
		Test_assert(t, "rst reset seen", rstErrored);

		//Re-register the client Write-only: the reset's error state persists, so the Write-only poll
		// must still report Error, and readyCount must match the nonzero entries.
		Test_assert(t, "rst re-register write", SocketPoller_modify(
			&rstWoPoller, rstWoIndex, ESocketEvent_Write, &t->err
		));

		U32 rstFinalReady = 0;
		Test_assert(t, "rst wo final poll", SocketPoller_poll(&rstWoPoller, 0, &rstFinalReady, &t->err));
		Test_assert(t, "rst wo error flag", rstWoPoller.entries[rstWoIndex].ready & ESocketEvent_Error);

		U32 rstNonzero = 0;

		for(U32 i = 0; i < rstWoPoller.count; ++i)
			if(rstWoPoller.entries[i].ready)
				rstNonzero += 1;
		Test_assert(t, "rst readyCount matches", rstFinalReady == rstNonzero);

		SocketPoller_free(&rstWoPoller);
		TcpSocket_close(&rstClient);
		SocketPoller_free(&rstPoller);
		TcpListener_close(&rstListener);
	}

	SocketPoller_free(&poller);
	Test_assert(t, "free zeroes", poller.count == 0 && poller.entries == NULL);
	UdpSocket_close(&b);
	UdpSocket_close(&cc);
}

//The error contract the header promises, on loopback only: invalidState and NullPointer answers
// with defined outputs, idempotent close, busy port and the Write-only readiness split.

extern "C" void Test_networkContract(Test *t) {

	Test_setModule(t, "Network/Contract");

	const Allocator *alloc = t->alloc;
	const IpAddress loopback = IpAddress_v4(127, 0, 0, 1, 0);
	Error err = Error_none();

	//Zeroed sockets answer invalidState with every output left defined; the sentinels below prove
	// the call, not a pre-existing zero, wrote them.

	TcpSocket zeroedTcp = { .handle = 0 };
	TcpListener zeroedListener = { .handle = 0 };
	UdpSocket zeroedUdp = { .handle = 0 };

	U8 zeroBuf[16];
	Buffer zeroRecv = Buffer_createRef(zeroBuf, sizeof(zeroBuf));
	U64 zeroSent = 999;
	U64 zeroReceived = 999;
	Bool zeroPeer = true;

	err = Error_none();
	Test_assert(t, "zeroed tcp send refused", !TcpSocket_send(&zeroedTcp, &zeroRecv, &zeroSent, &err));
	Test_assert(t, "zeroed tcp send kind", err.genericError == EGenericError_InvalidState);
	Test_assert(t, "zeroed tcp send bytes zero", zeroSent == 0);

	//A refused receive leaves receivedOut and peerClosed untouched (the sentinel survives), while the
	// send above zeroes bytesSent at entry. The capacity and const refusals are further below.

	err = Error_none();
	Test_assert(t, "zeroed tcp receive refused", !TcpSocket_receive(&zeroedTcp, zeroRecv, &zeroReceived, &zeroPeer, &err));
	Test_assert(t, "zeroed tcp receive kind", err.genericError == EGenericError_InvalidState);
	Test_assert(t, "zeroed tcp receive received untouched", zeroReceived == 999);
	Test_assert(t, "zeroed tcp receive peer untouched", zeroPeer);

	err = Error_none();
	Test_assert(t, "zeroed finishConnect refused", !TcpSocket_finishConnect(&zeroedTcp, &err));
	Test_assert(t, "zeroed finishConnect kind", err.genericError == EGenericError_InvalidState);

	//The address-query rows reset the output first, so the zeroed assertion proves the call wrote
	// the defined any-address rather than leaving the sentinel behind.

	IpAddress zeroAddr = IpAddress_v4(203, 0, 113, 9, 7);
	err = Error_none();
	Test_assert(t, "zeroed tcp localAddress refused", !TcpSocket_localAddress(&zeroedTcp, &zeroAddr, &err));
	Test_assert(t, "zeroed tcp localAddress kind", err.genericError == EGenericError_InvalidState);
	Test_assert(t, "zeroed tcp localAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	zeroAddr = IpAddress_v4(203, 0, 113, 9, 7);
	err = Error_none();
	Test_assert(t, "zeroed tcp remoteAddress refused", !TcpSocket_remoteAddress(&zeroedTcp, &zeroAddr, &err));
	Test_assert(t, "zeroed tcp remoteAddress kind", err.genericError == EGenericError_InvalidState);
	Test_assert(t, "zeroed tcp remoteAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	err = Error_none();
	Test_assert(t, "zeroed accept refused", !TcpListener_accept(&zeroedListener, &zeroedTcp, &err));
	Test_assert(t, "zeroed accept kind", err.genericError == EGenericError_InvalidState);
	Test_assert(t, "zeroed accept socket zeroed", zeroedTcp.handle == 0);

	err = Error_none();
	Test_assert(t, "zeroed udp sendTo refused", !UdpSocket_sendTo(&zeroedUdp, &zeroRecv, &loopback, &err));
	Test_assert(t, "zeroed udp sendTo kind", err.genericError == EGenericError_InvalidState);

	zeroAddr = IpAddress_v4(203, 0, 113, 9, 7);
	err = Error_none();
	Test_assert(t, "zeroed udp receiveFrom refused", !UdpSocket_receiveFrom(
		&zeroedUdp, zeroRecv, &zeroReceived, &zeroAddr, &zeroPeer, &err
	));

	Test_assert(t, "zeroed udp receiveFrom kind", err.genericError == EGenericError_InvalidState);
	Test_assert(t, "zeroed udp receiveFrom received untouched", zeroReceived == 999);
	Test_assert(t, "zeroed udp receiveFrom truncated untouched", zeroPeer);
	Test_assert(t, "zeroed udp receiveFrom sender untouched", zeroAddr.port == 7 && zeroAddr.bytes[0] == 203);

	zeroAddr = IpAddress_v4(203, 0, 113, 9, 7);
	err = Error_none();
	Test_assert(t, "zeroed udp localAddress refused", !UdpSocket_localAddress(&zeroedUdp, &zeroAddr, &err));
	Test_assert(t, "zeroed udp localAddress kind", err.genericError == EGenericError_InvalidState);
	Test_assert(t, "zeroed udp localAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	//NULL pointer arguments are refused with NullPointer, not a crash; these checks precede the
	// handle check, so a zeroed struct is enough.

	TcpListener nullListener = { .handle = 0 };
	TcpSocket nullSocket = { .handle = 0 };
	UdpSocket nullUdp = { .handle = 0 };
	SocketPoller nullPoller = { .alloc = NULL };

	err = Error_none();
	Test_assert(t, "listener create NULL bindAddress refused", !TcpListener_create(&nullListener, NULL, 8, &err));
	Test_assert(t, "listener create NULL kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "connect NULL address refused", !TcpSocket_connect(&nullSocket, NULL, &err));
	Test_assert(t, "connect NULL kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "receive capacity 0 refused", !TcpSocket_receive(
		&zeroedTcp, Buffer_createNull(), &zeroReceived, &zeroPeer, &err
	));

	Test_assert(t, "receive capacity 0 kind", err.genericError == EGenericError_InvalidParameter);

	err = Error_none();
	Test_assert(t, "receive const dst refused", !TcpSocket_receive(
		&zeroedTcp, Buffer_createRefConst(zeroBuf, sizeof(zeroBuf)), &zeroReceived, &zeroPeer, &err
	));

	Test_assert(t, "receive const dst kind", err.genericError == EGenericError_InvalidParameter);

	err = Error_none();
	Test_assert(t, "receive NULL peerClosed refused", !TcpSocket_receive(&zeroedTcp, zeroRecv, &zeroReceived, NULL, &err));
	Test_assert(t, "receive NULL peerClosed kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "tcp localAddress NULL refused", !TcpSocket_localAddress(&zeroedTcp, NULL, &err));
	Test_assert(t, "tcp localAddress NULL kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "tcp remoteAddress NULL refused", !TcpSocket_remoteAddress(&zeroedTcp, NULL, &err));
	Test_assert(t, "tcp remoteAddress NULL kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "listener localAddress NULL refused", !TcpListener_localAddress(&zeroedListener, NULL, &err));
	Test_assert(t, "listener localAddress NULL kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "udp create NULL bindAddress refused", !UdpSocket_create(&nullUdp, NULL, &err));
	Test_assert(t, "udp create NULL kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "receiveFrom capacity 0 refused", !UdpSocket_receiveFrom(
		&zeroedUdp, Buffer_createNull(), &zeroReceived, &zeroAddr, &zeroPeer, &err
	));

	Test_assert(t, "receiveFrom capacity 0 kind", err.genericError == EGenericError_InvalidParameter);

	err = Error_none();
	Test_assert(t, "receiveFrom const dst refused", !UdpSocket_receiveFrom(
		&zeroedUdp, Buffer_createRefConst(zeroBuf, sizeof(zeroBuf)), &zeroReceived, &zeroAddr, &zeroPeer, &err
	));

	Test_assert(t, "receiveFrom const dst kind", err.genericError == EGenericError_InvalidParameter);

	err = Error_none();
	Test_assert(t, "receiveFrom NULL sender refused", !UdpSocket_receiveFrom(
		&zeroedUdp, zeroRecv, &zeroReceived, NULL, &zeroPeer, &err
	));

	Test_assert(t, "receiveFrom NULL sender kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "receiveFrom NULL truncated refused", !UdpSocket_receiveFrom(
		&zeroedUdp, zeroRecv, &zeroReceived, &zeroAddr, NULL, &err
	));

	Test_assert(t, "receiveFrom NULL truncated kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "udp localAddress NULL refused", !UdpSocket_localAddress(&zeroedUdp, NULL, &err));
	Test_assert(t, "udp localAddress NULL kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "poller create NULL alloc refused", !SocketPoller_create(&nullPoller, 4, NULL, &err));
	Test_assert(t, "poller create NULL kind", err.genericError == EGenericError_NullPointer);

	//A live loopback pair for the rows that need a real connection; the non-blocking connect and
	// accept are polled because loopback can report them in progress.

	SocketPoller pairPoller = { .alloc = NULL };
	Test_assert(t, "pair poller create", SocketPoller_create(&pairPoller, 4, alloc, &t->err));

	TcpListener listener = { .handle = 0 };
	Test_assert(t, "pair listener", TcpListener_create(&listener, &loopback, 8, &t->err));

	U32 listenerIndex = 0;
	Test_assert(t, "pair poll listener", SocketPoller_add(
		&pairPoller, listener.handle, ESocketEvent_Read, NULL, &listenerIndex, &t->err
	));

	IpAddress bound = { .family = EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "pair listener addr", TcpListener_localAddress(&listener, &bound, &t->err));
	Test_assert(t, "pair ephemeral port", bound.port != 0);

	TcpSocket client = { .handle = 0 };
	Test_assert(t, "pair connect", TcpSocket_connect(&client, &bound, &t->err));

	U32 clientIndex = 0;
	Test_assert(t, "pair poll client", SocketPoller_add(
		&pairPoller, client.handle, ESocketEvent_Read | ESocketEvent_Write, NULL, &clientIndex, &t->err
	));

	_finishConnect(t, &client, &pairPoller, clientIndex);

	TcpSocket server = { .handle = 0 };
	Bool pairListenerPollOk = true;

	for(I32 attempt = 0; attempt < 100; ++attempt) {

		U32 ready = 0;
		pairListenerPollOk &= SocketPoller_poll(&pairPoller, SECOND, &ready, &t->err);
		err = Error_none();
		if(TcpListener_accept(&listener, &server, &err))
			break;
	}
	Test_assert(t, "pair listener poll", pairListenerPollOk);
	Test_assert(t, "pair accepted", server.handle > 0);

	UdpSocket datagram = { .handle = 0 };
	Test_assert(t, "pair udp", UdpSocket_create(&datagram, &loopback, &t->err));

	//The send/sendTo data checks come after the handle check, so these NULL rows need a live
	// socket; a zeroed one would answer invalidState before it ever saw the NULL pointer.

	err = Error_none();
	Test_assert(t, "send NULL data refused", !TcpSocket_send(&client, NULL, &zeroSent, &err));
	Test_assert(t, "send NULL data kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "sendTo NULL data refused", !UdpSocket_sendTo(&datagram, NULL, &loopback, &err));
	Test_assert(t, "sendTo NULL data kind", err.genericError == EGenericError_NullPointer);

	err = Error_none();
	Test_assert(t, "sendTo NULL target refused", !UdpSocket_sendTo(&datagram, &zeroRecv, NULL, &err));
	Test_assert(t, "sendTo NULL target kind", err.genericError == EGenericError_NullPointer);

	//Error_isWouldBlock is false for NULL and for any non-platform error; only the three
	// retry-after-ready errno values on a platform error are true.

	Test_assert(t, "isWouldBlock NULL false", !Error_isWouldBlock(NULL));

	err = Error_none();
	Test_assert(t, "isWouldBlock none false", !Error_isWouldBlock(&err));

	const Error oomErr = Error_outOfMemory(0, "contract oom");
	Test_assert(t, "isWouldBlock non-platform false", !Error_isWouldBlock(&oomErr));

	//Binding a second listener to the first's port is a platform error, not WouldBlock: the first
	// listener is actively listening, so the kernel refuses with EADDRINUSE.

	TcpListener busy = { .handle = 0 };
	err = Error_none();
	Test_assert(t, "busy port refused", !TcpListener_create(&busy, &bound, 8, &err));
	Test_assert(t, "busy port kind", err.genericError == EGenericError_PlatformError);
	Test_assert(t, "busy port not would block", !Error_isWouldBlock(&err));

	//An accepted socket is already connected, so finishConnect returns true at once instead of
	// waiting for a connection that never was in progress.

	err = Error_none();
	Test_assert(t, "accepted finishConnect at once", TcpSocket_finishConnect(&server, &err));

	//A Write-only entry of a connected socket reports Write and not Read: the socket is writable
	// but has no incoming data, so only POLLOUT is set.

	SocketPoller woPoller = { .alloc = NULL };
	Test_assert(t, "wo poller create", SocketPoller_create(&woPoller, 1, alloc, &t->err));

	U32 woIndex = 0;
	Test_assert(t, "wo add", SocketPoller_add(
		&woPoller, client.handle, ESocketEvent_Write, NULL, &woIndex, &t->err
	));

	U32 woReady = 0;
	Test_assert(t, "wo poll", SocketPoller_poll(&woPoller, 0, &woReady, &t->err));
	Test_assert(t, "wo ready one", woReady == 1);
	Test_assert(t, "wo write flag", woPoller.entries[woIndex].ready & ESocketEvent_Write);
	Test_assert(t, "wo not read", !(woPoller.entries[woIndex].ready & ESocketEvent_Read));

	SocketPoller_free(&woPoller);

	//Item 1: receive keeps the Buffer's capacity, so the documented retry with the SAME Buffer
	// value works; the server is waited on through a Read registration (a real wait).

	Test_assert(t, "item1 client read-only", SocketPoller_modify(
		&pairPoller, clientIndex, ESocketEvent_Read, &t->err
	));

	U32 item1ServerIndex = 0;
	Test_assert(t, "item1 poll server", SocketPoller_add(
		&pairPoller, server.handle, ESocketEvent_Read, NULL, &item1ServerIndex, &t->err
	));

	//(a) Nothing queued: the receive reports WouldBlock, then the peer sends and the SAME Buffer
	// value receives the data with peerClosed false.

	U8 item1In[16];
	Buffer item1Dst = Buffer_createRef(item1In, sizeof(item1In));
	U64 item1Received = 999;
	Bool item1PeerClosed = true;

	err = Error_none();
	Test_assert(t, "item1 empty receive blocked",
		!TcpSocket_receive(&server, item1Dst, &item1Received, &item1PeerClosed, &err)
	);

	Test_assert(t, "item1 empty would block", Error_isWouldBlock(&err));

	const C8 item1Msg[] = "retry";
	Buffer item1Out = Buffer_createRefConst(item1Msg, sizeof(item1Msg));
	U64 item1Sent = 0;
	err = Error_none();
	Test_assert(t, "item1 peer send", TcpSocket_send(&client, &item1Out, &item1Sent, &err));

	Bool item1Ready = false;
	Bool item1ServerPollOk = true;

	for(I32 attempt = 0; attempt < 100 && !item1Ready; ++attempt) {

		U32 item1Count = 0;
		item1ServerPollOk &= SocketPoller_poll(&pairPoller, SECOND, &item1Count, &t->err);
		if(pairPoller.entries[item1ServerIndex].ready & ESocketEvent_Read)
			item1Ready = true;
	}
	Test_assert(t, "item1 server poll", item1ServerPollOk);
	Test_assert(t, "item1 data ready", item1Ready);

	err = Error_none();
	Test_assert(t, "item1 retry receive",
		TcpSocket_receive(&server, item1Dst, &item1Received, &item1PeerClosed, &err)
	);

	Test_assert(t, "item1 retry bytes", item1Received == sizeof(item1Msg));
	Test_assert(t, "item1 retry peer open", !item1PeerClosed);
	Test_assert(t, "item1 retry payload",
		Buffer_eq(Buffer_createRef(item1In, item1Received), Buffer_createRefConst(item1Msg, sizeof(item1Msg)))
	);

	//(b) A 4-byte send into a 16-byte dst reports receivedOut 4, and a second send is read with the
	// same dst; the capacity is never consumed by the read.

	const C8 item1First[4] = { 'a', 'b', 'c', 'd' };
	Buffer item1FirstBuf = Buffer_createRefConst(item1First, sizeof(item1First));
	U64 item1FirstSent = 0;
	err = Error_none();
	Test_assert(t, "item1 first send", TcpSocket_send(&client, &item1FirstBuf, &item1FirstSent, &err));

	item1Ready = false;
	Bool item1FirstPollOk = true;

	for(I32 attempt = 0; attempt < 100 && !item1Ready; ++attempt) {

		U32 item1Count = 0;
		item1FirstPollOk &= SocketPoller_poll(&pairPoller, SECOND, &item1Count, &t->err);
		if(pairPoller.entries[item1ServerIndex].ready & ESocketEvent_Read)
			item1Ready = true;
	}
	Test_assert(t, "item1 first poll", item1FirstPollOk);
	Test_assert(t, "item1 first ready", item1Ready);

	err = Error_none();
	Test_assert(t, "item1 first receive",
		TcpSocket_receive(&server, item1Dst, &item1Received, &item1PeerClosed, &err)
	);

	Test_assert(t, "item1 first bytes", item1Received == 4);
	Test_assert(t, "item1 first payload",
		Buffer_eq(Buffer_createRef(item1In, item1Received), Buffer_createRefConst(item1First, 4))
	);

	const C8 item1Second[4] = { 'e', 'f', 'g', 'h' };
	Buffer item1SecondBuf = Buffer_createRefConst(item1Second, sizeof(item1Second));
	U64 item1SecondSent = 0;
	err = Error_none();
	Test_assert(t, "item1 second send", TcpSocket_send(&client, &item1SecondBuf, &item1SecondSent, &err));

	item1Ready = false;
	Bool item1SecondPollOk = true;

	for(I32 attempt = 0; attempt < 100 && !item1Ready; ++attempt) {

		U32 item1Count = 0;
		item1SecondPollOk &= SocketPoller_poll(&pairPoller, SECOND, &item1Count, &t->err);
		if(pairPoller.entries[item1ServerIndex].ready & ESocketEvent_Read)
			item1Ready = true;
	}
	Test_assert(t, "item1 second poll", item1SecondPollOk);
	Test_assert(t, "item1 second ready", item1Ready);

	err = Error_none();
	Test_assert(t, "item1 second receive",
		TcpSocket_receive(&server, item1Dst, &item1Received, &item1PeerClosed, &err)
	);

	Test_assert(t, "item1 second bytes", item1Received == 4);
	Test_assert(t, "item1 second payload",
		Buffer_eq(Buffer_createRef(item1In, item1Received), Buffer_createRefConst(item1Second, 4))
	);

	//(e) The UDP equivalent: an empty receiveFrom reports WouldBlock, then the SAME Buffer value
	// receives the peer's datagram through a fresh Read poller.

	UdpSocket udpSender = { .handle = 0 };
	Test_assert(t, "udp retry sender", UdpSocket_create(&udpSender, &loopback, &t->err));

	IpAddress udpRetryAddr = { .family = EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "udp retry datagram addr", UdpSocket_localAddress(&datagram, &udpRetryAddr, &t->err));

	SocketPoller udpRetryPoller = { .alloc = NULL };
	Test_assert(t, "udp retry poller", SocketPoller_create(&udpRetryPoller, 1, alloc, &t->err));

	U32 udpRetryIndex = 0;
	Test_assert(t, "udp retry poll add", SocketPoller_add(
		&udpRetryPoller, datagram.handle, ESocketEvent_Read, NULL, &udpRetryIndex, &t->err
	));

	U8 udpRetryIn[16];
	Buffer udpRetryDst = Buffer_createRef(udpRetryIn, sizeof(udpRetryIn));
	U64 udpRetryReceived = 999;
	IpAddress udpRetrySender = { .family = EAddressFamily_IPv4, .port = 0 };
	Bool udpRetryTruncated = true;

	err = Error_none();
	Test_assert(t, "udp retry empty blocked",
		!UdpSocket_receiveFrom(&datagram, udpRetryDst, &udpRetryReceived, &udpRetrySender, &udpRetryTruncated, &err)
	);

	Test_assert(t, "udp retry empty would block", Error_isWouldBlock(&err));

	const C8 udpRetryMsg[] = "udp retry";
	Buffer udpRetryOut = Buffer_createRefConst(udpRetryMsg, sizeof(udpRetryMsg));
	err = Error_none();
	Test_assert(t, "udp retry send", UdpSocket_sendTo(&udpSender, &udpRetryOut, &udpRetryAddr, &err));

	Bool udpRetryReady = false;
	Bool udpRetryPollOk = true;

	for(I32 attempt = 0; attempt < 100 && !udpRetryReady; ++attempt) {

		U32 udpRetryCount = 0;
		udpRetryPollOk &= SocketPoller_poll(&udpRetryPoller, SECOND, &udpRetryCount, &t->err);
		if(udpRetryPoller.entries[udpRetryIndex].ready & ESocketEvent_Read)
			udpRetryReady = true;
	}
	Test_assert(t, "udp retry poll", udpRetryPollOk);
	Test_assert(t, "udp retry datagram ready", udpRetryReady);

	err = Error_none();
	Test_assert(t, "udp retry receive",
		UdpSocket_receiveFrom(&datagram, udpRetryDst, &udpRetryReceived, &udpRetrySender, &udpRetryTruncated, &err)
	);

	Test_assert(t, "udp retry received bytes", udpRetryReceived == sizeof(udpRetryMsg));
	Test_assert(t, "udp retry payload",
		Buffer_eq(
			Buffer_createRef(udpRetryIn, udpRetryReceived),
			Buffer_createRefConst(udpRetryMsg, sizeof(udpRetryMsg))
		)
	);

	UdpSocket_close(&udpSender);
	SocketPoller_free(&udpRetryPoller);

	//Partial send: the pair's buffers are shrunk with SO_SNDBUF/SO_RCVBUF and a small fill buffer is
	// sent until WouldBlock, with the round count bounded and the asserts after the loop.

	I32 smallBuf = 4096;
	setsockopt(client.handle, SOL_SOCKET, SO_SNDBUF, &smallBuf, sizeof(smallBuf));
	setsockopt(server.handle, SOL_SOCKET, SO_RCVBUF, &smallBuf, sizeof(smallBuf));

	U8 fillData[1024];
	Buffer fill = Buffer_createRefConst(fillData, sizeof(fillData));
	U64 totalSent = 0;
	Bool sawWouldBlock = false;
	Bool sawOtherError = false;

	for(I32 round = 0; round < 4096 && !sawWouldBlock && !sawOtherError; ++round) {

		U64 sent = 0;
		err = Error_none();
		if(TcpSocket_send(&client, &fill, &sent, &err)) {
			totalSent += sent;
		} else if(Error_isWouldBlock(&err)) {
			sawWouldBlock = true;
		} else {
			sawOtherError = true;
		}
	}
	Test_assert(t, "fill no unexpected error", !sawOtherError);
	Test_assert(t, "fill saw would block", sawWouldBlock);
	Test_assert(t, "fill bounded", totalSent < (U64) 4096 * sizeof(fillData));

	//Close is idempotent per network.h: closing an open socket, then closing it again, is safe and
	// leaves the handle at zero for every socket type.

	TcpListener_close(&listener);
	TcpListener_close(&listener);
	Test_assert(t, "listener double close zeroed", listener.handle == 0);

	TcpSocket_close(&client);
	TcpSocket_close(&client);
	Test_assert(t, "client double close zeroed", client.handle == 0);

	TcpSocket_close(&server);
	TcpSocket_close(&server);
	Test_assert(t, "server double close zeroed", server.handle == 0);

	UdpSocket_close(&datagram);
	UdpSocket_close(&datagram);
	Test_assert(t, "datagram double close zeroed", datagram.handle == 0);

	SocketPoller_free(&pairPoller);
}
