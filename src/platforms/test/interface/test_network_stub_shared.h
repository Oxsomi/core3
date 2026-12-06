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

//platforms/test/interface/test_network_stub_shared.h
//
//The stub-contract rows shared by the platforms whose network implementation refuses every call:
//windows (wnetwork.c) and web (webnetwork.c). Each platform's TU defines Test_networkAll and
//calls Test_networkStubContract with its own module name, so the rows live in one place and
//every bundle holds exactly one Test_networkAll.
//
//The stubs dereference their pointer arguments without checking them, so no row here passes NULL.

#pragma once

#include "platforms/network.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"

	//Every entry point answers Error_unsupportedOperation and never a would-block a caller could
	//retry, Error_isWouldBlock is false for everything including NULL, the close and free functions
	//are idempotent, and the out params are zeroed before the failure.
	//The SocketPoller_create rows also pin the one place a stub differs from the unix
	//implementation: it does not refuse capacity 0 or a NULL allocator, those arguments just reach
	//the unsupported answer.

	static void Test_networkStubContract(c::Test *t, const C8 *moduleName) {

		Test_setModule(t, moduleName);

		const c::Allocator *alloc = t->alloc;

		//Expected failures use a local Error: an assert fails if t->err carries anything.
		c::Error err = c::Error_none();

		//The address API refuses, and the refusal is unsupported, not a would-block the caller
		//could retry by polling.
		c::IpAddress address = {};
		c::CharString text = c::CharString_createNull();

		Test_assert(t, "parse unsupported", !c::IpAddress_parse(
			c::CharString_createRefCStrConst("127.0.0.1:80"), &address, &err
		));

		Test_assert(t, "parse unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "parse not wouldblock", !c::Error_isWouldBlock(&err));

		err = c::Error_none();
		Test_assert(t, "toString unsupported", !c::IpAddress_toString(&address, alloc, &text, &err));
		Test_assert(t, "toString unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		//Error_isWouldBlock is false for a NULL error, a plain parameter error and the unsupported
		//error itself: nothing the stub produces is a retryable would-block.
		Test_assert(t, "wouldblock NULL false", !c::Error_isWouldBlock(NULL));

		err = c::Error_invalidParameter(0, 0, "test");
		Test_assert(t, "wouldblock invalid false", !c::Error_isWouldBlock(&err));

		//The listener family: every call refuses, the handle stays zero and closing is idempotent.
		c::TcpListener listener = {};
		c::TcpSocket socket = {};

		err = c::Error_none();
		Test_assert(t, "listener create unsupported", !c::TcpListener_create(&listener, &address, 8, &err));
		Test_assert(t, "listener create unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "listener create zeroes handle", listener.handle == 0);

		err = c::Error_none();
		Test_assert(t, "listener accept unsupported", !c::TcpListener_accept(&listener, &socket, &err));
		Test_assert(t, "listener accept unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		err = c::Error_none();
		Test_assert(t, "listener localAddress unsupported", !c::TcpListener_localAddress(&listener, &address, &err));
		Test_assert(t, "listener localAddress unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		c::TcpListener_close(&listener);
		c::TcpListener_close(&listener);
		Test_assert(t, "listener close idempotent", listener.handle == 0);

		//The TCP socket family: connect refuses, finishConnect refuses on the zeroed socket, send
		//zeroes bytesSent and receive zeroes peerClosed before failing, and closing is idempotent.
		err = c::Error_none();
		Test_assert(t, "connect unsupported", !c::TcpSocket_connect(&socket, &address, &err));
		Test_assert(t, "connect unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "connect zeroes handle", socket.handle == 0 && !socket.connecting);

		err = c::Error_none();
		Test_assert(t, "finishConnect unsupported", !c::TcpSocket_finishConnect(&socket, &err));
		Test_assert(t, "finishConnect unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		c::U64 bytesSent = 12345;
		c::Bool peerClosed = true;
		c::Buffer buffer = c::Buffer_createNull();

		err = c::Error_none();
		Test_assert(t, "send unsupported", !c::TcpSocket_send(&socket, &buffer, &bytesSent, &err));
		Test_assert(t, "send unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "send zeroes bytesSent", bytesSent == 0);

		err = c::Error_none();
		Test_assert(t, "receive unsupported", !c::TcpSocket_receive(&socket, &buffer, &peerClosed, &err));
		Test_assert(t, "receive unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "receive zeroes peerClosed", !peerClosed);

		err = c::Error_none();
		Test_assert(t, "localAddress unsupported", !c::TcpSocket_localAddress(&socket, &address, &err));
		Test_assert(t, "localAddress unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		err = c::Error_none();
		Test_assert(t, "remoteAddress unsupported", !c::TcpSocket_remoteAddress(&socket, &address, &err));
		Test_assert(t, "remoteAddress unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		c::TcpSocket_close(&socket);
		c::TcpSocket_close(&socket);
		Test_assert(t, "socket close idempotent", socket.handle == 0);

		//The UDP family: create refuses with a zeroed handle, sendTo refuses, receiveFrom zeroes
		//truncated and the sender before failing, and closing is idempotent.
		c::UdpSocket udp = {};

		err = c::Error_none();
		Test_assert(t, "udp create unsupported", !c::UdpSocket_create(&udp, &address, &err));
		Test_assert(t, "udp create unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "udp create zeroes handle", udp.handle == 0);

		err = c::Error_none();
		Test_assert(t, "sendTo unsupported", !c::UdpSocket_sendTo(&udp, &buffer, &address, &err));
		Test_assert(t, "sendTo unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		c::Bool truncated = true;
		c::IpAddress sender = c::IpAddress_v4(9, 9, 9, 9, 9);

		err = c::Error_none();
		Test_assert(t, "receiveFrom unsupported", !c::UdpSocket_receiveFrom(&udp, &buffer, &sender, &truncated, &err));
		Test_assert(t, "receiveFrom unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "receiveFrom zeroes truncated", !truncated);
		Test_assert(t, "receiveFrom zeroes sender", sender.family == c::EAddressFamily_IPv4 && sender.port == 0);

		err = c::Error_none();
		Test_assert(t, "udp localAddress unsupported", !c::UdpSocket_localAddress(&udp, &address, &err));
		Test_assert(t, "udp localAddress unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		c::UdpSocket_close(&udp);
		c::UdpSocket_close(&udp);
		Test_assert(t, "udp close idempotent", udp.handle == 0);

		//The poller family: create refuses (with the alloc stored), add, modify, remove and poll all
		//refuse with their out params zeroed, and free is idempotent.
		c::SocketPoller poller = {};
		c::U32 index = 7;
		c::U32 readyCount = 7;

		err = c::Error_none();
		Test_assert(t, "poller create unsupported", !c::SocketPoller_create(&poller, 4, alloc, &err));
		Test_assert(t, "poller create unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "poller create stores alloc", poller.alloc == alloc && poller.count == 0 && poller.entries == NULL);

		//The pinned difference from the unix implementation: capacity 0 and a NULL allocator are not
		//refused here, they just reach the unsupported answer instead of an invalid-parameter one.
		err = c::Error_none();
		Test_assert(t, "poller create capacity 0 unsupported", !c::SocketPoller_create(&poller, 0, alloc, &err));
		Test_assert(t, "poller create capacity 0 not invalid", err.genericError == c::EGenericError_UnsupportedOperation);

		err = c::Error_none();
		Test_assert(t, "poller create NULL alloc unsupported", !c::SocketPoller_create(&poller, 4, NULL, &err));
		Test_assert(t, "poller create NULL alloc not null", err.genericError == c::EGenericError_UnsupportedOperation);

		err = c::Error_none();
		Test_assert(t, "poller add unsupported", !c::SocketPoller_add(&poller, 1, c::ESocketEvent_Read, NULL, &index, &err));
		Test_assert(t, "poller add unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "poller add zeroes index", index == 0);

		err = c::Error_none();
		Test_assert(t, "poller modify unsupported", !c::SocketPoller_modify(&poller, 0, c::ESocketEvent_Read, &err));
		Test_assert(t, "poller modify unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		err = c::Error_none();
		Test_assert(t, "poller remove unsupported", !c::SocketPoller_remove(&poller, 0, &err));
		Test_assert(t, "poller remove unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);

		err = c::Error_none();
		Test_assert(t, "poller poll unsupported", !c::SocketPoller_poll(&poller, c::SECOND, &readyCount, &err));
		Test_assert(t, "poller poll unsupported kind", err.genericError == c::EGenericError_UnsupportedOperation);
		Test_assert(t, "poller poll zeroes readyCount", readyCount == 0);

		c::SocketPoller_free(&poller);
		c::SocketPoller_free(&poller);
		Test_assert(t, "poller free idempotent", poller.alloc == NULL && poller.count == 0);
	}
}}
