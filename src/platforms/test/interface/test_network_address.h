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

//platforms/test/interface/test_network_address.h
//Shared IpAddress_parse/toString rows and OOM allocator helpers, run by every platform's network TU.

#pragma once

#include "platforms/network.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/string_read.h"

	static Bool _sameAddress(const IpAddress *a, const IpAddress *b) {

		if(a->family != b->family || a->port != b->port || a->scopeId != b->scopeId)
			return false;

		return Buffer_eq(
			Buffer_createRefConst(a->bytes, sizeof(a->bytes)), Buffer_createRefConst(b->bytes, sizeof(b->bytes))
		);
	}

	static Bool networkError(const Error &err, EGenericError kind, U32 paramId = 0, U32 subId = 0) {
		return err.genericError == kind && err.paramId == paramId && err.errorSubId == subId;
	}

	static void parseRefused(Test *t, const C8 *name, StringView text, U32 subId) {

		const IpAddress sentinel = IpAddress_v4(192, 0, 2, 1, 53);
		IpAddress kept = sentinel;
		Error err = Error_none();
		Test_assert(t, name, !IpAddress_parse(text.handle(), &kept, &err) &&
			networkError(err, EGenericError_InvalidParameter, 0, subId) && _sameAddress(&kept, &sentinel)
		);
	}

	static Bool _failAlloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

		(void) allocator;
		(void) length;
		(void) output;
		if(e_rr)
			*e_rr = Error_outOfMemory(0, "_failAlloc() simulated OOM");

		return false;
	}

	static void _failFree(void *allocator, Buffer buf) {
		const Allocator *real = (const Allocator *) allocator;

		if(real && buf.ptr)
			real->free(real->ptr, buf);
	}

	static inline void Test_networkAddressRows(Test *t) {

		Test_setModule(t, "Network/Address");

		IpAddress address = { .family = EAddressFamily_IPv4, .port = 0 };

		Test_assert(t, "parse v4", IpAddress_parse(
			StringView("127.0.0.1:4242").handle(), &address, &t->err
		));

		Test_assert(t, "v4 family", address.family == EAddressFamily_IPv4);
		Test_assert(t, "v4 bytes", address.bytes[0] == 127 && address.bytes[3] == 1);
		Test_assert(t, "v4 port", address.port == 4242);

		Test_assert(t, "parse v6", IpAddress_parse(
			StringView("[::1]:80").handle(), &address, &t->err
		));

		Test_assert(t, "v6 family", address.family == EAddressFamily_IPv6);
		Test_assert(t, "v6 port", address.port == 80);
		IpAddress loopback = { .family = EAddressFamily_IPv6, .port = 80 };
		loopback.bytes[15] = 1;
		Test_assert(t, "v6 loopback", _sameAddress(&address, &loopback));

		Test_assert(t, "parse v6 scope", IpAddress_parse(
			StringView("[fe80::1%2]:9").handle(), &address, &t->err
		));

		Test_assert(t, "v6 scope id", address.scopeId == 2);

		parseRefused(t, "reject octet > 255", "999.1.1.1:80", 9);
		parseRefused(t, "reject no port", "1.2.3.4", 1);
		parseRefused(t, "reject empty port", "1.2.3.4:", 1);
		parseRefused(t, "reject port overflow", "1.2.3.4:65536", 3);

		parseRefused(t, "reject bare v6", "::1:80", 6);

		parseRefused(t, "reject unterminated bracket", "[::1:80", 4);
		parseRefused(t, "reject text", "example.com:80", 9);
		parseRefused(t, "reject empty", "", 0);

		parseRefused(t, "reject non-numeric zone", "[fe80::1%eth0]:9", 7);
		parseRefused(t, "reject empty zone", "[fe80::1%]:9", 7);
		parseRefused(t, "reject scope overflow", "[fe80::1%4294967296]:9", 7);
		parseRefused(t, "reject bracketed v4", "[1.2.3.4]:80", 8);
		parseRefused(t, "reject zoned v4", "1.2.3.4%1:80", 8);

		String host(*t->alloc);

		if(!Test_assert(t, "long host", host.createRepeated('a', 64, &t->err) && host.append(":80", &t->err)))
			return;

		parseRefused(t, "reject host 64 chars", host, 5);
		parseRefused(t, "reject host 63 chars", host.data() + 1, 9);
		parseRefused(t, "reject non-numeric port", "1.2.3.4:http", 3);

		{
			const C8 nulHost[] = { '[', ':', ':', '1', '\0', 'j', 'u', 'n', 'k', ']', ':', '8', '0' };
			parseRefused(t, "reject embedded NUL", StringView(nulHost, sizeof(nulHost)), 2);
		}

		const Allocator *alloc = t->alloc;

		IpAddress v4 = IpAddress_v4(10, 20, 30, 40, 8080);
		String v4Text(*alloc);
		Test_assert(t, "toString v4", IpAddress_toString(&v4, alloc, &v4Text.handle(), &t->err));
		IpAddress back = { .family = EAddressFamily_IPv4, .port = 0 };
		Test_assert(t, "reparse v4", IpAddress_parse(v4Text.handle(), &back, &t->err));
		Test_assert(t, "v4 round trip", _sameAddress(&back, &v4));

		IpAddress v6 = { .family = EAddressFamily_IPv6, .port = 9000 };
		v6.bytes[15] = 1;
		String v6Text(*alloc);
		Test_assert(t, "toString v6", IpAddress_toString(&v6, alloc, &v6Text.handle(), &t->err));

		Test_assert(t, "v6 compressed text",
			v6Text == StringView("[::1]:9000")
		);

		Test_assert(t, "reparse v6", IpAddress_parse(v6Text.handle(), &back, &t->err));
		Test_assert(t, "v6 round trip", _sameAddress(&back, &v6));

		Test_assert(t, "bracketed zoned v6 with port",
			IpAddress_parse(StringView("[fe80::1%2]:9").handle(), &back, &t->err)
		);

		Test_assert(t, "bracketed scope and port",
			back.family == EAddressFamily_IPv6 && back.scopeId == 2 && back.port == 9
		);

		IpAddress scoped = { .family = EAddressFamily_IPv6, .port = 9 };
		scoped.bytes[0] = 0xfe;
		scoped.bytes[1] = 0x80;
		scoped.bytes[15] = 1;
		scoped.scopeId = 2;

		String scopedText(*alloc);
		Test_assert(t, "toString scoped", IpAddress_toString(&scoped, alloc, &scopedText.handle(), &t->err));
		Test_assert(t, "scoped text",
			scopedText == StringView("[fe80::1%2]:9")
		);

		Test_assert(t, "parse max scope", IpAddress_parse(
			StringView("[fe80::1%4294967295]:9").handle(), &address, &t->err
		));

		Test_assert(t, "max scope id", address.scopeId == 0xFFFFFFFF);

		Test_assert(t, "parse port 65535", IpAddress_parse(
			StringView("1.2.3.4:65535").handle(), &address, &t->err
		));

		Test_assert(t, "port 65535", address.port == 65535);

		Test_assert(t, "parse port 0", IpAddress_parse(
			StringView("1.2.3.4:0").handle(), &address, &t->err
		));

		Test_assert(t, "port 0", address.port == 0);

		Test_assert(t, "parse NULL e_rr", IpAddress_parse(
			StringView("127.0.0.1:4242").handle(), &address, NULL
		));

		Test_assert(t, "parse NULL e_rr port", address.port == 4242);

		String nullErrText(*alloc);
		Test_assert(t, "toString NULL e_rr", IpAddress_toString(&address, alloc, &nullErrText.handle(), NULL));

		Error err = Error_none();
		Test_assert(t, "parse NULL address refused",
			!IpAddress_parse(StringView("1.2.3.4:80").handle(), NULL, &err) &&
			networkError(err, EGenericError_NullPointer, 1)
		);

		err = Error_none();
		Test_assert(t, "format populated text",
			!IpAddress_toString(&v4, alloc, &v4Text.handle(), &err) &&
			networkError(err, EGenericError_InvalidOperation) && v4Text == "10.20.30.40:8080"
		);

		String empty(*alloc);
		err = Error_none();
		Test_assert(t, "format null address", !IpAddress_toString(NULL, alloc, &empty.handle(), &err) &&
			networkError(err, EGenericError_NullPointer)
		);

		err = Error_none();
		Test_assert(t, "format null allocator", !IpAddress_toString(&v4, NULL, &empty.handle(), &err) &&
			networkError(err, EGenericError_NullPointer, 1)
		);

		err = Error_none();
		Test_assert(t, "format null result", !IpAddress_toString(&v4, alloc, NULL, &err) &&
			networkError(err, EGenericError_NullPointer, 2)
		);

		IpAddress invalid{};
		invalid.family = EAddressFamily_Count;
		err = Error_none();
		Test_assert(t, "format invalid family",
			!IpAddress_toString(&invalid, alloc, &empty.handle(), &err) &&
			networkError(err, EGenericError_InvalidEnum) && !empty.handle().ptr
		);

		const Allocator oom = { .ptr = (void *) alloc, .alloc = _failAlloc, .free = _failFree };
		String oomText(oom);
		err = Error_none();
		Test_assert(t, "toString oom fails",
			!IpAddress_toString(&v4, &oom, &oomText.handle(), &err) &&
			networkError(err, EGenericError_OutOfMemory, 0, 0)
		);

		Test_assert(t, "toString oom result null", oomText.handle().ptr == NULL);
	}
}}
