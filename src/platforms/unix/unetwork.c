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

//platforms/unix/unetwork.c

#include "platforms/network.h"
#include "types/base/allocator.h"
#include "types/base/constants.h"
#include "types/base/string_read.h"

#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <limits.h>
#include <sys/uio.h>

//SO_NOSIGPIPE covers the BSDs and macOS; Linux uses MSG_NOSIGNAL at the send sites instead and
//has no such option, where the fallback defines it as 0 and _configureSocket skips the call
//instead of issuing a setsockopt that is known to fail.
#ifndef SO_NOSIGPIPE
	#define SO_NOSIGPIPE 0
#endif
#ifndef MSG_NOSIGNAL
	#define MSG_NOSIGNAL 0
#endif

//The largest numeric endpoint text: IPv6 full form, zone, brackets, port.
#define MAX_ADDRESS_TEXT 64

static Bool _setNonBlocking(I64 fd, Error *e_rr) {

	Bool s_uccess = true;

	const int flags = fcntl((int) fd, F_GETFL, 0);

	if(flags < 0)
		retError(clean, Error_platformError(0, errno, "_setNonBlocking() F_GETFL failed"));
	if(fcntl((int) fd, F_SETFL, flags | O_NONBLOCK) < 0)
		retError(clean, Error_platformError(0, errno, "_setNonBlocking() F_SETFL failed"));

	return true;

clean:
	return s_uccess;
}

//Every socket leaves creation non-blocking and close-on-exec; the loop owns the thread, not the kernel.
static Bool _configureSocket(I64 fd, Error *e_rr) {

	//SO_NOSIGPIPE is the fallback 0 where the platform lacks it (Linux): a setsockopt with
	//option 0 always fails, so the call is skipped rather than issued as a known-failing syscall.
#if SO_NOSIGPIPE != 0
	const int enable = 1;
	(void) setsockopt((int) fd, SOL_SOCKET, SO_NOSIGPIPE, &enable, sizeof(enable));
#endif
	fcntl((int) fd, F_SETFD, FD_CLOEXEC);

	return _setNonBlocking(fd, e_rr);
}

static sa_family_t _familyOf(const IpAddress *address) {
	return address->family == EAddressFamily_IPv6 ? AF_INET6 : AF_INET;
}

//Fills a caller-owned storage with the sockaddr for address and answers its length; NULL on an
//invalid family so callers fail before touching the kernel.
static struct sockaddr *_toSockaddr(const IpAddress *address, struct sockaddr_storage *storage, socklen_t *length) {

	if(address->family == EAddressFamily_IPv4) {

		struct sockaddr_in *v4 = (struct sockaddr_in *) storage;
		*v4 = (struct sockaddr_in) { .sin_family = AF_INET, .sin_port = htons(address->port) };
		for(U64 i = 0; i < 4; ++i)
			((U8 *) &v4->sin_addr.s_addr)[i] = address->bytes[i];
		*length = sizeof(struct sockaddr_in);
		return (struct sockaddr *) v4;
	}
	else if(address->family == EAddressFamily_IPv6) {

		struct sockaddr_in6 *v6 = (struct sockaddr_in6 *) storage;
		*v6 = (struct sockaddr_in6) {
			.sin6_family = AF_INET6, .sin6_port = htons(address->port), .sin6_scope_id = address->scopeId
		};
		for(U64 i = 0; i < 16; ++i)
			v6->sin6_addr.s6_addr[i] = address->bytes[i];
		*length = sizeof(struct sockaddr_in6);
		return (struct sockaddr *) v6;
	}

	return NULL;
}

static Bool _fromSockaddr(const struct sockaddr *sockaddr, socklen_t length, IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	if(!sockaddr || (length != sizeof(struct sockaddr_in) && length != sizeof(struct sockaddr_in6)))
		retError(clean, Error_platformError(0, 0, "_fromSockaddr() unexpected sockaddr size or NULL"));

	if(sockaddr->sa_family == AF_INET) {

		const struct sockaddr_in *v4 = (const struct sockaddr_in *) sockaddr;
		*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = ntohs(v4->sin_port) };
		for(U64 i = 0; i < 4; ++i)
			address->bytes[i] = ((const U8 *) &v4->sin_addr.s_addr)[i];
	}
	else if(sockaddr->sa_family == AF_INET6) {

		const struct sockaddr_in6 *v6 = (const struct sockaddr_in6 *) sockaddr;
		*address = (IpAddress) {
			.family = EAddressFamily_IPv6, .port = ntohs(v6->sin6_port), .scopeId = v6->sin6_scope_id
		};
		for(U64 i = 0; i < 16; ++i)
			address->bytes[i] = v6->sin6_addr.s6_addr[i];
	}
	else
		retError(clean, Error_platformError(0, sockaddr->sa_family, "_fromSockaddr() unsupported family"));

	return true;

