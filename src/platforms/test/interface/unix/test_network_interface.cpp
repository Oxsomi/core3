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
//
//Network interface tests, all on loopback: no external host, no firewall, no name resolution.
//TCP and UDP over IPv4 and IPv6, the poll loop, and the WouldBlock contract every call keeps.
//A C++ TU over the C API (platforms/network.h), written the way the migrated interface tests are.

#include "platforms/network.hpp"

//The C test framework carries an extern "C" guard, so it is included inside oxc::c after the
//wrapper, which already pulled its C header dependencies in there (test_platforms_file_hpp.cpp
//does the same).

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/time.h"
	#include "types/base/string_read.h"
}}

using namespace oxc;

//Drives a non-blocking connect to completion through the poll loop, asserting each step.
static void _finishConnect(c::Test *t, c::TcpSocket *socket, c::SocketPoller *poller, c::U32 pollIndex) {

	for(c::I32 attempt = 0; attempt < 100 && socket->connecting; ++attempt) {

		c::U32 ready = 0;
		Test_assert(t, "connect poll", c::SocketPoller_poll(poller, c::SECOND, &ready, &t->err));

		//finishConnect must only run once the socket is writable; earlier it is still in progress.
		if(poller->entries[pollIndex].ready & c::ESocketEvent_Write)
			Test_assert(t, "finish connect", c::TcpSocket_finishConnect(socket, &t->err));
	}

	Test_assert(t, "connected", !socket->connecting);
}

//An allocator that always fails, for the out-of-memory rows. The error is set the way the real
//allocators report it; the free side delegates to the real allocator stored in the wrapper's ptr,
//so the suite's no-leaks check still sees every block that was allocated for real.
static c::Bool _failAlloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

	(void) allocator;
	(void) length;
	(void) output;

	if(e_rr)
		*e_rr = c::Error_outOfMemory(0, "_failAlloc() simulated OOM");

	return false;
}

static void _failFree(void *allocator, c::Buffer buf) {

	const c::Allocator *real = (const c::Allocator *) allocator;

	if(real && buf.ptr)
		real->free(real->ptr, buf);
}

//Full comparison for the "output untouched" rows: family, port, scope id and all sixteen bytes.
static c::Bool _sameAddress(const c::IpAddress *a, const c::IpAddress *b) {

	if(a->family != b->family || a->port != b->port || a->scopeId != b->scopeId)
		return false;

	for(c::U32 i = 0; i < 16; ++i)
		if(a->bytes[i] != b->bytes[i])
			return false;

	return true;
}

//One refusal row for IpAddress_parse: the call must fail, report InvalidParameter and leave the
//output address byte-for-byte untouched, so a kept previous value stays a valid address. err and
//sentinel belong to the caller; the macro pastes the row name into the three assert labels.
#define PARSE_REFUSED(name, text) do {\
	err = c::Error_none();\
	c::IpAddress kept = sentinel;\
	Test_assert(t, name, !c::IpAddress_parse(c::CharString_createRefCStrConst(text), &kept, &err));\
	Test_assert(t, name " kind", err.genericError == c::EGenericError_InvalidParameter);\
	Test_assert(t, name " untouched", _sameAddress(&kept, &sentinel));\
} while(false)

