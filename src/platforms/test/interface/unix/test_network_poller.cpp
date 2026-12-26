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

//platforms/test/interface/unix/test_network_poller.cpp

#include "test_network_loopback.hpp"

#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../test_network_address.h"

extern "C" void Test_networkPoller(Test *t) {

	Test_setModule(t, "Network/Poller");

	const Allocator *alloc = t->alloc;

	IpAddress any = IpAddress_v4(127, 0, 0, 1, 0);
	net::Udp aOwner;
	UdpSocket &a = *aOwner.raw();
	net::Udp bOwner;
	UdpSocket &b = *bOwner.raw();
	net::Udp ccOwner;
	UdpSocket &cc = *ccOwner.raw();

	if(!Test_assert(t, "socket a", UdpSocket_create(&a, &any, &t->err)))
		return;

	if(!Test_assert(t, "socket b", UdpSocket_create(&b, &any, &t->err)))
		return;

	if(!Test_assert(t, "socket cc", UdpSocket_create(&cc, &any, &t->err)))
		return;

	net::Poller pollerOwner;
	SocketPoller &poller = *pollerOwner.raw();

	if(!Test_assert(t, "create", SocketPoller_create(&poller, 3, alloc, &t->err)))
		return;

	U32 indexA = 0;
	U32 indexB = 0;
	U32 indexC = 0;

	if(!Test_assert(t, "add a", SocketPoller_add(
		&poller, a.handle, ESocketEvent_Read, NULL, &indexA, &t->err
	)))
		return;

	if(!Test_assert(t, "add b", SocketPoller_add(
		&poller, b.handle, ESocketEvent_Read, NULL, &indexB, &t->err
	)))
		return;

	if(!Test_assert(t, "add cc", SocketPoller_add(
		&poller, cc.handle, ESocketEvent_Read, NULL, &indexC, &t->err
	)))
		return;

	U32 dup = 0;
	Error err = Error_none();
	Test_assert(t, "add over capacity fails",
		!SocketPoller_add(&poller, 12345, ESocketEvent_Read, NULL, &dup, &err) &&
		networkError(err, EGenericError_OutOfBounds)
	);

	if(!Test_assert(t, "remove a", SocketPoller_remove(&poller, indexA, &t->err)))
		return;

	Test_assert(t, "count after remove", poller.count == 2);
	Test_assert(t, "cc moved to zero", poller.entries[0].handle == cc.handle);
	Test_assert(t, "b kept one", poller.entries[1].handle == b.handle);
	err = Error_none();
	Test_assert(t, "remove out of bounds", !SocketPoller_remove(&poller, 2, &err) &&
		networkError(err, EGenericError_OutOfBounds, 1)
	);

	U32 regIndex = 12345;
	err = Error_none();
	Test_assert(t, "add registered handle fails",
		!SocketPoller_add(&poller, b.handle, ESocketEvent_Read, NULL, &regIndex, &err) &&
		networkError(err, EGenericError_AlreadyDefined, 0, 0)
	);

	Test_assert(t, "add registered handle count unchanged", poller.count == 2);
	Test_assert(t, "add registered handle index untouched", regIndex == 12345);

	if(!Test_assert(t, "modify cc", SocketPoller_modify(
		&poller, 0, ESocketEvent_Read | ESocketEvent_Write, &t->err
	)))
		return;

	err = Error_none();
	Test_assert(t, "modify out of bounds", !SocketPoller_modify(&poller, 2, ESocketEvent_Read, &err) &&
		networkError(err, EGenericError_OutOfBounds, 1)
	);

	err = Error_none();
	Test_assert(t, "output-only flag",
		!SocketPoller_add(&poller, a.handle, ESocketEvent_Error, NULL, &dup, &err) &&
		networkError(err, EGenericError_InvalidParameter, 2) && poller.count == 2
	);

	err = Error_none();
	Test_assert(t, "unknown flag", !SocketPoller_modify(&poller, 1, 0x80, &err) &&
		networkError(err, EGenericError_InvalidParameter, 2) && poller.entries[1].requested == ESocketEvent_Read
	);

	err = Error_none();
	Test_assert(t, "handle beyond int",
		!SocketPoller_add(&poller, I64_MAX, ESocketEvent_Read, NULL, &dup, &err) &&
		networkError(err, EGenericError_InvalidParameter, 1) && poller.count == 2
	);

	if(!Test_assert(t, "modify cc read only", SocketPoller_modify(
		&poller, 0, ESocketEvent_Read, &t->err
	)))
		return;

	U32 ready = 0;
	Ns start = Time_now();

	if(!Test_assert(t, "poll zero timeout", SocketPoller_poll(&poller, 0, &ready, &t->err)))
		return;

	Test_assert(t, "zero timeout at once", Time_now() - start < SECOND);
	Test_assert(t, "zero timeout ready zero", ready == 0);

	if(!Test_assert(t, "poll 1ns timeout", SocketPoller_poll(&poller, 1, &ready, &t->err)))
		return;

	Test_assert(t, "1ns timeout ready zero", ready == 0);

	IpAddress bAddr = { .family = EAddressFamily_IPv4, .port = 0 };

	if(!Test_assert(t, "b address", UdpSocket_localAddress(&b, &bAddr, &t->err)))
		return;

	const C8 probe[] = "ready";
	Buffer probeBuf = Buffer_createRefConst(probe, sizeof(probe));

	if(!Test_assert(t, "probe send", UdpSocket_sendTo(&a, &probeBuf, &bAddr, &t->err)))
		return;

	if(!Test_assert(t, "probe arrived",
		SocketPoller_poll(&poller, SECOND, &ready, &t->err) && ready == 1 &&
		(poller.entries[1].ready & ESocketEvent_Read)
	))
		return;

	{
		start = Time_now();

		if(!Test_assert(t, "poll huge timeout", SocketPoller_poll(&poller, (U64) 1 << 62, &ready, &t->err)))
			return;

		Test_assert(t, "huge timeout at once", Time_now() - start < SECOND);
		Test_assert(t, "huge timeout ready one", ready == 1);
	}

	Test_assert(t, "read only reports read", poller.entries[1].ready & ESocketEvent_Read);
	Test_assert(t, "read only not write", !(poller.entries[1].ready & ESocketEvent_Write));

	U8 drain[16];
	Buffer drainBuf = Buffer_createRef(drain, sizeof(drain));
	IpAddress drainSender = { .family = EAddressFamily_IPv4, .port = 0 };
	Bool drainTruncated = false;
	U64 drainReceived = 0;

	if(!Test_assert(t, "drain probe", UdpSocket_receiveFrom(
		&b, drainBuf, &drainReceived, &drainSender, &drainTruncated, &t->err
	)))
		return;

	if(!Test_assert(t, "drained poll", SocketPoller_poll(&poller, 0, &ready, &t->err)))
		return;

	Test_assert(t, "drained ready none", ready == 0 && !poller.entries[1].ready);

	const Allocator oom = { .ptr = (void *) alloc, .alloc = _failAlloc, .free = _failFree };
	net::Poller oomPollerOwner;
	SocketPoller &oomPoller = *oomPollerOwner.raw();
	err = Error_none();
	Test_assert(t, "create oom fails",
		!SocketPoller_create(&oomPoller, 4, &oom, &err) &&
		networkError(err, EGenericError_OutOfMemory, 0, 0)
	);

	Test_assert(t, "create oom zeroed", oomPoller.entries == NULL && oomPoller.count == 0);

	net::Poller growPollerOwner;
	SocketPoller &growPoller = *growPollerOwner.raw();

	if(!Test_assert(t, "grow poller create", SocketPoller_create(&growPoller, 2, alloc, &t->err)))
		return;

	U32 growIndex = 0;

	if(!Test_assert(t, "grow add", SocketPoller_add(
		&growPoller, a.handle, ESocketEvent_Read, NULL, &growIndex, &t->err
	)))
		return;

	if(!Test_assert(t, "grow prime poll", SocketPoller_poll(&growPoller, 0, &ready, &t->err)))
		return;

	if(!Test_assert(t, "grow add second", SocketPoller_add(
		&growPoller, b.handle, ESocketEvent_Read, NULL, &growIndex, &t->err
	)))
		return;

	growPoller.alloc = &oom;
	err = Error_none();
	Test_assert(t, "grow oom fails",
		!SocketPoller_poll(&growPoller, 0, &ready, &err) &&
		networkError(err, EGenericError_OutOfMemory, 0, 0)
	);

	Test_assert(t, "grow oom scratch null", growPoller.scratch.ptr == NULL);

	growPoller.scratch = Buffer_createNull();
	growPoller.alloc = alloc;
	SocketPoller_free(&growPoller);

	if(!Test_assert(t, "add a for nval", SocketPoller_add(
		&poller, a.handle, ESocketEvent_Read, NULL, &indexA, &t->err
	)))
		return;

	UdpSocket_close(&a);

	err = Error_none();

	if(!Test_assert(t, "nval poll", SocketPoller_poll(&poller, 0, &ready, &err)))
		return;

	Test_assert(t, "nval ready one", ready == 1);
	Test_assert(t, "nval error flag", poller.entries[indexA].ready & ESocketEvent_Error);
	Test_assert(t, "nval not read", !(poller.entries[indexA].ready & ESocketEvent_Read));

	err = Error_none();
	Test_assert(t, "add closed handle fails",
		!SocketPoller_add(&poller, a.handle, ESocketEvent_Read, NULL, &dup, &err) &&
		networkError(err, EGenericError_InvalidParameter, 1)
	);

	for(U32 mode = 0; mode < 2; ++mode) {

		int fds[2];

		if(!Test_assert(t, "pipe create", pipe(fds) == 0))
			return;

		//Both ends go above the standard descriptors: with stdin closed pipe() hands out 0, which
		// SocketPoller_add refuses.
		const int readFd = fcntl(fds[0], F_DUPFD, 3);
		const int writeFd = fcntl(fds[1], F_DUPFD, 3);
		close(fds[0]);
		close(fds[1]);

		net::Poller hup;
		U32 slot = 0;
		U32 count = 0;
		const U32 wanted = mode ? ESocketEvent_Write : ESocketEvent_Read;
		const U32 expected = mode ? ESocketEvent_Error : ESocketEvent_Read;
		Test_assert(t, mode ? "write hangup" : "read hangup",
			!close(writeFd) && hup.create(1, alloc, &t->err) && hup.add(readFd, wanted, NULL, &slot, &t->err) &&
			hup.poll(0, &count, &t->err) && count == 1 && (hup.entry(slot).ready & expected) &&
			(!mode || !(hup.entry(slot).ready & ESocketEvent_Read))
		);

		close(readFd);
	}

	SocketPoller_free(&poller);
	Test_assert(t, "free zeroes", !poller.count && !poller.entries);

	LoopbackPair pair;

	if(!Test_assert(t, "reset pair", pair.open(t, any)))
		return;

	const Buffer byte = Buffer_createRefConst("x", 1);
	U64 sent = 0;

	if(!Test_assert(t, "unread byte", pair.client.send(&byte, &sent, &t->err) && sent == 1 &&
		pair.wait(t, pair.server.raw()->handle, ESocketEvent_Read)
	))
		return;

	pair.server.close();
	net::Poller reset;
	U32 index = 0;

	if(!Test_assert(t, "reset ready",
		reset.create(1, alloc, &t->err) &&
		reset.add(pair.client.raw()->handle, ESocketEvent_Read, NULL, &index, &t->err) &&
		reset.poll(SECOND, &ready, &t->err) && ready == 1 && reset.entry(index).ready
	))
		return;

	Test_assert(t, "reset write reports error", reset.modify(index, ESocketEvent_Write, &t->err) &&
		reset.poll(0, &ready, &t->err) && ready == 1 && (reset.entry(index).ready & ESocketEvent_Error)
	);

	U8 in[4];
	U64 received = 0;
	Bool peer = false;
	err = Error_none();
	Test_assert(t, "reset receive", !pair.client.receive(Buffer_createRef(in, sizeof(in)), &received, &peer, &err) &&
		networkError(err, EGenericError_PlatformError, 0, 1) && err.paramValue0 == ECONNRESET
	);
}