clean:
	*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	return s_uccess;
}

//The last colon separates the port; brackets make the IPv6 form unambiguous.
static Bool _splitHostPort(CharString text, CharString *host, CharString *port, Error *e_rr) {

	Bool s_uccess = true;

	if(CharString_isEmpty(text))
		retError(clean, Error_invalidParameter(0, 0, "_splitHostPort() empty address text"));

	I64 last = -1;

	for(I64 i = (I64) CharString_length(text) - 1; i >= 0; --i) {
		if(CharString_getAt(text, (U64) i) == ':') {
			last = i;
			break;
		}
	}

	if(last <= 0 || (U64) last + 1 >= CharString_length(text))
		retError(clean, Error_invalidParameter(0, 0, "_splitHostPort() missing or empty port"));

	*host = CharString_createRefAutoConst(text.ptr, (U64) last);
	*port = CharString_createRefAutoConst(text.ptr + (U64) last + 1, CharString_length(text) - (U64) last - 1);

	return true;

clean:
	return s_uccess;
}

Bool IpAddress_parse(CharString text, IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	if(!address)
		retError(clean, Error_nullPointer(0, "IpAddress_parse()::address NULL"));

	CharString host = CharString_createNull();

	CharString port = CharString_createNull();

	gotoIfError3(clean, _splitHostPort(text, &host, &port, e_rr));

	U64 portValue = 0;

	if(!CharString_parseDec(port, &portValue) || portValue > 65535)
		retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() port out of range or not numeric"));

	//The result is built locally and written to *address only on success: a failed parse leaves
	//the caller's address untouched, so a kept previous value stays a valid address (network.h).
	IpAddress parsed = { .family = EAddressFamily_IPv4, .port = (U16) portValue };

	Bool bracketed = CharString_getAt(host, 0) == '[';

	if(bracketed) {

		if(CharString_getAt(host, CharString_length(host) - 1) != ']')
			retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() unterminated IPv6 bracket"));
		host = CharString_createRefAutoConst(host.ptr + 1, CharString_length(host) - 2);
	}

	//A zone (fe80::1%eth0) is not supported; only numeric scope ids, and only after stripping brackets.
	CharString zone = CharString_createNull();

	U64 percent = 0;

	for(U64 i = 0; i < CharString_length(host); ++i) {
		if(CharString_getAt(host, i) == '%') {
			zone = CharString_createRefAutoConst(host.ptr + i + 1, CharString_length(host) - i - 1);
			host = CharString_createRefAutoConst(host.ptr, i);
			percent = 1;
			break;
		}
	}

	//inet_pton wants a NUL terminated string and host is a length-carrying slice of the input.
	char hostText[MAX_ADDRESS_TEXT];

	if(CharString_length(host) >= MAX_ADDRESS_TEXT)
		retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() address text too long"));

	for(U64 i = 0; i < CharString_length(host); ++i)
		hostText[i] = (char) CharString_getAt(host, i);
	hostText[CharString_length(host)] = '\0';

	struct in6_addr v6;
	struct in_addr v4;

	if(inet_pton(AF_INET6, hostText, &v6) == 1) {

		if(!bracketed)
			retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() IPv6 with a port needs brackets"));

		parsed.family = EAddressFamily_IPv6;
		for(U64 i = 0; i < 16; ++i)
			parsed.bytes[i] = v6.s6_addr[i];

		if(percent) {

			U64 scope = 0;

			if(CharString_isEmpty(zone) || !CharString_parseDec(zone, &scope) || scope > 0xFFFFFFFF)
				retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() zone is not a numeric scope id"));
			parsed.scopeId = (U32) scope;
		}
	}
	else if(inet_pton(AF_INET, hostText, &v4) == 1) {

		if(bracketed || percent)
			retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() IPv4 cannot be bracketed or zoned"));

		for(U64 i = 0; i < 4; ++i)
			parsed.bytes[i] = ((const U8 *) &v4.s_addr)[i];
	}
	else
		retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() not a numeric IPv4 or IPv6 address"));

	*address = parsed;
	return true;

clean:
	return s_uccess;
}

