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

	//Full comparison for the "output untouched" rows: family, port, scope id and all sixteen bytes.
	static c::Bool _sameAddress(const c::IpAddress *a, const c::IpAddress *b) {

		if(a->family != b->family || a->port != b->port || a->scopeId != b->scopeId)
			return false;

		for(c::U32 i = 0; i < 16; ++i)
			if(a->bytes[i] != b->bytes[i])
				return false;

		return true;
	}

	//IpAddress_parse refusal row: fails with InvalidParameter and leaves the output address untouched.
	#define PARSE_REFUSED(name, text) do {\
		err = c::Error_none();\
		c::IpAddress kept = sentinel;\
		Test_assert(t, name, !c::IpAddress_parse(c::CharString_createRefCStrConst(text), &kept, &err));\
		Test_assert(t, name " kind", err.genericError == c::EGenericError_InvalidParameter);\
		Test_assert(t, name " untouched", _sameAddress(&kept, &sentinel));\
	} while(false)

	//Allocator that always fails, for the out-of-memory rows.
	static c::Bool _failAlloc(void *allocator, c::U64 length, c::Buffer *output, c::Error *e_rr) {

		(void) allocator;
		(void) length;
		(void) output;

		if(e_rr)
			*e_rr = c::Error_outOfMemory(0, "_failAlloc() simulated OOM");

		return false;
	}

	static void _failFree(void *allocator, c::Buffer buf) {

		const c::Allocator *real = (const c::Allocator *) allocator;

		if(real && buf.ptr)
			real->free(real->ptr, buf);
	}

	//The address rows. Every platform runs these: parse and toString are generic now, so the same
	// oracle pins them on unix, windows and web alike.
	static void Test_networkAddressRows(c::Test *t) {

		Test_setModule(t, "Network/Address");

		c::IpAddress address = { .family = c::EAddressFamily_IPv4, .port = 0 };

		Test_assert(t, "parse v4", c::IpAddress_parse(
			c::CharString_createRefCStrConst("127.0.0.1:4242"), &address, &t->err
		));

		Test_assert(t, "v4 family", address.family == c::EAddressFamily_IPv4);
		Test_assert(t, "v4 bytes", address.bytes[0] == 127 && address.bytes[3] == 1);
		Test_assert(t, "v4 port", address.port == 4242);

		Test_assert(t, "parse v6", c::IpAddress_parse(
			c::CharString_createRefCStrConst("[::1]:80"), &address, &t->err
		));

		Test_assert(t, "v6 family", address.family == c::EAddressFamily_IPv6);
		Test_assert(t, "v6 port", address.port == 80);
		Test_assert(t, "v6 first byte", address.bytes[15] == 1);

		Test_assert(t, "parse v6 scope", c::IpAddress_parse(
			c::CharString_createRefCStrConst("[fe80::1%2]:9"), &address, &t->err
		));

		Test_assert(t, "v6 scope id", address.scopeId == 2);

		//Rejected forms: each fails with InvalidParameter and leaves the output address untouched.

		const c::IpAddress sentinel = c::IpAddress_v4(192, 0, 2, 1, 53);
		c::Error err = c::Error_none();

		PARSE_REFUSED("reject octet > 255", "999.1.1.1:80");
		PARSE_REFUSED("reject no port", "1.2.3.4");
		PARSE_REFUSED("reject empty port", "1.2.3.4:");
		PARSE_REFUSED("reject port overflow", "1.2.3.4:65536");

		//A bare IPv6 with a port always hits the "needs brackets" branch, whether it is zone-less,
		// unbracketed or zoned; one row pins that branch.
		PARSE_REFUSED("reject bare v6", "::1:80");

		PARSE_REFUSED("reject unterminated bracket", "[::1:80");
		PARSE_REFUSED("reject text", "example.com:80");
		PARSE_REFUSED("reject empty", "");

		//Zone forms that are not a bare v6: a non-numeric zone, an empty zone and a scope id that
		// overflows U32 are all refused, as is a bracketed or zoned IPv4.
		PARSE_REFUSED("reject non-numeric zone", "[fe80::1%eth0]:9");
		PARSE_REFUSED("reject empty zone", "[fe80::1%]:9");
		PARSE_REFUSED("reject scope overflow", "[fe80::1%4294967296]:9");
		PARSE_REFUSED("reject bracketed v4", "[1.2.3.4]:80");
		PARSE_REFUSED("reject zoned v4", "1.2.3.4%1:80");

		//Host length boundary: 64 chars is refused outright, 63 chars reaches the numeric parser.
		c::C8 host64[80];
		c::C8 host63[80];

		for(c::U64 i = 0; i < 64; ++i) {

			host64[i] = 'a';
			if(i < 63)
				host63[i] = 'a';
		}

		host64[64] = ':'; host64[65] = '8'; host64[66] = '0'; host64[67] = '\0';
		host63[63] = ':'; host63[64] = '8'; host63[65] = '0'; host63[66] = '\0';

		PARSE_REFUSED("reject host 64 chars", host64);
		PARSE_REFUSED("reject host 63 chars", host63);

		PARSE_REFUSED("reject non-numeric port", "1.2.3.4:http");

		//An embedded NUL in the host text must be refused: the parser reads the whole sized string,
		// not just up to the first NUL, so "[::1\0junk]:80" cannot smuggle a valid address past it.
		{
			const c::C8 nulHost[] = { '[', ':', ':', '1', '\0', 'j', 'u', 'n', 'k', ']', ':', '8', '0' };
			err = c::Error_none();
			c::IpAddress kept = sentinel;
			Test_assert(t, "reject embedded NUL", !c::IpAddress_parse(
				c::CharString_createRefSizedConst(nulHost, sizeof(nulHost), false), &kept, &err
			));

			Test_assert(t, "reject embedded NUL kind", err.genericError == c::EGenericError_InvalidParameter);
			Test_assert(t, "reject embedded NUL untouched", _sameAddress(&kept, &sentinel));
		}

		//Round trips through toString.

		const c::Allocator *alloc = t->alloc;

		c::IpAddress v4 = c::IpAddress_v4(10, 20, 30, 40, 8080);
		c::CharString text = c::CharString_createNull();
		Test_assert(t, "toString v4", c::IpAddress_toString(&v4, alloc, &text, &t->err));
		c::IpAddress back = { .family = c::EAddressFamily_IPv4, .port = 0 };
		Test_assert(t, "reparse v4", c::IpAddress_parse(text, &back, &t->err));
		Test_assert(t, "v4 round trip", back.family == c::EAddressFamily_IPv4 && back.port == 8080 &&
			back.bytes[0] == 10 && back.bytes[1] == 20 && back.bytes[2] == 30 && back.bytes[3] == 40
		);

		c::CharString_free(&text, alloc);

		c::IpAddress v6 = { .family = c::EAddressFamily_IPv6, .port = 9000 };
		v6.bytes[15] = 1;
		Test_assert(t, "toString v6", c::IpAddress_toString(&v6, alloc, &text, &t->err));

		//The exact text: the printer compresses the zero run, and a round trip alone would not notice
		// a printer that drops the compression, so the compressed form is asserted by name.
		Test_assert(t, "v6 compressed text",
			c::CharString_equalsCString(&text, "[::1]:9000", c::EStringCase_Sensitive)
		);

		Test_assert(t, "reparse v6", c::IpAddress_parse(text, &back, &t->err));
		Test_assert(t, "v6 round trip", back.family == c::EAddressFamily_IPv6 && back.port == 9000 && back.bytes[15] == 1);
		c::CharString_free(&text, alloc);

		//IPv6 with a port is bracketed (docs/network.md); the bare zoned form would split its port
		// at the wrong colon, so the bracketed form is the one that parses.

		Test_assert(t, "bracketed zoned v6 with port",
			c::IpAddress_parse(c::CharString_createRefCStrConst("[fe80::1%2]:9"), &back, &t->err)
		);

		Test_assert(t, "bracketed scope and port",
			back.family == c::EAddressFamily_IPv6 && back.scopeId == 2 && back.port == 9
		);

		//The scoped address prints back with its zone, compressed: "[fe80::1%2]:9".

		c::IpAddress scoped = { .family = c::EAddressFamily_IPv6, .port = 9 };
		scoped.bytes[0] = 0xfe;
		scoped.bytes[1] = 0x80;
		scoped.bytes[15] = 1;
		scoped.scopeId = 2;

		c::CharString scopedText = c::CharString_createNull();
		Test_assert(t, "toString scoped", c::IpAddress_toString(&scoped, alloc, &scopedText, &t->err));
		Test_assert(t, "scoped text",
			c::CharString_equalsCString(&scopedText, "[fe80::1%2]:9", c::EStringCase_Sensitive)
		);

		c::CharString_free(&scopedText, alloc);

		//Accepted boundary values: the largest numeric scope id, the largest valid port next to the
		// refused 65536 above, and port 0, which the parser accepts.

		Test_assert(t, "parse max scope", c::IpAddress_parse(
			c::CharString_createRefCStrConst("[fe80::1%4294967295]:9"), &address, &t->err
		));

		Test_assert(t, "max scope id", address.scopeId == 0xFFFFFFFF);

		Test_assert(t, "parse port 65535", c::IpAddress_parse(
			c::CharString_createRefCStrConst("1.2.3.4:65535"), &address, &t->err
		));

		Test_assert(t, "port 65535", address.port == 65535);

		Test_assert(t, "parse port 0", c::IpAddress_parse(
			c::CharString_createRefCStrConst("1.2.3.4:0"), &address, &t->err
		));

		Test_assert(t, "port 0", address.port == 0);

		//A NULL e_rr must be tolerated on the success path: the call still reports success and the
		// result is still written.

		Test_assert(t, "parse NULL e_rr", c::IpAddress_parse(
			c::CharString_createRefCStrConst("127.0.0.1:4242"), &address, NULL
		));

		Test_assert(t, "parse NULL e_rr port", address.port == 4242);

		c::CharString nullErrText = c::CharString_createNull();
		Test_assert(t, "toString NULL e_rr", c::IpAddress_toString(&address, alloc, &nullErrText, NULL));
		c::CharString_free(&nullErrText, alloc);

		//A NULL output pointer is refused with NullPointer, not a crash.

		err = c::Error_none();
		Test_assert(t, "parse NULL address refused", !c::IpAddress_parse(
			c::CharString_createRefCStrConst("1.2.3.4:80"), NULL, &err
		));

		Test_assert(t, "parse NULL address kind", err.genericError == c::EGenericError_NullPointer);

		//toString under a failing allocator: the first string alloc fails and the result is left
		// null, so there is nothing allocated and nothing to free.

		const c::Allocator oom = { .ptr = (void *) alloc, .alloc = _failAlloc, .free = _failFree };
		c::CharString oomText = c::CharString_createNull();
		err = c::Error_none();
		Test_assert(t, "toString oom fails", !c::IpAddress_toString(&v4, &oom, &oomText, &err));
		Test_assert(t, "toString oom kind", err.genericError == c::EGenericError_OutOfMemory);
		Test_assert(t, "toString oom result null", oomText.ptr == NULL);
	}

}}