extern "C" void Test_networkAddress(c::Test *t) {

	Test_setModule(t, "Network/Address");

	c::IpAddress address = { .family = c::EAddressFamily_IPv4, .port = 0 };

	Test_assert(t, "parse v4", c::IpAddress_parse(
		c::CharString_createRefCStrConst("127.0.0.1:4242"), &address, &t->err
	));

	Test_assert(t, "v4 family", address.family == c::EAddressFamily_IPv4);
	Test_assert(t, "v4 bytes", address.bytes[0] == 127 && address.bytes[3] == 1);
	Test_assert(t, "v4 port", address.port == 4242);

	Test_assert(t, "parse v6", c::IpAddress_parse(
		c::CharString_createRefCStrConst("[::1]:80"), &address, &t->err
	));

	Test_assert(t, "v6 family", address.family == c::EAddressFamily_IPv6);
	Test_assert(t, "v6 port", address.port == 80);
	Test_assert(t, "v6 first byte", address.bytes[15] == 1);

	Test_assert(t, "parse v6 scope", c::IpAddress_parse(
		c::CharString_createRefCStrConst("[fe80::1%2]:9"), &address, &t->err
	));

	Test_assert(t, "v6 scope id", address.scopeId == 2);

	//Rejected forms: each one has to fail with InvalidParameter and leave the output address
	//untouched, so a kept previous value stays a valid address. Expected failures use a local
	//Error: an assert fails if t->err carries anything.

	const c::IpAddress sentinel = c::IpAddress_v4(192, 0, 2, 1, 53);
	c::Error err = c::Error_none();

	PARSE_REFUSED("reject octet > 255", "999.1.1.1:80");
	PARSE_REFUSED("reject no port", "1.2.3.4");
	PARSE_REFUSED("reject empty port", "1.2.3.4:");
	PARSE_REFUSED("reject port overflow", "1.2.3.4:65536");

	//A bare IPv6 with a port always hits the "needs brackets" branch, whether it is zone-less,
	//unbracketed or zoned; one row pins that branch.
	PARSE_REFUSED("reject bare v6", "::1:80");

	PARSE_REFUSED("reject unterminated bracket", "[::1:80");
	PARSE_REFUSED("reject text", "example.com:80");
	PARSE_REFUSED("reject empty", "");

	//Zone forms that are not a bare v6: a non-numeric zone, an empty zone and a scope id that
	//overflows U32 are all refused, as is a bracketed or zoned IPv4.
	PARSE_REFUSED("reject non-numeric zone", "[fe80::1%eth0]:9");
	PARSE_REFUSED("reject empty zone", "[fe80::1%]:9");
	PARSE_REFUSED("reject scope overflow", "[fe80::1%4294967296]:9");
	PARSE_REFUSED("reject bracketed v4", "[1.2.3.4]:80");
	PARSE_REFUSED("reject zoned v4", "1.2.3.4%1:80");

	//Host length boundary: 64 chars (MAX_ADDRESS_TEXT) is refused by the length check, 63 chars
	//pass it and reach inet_pton, which refuses the non-numeric host. Built in a buffer so the
	//lengths are exact and not hand-counted literals.
	c::C8 host64[80];
	c::C8 host63[80];

	for(c::U64 i = 0; i < 64; ++i) {

		host64[i] = 'a';
		if(i < 63)
			host63[i] = 'a';
	}

	host64[64] = ':'; host64[65] = '8'; host64[66] = '0'; host64[67] = '\0';
	host63[63] = ':'; host63[64] = '8'; host63[65] = '0'; host63[66] = '\0';

	PARSE_REFUSED("reject host 64 chars", host64);
	PARSE_REFUSED("reject host 63 chars", host63);

	PARSE_REFUSED("reject non-numeric port", "1.2.3.4:http");

	//Round trips through toString.

	const c::Allocator *alloc = t->alloc;

	c::IpAddress v4 = c::IpAddress_v4(10, 20, 30, 40, 8080);
	c::CharString text = c::CharString_createNull();
	Test_assert(t, "toString v4", c::IpAddress_toString(&v4, alloc, &text, &t->err));
	c::IpAddress back = { .family = c::EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "reparse v4", c::IpAddress_parse(text, &back, &t->err));
	Test_assert(t, "v4 round trip", back.family == c::EAddressFamily_IPv4 && back.port == 8080 &&
		back.bytes[0] == 10 && back.bytes[1] == 20 && back.bytes[2] == 30 && back.bytes[3] == 40
	);

	c::CharString_free(&text, alloc);

	c::IpAddress v6 = { .family = c::EAddressFamily_IPv6, .port = 9000 };
	v6.bytes[15] = 1;
	Test_assert(t, "toString v6", c::IpAddress_toString(&v6, alloc, &text, &t->err));

	//The exact text: inet_ntop compresses the zero run, and a round trip alone would not notice
	//a printer that drops the compression, so the compressed form is asserted by name.
	Test_assert(t, "v6 compressed text",
		c::CharString_equalsCString(&text, "[::1]:9000", c::EStringCase_Sensitive)
	);

	Test_assert(t, "reparse v6", c::IpAddress_parse(text, &back, &t->err));
	Test_assert(t, "v6 round trip", back.family == c::EAddressFamily_IPv6 && back.port == 9000 && back.bytes[15] == 1);
	c::CharString_free(&text, alloc);

	//IPv6 with a port is bracketed (docs/network.md); the bare zoned form would split its port
	//at the wrong colon, so the bracketed form is the one that parses.

	Test_assert(t, "bracketed zoned v6 with port",
		c::IpAddress_parse(c::CharString_createRefCStrConst("[fe80::1%2]:9"), &back, &t->err)
	);

	Test_assert(t, "bracketed scope and port",
		back.family == c::EAddressFamily_IPv6 && back.scopeId == 2 && back.port == 9
	);

	//The scoped address prints back with its zone, compressed: "[fe80::1%2]:9".

	c::IpAddress scoped = { .family = c::EAddressFamily_IPv6, .port = 9 };
	scoped.bytes[0] = 0xfe;
	scoped.bytes[1] = 0x80;
	scoped.bytes[15] = 1;
	scoped.scopeId = 2;

	c::CharString scopedText = c::CharString_createNull();
	Test_assert(t, "toString scoped", c::IpAddress_toString(&scoped, alloc, &scopedText, &t->err));
	Test_assert(t, "scoped text",
		c::CharString_equalsCString(&scopedText, "[fe80::1%2]:9", c::EStringCase_Sensitive)
	);

	c::CharString_free(&scopedText, alloc);

	//Accepted boundary values: the largest numeric scope id, the largest valid port next to the
	//refused 65536 above, and port 0, which the parser accepts.

	Test_assert(t, "parse max scope", c::IpAddress_parse(
		c::CharString_createRefCStrConst("[fe80::1%4294967295]:9"), &address, &t->err
	));

	Test_assert(t, "max scope id", address.scopeId == 0xFFFFFFFF);

	Test_assert(t, "parse port 65535", c::IpAddress_parse(
		c::CharString_createRefCStrConst("1.2.3.4:65535"), &address, &t->err
	));

	Test_assert(t, "port 65535", address.port == 65535);

	Test_assert(t, "parse port 0", c::IpAddress_parse(
		c::CharString_createRefCStrConst("1.2.3.4:0"), &address, &t->err
	));

	Test_assert(t, "port 0", address.port == 0);

	//A NULL e_rr must be tolerated on the success path: the call still reports success and the
	//result is still written.

	Test_assert(t, "parse NULL e_rr", c::IpAddress_parse(
		c::CharString_createRefCStrConst("127.0.0.1:4242"), &address, NULL
	));

	Test_assert(t, "parse NULL e_rr port", address.port == 4242);

	c::CharString nullErrText = c::CharString_createNull();
	Test_assert(t, "toString NULL e_rr", c::IpAddress_toString(&address, alloc, &nullErrText, NULL));
	c::CharString_free(&nullErrText, alloc);

	//A NULL output pointer is refused with NullPointer, not a crash.

	err = c::Error_none();
	Test_assert(t, "parse NULL address refused", !c::IpAddress_parse(
		c::CharString_createRefCStrConst("1.2.3.4:80"), NULL, &err
	));

	Test_assert(t, "parse NULL address kind", err.genericError == c::EGenericError_NullPointer);

	//toString under a failing allocator: the first string alloc fails and the result is left
	//null, so there is nothing allocated and nothing to free.

	const c::Allocator oom = { .ptr = (void *) alloc, .alloc = _failAlloc, .free = _failFree };
	c::CharString oomText = c::CharString_createNull();
	err = c::Error_none();
	Test_assert(t, "toString oom fails", !c::IpAddress_toString(&v4, &oom, &oomText, &err));
	Test_assert(t, "toString oom kind", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "toString oom result null", oomText.ptr == NULL);
}