Bool IpAddress_toString(const IpAddress *address, const Allocator *alloc, CharString *result, Error *e_rr) {

	Bool s_uccess = true;

	*result = CharString_createNull();
	CharString portText = CharString_createNull();
	CharString scopeText = CharString_createNull();

	gotoIfError3(clean, CharString_create('\0', 0, alloc, result, e_rr));

	char text[MAX_ADDRESS_TEXT];
	const char *numeric = NULL;

	if(address->family == EAddressFamily_IPv4) {

		struct in_addr v4;

		for(U64 i = 0; i < 4; ++i)
			((U8 *) &v4.s_addr)[i] = address->bytes[i];
		numeric = inet_ntop(AF_INET, &v4, text, (socklen_t) sizeof(text));
	}
	else if(address->family == EAddressFamily_IPv6) {

		struct in6_addr v6;

		for(U64 i = 0; i < 16; ++i)
			v6.s6_addr[i] = address->bytes[i];
		numeric = inet_ntop(AF_INET6, &v6, text, (socklen_t) sizeof(text));
	}

	if(!numeric)
		retError(clean, Error_platformError(0, errno, "IpAddress_toString() inet_ntop failed"));

	CharString numericText = CharString_createRefCStrConst(numeric);

	const CharStringCreateNumber portNumber = { .v = address->port, .allocator = alloc, .result = &portText };
	gotoIfError3(clean, CharString_createDec(&portNumber, e_rr));

	if(address->family == EAddressFamily_IPv6) {

		gotoIfError3(clean, CharString_append(result, '[', alloc, e_rr));
		gotoIfError3(clean, CharString_appendString(result, &numericText, alloc, e_rr));

		//inet_ntop leaves the scope out; parse accepts %<scopeId>, so print it back.
		if(address->scopeId) {

			const CharStringCreateNumber scopeNumber = { .v = address->scopeId, .allocator = alloc, .result = &scopeText };

			gotoIfError3(clean, CharString_append(result, '%', alloc, e_rr));
			gotoIfError3(clean, CharString_createDec(&scopeNumber, e_rr));
			gotoIfError3(clean, CharString_appendString(result, &scopeText, alloc, e_rr));
		}

		gotoIfError3(clean, CharString_append(result, ']', alloc, e_rr));
	}
	else
		gotoIfError3(clean, CharString_appendString(result, &numericText, alloc, e_rr));

	gotoIfError3(clean, CharString_append(result, ':', alloc, e_rr));
	gotoIfError3(clean, CharString_appendString(result, &portText, alloc, e_rr));

	CharString_free(&portText, alloc);
	CharString_free(&scopeText, alloc);
	return true;

clean:
	CharString_free(result, alloc);
	CharString_free(&portText, alloc);
	CharString_free(&scopeText, alloc);
	return s_uccess;
}

Bool Error_isWouldBlock(const Error *err) {

	//EINPROGRESS is the connect-shaped "not yet": same retry-after-ready contract as EAGAIN.
	return err && err->genericError == EGenericError_PlatformError &&
		(err->paramValue0 == (U64) EAGAIN || err->paramValue0 == (U64) EWOULDBLOCK ||
			err->paramValue0 == (U64) EINPROGRESS);
}

//The API reads handle 0 as "closed", so a socket must never land on 0. With stdin closed the
//kernel hands out 0 first; dup moves such a descriptor to the lowest free slot, which is 1 or 2
//when those are closed too. The result is non-zero either way, so the "0 means closed" invariant holds.
static I64 _moveUpLowFd(I64 fd) {

	if(fd >= 0 && fd <= 2) {

		const I64 moved = dup((int) fd);
		close((int) fd);

		return moved;
	}

	return fd;
}

//Shared open path for stream and datagram sockets: create, mark close-on-exec, make non-blocking.
static Bool _openSocket(I64 *fd, sa_family_t family, int type, Error *e_rr) {

	Bool s_uccess = true;

	const I64 raw = socket(family, type, 0);
	const I64 opened = _moveUpLowFd(raw);

	if(opened < 0)
		retError(clean, Error_platformError(0, errno, "_openSocket() socket() failed"));

	if(!_configureSocket(opened, e_rr))
		gotoIfError3(clean, false);

	*fd = opened;
	return true;

clean:
	if(opened >= 0)
		close((int) opened);
	*fd = 0;
	return s_uccess;
}

