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

//platforms/network.hpp
//C++ layer over the platforms network API: endpoints, TCP, UDP and the poll loop.

#pragma once

#include "types/container/string.hpp"

//Pre-include system headers used by the C headers below at global scope; see file.hpp for why
// <atomic> is here and lock.hpp for <intrin0.h>.

#include <atomic>
#include <stdalign.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //buffer_base.h's copies under MSVC, see lock.hpp
#endif

namespace oxc {

	namespace c {
		#include "platforms/network.h"
	}

	namespace net {

		using Address = c::IpAddress;

		//Parse "1.2.3.4:80" or "[fe80::1%2]:8080"; numeric only, no name resolution anywhere.

		[[nodiscard]] inline c::Bool parse(c::CharString text, c::IpAddress *address, c::Error *e_rr) noexcept {
			return c::IpAddress_parse(text, address, e_rr);
		}

		//The reverse; allocates through alloc.

		[[nodiscard]] inline c::Bool toString(
			const c::IpAddress *address, const c::Allocator *alloc, c::CharString *result, c::Error *e_rr
		) noexcept {
			return c::IpAddress_toString(address, alloc, result, e_rr);
		}

		//True when err is the "not now" outcome of a non-blocking call, so callers can retry
		// without knowing platform error numbers.

		[[nodiscard]] inline c::Bool isWouldBlock(const c::Error *err) noexcept { return c::Error_isWouldBlock(err); }

		class Tcp;    //Listener::accept hands out an owning Tcp wrapper; defined out-of-line below

		//---------------------------------------------------------------- listener

		class Listener {

			c::TcpListener _listener = {};

			Listener(const Listener &) = delete;
			Listener &operator=(const Listener &) = delete;

		public:

			Listener() = default;
			~Listener() { c::TcpListener_close(&_listener); }

			Listener(Listener &&other) noexcept : _listener(other._listener) { other._listener = {}; }

			Listener &operator=(Listener &&other) noexcept {

				if(this != &other) {

					c::TcpListener_close(&_listener);
					_listener = other._listener;
					other._listener = {};
				}

				return *this;
			}

			//Bind and listen in one step; port 0 picks an ephemeral port (see localAddress).
			//An owned listener from an earlier create is closed first.

			[[nodiscard]] c::Bool create(const c::IpAddress *bindAddress, c::U32 backlog, c::Error *e_rr) noexcept {
				c::TcpListener_close(&_listener);
				return c::TcpListener_create(&_listener, bindAddress, backlog, e_rr);
			}

			[[nodiscard]] c::Bool localAddress(c::IpAddress *address, c::Error *e_rr) const noexcept {
				return c::TcpListener_localAddress(&_listener, address, e_rr);
			}

			//The next connection into socket, or a WouldBlock error when none is pending.
			//socket is an owning net::Tcp wrapper: any socket it owns is closed first, so
			// accepting into the same wrapper twice replaces instead of leaking.

			[[nodiscard]] c::Bool accept(Tcp *socket, c::Error *e_rr) noexcept;

			void close() noexcept { c::TcpListener_close(&_listener); }
			[[nodiscard]] c::TcpListener *raw() noexcept { return &_listener; }
		};

		//---------------------------------------------------------------- tcp

		class Tcp {

			c::TcpSocket _socket = {};

			Tcp(const Tcp &) = delete;
			Tcp &operator=(const Tcp &) = delete;

		public:

			Tcp() = default;
			~Tcp() { c::TcpSocket_close(&_socket); }

			Tcp(Tcp &&other) noexcept : _socket(other._socket) { other._socket = {}; }

			Tcp &operator=(Tcp &&other) noexcept {

				if(this != &other) {

					c::TcpSocket_close(&_socket);
					_socket = other._socket;
					other._socket = {};
				}

				return *this;
			}

			//Start a connection without waiting: true means connected or in progress (confirm with
			// finishConnect after the socket turns writable). An owned socket from an earlier
			// connect is closed first.

			[[nodiscard]] c::Bool connect(const c::IpAddress *address, c::Error *e_rr) noexcept {
				c::TcpSocket_close(&_socket);
				return c::TcpSocket_connect(&_socket, address, e_rr);
			}

			[[nodiscard]] c::Bool connecting() const noexcept { return _socket.connecting; }

			[[nodiscard]] c::Bool finishConnect(c::Error *e_rr) noexcept {
				return c::TcpSocket_finishConnect(&_socket, e_rr);
			}

			//As much of data as the buffers take; *bytesSent may be below the request.

			[[nodiscard]] c::Bool send(const c::Buffer *data, c::U64 *bytesSent, c::Error *e_rr) noexcept {
				return c::TcpSocket_send(&_socket, data, bytesSent, e_rr);
			}

			//Read into dst, which is passed by value: its length is the capacity and never
			// changes, so a retry passes the same Buffer again. Zero bytes with *peerClosed set
			// is the orderly close of the far end.

			[[nodiscard]] c::Bool receive(
				c::Buffer dst, c::U64 *receivedOut, c::Bool *peerClosed, c::Error *e_rr
			) noexcept {
				return c::TcpSocket_receive(&_socket, dst, receivedOut, peerClosed, e_rr);
			}

