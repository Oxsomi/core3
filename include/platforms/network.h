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

//platforms/network.h

#pragma once
#include "types/base/types.h"
#include "types/base/error.h"
#include "types/base/time.h"
#include "types/container/string.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Non-blocking sockets and a poll loop; the shape is the same on every platform, the implementation
//lives in src/platforms/unix/unetwork.c (windows: wnetwork.c). Every socket this API hands out is
//non-blocking from the moment it exists, so a call that cannot complete now says so
//(Error_isWouldBlock) instead of parking the thread; readiness comes from SocketPoller_poll.

typedef enum EAddressFamily {
	EAddressFamily_IPv4,
	EAddressFamily_IPv6
} EAddressFamily;

//A numeric endpoint, host byte order throughout, no allocation.
//For IPv4 only the first 4 bytes are used and scopeId stays 0.

typedef struct IpAddress {

	U8 bytes[16];
	EAddressFamily family;
	U16 port;
	U32 scopeId;    //IPv6 zone index for link-local addresses, 0 for everything else

} IpAddress;

static inline IpAddress IpAddress_v4(U8 a, U8 b, U8 c, U8 d, U16 port) {

	IpAddress address = { .bytes = { a, b, c, d }, .family = EAddressFamily_IPv4, .port = port };
	return address;
}

//Parse a numeric endpoint: "1.2.3.4:80" or "[fe80::1%2]:8080". Only numeric forms; no name
//resolution anywhere in this API (a resolver that can block is a different, visible decision).
//On failure *address is untouched, so a kept previous value stays a valid address.

Bool IpAddress_parse(CharString text, IpAddress *address, Error *e_rr);

//The reverse: "1.2.3.4:80" and "[fe80::1%2]:8080"; allocates through alloc.

Bool IpAddress_toString(const IpAddress *address, const Allocator *alloc, CharString *result, Error *e_rr);

//Sockets are plain structs holding the OS handle; they own it until closed, and closing is
//idempotent (a zeroed struct closes nothing). No socket may be used from two threads at once.

typedef struct TcpListener {
	I64 handle;
} TcpListener;

typedef struct TcpSocket {
	I64 handle;
	Bool connecting;    //non-blocking connect not confirmed yet; see TcpSocket_finishConnect
} TcpSocket;

typedef struct UdpSocket {
	I64 handle;
} UdpSocket;

//Bind and listen in one step. Port 0 picks an ephemeral port; read it back with
//TcpListener_localAddress. The backlog is capped to the platform's maximum.

Bool TcpListener_create(TcpListener *listener, const IpAddress *bindAddress, U32 backlog, Error *e_rr);

//The bound address with the real port, which matters when bind used port 0.

Bool TcpListener_localAddress(const TcpListener *listener, IpAddress *address, Error *e_rr);

//The next connection, or a WouldBlock error when none is pending. The accepted socket is
//non-blocking and already connected.

Bool TcpListener_accept(TcpListener *listener, TcpSocket *socket, Error *e_rr);

void TcpListener_close(TcpListener *listener);

//Start a connection without waiting: true means connected or in progress (confirm after the
//socket turns writable with TcpSocket_finishConnect), false is a definite failure.

Bool TcpSocket_connect(TcpSocket *socket, const IpAddress *address, Error *e_rr);

//After a connect and a writable poll: true once the handshake completed, WouldBlock while it is
//still running, a real error if it failed. Returns true immediately for an accepted socket.

Bool TcpSocket_finishConnect(TcpSocket *socket, Error *e_rr);

//Send as much of data as the buffers take: true with *bytesSent possibly below the request
//(drain the rest after the next writable poll), WouldBlock only when nothing went out at all.

Bool TcpSocket_send(TcpSocket *socket, const Buffer *data, U64 *bytesSent, Error *e_rr);

//Read into *buffer, which carries its capacity in; *buffer is resized to what arrived.
//true with zero bytes and *peerClosed set is the orderly close of the far end.

Bool TcpSocket_receive(TcpSocket *socket, Buffer *buffer, Bool *peerClosed, Error *e_rr);

Bool TcpSocket_localAddress(const TcpSocket *socket, IpAddress *address, Error *e_rr);
Bool TcpSocket_remoteAddress(const TcpSocket *socket, IpAddress *address, Error *e_rr);

void TcpSocket_close(TcpSocket *socket);

//Bind a datagram socket; port 0 picks an ephemeral port, read it back with
//UdpSocket_localAddress. bindAddress's family picks IPv4 or IPv6.

Bool UdpSocket_create(UdpSocket *socket, const IpAddress *bindAddress, Error *e_rr);

//One whole datagram out, or a WouldBlock error when the buffer queue is full.

Bool UdpSocket_sendTo(UdpSocket *socket, const Buffer *data, const IpAddress *target, Error *e_rr);

//One whole datagram in; *buffer carries capacity in and is resized to the datagram, sender gets
//the origin. A datagram larger than the capacity is truncated by the platform and reported:
//*truncated is set and the rest is dropped.

Bool UdpSocket_receiveFrom(
	UdpSocket *socket, Buffer *buffer, IpAddress *sender, Bool *truncated, Error *e_rr
);

Bool UdpSocket_localAddress(const UdpSocket *socket, IpAddress *address, Error *e_rr);

void UdpSocket_close(UdpSocket *socket);

//Which direction a socket is wanted in.

typedef enum ESocketEvents {
	ESocketEvent_Read  = 1 << 0,
	ESocketEvent_Write = 1 << 1,
	ESocketEvent_Error = 1 << 2    //reported by poll on POLLERR/POLLNVAL, never requested
} ESocketEvents;

//A fixed-capacity set of sockets to wait on. Entries are addressed by the index add returns;
//entries survive poll, so a handler can be found by walking the ready entries.

typedef struct SocketPollEntry {
	I64 handle;
	U32 requested;    //ESocketEvents mask
	U32 ready;        //ESocketEvents mask after poll
	void *userData;
} SocketPollEntry;

typedef struct SocketPoller {
	Buffer entriesBuffer;    //the allocation entries points into
	Buffer scratch;          //the pollfd array poll() works from, kept to avoid per-call allocation
	SocketPollEntry *entries;
	U32 count;
	U32 capacity;
	const Allocator *alloc;
} SocketPoller;

Bool SocketPoller_create(SocketPoller *poller, U32 capacity, const Allocator *alloc, Error *e_rr);
void SocketPoller_free(SocketPoller *poller);

Bool SocketPoller_add(
	SocketPoller *poller, I64 handle, U32 requested, void *userData, U32 *index, Error *e_rr
);

//Only the requested mask changes; the handle and userData stay.

Bool SocketPoller_modify(SocketPoller *poller, U32 index, U32 requested, Error *e_rr);

//Removes the entry and renumbers the one that moved into its place (swap removal); the poller
//stays a dense array, so callers must not keep stale indices.

Bool SocketPoller_remove(SocketPoller *poller, U32 index, Error *e_rr);

//Wait up to timeout for any entry to become ready; *readyCount answers how many did (0 is the
//timeout, not an error). timeout is Ns relative, 0 checks without waiting and U64_MAX blocks
//until something is ready. A signal interrupting the wait is reported as WouldBlock so a loop
//can re-check its exit flag.

Bool SocketPoller_poll(SocketPoller *poller, Ns timeout, U32 *readyCount, Error *e_rr);

//True when err is the "not now" outcome of a non-blocking call (or a poll cut short by a
//signal), so the caller can distinguish it from a failure without knowing platform error numbers.

Bool Error_isWouldBlock(const Error *err);

#ifdef __cplusplus
	}
#endif
