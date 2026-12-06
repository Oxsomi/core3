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

//platforms/web/webnetwork.c

//Emscripten emulates sockets over WebSockets: there is no loopback TCP/UDP under node, so every
//call refuses with unsupportedOperation. The contract matches the windows stub
//(src/platforms/windows/wnetwork.c); the real implementation is unix-only
//(src/platforms/unix/unetwork.c).

#include "platforms/network.h"

#define NOT_IMPLEMENTED(fn) Error_unsupportedOperation(0, fn "() is not implemented on web yet")

Bool IpAddress_parse(CharString text, IpAddress *address, Error *e_rr) {

	(void) text;
	Bool s_uccess = true;

	*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	retError(clean, NOT_IMPLEMENTED("IpAddress_parse"));

clean:
	return s_uccess;
}

Bool IpAddress_toString(const IpAddress *address, const Allocator *alloc, CharString *result, Error *e_rr) {

	(void) address;
	(void) alloc;
	Bool s_uccess = true;

	*result = CharString_createNull();
	retError(clean, NOT_IMPLEMENTED("IpAddress_toString"));

clean:
	return s_uccess;
}

Bool Error_isWouldBlock(const Error *err) {

	(void) err;
	return false;
}

Bool TcpListener_create(TcpListener *listener, const IpAddress *bindAddress, U32 backlog, Error *e_rr) {

	(void) bindAddress;
	(void) backlog;
	Bool s_uccess = true;

	*listener = (TcpListener) { .handle = 0 };
	retError(clean, NOT_IMPLEMENTED("TcpListener_create"));

clean:
	return s_uccess;
}

Bool TcpListener_accept(TcpListener *listener, TcpSocket *socket, Error *e_rr) {

	(void) listener;
	Bool s_uccess = true;

	*socket = (TcpSocket) { .handle = 0 };
	retError(clean, NOT_IMPLEMENTED("TcpListener_accept"));

clean:
	return s_uccess;
}

Bool TcpListener_localAddress(const TcpListener *listener, IpAddress *address, Error *e_rr) {

	(void) listener;
	Bool s_uccess = true;

	*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	retError(clean, NOT_IMPLEMENTED("TcpListener_localAddress"));

clean:
	return s_uccess;
}

void TcpListener_close(TcpListener *listener) {

	if(listener)
		listener->handle = 0;
}

Bool TcpSocket_connect(TcpSocket *socket, const IpAddress *address, Error *e_rr) {

	(void) address;
	Bool s_uccess = true;

	*socket = (TcpSocket) { .handle = 0 };
	retError(clean, NOT_IMPLEMENTED("TcpSocket_connect"));

clean:
	return s_uccess;
}

Bool TcpSocket_finishConnect(TcpSocket *socket, Error *e_rr) {

	(void) socket;
	Bool s_uccess = true;

	retError(clean, NOT_IMPLEMENTED("TcpSocket_finishConnect"));

clean:
	return s_uccess;
}

Bool TcpSocket_send(TcpSocket *socket, const Buffer *data, U64 *bytesSent, Error *e_rr) {

	(void) socket;
	(void) data;
	Bool s_uccess = true;

	*bytesSent = 0;
	retError(clean, NOT_IMPLEMENTED("TcpSocket_send"));

clean:
	return s_uccess;
}

Bool TcpSocket_receive(TcpSocket *socket, Buffer *buffer, Bool *peerClosed, Error *e_rr) {

	(void) socket;
	(void) buffer;
	Bool s_uccess = true;

	*peerClosed = false;
	retError(clean, NOT_IMPLEMENTED("TcpSocket_receive"));

clean:
	return s_uccess;
}

Bool TcpSocket_localAddress(const TcpSocket *socket, IpAddress *address, Error *e_rr) {

	(void) socket;
	Bool s_uccess = true;

	*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	retError(clean, NOT_IMPLEMENTED("TcpSocket_localAddress"));

clean:
	return s_uccess;
}

