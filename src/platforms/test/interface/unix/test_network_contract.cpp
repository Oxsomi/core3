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

//platforms/test/interface/unix/test_network_contract.cpp

#include "test_network_loopback.hpp"

#include <errno.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../test_network_address.h"

extern "C" void Test_networkContract(Test *t) {

	Test_setModule(t, "Network/Contract");

	const Allocator *alloc = t->alloc;
	const IpAddress loopback = IpAddress_v4(127, 0, 0, 1, 0);
	Error err = Error_none();

	TcpSocket zeroedTcp = { .handle = 0 };
	TcpListener zeroedListener = { .handle = 0 };
	UdpSocket zeroedUdp = { .handle = 0 };

	U8 zeroBuf[16];
	Buffer zeroRecv = Buffer_createRef(zeroBuf, sizeof(zeroBuf));
	U64 zeroSent = 999;
	U64 zeroReceived = 999;
	Bool zeroPeer = true;

	err = Error_none();
	Test_assert(t, "zeroed tcp send refused",
		!TcpSocket_send(&zeroedTcp, &zeroRecv, &zeroSent, &err) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	Test_assert(t, "zeroed tcp send bytes zero", zeroSent == 0);

	err = Error_none();
	Test_assert(t, "zeroed tcp receive refused",
		!TcpSocket_receive(&zeroedTcp, zeroRecv, &zeroReceived, &zeroPeer, &err) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	Test_assert(t, "zeroed tcp receive received untouched", zeroReceived == 999);
	Test_assert(t, "zeroed tcp receive peer untouched", zeroPeer);

	err = Error_none();
	Test_assert(t, "zeroed finishConnect refused",
		!TcpSocket_finishConnect(&zeroedTcp, &err) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	IpAddress zeroAddr = IpAddress_v4(203, 0, 113, 9, 7);
	err = Error_none();
	Test_assert(t, "zeroed tcp localAddress refused",
		!TcpSocket_localAddress(&zeroedTcp, &zeroAddr, &err) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	Test_assert(t, "zeroed tcp localAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	zeroAddr = IpAddress_v4(203, 0, 113, 9, 7);
	err = Error_none();
	Test_assert(t, "zeroed tcp remoteAddress refused",
		!TcpSocket_remoteAddress(&zeroedTcp, &zeroAddr, &err) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	Test_assert(t, "zeroed tcp remoteAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	err = Error_none();
	Test_assert(t, "zeroed accept refused",
		!TcpListener_accept(&zeroedListener, &zeroedTcp, &err) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	Test_assert(t, "zeroed accept socket zeroed", zeroedTcp.handle == 0);

	err = Error_none();
	Test_assert(t, "zeroed udp sendTo refused",
		!UdpSocket_sendTo(&zeroedUdp, &zeroRecv, &loopback, &err) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	zeroAddr = IpAddress_v4(203, 0, 113, 9, 7);
	err = Error_none();
	Test_assert(t, "zeroed udp receiveFrom refused",
		!UdpSocket_receiveFrom(
			&zeroedUdp, zeroRecv, &zeroReceived, &zeroAddr, &zeroPeer, &err
		) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	Test_assert(t, "zeroed udp receiveFrom received untouched", zeroReceived == 999);
	Test_assert(t, "zeroed udp receiveFrom truncated untouched", zeroPeer);
	Test_assert(t, "zeroed udp receiveFrom sender untouched", zeroAddr.port == 7 && zeroAddr.bytes[0] == 203);

	zeroAddr = IpAddress_v4(203, 0, 113, 9, 7);
	err = Error_none();
	Test_assert(t, "zeroed udp localAddress refused",
		!UdpSocket_localAddress(&zeroedUdp, &zeroAddr, &err) &&
		networkError(err, EGenericError_InvalidState, 0, 0)
	);

	Test_assert(t, "zeroed udp localAddress zeroed", zeroAddr.port == 0 && zeroAddr.bytes[0] == 0);

	TcpListener nullListener = { .handle = 0 };
	TcpSocket nullSocket = { .handle = 0 };
	UdpSocket nullUdp = { .handle = 0 };
	SocketPoller nullPoller = { .alloc = NULL };

	err = Error_none();
	Test_assert(t, "listener create NULL bindAddress refused",
		!TcpListener_create(&nullListener, NULL, 8, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "connect NULL address refused",
		!TcpSocket_connect(&nullSocket, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "receive capacity 0 refused",
		!TcpSocket_receive(
			&zeroedTcp, Buffer_createNull(), &zeroReceived, &zeroPeer, &err
		) &&
		networkError(err, EGenericError_InvalidParameter, 1, 1)
	);

	err = Error_none();
	Test_assert(t, "receive const dst refused",
		!TcpSocket_receive(
			&zeroedTcp, Buffer_createRefConst(zeroBuf, sizeof(zeroBuf)), &zeroReceived, &zeroPeer, &err
		) &&
		networkError(err, EGenericError_InvalidParameter, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "receive NULL peerClosed refused",
		!TcpSocket_receive(&zeroedTcp, zeroRecv, &zeroReceived, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 3, 0)
	);

	err = Error_none();
	Test_assert(t, "tcp localAddress NULL refused",
		!TcpSocket_localAddress(&zeroedTcp, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "tcp remoteAddress NULL refused",
		!TcpSocket_remoteAddress(&zeroedTcp, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "listener localAddress NULL refused",
		!TcpListener_localAddress(&zeroedListener, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "udp create NULL bindAddress refused",
		!UdpSocket_create(&nullUdp, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "receiveFrom capacity 0 refused",
		!UdpSocket_receiveFrom(
			&zeroedUdp, Buffer_createNull(), &zeroReceived, &zeroAddr, &zeroPeer, &err
		) &&
		networkError(err, EGenericError_InvalidParameter, 1, 1)
	);

	err = Error_none();
	Test_assert(t, "receiveFrom const dst refused",
		!UdpSocket_receiveFrom(
			&zeroedUdp, Buffer_createRefConst(zeroBuf, sizeof(zeroBuf)), &zeroReceived, &zeroAddr, &zeroPeer, &err
		) &&
		networkError(err, EGenericError_InvalidParameter, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "receiveFrom NULL sender refused",
		!UdpSocket_receiveFrom(
			&zeroedUdp, zeroRecv, &zeroReceived, NULL, &zeroPeer, &err
		) &&
		networkError(err, EGenericError_NullPointer, 3, 0)
	);

	err = Error_none();
	Test_assert(t, "receiveFrom NULL truncated refused",
		!UdpSocket_receiveFrom(
			&zeroedUdp, zeroRecv, &zeroReceived, &zeroAddr, NULL, &err
		) &&
		networkError(err, EGenericError_NullPointer, 4, 0)
	);

	err = Error_none();
	Test_assert(t, "udp localAddress NULL refused",
		!UdpSocket_localAddress(&zeroedUdp, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "poller create NULL alloc refused",
		!SocketPoller_create(&nullPoller, 4, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 2, 0)
	);

	U32 index = 0;
	err = Error_none();
	Test_assert(t, "poller null output", !SocketPoller_poll(&nullPoller, 0, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 2)
	);

	err = Error_none();
	Test_assert(t, "poller missing", !SocketPoller_poll(NULL, 0, &index, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "accept null socket", !TcpListener_accept(&nullListener, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 1)
	);

	err = Error_none();
	Test_assert(t, "send null output", !TcpSocket_send(&nullSocket, &zeroRecv, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 2)
	);

	err = Error_none();
	Test_assert(t, "receive null output", !TcpSocket_receive(&nullSocket, zeroRecv, NULL, &zeroPeer, &err) &&
		networkError(err, EGenericError_NullPointer, 2)
	);

	err = Error_none();
	Test_assert(t, "receiveFrom null output",
		!UdpSocket_receiveFrom(&nullUdp, zeroRecv, NULL, &zeroAddr, &zeroPeer, &err) &&
		networkError(err, EGenericError_NullPointer, 2)
	);

	err = Error_none();
	Test_assert(t, "TcpListener_create null object",
		!TcpListener_create(NULL, &loopback, 8, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "TcpListener_accept null object",
		!TcpListener_accept(NULL, &nullSocket, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "TcpListener_localAddress null object",
		!TcpListener_localAddress(NULL, &zeroAddr, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "TcpSocket_connect null object",
		!TcpSocket_connect(NULL, &loopback, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "TcpSocket_finishConnect null object",
		!TcpSocket_finishConnect(NULL, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "TcpSocket_send null object",
		!TcpSocket_send(NULL, &zeroRecv, &zeroSent, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "TcpSocket_receive null object",
		!TcpSocket_receive(NULL, zeroRecv, &zeroReceived, &zeroPeer, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "TcpSocket_localAddress null object",
		!TcpSocket_localAddress(NULL, &zeroAddr, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "TcpSocket_remoteAddress null object",
		!TcpSocket_remoteAddress(NULL, &zeroAddr, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "UdpSocket_create null object",
		!UdpSocket_create(NULL, &loopback, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "UdpSocket_sendTo null object",
		!UdpSocket_sendTo(NULL, &zeroRecv, &loopback, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "UdpSocket_receiveFrom null object",
		!UdpSocket_receiveFrom(NULL, zeroRecv, &zeroReceived, &zeroAddr, &zeroPeer, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "UdpSocket_localAddress null object",
		!UdpSocket_localAddress(NULL, &zeroAddr, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "SocketPoller_create null object",
		!SocketPoller_create(NULL, 4, alloc, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "SocketPoller_add null object",
		!SocketPoller_add(NULL, 1, ESocketEvent_Read, NULL, &index, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "SocketPoller_modify null object",
		!SocketPoller_modify(NULL, 0, ESocketEvent_Read, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "SocketPoller_remove null object",
		!SocketPoller_remove(NULL, 0, &err) &&
		networkError(err, EGenericError_NullPointer)
	);

	err = Error_none();
	Test_assert(t, "poller add null index",
		!SocketPoller_add(&nullPoller, 1, ESocketEvent_Read, NULL, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 4)
	);

	err = Error_none();
	Test_assert(t, "poller zero capacity", !SocketPoller_create(&nullPoller, 0, alloc, &err) &&
		networkError(err, EGenericError_InvalidParameter, 1)
	);

	LoopbackPair pair;

	if(!Test_assert(t, "contract pair", pair.open(t, loopback)))
		return;

	TcpListener &listener = *pair.listener.raw();
	TcpSocket &client = *pair.client.raw();
	TcpSocket &server = *pair.server.raw();
	const IpAddress &bound = pair.bound;
	net::Udp datagramOwner;
	UdpSocket &datagram = *datagramOwner.raw();

	if(!Test_assert(t, "pair udp", UdpSocket_create(&datagram, &loopback, &t->err)))
		return;

	err = Error_none();
	Test_assert(t, "send NULL data refused",
		!TcpSocket_send(&client, NULL, &zeroSent, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "sendTo NULL data refused",
		!UdpSocket_sendTo(&datagram, NULL, &loopback, &err) &&
		networkError(err, EGenericError_NullPointer, 1, 0)
	);

	err = Error_none();
	Test_assert(t, "sendTo NULL target refused",
		!UdpSocket_sendTo(&datagram, &zeroRecv, NULL, &err) &&
		networkError(err, EGenericError_NullPointer, 2, 0)
	);

	Test_assert(t, "isWouldBlock NULL false", !Error_isWouldBlock(NULL));

	err = Error_none();
	Test_assert(t, "isWouldBlock none false", !Error_isWouldBlock(&err));

	err = Error_outOfMemory(0, "contract oom");
	Test_assert(t, "isWouldBlock non-platform false", !Error_isWouldBlock(&err));

	net::Listener busyOwner;
	TcpListener &busy = *busyOwner.raw();
	err = Error_none();
	Test_assert(t, "busy port refused",
		!TcpListener_create(&busy, &bound, 8, &err) &&
		networkError(err, EGenericError_PlatformError, 0, 0)
	);

	Test_assert(t, "busy port", err.paramValue0 == EADDRINUSE && !Error_isWouldBlock(&err));

	err = Error_none();
	Test_assert(t, "accepted finishConnect at once", TcpSocket_finishConnect(&server, &err));

	net::Poller woPollerOwner;
	SocketPoller &woPoller = *woPollerOwner.raw();

	if(!Test_assert(t, "wo poller create", SocketPoller_create(&woPoller, 1, alloc, &t->err)))
		return;

	U32 woIndex = 0;

	if(!Test_assert(t, "wo add", SocketPoller_add(
		&woPoller, client.handle, ESocketEvent_Write, NULL, &woIndex, &t->err
	)))
		return;

	U32 woReady = 0;

	if(!Test_assert(t, "wo poll", SocketPoller_poll(&woPoller, 0, &woReady, &t->err)))
		return;

	Test_assert(t, "wo ready one", woReady == 1);
	Test_assert(t, "wo write flag", woPoller.entries[woIndex].ready & ESocketEvent_Write);
	Test_assert(t, "wo not read", !(woPoller.entries[woIndex].ready & ESocketEvent_Read));

	SocketPoller_free(&woPoller);

	U8 bytes[16]{};
	const Buffer dst = Buffer_createRef(bytes, sizeof(bytes));
	U64 received = 999;
	Bool peer = true;
	err = Error_none();
	Test_assert(t, "empty receive", !TcpSocket_receive(&server, dst, &received, &peer, &err) &&
		Error_isWouldBlock(&err) && networkError(err, EGenericError_PlatformError) && received == 999 && peer
	);

	static const C8 *const messages[] = { "retry", "abcd", "efgh" };

	for(U32 i = 0; i < 3; ++i) {
		const Buffer src = Buffer_createRefConst(messages[i], i ? 4 : 6);

		if(!Test_assert(t, messages[i], pair.transfer(t, pair.client, pair.server, src, dst) &&
			Buffer_length(dst) == sizeof(bytes)
		))
			return;
	}

	net::Udp udpSenderOwner;
	UdpSocket &udpSender = *udpSenderOwner.raw();

	if(!Test_assert(t, "udp retry sender", UdpSocket_create(&udpSender, &loopback, &t->err)))
		return;

	IpAddress udpRetryAddr = { .family = EAddressFamily_IPv4, .port = 0 };

	if(!Test_assert(t, "udp retry datagram addr", UdpSocket_localAddress(&datagram, &udpRetryAddr, &t->err)))
		return;

	net::Poller udpRetryPollerOwner;
	SocketPoller &udpRetryPoller = *udpRetryPollerOwner.raw();

	if(!Test_assert(t, "udp retry poller", SocketPoller_create(&udpRetryPoller, 1, alloc, &t->err)))
		return;

	U32 udpRetryIndex = 0;

	if(!Test_assert(t, "udp retry poll add", SocketPoller_add(
		&udpRetryPoller, datagram.handle, ESocketEvent_Read, NULL, &udpRetryIndex, &t->err
	)))
		return;

	U8 udpRetryIn[16];
	Buffer udpRetryDst = Buffer_createRef(udpRetryIn, sizeof(udpRetryIn));
	U64 udpRetryReceived = 999;
	IpAddress udpRetrySender = { .family = EAddressFamily_IPv4, .port = 0 };
	Bool udpRetryTruncated = true;

	err = Error_none();
	Test_assert(t, "udp retry empty blocked",
		!UdpSocket_receiveFrom(&datagram, udpRetryDst, &udpRetryReceived, &udpRetrySender, &udpRetryTruncated, &err)
	);

	Test_assert(t, "udp retry empty would block", Error_isWouldBlock(&err) && networkError(err, EGenericError_PlatformError));

	const C8 udpRetryMsg[] = "udp retry";
	Buffer udpRetryOut = Buffer_createRefConst(udpRetryMsg, sizeof(udpRetryMsg));
	err = Error_none();

	if(!Test_assert(t, "udp retry send", UdpSocket_sendTo(&udpSender, &udpRetryOut, &udpRetryAddr, &err)))
		return;

	U32 count = 0;

	if(!Test_assert(t, "udp retry ready", SocketPoller_poll(&udpRetryPoller, SECOND, &count, &t->err) &&
		count == 1 && (udpRetryPoller.entries[udpRetryIndex].ready & ESocketEvent_Read)
	))
		return;

	err = Error_none();

	if(!Test_assert(t, "udp retry receive",
		UdpSocket_receiveFrom(&datagram, udpRetryDst, &udpRetryReceived, &udpRetrySender, &udpRetryTruncated, &err)
	))
		return;

	Test_assert(t, "udp retry received bytes", udpRetryReceived == sizeof(udpRetryMsg));
	Test_assert(t, "udp retry payload",
		Buffer_eq(
			Buffer_createRef(udpRetryIn, udpRetryReceived),
			Buffer_createRefConst(udpRetryMsg, sizeof(udpRetryMsg))
		)
	);

	UdpSocket_close(&udpSender);
	SocketPoller_free(&udpRetryPoller);

	I32 smallBuf = 4096;

	if(!Test_assert(t, "small buffers",
		!setsockopt((int) client.handle, SOL_SOCKET, SO_SNDBUF, &smallBuf, sizeof(smallBuf)) &&
		!setsockopt((int) server.handle, SOL_SOCKET, SO_RCVBUF, &smallBuf, sizeof(smallBuf))
	))
		return;

	U8 fillData[1024] = {};
	Buffer fill = Buffer_createRefConst(fillData, sizeof(fillData));
	U64 totalSent = 0;
	Bool sawWouldBlock = false;
	Bool sawOtherError = false;

	for(I32 round = 0; round < 4096 && !sawWouldBlock && !sawOtherError; ++round) {

		U64 sent = 0;
		err = Error_none();
		if(TcpSocket_send(&client, &fill, &sent, &err))
			totalSent += sent;
		else if(Error_isWouldBlock(&err))
			sawWouldBlock = true;
		else sawOtherError = true;
	}
	Test_assert(t, "fill no unexpected error", !sawOtherError);
	Test_assert(t, "fill saw would block", sawWouldBlock);
	Test_assert(t, "fill bounded", totalSent < (U64) 4096 * sizeof(fillData));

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
}