//One loopback TCP exchange; family decides v4 or v6.
static void _tcpRoundTrip(c::Test *t, c::IpAddress bindAddress) {

	const c::Allocator *alloc = t->alloc;

	c::TcpListener listener = { .handle = 0 };
	Test_assert(t, "listener create", c::TcpListener_create(&listener, &bindAddress, 8, &t->err));

	c::IpAddress bound = { .family = bindAddress.family, .port = 0 };
	Test_assert(t, "listener address", c::TcpListener_localAddress(&listener, &bound, &t->err));
	Test_assert(t, "ephemeral port", bound.port != 0);

	//Accept with nothing pending must say WouldBlock, not fail and not wait.

	c::TcpSocket early = { .handle = 0 };
	c::Error err = c::Error_none();
	Test_assert(t, "accept empty", !c::TcpListener_accept(&listener, &early, &err));
	Test_assert(t, "accept would block", c::Error_isWouldBlock(&err));

	c::SocketPoller poller = { .alloc = NULL };
	Test_assert(t, "poller create", c::SocketPoller_create(&poller, 8, alloc, &t->err));

	c::U32 listenerIndex = 0;
	Test_assert(t, "poll listener", c::SocketPoller_add(
		&poller, listener.handle, c::ESocketEvent_Read, NULL, &listenerIndex, &t->err
	));

	//Connect: loopback usually completes instantly, but the code path must handle in-progress too.

	c::TcpSocket client = { .handle = 0 };
	Test_assert(t, "connect", c::TcpSocket_connect(&client, &bound, &t->err));

	c::U32 clientIndex = 0;
	Test_assert(t, "poll client", c::SocketPoller_add(
		&poller, client.handle, c::ESocketEvent_Read | c::ESocketEvent_Write, NULL, &clientIndex, &t->err
	));

	_finishConnect(t, &client, &poller, clientIndex);

	c::TcpSocket server = { .handle = 0 };

	for(c::I32 attempt = 0; attempt < 100; ++attempt) {

		c::U32 ready = 0;
		Test_assert(t, "listener poll", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));

		err = c::Error_none();
		if(c::TcpListener_accept(&listener, &server, &err))
			break;
		Test_assert(t, "accept still would block", c::Error_isWouldBlock(&err));
	}

	Test_assert(t, "accepted", server.handle > 0);

	c::U32 serverIndex = 0;
	Test_assert(t, "poll server", c::SocketPoller_add(
		&poller, server.handle, c::ESocketEvent_Read, NULL, &serverIndex, &t->err
	));

	//Client to server.

	const c::C8 message[] = "hello core3 loopback";
	c::Buffer out = c::Buffer_createRefConst(message, sizeof(message));
	c::U64 sent = 0;
	Test_assert(t, "send", c::TcpSocket_send(&client, &out, &sent, &t->err));
	Test_assert(t, "all sent", sent == sizeof(message));

	c::U8 in[64];
	c::Buffer recv = c::Buffer_createRef(in, sizeof(in));
	c::Bool peerClosed = false;

	for(c::I32 attempt = 0; attempt < 100; ++attempt) {

		c::U32 ready = 0;
		Test_assert(t, "server poll", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));

		err = c::Error_none();
		if(c::TcpSocket_receive(&server, &recv, &peerClosed, &err))
			break;
		Test_assert(t, "receive would block", c::Error_isWouldBlock(&err));
	}

	Test_assert(t, "server got all", c::Buffer_length(recv) == sizeof(message));
	Test_assert(t, "server payload", c::Buffer_eq(
		recv, c::Buffer_createRefConst(message, sizeof(message))
	));

	//Server echoes back.

	c::Buffer echo = c::Buffer_createRef(in, c::Buffer_length(recv));
	sent = 0;
	Test_assert(t, "echo", c::TcpSocket_send(&server, &echo, &sent, &t->err));
	Test_assert(t, "echo sent", sent == sizeof(message));

	c::Buffer backBuf = c::Buffer_createRef(in, sizeof(in));
	peerClosed = false;

	for(c::I32 attempt = 0; attempt < 100; ++attempt) {

		c::U32 ready = 0;
		Test_assert(t, "client poll", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));

		err = c::Error_none();
		if(c::TcpSocket_receive(&client, &backBuf, &peerClosed, &err))
			break;
		Test_assert(t, "client receive would block", c::Error_isWouldBlock(&err));
	}

	Test_assert(t, "client got echo", c::Buffer_length(backBuf) == sizeof(message));

	//Remote addresses match on both ends.

	c::IpAddress clientRemote = { .family = bindAddress.family, .port = 0 };
	c::IpAddress serverLocal = { .family = bindAddress.family, .port = 0 };
	Test_assert(t, "client remote", c::TcpSocket_remoteAddress(&client, &clientRemote, &t->err));
	Test_assert(t, "server local", c::TcpSocket_localAddress(&server, &serverLocal, &t->err));
	Test_assert(t, "addresses agree", clientRemote.port == serverLocal.port);

	//Close the client: the server sees the orderly close as a readable event with zero bytes.

	c::TcpSocket_close(&client);

	c::Bool sawClose = false;

	for(c::I32 attempt = 0; attempt < 100 && !sawClose; ++attempt) {

		c::U32 ready = 0;
		Test_assert(t, "close poll", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));
		c::Buffer drain = c::Buffer_createRef(in, sizeof(in));

		err = c::Error_none();
		if(c::TcpSocket_receive(&server, &drain, &sawClose, &err))
			continue;
		Test_assert(t, "close would block", c::Error_isWouldBlock(&err));
	}

	Test_assert(t, "peer close seen", sawClose);

	c::TcpSocket_close(&server);
	c::TcpSocket_close(&early);
	c::SocketPoller_free(&poller);
	c::TcpListener_close(&listener);
}

extern "C" void Test_networkTcp(c::Test *t) {

	Test_setModule(t, "Network/Tcp");

	c::IpAddress v4 = c::IpAddress_v4(127, 0, 0, 1, 0);
	_tcpRoundTrip(t, v4);

	Test_setModule(t, "Network/Tcp/IPv6");

	c::IpAddress v6 = { .family = c::EAddressFamily_IPv6, .port = 0 };
	v6.bytes[15] = 1;    //::1
	_tcpRoundTrip(t, v6);
}

//The connect half of the contract on loopback: a connect to a port nothing listens on has to
//resolve to a real refusal, never to a hang, and the refusal must not wear a WouldBlock face.
//The port is a just-closed listener's ephemeral port, so no external host is touched; the probe
//in this unit's folder showed loopback refusals arrive as POLLOUT|POLLERR with SO_ERROR set.

extern "C" void Test_networkConnect(c::Test *t) {

	Test_setModule(t, "Network/Connect");

	//Find a port nothing listens on: bind one, read the port back, close it again.

	const c::IpAddress loopback = c::IpAddress_v4(127, 0, 0, 1, 0);

	c::TcpListener finder = { .handle = 0 };
	Test_assert(t, "finder create", c::TcpListener_create(&finder, &loopback, 1, &t->err));

	c::IpAddress closed = { .family = c::EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "finder address", c::TcpListener_localAddress(&finder, &closed, &t->err));
	c::TcpListener_close(&finder);

	Test_assert(t, "port found", closed.port != 0);

	c::TcpSocket socket = { .handle = 0 };
	c::Error err = c::Error_none();

	if(Test_assert(t, "connect started", c::TcpSocket_connect(&socket, &closed, &err))) {

		//In progress: it has to resolve to a refusal through the poll loop, and poll has to
		//report the writability the refusal arrives with.

		c::SocketPoller poller = { .alloc = NULL };
		Test_assert(t, "poller create", c::SocketPoller_create(&poller, 1, t->alloc, &t->err));

		c::U32 index = 0;
		Test_assert(t, "poll add", c::SocketPoller_add(
			&poller, socket.handle, c::ESocketEvent_Read | c::ESocketEvent_Write, NULL, &index, &t->err
		));

		c::Bool refused = false;
		c::Bool sawWrite = false;

		for(c::I32 attempt = 0; attempt < 100 && !refused; ++attempt) {

			c::U32 readyCount = 0;
			Test_assert(t, "connect poll", c::SocketPoller_poll(&poller, c::SECOND, &readyCount, &t->err));

			if(poller.entries[index].ready & c::ESocketEvent_Write)
				sawWrite = true;

			err = c::Error_none();

			if(c::TcpSocket_finishConnect(&socket, &err)) {

				//A closed port cannot complete a connect; if it ever does, something else is
				//listening on that port and this is no longer the refusal under test.
				Test_assert(t, "closed port stays closed", false);
				refused = true;
			}
			else if(!c::Error_isWouldBlock(&err))
				refused = true;    //A real error: the refusal, not dressed up as WouldBlock.

			//A WouldBlock here means the connect is still in flight; poll again.
		}

		Test_assert(t, "connect refused", refused);
		Test_assert(t, "write readiness observed", sawWrite);

		c::SocketPoller_free(&poller);
	}
	else {
		//The platform refused the connect synchronously: the same outcome arrived early, and
		//still not a WouldBlock.
		Test_assert(t, "sync refusal is not would block", !c::Error_isWouldBlock(&err));
	}

	c::TcpSocket_close(&socket);
}