Bool TcpSocket_remoteAddress(const TcpSocket *socket, IpAddress *address, Error *e_rr) {

	(void) socket;
	Bool s_uccess = true;

	*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	retError(clean, NOT_IMPLEMENTED("TcpSocket_remoteAddress"));

clean:
	return s_uccess;
}

void TcpSocket_close(TcpSocket *socket) {

	if(socket)
		*socket = (TcpSocket) { .handle = 0 };
}

Bool UdpSocket_create(UdpSocket *socket, const IpAddress *bindAddress, Error *e_rr) {

	(void) bindAddress;
	Bool s_uccess = true;

	*socket = (UdpSocket) { .handle = 0 };
	retError(clean, NOT_IMPLEMENTED("UdpSocket_create"));

clean:
	return s_uccess;
}

Bool UdpSocket_sendTo(UdpSocket *socket, const Buffer *data, const IpAddress *target, Error *e_rr) {

	(void) socket;
	(void) data;
	(void) target;
	Bool s_uccess = true;

	retError(clean, NOT_IMPLEMENTED("UdpSocket_sendTo"));

clean:
	return s_uccess;
}

Bool UdpSocket_receiveFrom(
	UdpSocket *socket, Buffer *buffer, IpAddress *sender, Bool *truncated, Error *e_rr
) {

	(void) socket;
	(void) buffer;
	Bool s_uccess = true;

	*truncated = false;
	*sender = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	retError(clean, NOT_IMPLEMENTED("UdpSocket_receiveFrom"));

clean:
	return s_uccess;
}

Bool UdpSocket_localAddress(const UdpSocket *socket, IpAddress *address, Error *e_rr) {

	(void) socket;
	Bool s_uccess = true;

	*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	retError(clean, NOT_IMPLEMENTED("UdpSocket_localAddress"));

clean:
	return s_uccess;
}

void UdpSocket_close(UdpSocket *socket) {

	if(socket)
		socket->handle = 0;
}

Bool SocketPoller_create(SocketPoller *poller, U32 capacity, const Allocator *alloc, Error *e_rr) {

	(void) capacity;
	Bool s_uccess = true;

	*poller = (SocketPoller) { .alloc = alloc };
	retError(clean, NOT_IMPLEMENTED("SocketPoller_create"));

clean:
	return s_uccess;
}

void SocketPoller_free(SocketPoller *poller) {

	if(poller)
		*poller = (SocketPoller) { .alloc = NULL };
}

Bool SocketPoller_add(
	SocketPoller *poller, I64 handle, U32 requested, void *userData, U32 *index, Error *e_rr
) {

	(void) poller;
	(void) handle;
	(void) requested;
	(void) userData;
	Bool s_uccess = true;

	*index = 0;
	retError(clean, NOT_IMPLEMENTED("SocketPoller_add"));

clean:
	return s_uccess;
}

Bool SocketPoller_modify(SocketPoller *poller, U32 index, U32 requested, Error *e_rr) {

	(void) poller;
	(void) index;
	(void) requested;
	Bool s_uccess = true;

	retError(clean, NOT_IMPLEMENTED("SocketPoller_modify"));

clean:
	return s_uccess;
}

Bool SocketPoller_remove(SocketPoller *poller, U32 index, Error *e_rr) {

	(void) poller;
	(void) index;
	Bool s_uccess = true;

	retError(clean, NOT_IMPLEMENTED("SocketPoller_remove"));

clean:
	return s_uccess;
}

Bool SocketPoller_poll(SocketPoller *poller, Ns timeout, U32 *readyCount, Error *e_rr) {

	(void) poller;
	(void) timeout;
	Bool s_uccess = true;

	*readyCount = 0;
	retError(clean, NOT_IMPLEMENTED("SocketPoller_poll"));

clean:
	return s_uccess;
}