Bool TcpListener_create(TcpListener *listener, const IpAddress *bindAddress, U32 backlog, Error *e_rr) {

	Bool s_uccess = true;

	I64 fd = 0;

	*listener = (TcpListener) { .handle = 0 };
	if(!bindAddress)
		retError(clean, Error_nullPointer(0, "TcpListener_create()::bindAddress NULL"));

	gotoIfError3(clean, _openSocket(&fd, _familyOf(bindAddress), SOCK_STREAM, e_rr));

	const int reuse = 1;
	(void) setsockopt((int) fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

	socklen_t length = 0;
	struct sockaddr_storage storage;
	const struct sockaddr *sockaddr = _toSockaddr(bindAddress, &storage, &length);

	if(!sockaddr)
		retError(clean, Error_invalidEnum(
			1, bindAddress->family, EAddressFamily_IPv6, "TcpListener_create()::bindAddress family"
		));

	if(bind((int) fd, sockaddr, length) < 0)
		retError(clean, Error_platformError(0, errno, "TcpListener_create() bind failed"));

	//A U32 backlog above INT_MAX would cast negative; the header promises the platform maximum
	//caps it, so clamp before the cast.
	const int backlogCapped = backlog > (U32) INT_MAX ? INT_MAX : (int) backlog;

	if(listen((int) fd, backlogCapped) < 0)
		retError(clean, Error_platformError(0, errno, "TcpListener_create() listen failed"));

	listener->handle = fd;
	return true;

clean:
	if(fd > 0)
		close((int) fd);
	return s_uccess;
}

Bool TcpListener_accept(TcpListener *listener, TcpSocket *socket, Error *e_rr) {

	Bool s_uccess = true;

	I64 accepted = 0;

	*socket = (TcpSocket) { .handle = 0 };
	if(listener->handle <= 0)
		retError(clean, Error_invalidState(0, "TcpListener_accept() listener is closed"));

	struct sockaddr_storage storage;
	socklen_t length = sizeof(storage);
	const I64 acceptedRaw = accept((int) listener->handle, (struct sockaddr *) &storage, &length);
	accepted = _moveUpLowFd(acceptedRaw);

	if(acceptedRaw >= 0 && accepted < 0)
		retError(clean, Error_platformError(0, errno, "TcpListener_accept() dup failed"));

	if(accepted < 0) {

		//A connection the peer aborted before accept, or a signal, is a try-again, not a failure.
		if(errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNABORTED || errno == EINTR)
			retError(clean, Error_platformError(0, EAGAIN, "TcpListener_accept() no connection pending"));
		retError(clean, Error_platformError(1, errno, "TcpListener_accept() accept failed"));
	}

	if(!_configureSocket(accepted, e_rr))
		gotoIfError3(clean, false);

	socket->handle = accepted;
	return true;

clean:
	if(accepted > 0)
		close((int) accepted);
	return s_uccess;
}

void TcpListener_close(TcpListener *listener) {

	if(listener && listener->handle > 0)
		close((int) listener->handle);
	if(listener)
		listener->handle = 0;
}

Bool TcpSocket_connect(TcpSocket *socket, const IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	I64 fd = 0;

	*socket = (TcpSocket) { .handle = 0 };
	if(!address)
		retError(clean, Error_nullPointer(0, "TcpSocket_connect()::address NULL"));

	gotoIfError3(clean, _openSocket(&fd, _familyOf(address), SOCK_STREAM, e_rr));

	socklen_t length = 0;
	struct sockaddr_storage storage;
	const struct sockaddr *sockaddr = _toSockaddr(address, &storage, &length);

	if(!sockaddr)
		retError(clean, Error_invalidEnum(
			1, address->family, EAddressFamily_IPv6, "TcpSocket_connect()::address family"
		));

	if(connect((int) fd, sockaddr, length) == 0) {
		socket->handle = fd;
		return true;
	}

	if(errno != EINPROGRESS)
		retError(clean, Error_platformError(0, errno, "TcpSocket_connect() connect failed"));

	socket->handle = fd;
	socket->connecting = true;
	return true;

clean:
	if(fd > 0)
		close((int) fd);
	return s_uccess;
}

Bool TcpSocket_finishConnect(TcpSocket *socket, Error *e_rr) {

	Bool s_uccess = true;

	if(socket->handle <= 0)
		retError(clean, Error_invalidState(0, "TcpSocket_finishConnect() socket is closed"));
	if(!socket->connecting)
		return true;

	//SO_ERROR reads 0 while a connect is still in flight, so ask writability first: a socket
	//that is not write-ready yet is still connecting.
	struct pollfd probe = { .fd = (int) socket->handle, .events = POLLOUT };

	const int ready = poll(&probe, 1, 0);

	if(ready < 0 && errno != EINTR)
		retError(clean, Error_platformError(0, errno, "TcpSocket_finishConnect() poll failed"));

	if(ready == 0)
		retError(clean, Error_platformError(0, EINPROGRESS, "TcpSocket_finishConnect() still connecting"));

	int soError = 0;
	socklen_t length = sizeof(soError);
	if(getsockopt((int) socket->handle, SOL_SOCKET, SO_ERROR, &soError, &length) < 0)
		retError(clean, Error_platformError(0, errno, "TcpSocket_finishConnect() getsockopt SO_ERROR failed"));

	if(soError != 0)
		retError(clean, Error_platformError(1, (U64) soError, "TcpSocket_finishConnect() connect failed"));

	socket->connecting = false;
	return true;

clean:
	return s_uccess;
}

Bool TcpSocket_send(TcpSocket *socket, const Buffer *data, U64 *bytesSent, Error *e_rr) {

	Bool s_uccess = true;

	*bytesSent = 0;
	if(socket->handle <= 0)
		retError(clean, Error_invalidState(0, "TcpSocket_send() socket is closed"));
	if(!data)
		retError(clean, Error_nullPointer(0, "TcpSocket_send()::data NULL"));

	const ssize_t sent = send((int) socket->handle, data->ptr, (size_t) Buffer_length(*data), MSG_NOSIGNAL);

	if(sent < 0) {
		if(errno == EAGAIN || errno == EWOULDBLOCK)
			retError(clean, Error_platformError(0, errno, "TcpSocket_send() nothing sent, try again after write-ready"));
		retError(clean, Error_platformError(1, errno, "TcpSocket_send() send failed"));
	}

	*bytesSent = (U64) sent;
	return true;

clean:
	return s_uccess;
}

Bool TcpSocket_receive(TcpSocket *socket, Buffer *buffer, Bool *peerClosed, Error *e_rr) {

	Bool s_uccess = true;

	if(!buffer)
		retError(clean, Error_nullPointer(0, "TcpSocket_receive()::buffer NULL"));
	if(!peerClosed)
		retError(clean, Error_nullPointer(0, "TcpSocket_receive()::peerClosed NULL"));

	*peerClosed = false;
	const U64 capacity = Buffer_length(*buffer);
	Buffer_setLength(buffer, 0);
	if(socket->handle <= 0)
		retError(clean, Error_invalidState(0, "TcpSocket_receive() socket is closed"));

	const ssize_t received = recv((int) socket->handle, buffer->ptrNonConst, (size_t) capacity, 0);

	if(received < 0) {
		if(errno == EAGAIN || errno == EWOULDBLOCK)
			retError(clean, Error_platformError(0, errno, "TcpSocket_receive() nothing available, try again after read-ready"));
		retError(clean, Error_platformError(1, errno, "TcpSocket_receive() recv failed"));
	}

	if(received == 0)
		*peerClosed = true;

	Buffer_setLength(buffer, (U64) received);
	return true;

clean:
	return s_uccess;
}

//Shared getsockname/getpeername path.
static Bool _queryName(I64 fd, Bool local, IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	struct sockaddr_storage storage;
	socklen_t length = sizeof(storage);

	const int result = local
		? getsockname((int) fd, (struct sockaddr *) &storage, &length)
		: getpeername((int) fd, (struct sockaddr *) &storage, &length);

	if(result < 0) {

		const C8 *what = local ? "_queryName() getsockname failed" : "_queryName() getpeername failed";
		retError(clean, Error_platformError(0, errno, what));
	}

	return _fromSockaddr((struct sockaddr *) &storage, length, address, e_rr);

clean:
	*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	return s_uccess;
}

Bool TcpListener_localAddress(const TcpListener *listener, IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	if(!address)
		retError(clean, Error_nullPointer(0, "TcpListener_localAddress()::address NULL"));
	if(listener->handle <= 0)
		retError(clean, Error_invalidState(0, "TcpListener_localAddress() listener is closed"));
	return _queryName(listener->handle, true, address, e_rr);

clean:
	if(address)
		*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	return s_uccess;
}

Bool TcpSocket_localAddress(const TcpSocket *socket, IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	if(!address)
		retError(clean, Error_nullPointer(0, "TcpSocket_localAddress()::address NULL"));
	if(socket->handle <= 0)
		retError(clean, Error_invalidState(0, "TcpSocket_localAddress() socket is closed"));
	return _queryName(socket->handle, true, address, e_rr);

clean:
	if(address)
		*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	return s_uccess;
}

Bool TcpSocket_remoteAddress(const TcpSocket *socket, IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	if(!address)
		retError(clean, Error_nullPointer(0, "TcpSocket_remoteAddress()::address NULL"));
	if(socket->handle <= 0)
		retError(clean, Error_invalidState(0, "TcpSocket_remoteAddress() socket is closed"));
	return _queryName(socket->handle, false, address, e_rr);

clean:
	if(address)
		*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	return s_uccess;
}

void TcpSocket_close(TcpSocket *socket) {

	if(socket && socket->handle > 0)
		close((int) socket->handle);
	if(socket)
		*socket = (TcpSocket) { .handle = 0 };
}

Bool UdpSocket_create(UdpSocket *socket, const IpAddress *bindAddress, Error *e_rr) {

	Bool s_uccess = true;

	I64 fd = 0;

	*socket = (UdpSocket) { .handle = 0 };
	if(!bindAddress)
		retError(clean, Error_nullPointer(0, "UdpSocket_create()::bindAddress NULL"));

	gotoIfError3(clean, _openSocket(&fd, _familyOf(bindAddress), SOCK_DGRAM, e_rr));

	socklen_t length = 0;
	struct sockaddr_storage storage;
	const struct sockaddr *sockaddr = _toSockaddr(bindAddress, &storage, &length);

	if(!sockaddr)
		retError(clean, Error_invalidEnum(
			1, bindAddress->family, EAddressFamily_IPv6, "UdpSocket_create()::bindAddress family"
		));

	if(bind((int) fd, sockaddr, length) < 0)
		retError(clean, Error_platformError(0, errno, "UdpSocket_create() bind failed"));

	socket->handle = fd;
	return true;

clean:
	if(fd > 0)
		close((int) fd);
	return s_uccess;
}

Bool UdpSocket_sendTo(UdpSocket *socket, const Buffer *data, const IpAddress *target, Error *e_rr) {

	Bool s_uccess = true;

	if(socket->handle <= 0)
		retError(clean, Error_invalidState(0, "UdpSocket_sendTo() socket is closed"));
	if(!data)
		retError(clean, Error_nullPointer(0, "UdpSocket_sendTo()::data NULL"));
	if(!target)
		retError(clean, Error_nullPointer(0, "UdpSocket_sendTo()::target NULL"));

	socklen_t length = 0;
	struct sockaddr_storage storage;
	const struct sockaddr *sockaddr = _toSockaddr(target, &storage, &length);

	if(!sockaddr)
		retError(clean, Error_invalidEnum(2, target->family, EAddressFamily_IPv6, "UdpSocket_sendTo()::target family"));

	const ssize_t sent = sendto((int) socket->handle, data->ptr, (size_t) Buffer_length(*data), MSG_NOSIGNAL, sockaddr, length);

	if(sent < 0) {
		if(errno == EAGAIN || errno == EWOULDBLOCK)
			retError(clean, Error_platformError(0, errno, "UdpSocket_sendTo() queue full, try again after write-ready"));
		retError(clean, Error_platformError(1, errno, "UdpSocket_sendTo() sendto failed"));
	}

	return true;

clean:
	return s_uccess;
}

Bool UdpSocket_receiveFrom(
	UdpSocket *socket, Buffer *buffer, IpAddress *sender, Bool *truncated, Error *e_rr
) {

	Bool s_uccess = true;

	if(!buffer)
		retError(clean, Error_nullPointer(0, "UdpSocket_receiveFrom()::buffer NULL"));
	if(!sender)
		retError(clean, Error_nullPointer(0, "UdpSocket_receiveFrom()::sender NULL"));
	if(!truncated)
		retError(clean, Error_nullPointer(0, "UdpSocket_receiveFrom()::truncated NULL"));

	*truncated = false;
	const U64 capacity = Buffer_length(*buffer);
	Buffer_setLength(buffer, 0);
	if(socket->handle <= 0)
		retError(clean, Error_invalidState(0, "UdpSocket_receiveFrom() socket is closed"));

	struct sockaddr_storage storage;

	//MSG_TRUNC through recvfrom reports the datagram's real length on Linux but clips to the
	//capacity on macOS/BSD, so *truncated would never be set there; recvmsg reports the clipping
	//in msg_flags on every platform instead.
	struct msghdr message = { .msg_name = &storage, .msg_namelen = sizeof(storage) };
	struct iovec io = { .iov_base = buffer->ptrNonConst, .iov_len = capacity };
	message.msg_iov = &io;
	message.msg_iovlen = 1;

	const ssize_t received = recvmsg((int) socket->handle, &message, 0);

	if(received < 0) {
		if(errno == EAGAIN || errno == EWOULDBLOCK)
			retError(clean, Error_platformError(0, errno, "UdpSocket_receiveFrom() nothing ready, retry after read-ready"));
		retError(clean, Error_platformError(1, errno, "UdpSocket_receiveFrom() recvmsg failed"));
	}

	Buffer_setLength(buffer, (U64) received < capacity ? (U64) received : capacity);
	*truncated = (message.msg_flags & MSG_TRUNC) != 0;

	return _fromSockaddr((struct sockaddr *) &storage, message.msg_namelen, sender, e_rr);

clean:
	//Every failure path leaves the sender in a defined state, matching the other entry points.
	if(sender)
		*sender = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	return s_uccess;
}

Bool UdpSocket_localAddress(const UdpSocket *socket, IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	if(!address)
		retError(clean, Error_nullPointer(0, "UdpSocket_localAddress()::address NULL"));
	if(socket->handle <= 0)
		retError(clean, Error_invalidState(0, "UdpSocket_localAddress() socket is closed"));
	return _queryName(socket->handle, true, address, e_rr);

clean:
	if(address)
		*address = (IpAddress) { .family = EAddressFamily_IPv4, .port = 0 };
	return s_uccess;
}

void UdpSocket_close(UdpSocket *socket) {

	if(socket && socket->handle > 0)
		close((int) socket->handle);
	if(socket)
		socket->handle = 0;
}

Bool SocketPoller_create(SocketPoller *poller, U32 capacity, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	*poller = (SocketPoller) { .alloc = alloc };
	if(!capacity)
		retError(clean, Error_invalidParameter(0, 0, "SocketPoller_create()::capacity zero"));
	if(!alloc)
		retError(clean, Error_nullPointer(0, "SocketPoller_create()::alloc NULL"));

	gotoIfError3(clean, alloc->alloc(alloc->ptr, sizeof(SocketPollEntry) * capacity, &poller->entriesBuffer, e_rr));

	poller->entries = (SocketPollEntry *) poller->entriesBuffer.ptrNonConst;
	poller->capacity = capacity;
	for(U32 i = 0; i < capacity; ++i)
		poller->entries[i] = (SocketPollEntry) { .handle = 0 };

	return true;

clean:
	*poller = (SocketPoller) { .alloc = alloc };
	return s_uccess;
}

void SocketPoller_free(SocketPoller *poller) {

	if(poller && poller->alloc && poller->entriesBuffer.ptr)
		poller->alloc->free(poller->alloc->ptr, poller->entriesBuffer);
	if(poller && poller->alloc && poller->scratch.ptr)
		poller->alloc->free(poller->alloc->ptr, poller->scratch);
	if(poller)
		*poller = (SocketPoller) { .alloc = NULL };
}

Bool SocketPoller_add(
	SocketPoller *poller, I64 handle, U32 requested, void *userData, U32 *index, Error *e_rr
) {

	Bool s_uccess = true;

	if(handle <= 0)
		retError(clean, Error_invalidParameter(0, 0, "SocketPoller_add()::handle not a live socket"));
	if(poller->count >= poller->capacity)
		retError(clean, Error_outOfBounds(0, poller->count, poller->capacity, "SocketPoller_add() poller is full"));

	for(U32 i = 0; i < poller->count; ++i)
		if(poller->entries[i].handle == handle)
			retError(clean, Error_alreadyDefined(0, "SocketPoller_add() handle already registered"));

	poller->entries[poller->count] = (SocketPollEntry) {
		.handle = handle, .requested = requested, .ready = 0, .userData = userData
	};
	*index = poller->count;
	poller->count++;

	return true;

clean:
	return s_uccess;
}

Bool SocketPoller_modify(SocketPoller *poller, U32 index, U32 requested, Error *e_rr) {

	Bool s_uccess = true;

	if(index >= poller->count)
		retError(clean, Error_outOfBounds(0, index, poller->count, "SocketPoller_modify() index past the end"));

	poller->entries[index].requested = requested;
	return true;

clean:
	return s_uccess;
}

Bool SocketPoller_remove(SocketPoller *poller, U32 index, Error *e_rr) {

	Bool s_uccess = true;

	if(index >= poller->count)
		retError(clean, Error_outOfBounds(0, index, poller->count, "SocketPoller_remove() index past the end"));

	//Swap removal keeps the array dense; the entry that moved gets the renumbered index back.
	const U32 moved = poller->count - 1;

	if(index != moved)
		poller->entries[index] = poller->entries[moved];
	poller->entries[moved] = (SocketPollEntry) { .handle = 0 };
	poller->count--;

	return true;

clean:
	return s_uccess;
}

Bool SocketPoller_poll(SocketPoller *poller, Ns timeout, U32 *readyCount, Error *e_rr) {

	Bool s_uccess = true;

	*readyCount = 0;
	if(!poller->entries)
		retError(clean, Error_invalidState(0, "SocketPoller_poll() poller is not created"));

	//The scratch buffer lives in the poller: grown when needed, and untouched when there is
	//nothing to watch (poll accepts a null array with a zero count).
	if(poller->count && Buffer_length(poller->scratch) < sizeof(struct pollfd) * poller->count) {

		if(poller->scratch.ptr)
			poller->alloc->free(poller->alloc->ptr, poller->scratch);

		//Null the handle before the alloc: when the alloc fails, scratch must not be left
		//pointing at freed memory for SocketPoller_free to free a second time.
		poller->scratch = Buffer_createNull();

		gotoIfError3(clean, poller->alloc->alloc(
			poller->alloc->ptr, sizeof(struct pollfd) * poller->count, &poller->scratch, e_rr
		));
	}

	struct pollfd *descriptors = (struct pollfd *) poller->scratch.ptrNonConst;

	for(U32 i = 0; i < poller->count; ++i) {

		short events = 0;

		if(poller->entries[i].requested & ESocketEvent_Read)
			events |= POLLIN;
		if(poller->entries[i].requested & ESocketEvent_Write)
			events |= POLLOUT;

		descriptors[i] = (struct pollfd) { .fd = (int) poller->entries[i].handle, .events = events };
		poller->entries[i].ready = 0;
	}

	//Ns to milliseconds, rounded up so a sub-millisecond timeout still waits; U64_MAX blocks
	//forever. The division comes first so a timeout near U64_MAX cannot overflow, and the result
	//clamps to INT_MAX so a large finite timeout stays a finite wait instead of casting to a
	//negative value, which poll reads as "block forever".
	int millis = 0;
	if(timeout == U64_MAX)
		millis = -1;
	else if(timeout > 0) {
		const U64 millisU64 = timeout / MS + (timeout % MS != 0 ? 1 : 0);
		millis = (int) (millisU64 > (U64) INT_MAX ? INT_MAX : millisU64);
	}

	const int ready = poll(descriptors, (nfds_t) poller->count, millis);

	//revents stays untouched by a failed poll, so only a successful one may read it back.
	if(ready >= 0) {

		for(U32 i = 0; i < poller->count; ++i) {

			const short revents = descriptors[i].revents;

			if(!revents)
				continue;

			U32 entryEvents = 0;

			if(revents & POLLIN)
				entryEvents |= ESocketEvent_Read;
			if(revents & POLLOUT)
				entryEvents |= ESocketEvent_Write;
			if(revents & (POLLERR | POLLNVAL))
				entryEvents |= ESocketEvent_Error;

			poller->entries[i].ready = entryEvents;
			*readyCount += 1;
		}
	}

	if(ready < 0) {
		if(errno == EINTR)
			retError(clean, Error_platformError(0, EAGAIN, "SocketPoller_poll() interrupted, re-check and retry"));
		retError(clean, Error_platformError(1, errno, "SocketPoller_poll() poll failed"));
	}

	return true;

clean:
	return s_uccess;
}