extern "C" void Test_networkUdp(c::Test *t) {

	Test_setModule(t, "Network/Udp/IPv4");

	const c::Allocator *alloc = t->alloc;

	c::IpAddress any = c::IpAddress_v4(127, 0, 0, 1, 0);
	c::UdpSocket a = { .handle = 0 };
	c::UdpSocket b = { .handle = 0 };
	Test_assert(t, "create a", c::UdpSocket_create(&a, &any, &t->err));
	Test_assert(t, "create b", c::UdpSocket_create(&b, &any, &t->err));

	c::Error nullErr = c::Error_none();
	Test_assert(t, "sendTo NULL data fails", !c::UdpSocket_sendTo(&a, NULL, &any, &nullErr));

	c::IpAddress aAddr = { .family = c::EAddressFamily_IPv4, .port = 0 };
	c::IpAddress bAddr = { .family = c::EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "a address", c::UdpSocket_localAddress(&a, &aAddr, &t->err));
	Test_assert(t, "b address", c::UdpSocket_localAddress(&b, &bAddr, &t->err));
	Test_assert(t, "distinct ports", aAddr.port != bAddr.port);

	c::SocketPoller poller = { .alloc = NULL };
	Test_assert(t, "poller create", c::SocketPoller_create(&poller, 4, alloc, &t->err));
	c::U32 bIndex = 0;
	Test_assert(t, "poll b", c::SocketPoller_add(
		&poller, b.handle, c::ESocketEvent_Read, NULL, &bIndex, &t->err
	));

	//Nothing sent yet: the poll must time out with zero ready.

	c::Ns start = c::Time_now();
	c::U32 ready = 0;
	Test_assert(t, "udp poll timeout", c::SocketPoller_poll(&poller, 20 * c::MS, &ready, &t->err));
	Test_assert(t, "timeout ready zero", ready == 0);
	Test_assert(t, "timeout waited", c::Time_now() - start >= 10 * c::MS);

	//Two datagrams in, they come out as two, in order, with the right sender.

	const c::C8 first[] = "ping";
	const c::C8 second[] = "pong";
	c::Buffer d1 = c::Buffer_createRefConst(first, sizeof(first));
	c::Buffer d2 = c::Buffer_createRefConst(second, sizeof(second));
	Test_assert(t, "send 1", c::UdpSocket_sendTo(&a, &d1, &bAddr, &t->err));
	Test_assert(t, "send 2", c::UdpSocket_sendTo(&a, &d2, &bAddr, &t->err));

	c::U8 in[16];
	c::IpAddress sender = { .family = c::EAddressFamily_IPv4, .port = 0 };
	c::Bool truncated = false;

	ready = 0;
	Test_assert(t, "poll datagram 1", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));
	Test_assert(t, "b ready", ready == 1);
	c::Buffer r1 = c::Buffer_createRef(in, sizeof(in));
	Test_assert(t, "receive 1", c::UdpSocket_receiveFrom(&b, &r1, &sender, &truncated, &t->err));
	Test_assert(t, "datagram 1 bytes", c::Buffer_length(r1) == sizeof(first) && !truncated);
	Test_assert(t, "datagram 1 payload",
		c::Buffer_eq(r1, c::Buffer_createRefConst(first, sizeof(first)))
	);

	Test_assert(t, "sender is a", sender.port == aAddr.port);

	r1 = c::Buffer_createRef(in, sizeof(in));
	Test_assert(t, "poll datagram 2", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));
	Test_assert(t, "receive 2", c::UdpSocket_receiveFrom(&b, &r1, &sender, &truncated, &t->err));
	Test_assert(t, "datagram 2 payload", c::Buffer_length(r1) == sizeof(second) &&
		c::Buffer_eq(r1, c::Buffer_createRefConst(second, sizeof(second)))
	);

	//A datagram bigger than the capacity is clipped and says so.

	const c::C8 longDatagram[] = "0123456789abcdef0123456789abcdef";
	c::Buffer d3 = c::Buffer_createRefConst(longDatagram, sizeof(longDatagram));
	Test_assert(t, "send big", c::UdpSocket_sendTo(&a, &d3, &bAddr, &t->err));

	c::U8 small[4];
	r1 = c::Buffer_createRef(small, sizeof(small));
	Test_assert(t, "poll big", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));
	Test_assert(t, "receive clipped", c::UdpSocket_receiveFrom(&b, &r1, &sender, &truncated, &t->err));
	Test_assert(t, "clipped length", c::Buffer_length(r1) == sizeof(small));
	Test_assert(t, "truncated reported", truncated);

	//Exact fit: a datagram the size of the capacity arrives whole and is not marked truncated.
	//The clipped row above only proves the over-capacity side of the boundary.

	const c::C8 exact[] = "1234";    //4 chars, 5 bytes on the wire with the NUL
	c::Buffer d4 = c::Buffer_createRefConst(exact, sizeof(exact));
	Test_assert(t, "send exact", c::UdpSocket_sendTo(&a, &d4, &bAddr, &t->err));

	c::U8 exactIn[5];
	r1 = c::Buffer_createRef(exactIn, sizeof(exactIn));
	Test_assert(t, "poll exact", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));
	Test_assert(t, "receive exact", c::UdpSocket_receiveFrom(&b, &r1, &sender, &truncated, &t->err));
	Test_assert(t, "exact length", c::Buffer_length(r1) == sizeof(exact));
	Test_assert(t, "exact not truncated", !truncated);
	Test_assert(t, "exact payload",
		c::Buffer_eq(r1, c::Buffer_createRefConst(exact, sizeof(exact)))
	);

	//IPv6 loopback datagram.

	Test_setModule(t, "Network/Udp/IPv6");

	c::IpAddress v6 = { .family = c::EAddressFamily_IPv6, .port = 0 };
	v6.bytes[15] = 1;
	c::UdpSocket v6a = { .handle = 0 };
	c::UdpSocket v6b = { .handle = 0 };
	Test_assert(t, "v6 create a", c::UdpSocket_create(&v6a, &v6, &t->err));
	Test_assert(t, "v6 create b", c::UdpSocket_create(&v6b, &v6, &t->err));

	c::IpAddress v6bAddr = { .family = c::EAddressFamily_IPv6, .port = 0 };
	Test_assert(t, "v6 b address", c::UdpSocket_localAddress(&v6b, &v6bAddr, &t->err));

	const c::C8 v6Message[] = "v6 loopback";
	c::Buffer v6d = c::Buffer_createRefConst(v6Message, sizeof(v6Message));
	Test_assert(t, "v6 send", c::UdpSocket_sendTo(&v6a, &v6d, &v6bAddr, &t->err));

	c::U8 v6In[32];
	c::Buffer v6r = c::Buffer_createRef(v6In, sizeof(v6In));
	truncated = false;
	c::Error err = c::Error_none();

	for(c::I32 attempt = 0; attempt < 100; ++attempt) {

		if(c::UdpSocket_receiveFrom(&v6b, &v6r, &sender, &truncated, &err))
			break;
		Test_assert(t, "v6 would block", c::Error_isWouldBlock(&err));
	}

	Test_assert(t, "v6 payload", c::Buffer_length(v6r) == sizeof(v6Message) &&
		c::Buffer_eq(v6r, c::Buffer_createRefConst(v6Message, sizeof(v6Message)))
	);

	c::UdpSocket_close(&a);
	c::UdpSocket_close(&b);
	c::UdpSocket_close(&v6a);
	c::UdpSocket_close(&v6b);
	c::SocketPoller_free(&poller);
}

