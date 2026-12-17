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

//platforms/test/interface/unix/test_network_loopback.hpp

#pragma once

#include "platforms/network.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/time.h"
}}

using namespace oxc;
using namespace oxc::c;

struct LoopbackPair {

	net::Listener listener;
	net::Tcp client;
	net::Tcp server;
	IpAddress bound{};

	static Bool wait(Test *t, I64 handle, U32 wanted) {

		net::Poller poller;
		U32 index = 0;
		U32 count = 0;
		return poller.create(1, t->alloc, &t->err) && poller.add(handle, wanted, NULL, &index, &t->err) &&
			poller.poll(SECOND, &count, &t->err) && count == 1 && poller.entry(index).ready;
	}

	Bool open(Test *t, const IpAddress &address) {

		if (
			!listener.create(&address, 8, &t->err) ||
			!listener.localAddress(&bound, &t->err) ||
			!bound.port
		)
			return false;

		Error err = Error_none();

		if(listener.accept(&server, &err) || !net::isWouldBlock(&err) || err.paramId || err.errorSubId)
			return false;

		if(!client.connect(&bound, &t->err))
			return false;

		for(U32 i = 0; client.connecting() && i < 10; ++i) {

			if(!wait(t, client.raw()->handle, ESocketEvent_Write))
				return false;

			err = Error_none();

			if(!client.finishConnect(&err) && !net::isWouldBlock(&err))
				return false;
		}

		if(client.connecting())
			return false;

		for(U32 i = 0; i < 10; ++i) {

			if(!wait(t, listener.raw()->handle, ESocketEvent_Read))
				return false;

			err = Error_none();

			if(listener.accept(&server, &err))
				return server.raw()->handle > 0;

			if(!net::isWouldBlock(&err))
				return false;
		}

		return false;
	}

	static Bool transfer(Test *t, net::Tcp &from, net::Tcp &to, Buffer src, Buffer dst) {

		const U64 length = Buffer_length(src);

		if(!length || length > Buffer_length(dst))
			return false;

		U64 sent = 0;
		U64 received = 0;

		for(U32 i = 0; sent < length && i < 100; ++i) {

			if(!wait(t, from.raw()->handle, ESocketEvent_Write))
				return false;

			const Buffer part = Buffer_createRefConst(src.ptr + sent, length - sent);
			U64 n = 0;
			Error err = Error_none();

			if(!from.send(&part, &n, &err)) {
				if(!net::isWouldBlock(&err))
					return false;
				continue;
			}

			if(!n || n > length - sent)
				return false;

			sent += n;
		}

		for(U32 i = 0; sent == length && received < length && i < 100; ++i) {

			if(!wait(t, to.raw()->handle, ESocketEvent_Read))
				return false;

			Buffer part = received ? Buffer_createRef(dst.ptrNonConst + received, Buffer_length(dst) - received) : dst;
			U64 n = 0;
			Bool closed = false;
			Error err = Error_none();

			if(!to.receive(part, &n, &closed, &err)) {
				if(!net::isWouldBlock(&err))
					return false;
				continue;
			}

			if(closed || !n || n > length - received)
				return false;

			received += n;
		}

		return received == length && Buffer_eq(src, Buffer_createRefConst(dst.ptr, length));
	}
};
