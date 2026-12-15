# OxC3 network

The network layer is OxC3's socket substrate: TCP listeners and
connections, UDP datagram sockets, an address type that parses and prints itself, and a poll
loop that waits on any set of them. It is deliberately thin: no threading, no buffering, no
protocol framing. Those belong above it.

This page is a map, not a reference: the API is `include/platforms/network.h`.

## Addresses

`IpAddress` is one type for both families: 16 bytes, a family tag, a port and, for IPv6, a
numeric scope id. `IpAddress_v4` builds an IPv4 address from its octets.

`IpAddress_parse` accepts `1.2.3.4:80`, `[::1]:80` and `[fe80::1%2]:9`. The port is mandatory,
IPv6 is bracketed, and the zone is a numeric scope id, not an interface name: names would make
parsing depend on the machine. `IpAddress_toString` prints the same forms, so parse and print
round trip.

## Non-blocking contract

Every socket is non-blocking from the moment it is created. A call that cannot finish
immediately fails with a platform error whose `errno` is `EAGAIN`/`EWOULDBLOCK`; that is not a
failure of the connection, it is the way the API says "try again once the socket is ready".
`Error_isWouldBlock` is the test for it, and every loop in this layer has the same shape:

```c
U64 received = 0;
Bool peerClosed = false;
if(!TcpSocket_receive(&socket, buffer, &received, &peerClosed, &err)) {
	if(Error_isWouldBlock(&err))
		/* wait for a read event, then retry with the same buffer */;
	else
		/* real failure */;
}
```

`buffer` is passed by value and its length is the capacity. `receive` never modifies it, so a
retry passes the very same `Buffer` and reads into the same storage: a blocked read consumes
nothing and shrinks nothing. `UdpSocket_receiveFrom` follows the same rule.

Partial sends are the normal case, not an error: `TcpSocket_send` reports how many bytes went
out in `bytesSent`, and the caller keeps the rest until the socket is write-ready.

## TCP

`TcpListener_create` binds and listens in one step; port 0 picks an ephemeral port, which
`TcpListener_localAddress` reads back. `TcpListener_accept` hands out the next connection, or a
WouldBlock error when none is pending.

IPv6 listeners set `IPV6_V6ONLY`, so an `[::]` wildcard bind claims IPv6 only: `0.0.0.0` on the
same port still binds afterwards, and a dual-stack wildcard never silently holds the IPv4 port.

`TcpSocket_connect` starts the handshake and returns while it is still in progress; the socket
is usable once `TcpSocket_finishConnect` succeeds, which is done by polling for write and
calling it. `TcpSocket_send` and `TcpSocket_receive` move bytes; `receive` sets `peerClosed`
when the other end has closed the connection orderly, which arrives as a readable event with
zero bytes, so a loop that polls before receiving cannot miss the close.

## UDP

`UdpSocket_create` binds a datagram socket. `UdpSocket_sendTo` sends one datagram,
`UdpSocket_receiveFrom` takes one in, with the sender address and a `truncated` flag: when the
datagram is larger than the buffer's capacity the front of it is kept and the flag says the
rest was dropped. Datagram boundaries are preserved: two sends come back as two receives.

## The poll loop

`SocketPoller` waits on up to `capacity` handles at once. `SocketPoller_add` registers one and
returns its index; `SocketPoller_modify` changes which events it wants, and
`SocketPoller_remove` drops it, moving the last entry into the freed slot (swap removal, so
indices shift and the caller keeps them straight).

`SocketPoller_poll` waits for the given relative timeout, `0` to check without waiting and
`U64_MAX` to block until something is ready. After it returns, every entry's `ready` holds the
events that fired; `ESocketEvent_Error` marks a dead handle and is reported without ever being
requested. `readyCount` counts the entries with any event.

Handles are plain `I64` (`socket->handle`), which is what the poller takes, so a poll loop can
mix listeners, TCP sockets and UDP sockets, and anything else that is a descriptor.

## Platforms

Linux, and the other unixes, are implemented in `src/platforms/unix/unetwork.c`. Windows is a
stub that answers `Error_unsupportedOperation` until it gets its winsock implementation; see
the [Platforms table](../STATUS.md#platforms).

## Tests

CMake picks the platform test folder: `src/platforms/test/interface/unix/` holds the loopback
tests, `windows/` and `web/` pin the network_stub.c contract, and the shared
`test_platforms_interface.c` only calls `Test_networkAll`.

`unix/test_network_interface.cpp` runs address parsing and formatting, TCP echo over IPv4 and
IPv6 loopback including the close notification and a refused connect, UDP datagram boundaries and
truncation, and the poller's add, modify, remove and timeout behaviour. `unix/test_network_hpp.cpp`
runs the same loopback exchanges through the C++ wrappers. `windows/test_network_windows.cpp`
asserts that the stub refuses every entry point with `Error_unsupportedOperation`, that
`Error_isWouldBlock` is false for everything, that close and free are idempotent and that the
receive outputs stay unchanged. Everything runs on loopback, so the suite needs no network, no name
resolution and no firewall exceptions.