extern "C" void Test_networkPoller(c::Test *t) {

	Test_setModule(t, "Network/Poller");

	const c::Allocator *alloc = t->alloc;

	c::IpAddress any = c::IpAddress_v4(127, 0, 0, 1, 0);
	c::UdpSocket a = { .handle = 0 };
	c::UdpSocket b = { .handle = 0 };
	c::UdpSocket cc = { .handle = 0 };
	Test_assert(t, "socket a", c::UdpSocket_create(&a, &any, &t->err));
	Test_assert(t, "socket b", c::UdpSocket_create(&b, &any, &t->err));
	Test_assert(t, "socket cc", c::UdpSocket_create(&cc, &any, &t->err));

	c::SocketPoller poller = { .alloc = NULL };
	Test_assert(t, "create", c::SocketPoller_create(&poller, 3, alloc, &t->err));

	c::U32 indexA = 0;
	c::U32 indexB = 0;
	c::U32 indexC = 0;
	Test_assert(t, "add a", c::SocketPoller_add(
		&poller, a.handle, c::ESocketEvent_Read, NULL, &indexA, &t->err
	));

	Test_assert(t, "add b", c::SocketPoller_add(
		&poller, b.handle, c::ESocketEvent_Read, NULL, &indexB, &t->err
	));

	Test_assert(t, "add cc", c::SocketPoller_add(
		&poller, cc.handle, c::ESocketEvent_Read, NULL, &indexC, &t->err
	));

	//An add past the capacity is refused while the poller is full.

	c::U32 dup = 0;
	c::Error err = c::Error_none();
	Test_assert(t, "add over capacity fails",
		!c::SocketPoller_add(&poller, 12345, c::ESocketEvent_Read, NULL, &dup, &err)
	);

	//Swap removal: removing the first entry moves the last one into its place, so the entry at
	//zero is the one that moved and the middle one keeps its slot.

	Test_assert(t, "remove a", c::SocketPoller_remove(&poller, indexA, &t->err));
	Test_assert(t, "count after remove", poller.count == 2);
	Test_assert(t, "cc moved to zero", poller.entries[0].handle == cc.handle);
	Test_assert(t, "b kept one", poller.entries[1].handle == b.handle);
	Test_assert(t, "remove out of bounds fails", !c::SocketPoller_remove(&poller, 2, &err));

	//Adding a handle that is already registered is refused with AlreadyDefined. The row runs
	//with room in the poller (two entries of three slots), so the refusal under test is the
	//already-registered check and not the capacity check, and the index output stays untouched.

	c::U32 regIndex = 12345;
	err = c::Error_none();
	Test_assert(t, "add registered handle fails",
		!c::SocketPoller_add(&poller, b.handle, c::ESocketEvent_Read, NULL, &regIndex, &err)
	);

	Test_assert(t, "add registered handle kind", err.genericError == c::EGenericError_AlreadyDefined);
	Test_assert(t, "add registered handle count unchanged", poller.count == 2);
	Test_assert(t, "add registered handle index untouched", regIndex == 12345);

	Test_assert(t, "modify cc", c::SocketPoller_modify(
		&poller, 0, c::ESocketEvent_Read | c::ESocketEvent_Write, &t->err
	));

	Test_assert(t, "modify out of bounds fails", !c::SocketPoller_modify(&poller, 2, c::ESocketEvent_Read, &err));

	//The entry at zero went through the modify test, so put it back read-only.
	Test_assert(t, "modify cc read only", c::SocketPoller_modify(
		&poller, 0, c::ESocketEvent_Read, &t->err
	));

	//Timeout conversion: 0 returns at once with nothing ready; 1 ns still rounds up to a
	//millisecond wait, because a floor conversion would return immediately; a huge finite timeout
	//with an already-ready socket returns at once instead of clamping to a negative wait that
	//poll reads as "block forever".

	c::U32 ready = 0;
	c::Ns start = c::Time_now();

	Test_assert(t, "poll zero timeout", c::SocketPoller_poll(&poller, 0, &ready, &t->err));
	Test_assert(t, "zero timeout at once", c::Time_now() - start < 10 * c::MS);
	Test_assert(t, "zero timeout ready zero", ready == 0);

	start = c::Time_now();
	Test_assert(t, "poll 1ns timeout", c::SocketPoller_poll(&poller, 1, &ready, &t->err));
	Test_assert(t, "1ns timeout waited", c::Time_now() - start >= c::MS / 2);
	Test_assert(t, "1ns timeout ready zero", ready == 0);

	//Make b ready with a probe datagram and wait until it really is, so the huge-timeout poll
	//below cannot be waiting on a socket that is not ready.

	c::IpAddress bAddr = { .family = c::EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "b address", c::UdpSocket_localAddress(&b, &bAddr, &t->err));

	const c::C8 probe[] = "ready";
	c::Buffer probeBuf = c::Buffer_createRefConst(probe, sizeof(probe));
	Test_assert(t, "probe send", c::UdpSocket_sendTo(&a, &probeBuf, &bAddr, &t->err));

	for(c::I32 attempt = 0; attempt < 100; ++attempt) {

		Test_assert(t, "probe poll", c::SocketPoller_poll(&poller, c::SECOND, &ready, &t->err));
		if(ready)
			break;
	}
	Test_assert(t, "probe arrived", ready == 1);

	start = c::Time_now();
	Test_assert(t, "poll huge timeout", c::SocketPoller_poll(&poller, (c::U64) 1 << 62, &ready, &t->err));
	Test_assert(t, "huge timeout at once", c::Time_now() - start < 10 * c::MS);
	Test_assert(t, "huge timeout ready one", ready == 1);

	//Read-only readiness: the probe's entry at index one asked for Read only, so the readable
	//socket reports Read and not Write, even though the UDP socket is also writable.

	Test_assert(t, "read only reports read", poller.entries[1].ready & c::ESocketEvent_Read);
	Test_assert(t, "read only not write", !(poller.entries[1].ready & c::ESocketEvent_Write));

	//Drain the probe so the POLLNVAL poll below counts only the closed descriptor.

	c::U8 drain[16];
	c::Buffer drainBuf = c::Buffer_createRef(drain, sizeof(drain));
	c::IpAddress drainSender = { .family = c::EAddressFamily_IPv4, .port = 0 };
	c::Bool drainTruncated = false;
	Test_assert(t, "drain probe", c::UdpSocket_receiveFrom(
		&b, &drainBuf, &drainSender, &drainTruncated, &t->err
	));

	//With the probe drained nothing is readable: a zero-timeout poll reports nothing and clears the Read flag that
	//the poll above left on the probe's entry, since every poll starts from empty readiness.

	Test_assert(t, "drained poll", c::SocketPoller_poll(&poller, 0, &ready, &t->err));
	Test_assert(t, "drained ready none", ready == 0 && !poller.entries[1].ready);

	//SocketPoller_create under a failing allocator: the entry alloc fails and the poller is left
	//zeroed, so there is nothing allocated and nothing to free.

	const c::Allocator oom = { .ptr = (void *) alloc, .alloc = _failAlloc, .free = _failFree };
	c::SocketPoller oomPoller = { .alloc = NULL };
	err = c::Error_none();
	Test_assert(t, "create oom fails", !c::SocketPoller_create(&oomPoller, 4, &oom, &err));
	Test_assert(t, "create oom kind", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "create oom zeroed", oomPoller.entries == NULL && oomPoller.count == 0);

	//Scratch growth under a failing allocator: the first poll grows the scratch for one entry,
	//then a second entry forces a re-growth, which frees the old scratch and nulls the handle
	//before the failing alloc, so the failed growth leaves no dangling handle for free to
	//double-free.

	c::SocketPoller growPoller = { .alloc = NULL };
	Test_assert(t, "grow poller create", c::SocketPoller_create(&growPoller, 2, alloc, &t->err));

	c::U32 growIndex = 0;
	Test_assert(t, "grow add", c::SocketPoller_add(
		&growPoller, a.handle, c::ESocketEvent_Read, NULL, &growIndex, &t->err
	));

	//A real poll allocates the scratch for that one entry, so the failing poll below runs the
	//free-then-null growth path rather than a first alloc from null.
	Test_assert(t, "grow prime poll", c::SocketPoller_poll(&growPoller, 0, &ready, &t->err));

	Test_assert(t, "grow add second", c::SocketPoller_add(
		&growPoller, b.handle, c::ESocketEvent_Read, NULL, &growIndex, &t->err
	));

	growPoller.alloc = &oom;
	err = c::Error_none();
	Test_assert(t, "grow oom fails", !c::SocketPoller_poll(&growPoller, 0, &ready, &err));
	Test_assert(t, "grow oom kind", err.genericError == c::EGenericError_OutOfMemory);
	Test_assert(t, "grow oom scratch null", growPoller.scratch.ptr == NULL);

	//A mutant that skips the nulling leaves the handle dangling; clearing it before the free
	//keeps the failed row from taking the process down with a second free.
	growPoller.scratch = c::Buffer_createNull();
	growPoller.alloc = alloc;
	c::SocketPoller_free(&growPoller);

	//A registered descriptor that is closed under the poller reports POLLNVAL as the Error flag,
	//not readability, so the entry has to be seen as errored.

	Test_assert(t, "add a for nval", c::SocketPoller_add(
		&poller, a.handle, c::ESocketEvent_Read, NULL, &indexA, &t->err
	));

	c::UdpSocket_close(&a);

	err = c::Error_none();
	Test_assert(t, "nval poll", c::SocketPoller_poll(&poller, 0, &ready, &err));
	Test_assert(t, "nval ready one", ready == 1);
	Test_assert(t, "nval error flag", poller.entries[indexA].ready & c::ESocketEvent_Error);
	Test_assert(t, "nval not read", !(poller.entries[indexA].ready & c::ESocketEvent_Read));

	//Add of an already-closed handle (now 0) is refused.

	Test_assert(t, "add closed handle fails",
		!c::SocketPoller_add(&poller, a.handle, c::ESocketEvent_Read, NULL, &dup, &err)
	);

	c::SocketPoller_free(&poller);
	Test_assert(t, "free zeroes", poller.count == 0 && poller.entries == NULL);
	c::UdpSocket_close(&b);
	c::UdpSocket_close(&cc);
}

