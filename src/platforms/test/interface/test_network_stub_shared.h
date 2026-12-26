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
//Stub-contract rows shared by the platforms whose network implementation refuses every call.

#pragma once

#include "test_network_address.h"

namespace oxc { namespace c {
	#include "types/test/test.h"

	static void Test_networkStubContract(Test *t, const C8 *moduleName) {

		Test_setModule(t, moduleName);

		const Allocator *alloc = t->alloc;

		Error err = Error_none();

		IpAddress address = {};

		Test_assert(t, "wouldblock NULL false", !Error_isWouldBlock(NULL));

		err = Error_invalidParameter(0, 0, "test");
		Test_assert(t, "wouldblock invalid false", !Error_isWouldBlock(&err));

		TcpListener listener = {};
		TcpSocket socket = {};

		err = Error_none();
		Test_assert(t, "listener create unsupported",
			!TcpListener_create(&listener, &address, 8, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "listener create zeroes handle", listener.handle == 0);

		err = Error_none();
		Test_assert(t, "listener accept unsupported",
			!TcpListener_accept(&listener, &socket, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		err = Error_none();
		Test_assert(t, "listener localAddress unsupported",
			!TcpListener_localAddress(&listener, &address, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		TcpListener_close(&listener);
		TcpListener_close(&listener);
		Test_assert(t, "listener close idempotent", listener.handle == 0);

		err = Error_none();
		Test_assert(t, "connect unsupported",
			!TcpSocket_connect(&socket, &address, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "connect zeroes handle", socket.handle == 0 && !socket.connecting);

		err = Error_none();
		Test_assert(t, "finishConnect unsupported",
			!TcpSocket_finishConnect(&socket, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		U64 bytesSent = 12345;
		Bool peerClosed = true;
		Buffer buffer = Buffer_createNull();

		err = Error_none();
		Test_assert(t, "send unsupported",
			!TcpSocket_send(&socket, &buffer, &bytesSent, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "send zeroes bytesSent", bytesSent == 0);

		U64 received = 999;

		err = Error_none();
		Test_assert(t, "receive unsupported",
			!TcpSocket_receive(&socket, buffer, &received, &peerClosed, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "receive preserves received", received == 999);
		Test_assert(t, "receive preserves peerClosed", peerClosed);

		err = Error_none();
		Test_assert(t, "localAddress unsupported",
			!TcpSocket_localAddress(&socket, &address, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		err = Error_none();
		Test_assert(t, "remoteAddress unsupported",
			!TcpSocket_remoteAddress(&socket, &address, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		TcpSocket_close(&socket);
		TcpSocket_close(&socket);
		Test_assert(t, "socket close idempotent", socket.handle == 0);

		UdpSocket udp = {};

		err = Error_none();
		Test_assert(t, "udp create unsupported",
			!UdpSocket_create(&udp, &address, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "udp create zeroes handle", udp.handle == 0);

		err = Error_none();
		Test_assert(t, "sendTo unsupported",
			!UdpSocket_sendTo(&udp, &buffer, &address, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Bool truncated = true;
		const IpAddress initial = IpAddress_v4(9, 9, 9, 9, 9);
		IpAddress sender = initial;
		U64 receivedD = 999;

		err = Error_none();
		Test_assert(t, "receiveFrom unsupported",
			!UdpSocket_receiveFrom(
				&udp, buffer, &receivedD, &sender, &truncated, &err
			) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "receiveFrom preserves received", receivedD == 999);
		Test_assert(t, "receiveFrom preserves truncated", truncated);
		Test_assert(t, "receiveFrom preserves sender", _sameAddress(&sender, &initial));

		err = Error_none();
		Test_assert(t, "udp localAddress unsupported",
			!UdpSocket_localAddress(&udp, &address, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		UdpSocket_close(&udp);
		UdpSocket_close(&udp);
		Test_assert(t, "udp close idempotent", udp.handle == 0);

		SocketPoller poller = {};
		U32 index = 7;
		U32 readyCount = 7;

		err = Error_none();
		Test_assert(t, "poller create unsupported",
			!SocketPoller_create(&poller, 4, alloc, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "poller create stores alloc", poller.alloc == alloc && poller.count == 0 && poller.entries == NULL);

		err = Error_none();
		Test_assert(t, "poller create capacity 0 unsupported",
			!SocketPoller_create(&poller, 0, alloc, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		err = Error_none();
		Test_assert(t, "poller create NULL alloc unsupported",
			!SocketPoller_create(&poller, 4, NULL, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		err = Error_none();
		Test_assert(t, "poller add unsupported",
			!SocketPoller_add(&poller, 1, ESocketEvent_Read, NULL, &index, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "poller add zeroes index", index == 0);

		err = Error_none();
		Test_assert(t, "poller modify unsupported",
			!SocketPoller_modify(&poller, 0, ESocketEvent_Read, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		err = Error_none();
		Test_assert(t, "poller remove unsupported",
			!SocketPoller_remove(&poller, 0, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		err = Error_none();
		Test_assert(t, "poller poll unsupported",
			!SocketPoller_poll(&poller, SECOND, &readyCount, &err) &&
			networkError(err, EGenericError_UnsupportedOperation, 0, 0)
		);

		Test_assert(t, "poller poll zeroes readyCount", readyCount == 0);

		SocketPoller_free(&poller);
		SocketPoller_free(&poller);
		Test_assert(t, "poller free idempotent", poller.alloc == NULL && poller.count == 0);
	}
}}