			[[nodiscard]] c::Bool localAddress(c::IpAddress *address, c::Error *e_rr) const noexcept {
				return c::TcpSocket_localAddress(&_socket, address, e_rr);
			}

			[[nodiscard]] c::Bool remoteAddress(c::IpAddress *address, c::Error *e_rr) const noexcept {
				return c::TcpSocket_remoteAddress(&_socket, address, e_rr);
			}

			void close() noexcept { c::TcpSocket_close(&_socket); }
			[[nodiscard]] c::TcpSocket *raw() noexcept { return &_socket; }
		};

		//Listener::accept hands out an owning wrapper, so it needs the full Tcp definition.

		inline c::Bool Listener::accept(Tcp *socket, c::Error *e_rr) noexcept {

			socket->close();
			return c::TcpListener_accept(&_listener, socket->raw(), e_rr);
		}

		//---------------------------------------------------------------- udp

		class Udp {

			c::UdpSocket _socket = {};

			Udp(const Udp &) = delete;
			Udp &operator=(const Udp &) = delete;

		public:

			Udp() = default;
			~Udp() { c::UdpSocket_close(&_socket); }

			Udp(Udp &&other) noexcept : _socket(other._socket) { other._socket = {}; }

			Udp &operator=(Udp &&other) noexcept {

				if(this != &other) {

					c::UdpSocket_close(&_socket);
					_socket = other._socket;
					other._socket = {};
				}

				return *this;
			}

			//Bind a datagram socket; port 0 picks an ephemeral port, family of bindAddress picks v4/v6.
			//An owned socket from an earlier create is closed first.

			[[nodiscard]] c::Bool create(const c::IpAddress *bindAddress, c::Error *e_rr) noexcept {
				c::UdpSocket_close(&_socket);
				return c::UdpSocket_create(&_socket, bindAddress, e_rr);
			}

			[[nodiscard]] c::Bool sendTo(const c::Buffer *data, const c::IpAddress *target, c::Error *e_rr) noexcept {
				return c::UdpSocket_sendTo(&_socket, data, target, e_rr);
			}

			//One whole datagram in, dst passed by value like Tcp::receive; a datagram larger than
			// the capacity is truncated by the platform and reported through *truncated.

			[[nodiscard]] c::Bool receiveFrom(
				c::Buffer dst, c::U64 *receivedOut, c::IpAddress *sender, c::Bool *truncated, c::Error *e_rr
			) noexcept {
				return c::UdpSocket_receiveFrom(&_socket, dst, receivedOut, sender, truncated, e_rr);
			}

			[[nodiscard]] c::Bool localAddress(c::IpAddress *address, c::Error *e_rr) const noexcept {
				return c::UdpSocket_localAddress(&_socket, address, e_rr);
			}

			void close() noexcept { c::UdpSocket_close(&_socket); }
			[[nodiscard]] c::UdpSocket *raw() noexcept { return &_socket; }
		};

		//---------------------------------------------------------------- poller

		class Poller {

			c::SocketPoller _poller = {};

			Poller(const Poller &) = delete;
			Poller &operator=(const Poller &) = delete;

		public:

			Poller() = default;
			~Poller() { c::SocketPoller_free(&_poller); }

			Poller(Poller &&other) noexcept : _poller(other._poller) { other._poller = {}; }

			Poller &operator=(Poller &&other) noexcept {

				if(this != &other) {

					c::SocketPoller_free(&_poller);
					_poller = other._poller;
					other._poller = {};
				}

				return *this;
			}

			//An owned poller from an earlier create is freed first.

			[[nodiscard]] c::Bool create(c::U32 capacity, const c::Allocator *alloc, c::Error *e_rr) noexcept {
				c::SocketPoller_free(&_poller);
				return c::SocketPoller_create(&_poller, capacity, alloc, e_rr);
			}

			[[nodiscard]] c::Bool add(
				c::I64 handle, c::U32 requested, void *userData, c::U32 *index, c::Error *e_rr
			) noexcept {
				return c::SocketPoller_add(&_poller, handle, requested, userData, index, e_rr);
			}

			[[nodiscard]] c::Bool modify(c::U32 index, c::U32 requested, c::Error *e_rr) noexcept {
				return c::SocketPoller_modify(&_poller, index, requested, e_rr);
			}

			//Swap removal: the entry that moved into index gets renumbered, so callers must not
			// keep stale indices.

			[[nodiscard]] c::Bool remove(c::U32 index, c::Error *e_rr) noexcept {
				return c::SocketPoller_remove(&_poller, index, e_rr);
			}

			//Wait up to timeout (Ns relative, 0 checks, U64_MAX blocks); *readyCount answers how
			// many entries turned ready, 0 being the timeout and not an error.

			[[nodiscard]] c::Bool poll(c::Ns timeout, c::U32 *readyCount, c::Error *e_rr) noexcept {
				return c::SocketPoller_poll(&_poller, timeout, readyCount, e_rr);
			}

			[[nodiscard]] c::U32 count() const noexcept { return _poller.count; }
			[[nodiscard]] const c::SocketPollEntry &entry(c::U32 index) const noexcept { return _poller.entries[index]; }

			void close() noexcept { c::SocketPoller_free(&_poller); }
			[[nodiscard]] c::SocketPoller *raw() noexcept { return &_poller; }
		};
	}
}