//The error contract the header promises, on loopback only: zeroed and closed sockets answer
//invalidState with the outputs left defined, NULL pointer arguments are refused with NullPointer,
//close is idempotent, a busy port is a platform error and not WouldBlock, finishConnect on an
//accepted socket returns at once, a Write-only entry of a connected socket reports Write and not
//Read, and a full send buffer reports WouldBlock after partial sends.

extern "C" void Test_networkContract(c::Test *t) {

	Test_setModule(t, "Network/Contract");

	const c::Allocator *alloc = t->alloc;
	const c::IpAddress loopback = c::IpAddress_v4(127, 0, 0, 1, 0);
	c::Error err = c::Error_none();

	//Zeroed sockets answer invalidState, and every failure path leaves the outputs defined:
	//bytesSent 0, buffer length 0, peerClosed false, address zeroed to the IPv4 any-address. The
	//sentinel values below prove the call, not a pre-existing zero, left the output defined.

	c::TcpSocket zeroedTcp = { .handle = 0 };
	c::TcpListener zeroedListener = { .handle = 0 };
	c::UdpSocket zeroedUdp = { .handle = 0 };

	c::U8 zeroBuf[16];
	c::Buffer zeroRecv = c::Buffer_createRef(zeroBuf, sizeof(zeroBuf));
	c::U64 zeroSent = 999;
	c::Bool zeroPeer = true;

	err = c::Error_none();
	Test_assert(t, "zeroed tcp send refused", !c::TcpSocket_send(&zeroedTcp, &zeroRecv, &zeroSent, &err));
	Test_assert(t, "zeroed tcp send kind", err.genericError == c::EGenericError_InvalidState);
	Test_assert(t, "zeroed tcp send bytes zero", zeroSent == 0);

	err = c::Error_none();
	Test_assert(t, "zeroed tcp receive refused", !c::TcpSocket_receive(&zeroedTcp, &zeroRecv, &zeroPeer, &err));
	Test_assert(t, "zeroed tcp receive kind", err.genericError == c::EGenericError_InvalidState);
	Test_assert(t, "zeroed tcp receive buffer empty", c::Buffer_length(zeroRecv) == 0);
	Test_assert(t, "zeroed tcp receive peer false", !zeroPeer);

	err = c::Error_none();
	Test_assert(t, "zeroed finishConnect refused", !c::TcpSocket_finishConnect(&zeroedTcp, &err));
	Test_assert(t, "zeroed finishConnect kind", err.genericError == c::EGenericError_InvalidState);

	//The address-query rows reset the output first, so the zeroed assertion proves the call wrote
	//the defined any-address rather than leaving the sentinel behind.

	c::IpAddress zeroAddr = c::IpAddress_v4(203, 0, 113, 9, 7);
	err = c::Error_none();
	Test_assert(t, "zeroed tcp localAddress refused", !c::TcpSocket_localAddress(&zeroedTcp, &zeroAddr, &err));
	Test_assert(t, "zeroed tcp localAddress kind", err.genericError == c::EGenericError_InvalidState);
	Test_assert(t, "zeroed tcp localAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	zeroAddr = c::IpAddress_v4(203, 0, 113, 9, 7);
	err = c::Error_none();
	Test_assert(t, "zeroed tcp remoteAddress refused", !c::TcpSocket_remoteAddress(&zeroedTcp, &zeroAddr, &err));
	Test_assert(t, "zeroed tcp remoteAddress kind", err.genericError == c::EGenericError_InvalidState);
	Test_assert(t, "zeroed tcp remoteAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	err = c::Error_none();
	Test_assert(t, "zeroed accept refused", !c::TcpListener_accept(&zeroedListener, &zeroedTcp, &err));
	Test_assert(t, "zeroed accept kind", err.genericError == c::EGenericError_InvalidState);
	Test_assert(t, "zeroed accept socket zeroed", zeroedTcp.handle == 0);

	err = c::Error_none();
	Test_assert(t, "zeroed udp sendTo refused", !c::UdpSocket_sendTo(&zeroedUdp, &zeroRecv, &loopback, &err));
	Test_assert(t, "zeroed udp sendTo kind", err.genericError == c::EGenericError_InvalidState);

	zeroAddr = c::IpAddress_v4(203, 0, 113, 9, 7);
	err = c::Error_none();
	Test_assert(t, "zeroed udp receiveFrom refused", !c::UdpSocket_receiveFrom(
		&zeroedUdp, &zeroRecv, &zeroAddr, &zeroPeer, &err
	));

	Test_assert(t, "zeroed udp receiveFrom kind", err.genericError == c::EGenericError_InvalidState);
	Test_assert(t, "zeroed udp receiveFrom buffer empty", c::Buffer_length(zeroRecv) == 0);
	Test_assert(t, "zeroed udp receiveFrom truncated false", !zeroPeer);
	Test_assert(t, "zeroed udp receiveFrom sender zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	zeroAddr = c::IpAddress_v4(203, 0, 113, 9, 7);
	err = c::Error_none();
	Test_assert(t, "zeroed udp localAddress refused", !c::UdpSocket_localAddress(&zeroedUdp, &zeroAddr, &err));
	Test_assert(t, "zeroed udp localAddress kind", err.genericError == c::EGenericError_InvalidState);
	Test_assert(t, "zeroed udp localAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	//NULL pointer arguments are refused with NullPointer, not a crash. These checks precede the
	//handle check, so a zeroed struct is enough; the send/sendTo data checks come after the handle
	//check and use a live socket below.

	c::TcpListener nullListener = { .handle = 0 };
	c::TcpSocket nullSocket = { .handle = 0 };
	c::UdpSocket nullUdp = { .handle = 0 };
	c::SocketPoller nullPoller = { .alloc = NULL };

	err = c::Error_none();
	Test_assert(t, "listener create NULL bindAddress refused", !c::TcpListener_create(&nullListener, NULL, 8, &err));
	Test_assert(t, "listener create NULL kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "connect NULL address refused", !c::TcpSocket_connect(&nullSocket, NULL, &err));
	Test_assert(t, "connect NULL kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "receive NULL buffer refused", !c::TcpSocket_receive(&zeroedTcp, NULL, &zeroPeer, &err));
	Test_assert(t, "receive NULL buffer kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "receive NULL peerClosed refused", !c::TcpSocket_receive(&zeroedTcp, &zeroRecv, NULL, &err));
	Test_assert(t, "receive NULL peerClosed kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "tcp localAddress NULL refused", !c::TcpSocket_localAddress(&zeroedTcp, NULL, &err));
	Test_assert(t, "tcp localAddress NULL kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "tcp remoteAddress NULL refused", !c::TcpSocket_remoteAddress(&zeroedTcp, NULL, &err));
	Test_assert(t, "tcp remoteAddress NULL kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "listener localAddress NULL refused", !c::TcpListener_localAddress(&zeroedListener, NULL, &err));
	Test_assert(t, "listener localAddress NULL kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "udp create NULL bindAddress refused", !c::UdpSocket_create(&nullUdp, NULL, &err));
	Test_assert(t, "udp create NULL kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "receiveFrom NULL buffer refused", !c::UdpSocket_receiveFrom(&zeroedUdp, NULL, &zeroAddr, &zeroPeer, &err));
	Test_assert(t, "receiveFrom NULL buffer kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "receiveFrom NULL sender refused", !c::UdpSocket_receiveFrom(&zeroedUdp, &zeroRecv, NULL, &zeroPeer, &err));
	Test_assert(t, "receiveFrom NULL sender kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "receiveFrom NULL truncated refused", !c::UdpSocket_receiveFrom(
		&zeroedUdp, &zeroRecv, &zeroAddr, NULL, &err
	));

	Test_assert(t, "receiveFrom NULL truncated kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "udp localAddress NULL refused", !c::UdpSocket_localAddress(&zeroedUdp, NULL, &err));
	Test_assert(t, "udp localAddress NULL kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "poller create NULL alloc refused", !c::SocketPoller_create(&nullPoller, 4, NULL, &err));
	Test_assert(t, "poller create NULL kind", err.genericError == c::EGenericError_NullPointer);

	//A live loopback pair for the rows that need a real connection. Both sockets are non-blocking,
	//so the connect/accept dance polls; loopback usually completes instantly but the path must
	//handle in-progress too.

	c::SocketPoller pairPoller = { .alloc = NULL };
	Test_assert(t, "pair poller create", c::SocketPoller_create(&pairPoller, 4, alloc, &t->err));

	c::TcpListener listener = { .handle = 0 };
	Test_assert(t, "pair listener", c::TcpListener_create(&listener, &loopback, 8, &t->err));

	c::U32 listenerIndex = 0;
	Test_assert(t, "pair poll listener", c::SocketPoller_add(
		&pairPoller, listener.handle, c::ESocketEvent_Read, NULL, &listenerIndex, &t->err
	));

	c::IpAddress bound = { .family = c::EAddressFamily_IPv4, .port = 0 };
	Test_assert(t, "pair listener addr", c::TcpListener_localAddress(&listener, &bound, &t->err));
	Test_assert(t, "pair ephemeral port", bound.port != 0);

	c::TcpSocket client = { .handle = 0 };
	Test_assert(t, "pair connect", c::TcpSocket_connect(&client, &bound, &t->err));

	c::U32 clientIndex = 0;
	Test_assert(t, "pair poll client", c::SocketPoller_add(
		&pairPoller, client.handle, c::ESocketEvent_Read | c::ESocketEvent_Write, NULL, &clientIndex, &t->err
	));

	_finishConnect(t, &client, &pairPoller, clientIndex);

	c::TcpSocket server = { .handle = 0 };
	for(c::I32 attempt = 0; attempt < 100; ++attempt) {

		c::U32 ready = 0;
		Test_assert(t, "pair listener poll", c::SocketPoller_poll(&pairPoller, c::SECOND, &ready, &t->err));
		err = c::Error_none();
		if(c::TcpListener_accept(&listener, &server, &err))
			break;
	}
	Test_assert(t, "pair accepted", server.handle > 0);

	c::UdpSocket datagram = { .handle = 0 };
	Test_assert(t, "pair udp", c::UdpSocket_create(&datagram, &loopback, &t->err));

	//The send/sendTo data checks come after the handle check, so these NULL rows need a live
	//socket; a zeroed one would answer invalidState before it ever saw the NULL pointer.

	err = c::Error_none();
	Test_assert(t, "send NULL data refused", !c::TcpSocket_send(&client, NULL, &zeroSent, &err));
	Test_assert(t, "send NULL data kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "sendTo NULL data refused", !c::UdpSocket_sendTo(&datagram, NULL, &loopback, &err));
	Test_assert(t, "sendTo NULL data kind", err.genericError == c::EGenericError_NullPointer);

	err = c::Error_none();
	Test_assert(t, "sendTo NULL target refused", !c::UdpSocket_sendTo(&datagram, &zeroRecv, NULL, &err));
	Test_assert(t, "sendTo NULL target kind", err.genericError == c::EGenericError_NullPointer);

	//Error_isWouldBlock is false for NULL and for any non-platform error; only the three
	//retry-after-ready errno values on a platform error are true.

	Test_assert(t, "isWouldBlock NULL false", !c::Error_isWouldBlock(NULL));

	err = c::Error_none();
	Test_assert(t, "isWouldBlock none false", !c::Error_isWouldBlock(&err));

	const c::Error oomErr = c::Error_outOfMemory(0, "contract oom");
	Test_assert(t, "isWouldBlock non-platform false", !c::Error_isWouldBlock(&oomErr));

	//Binding a second listener to the first's port is a platform error, not WouldBlock: the first
	//listener is actively listening, so the kernel refuses with EADDRINUSE.

	c::TcpListener busy = { .handle = 0 };
	err = c::Error_none();
	Test_assert(t, "busy port refused", !c::TcpListener_create(&busy, &bound, 8, &err));
	Test_assert(t, "busy port kind", err.genericError == c::EGenericError_PlatformError);
	Test_assert(t, "busy port not would block", !c::Error_isWouldBlock(&err));

	//An accepted socket is already connected, so finishConnect returns true at once instead of
	//waiting for a connection that never was in progress.

	err = c::Error_none();
	Test_assert(t, "accepted finishConnect at once", c::TcpSocket_finishConnect(&server, &err));

	//A Write-only entry of a connected socket reports Write and not Read: the socket is writable
	//but has no incoming data, so only POLLOUT is set. This is the Read-vs-Write separation the
	//review asked for, kept apart from the POLLNVAL row in the Poller module.

	c::SocketPoller woPoller = { .alloc = NULL };
	Test_assert(t, "wo poller create", c::SocketPoller_create(&woPoller, 1, alloc, &t->err));

	c::U32 woIndex = 0;
	Test_assert(t, "wo add", c::SocketPoller_add(
		&woPoller, client.handle, c::ESocketEvent_Write, NULL, &woIndex, &t->err
	));

	c::U32 woReady = 0;
	Test_assert(t, "wo poll", c::SocketPoller_poll(&woPoller, 0, &woReady, &t->err));
	Test_assert(t, "wo ready one", woReady == 1);
	Test_assert(t, "wo write flag", woPoller.entries[woIndex].ready & c::ESocketEvent_Write);
	Test_assert(t, "wo not read", !(woPoller.entries[woIndex].ready & c::ESocketEvent_Read));

	c::SocketPoller_free(&woPoller);

	//Partial send: the server never reads, so the receive window and the send buffer fill until
	//send() can accept nothing more. The fill buffer is larger than the stock TCP send-buffer
	//maximum, so at least one partial send is guaranteed; the byte cap bounds the loop well above
	//the 32 MB receive-buffer maximum, so WouldBlock is reached before the cap can stop it.

	static c::U8 fillData[1 << 23];
	c::Buffer fill = c::Buffer_createRefConst(fillData, sizeof(fillData));
	c::U64 totalSent = 0;
	c::Bool sawPartial = false;
	c::Bool sawWouldBlock = false;
	const c::U64 cap = 48 * (1 << 20);

	for(c::I32 round = 0; round < 256 && !sawWouldBlock && totalSent < cap; ++round) {

		c::U64 sent = 0;
		err = c::Error_none();
		if(c::TcpSocket_send(&client, &fill, &sent, &err)) {
			totalSent += sent;
			if(sent < sizeof(fillData))
				sawPartial = true;
		} else {
			Test_assert(t, "fill would block", c::Error_isWouldBlock(&err));
			sawWouldBlock = true;
		}
	}
	Test_assert(t, "fill saw partial", sawPartial);
	Test_assert(t, "fill saw would block", sawWouldBlock);
	Test_assert(t, "fill under cap", totalSent < cap);

	//Close is idempotent per network.h: closing an open socket, then closing it again, is safe and
	//leaves the handle at zero for every socket type.

	c::TcpListener_close(&listener);
	c::TcpListener_close(&listener);
	Test_assert(t, "listener double close zeroed", listener.handle == 0);

	c::TcpSocket_close(&client);
	c::TcpSocket_close(&client);
	Test_assert(t, "client double close zeroed", client.handle == 0);

	c::TcpSocket_close(&server);
	c::TcpSocket_close(&server);
	Test_assert(t, "server double close zeroed", server.handle == 0);

	c::UdpSocket_close(&datagram);
	c::UdpSocket_close(&datagram);
	Test_assert(t, "datagram double close zeroed", datagram.handle == 0);

	c::SocketPoller_free(&pairPoller);
}
