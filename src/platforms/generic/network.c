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

//platforms/generic/network.c
//
//IpAddress_parse and IpAddress_toString: pure endpoint text with no sockets in sight, so they
// live in generic code and behave the same on every platform; the windows and web builds carry a
// socket stub only. The parsing is hand-written on purpose: the numeric forms below are this API's
// own contract (network.h), not whatever the platform's inet_pton happens to accept, and the web
// and windows builds have no inet_pton/inet_ntop surface to lean on.

#include "platforms/network.h"
#include "types/base/string_read.h"

//The largest numeric endpoint text: IPv6 full form, zone, brackets, port.
#define MAX_ADDRESS_TEXT 64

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

//One dotted-quad part: 1 to 3 decimal digits with a value at most 255.
static Bool _parseIPv4Part(CharString text, U64 start, U64 length, U32 *value) {

	if(length == 0 || length > 3)
		return false;

	U32 result = 0;

	for(U64 i = 0; i < length; ++i) {

		const C8 c = CharString_getAt(text, start + i);

		if(c < '0' || c > '9')
			return false;

		result = result * 10 + (U32) (c - '0');
	}

	if(result > 255)
		return false;

	*value = result;
	return true;
}

//Dotted-quad IPv4 text ("127.0.0.1") into 4 bytes; anything else is false.
static Bool _parseIPv4Text(CharString text, U8 bytes[4]) {

	U64 partStart = 0;

	for(U64 part = 0; part < 4; ++part) {

		U64 end = partStart;

		while(end < CharString_length(text) && CharString_getAt(text, end) != '.')
			++end;

		U32 value = 0;

		if(!_parseIPv4Part(text, partStart, end - partStart, &value))
			return false;
		bytes[part] = (U8) value;

		if(part < 3) {

			if(end >= CharString_length(text))
				return false;
			partStart = end + 1;
		}
		else if(end != CharString_length(text))
			return false;
	}

	return true;
}

//One hex digit's value, or -1 when c is not a hex digit.
static I32 _hexDigit(C8 c) {

	if(c >= '0' && c <= '9')
		return c - '0';
	if(c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if(c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

//IPv6 text into 16 bytes: up to 8 groups of 1 to 4 hex digits separated by colons, one "::"
// standing in for a run of zero groups, and a dotted quad allowed as the last two groups (the
// IPv4-mapped form "::ffff:127.0.0.1"). Embedded NULs were refused by the caller already.
static Bool _parseIPv6Text(CharString text, U8 bytes[16]) {

	U32 groups[8];
	U32 groupCount = 0;
	I32 compressionAt = -1;
	const U64 length = CharString_length(text);
	U64 i = 0;

	while(i < length) {

		//"::" stands in for a run of zero groups, at most once per address.
		if(CharString_getAt(text, i) == ':' && i + 1 < length && CharString_getAt(text, i + 1) == ':') {

			if(compressionAt >= 0)
				return false;
			compressionAt = (I32) groupCount;

			i += 2;

			//After "::" only a group or the end may follow; a third colon is a syntax error.
			if(i < length && CharString_getAt(text, i) == ':')
				return false;
			continue;
		}

		//A single colon is a group separator: valid only between two groups, so something must
		// precede it and a group must follow. A leading or trailing single colon is refused.
		if(CharString_getAt(text, i) == ':') {

			if(groupCount == 0 && compressionAt < 0)
				return false;
			if(i + 1 >= length)
				return false;
			i += 1;
			continue;
		}

		//A group ends at the next colon, at a dot (the start of a dotted quad) or at the end.
		const U64 groupStart = i;

		while(i < length && CharString_getAt(text, i) != ':' && CharString_getAt(text, i) != '.')
			++i;

		//A dot after the group's first characters makes it a dotted quad: four decimal parts of
		// at most three digits each, occupying the last two groups and with nothing after them.
		if(i < length && CharString_getAt(text, i) == '.') {

			U32 quad[4];
			U64 pos = groupStart;

			for(U32 part = 0; part < 4; ++part) {

				const U64 partStart = pos;

				while(pos < length && CharString_getAt(text, pos) != '.')
					++pos;

				if(!_parseIPv4Part(text, partStart, pos - partStart, &quad[part]))
					return false;

				if(part < 3) {

					if(pos >= length)
						return false;
					pos += 1;
				}
				else if(pos != length)
					return false;
			}

			if(groupCount + 2 > 8)
				return false;

			groups[groupCount++] = (quad[0] << 8) | quad[1];
			groups[groupCount++] = (quad[2] << 8) | quad[3];
			i = pos;
			continue;
		}

		//A plain hex group of 1 to 4 digits.
		const U64 groupLength = i - groupStart;

		if(groupLength == 0 || groupLength > 4)
			return false;

		U32 value = 0;

		for(U64 g = 0; g < groupLength; ++g) {

			const I32 digit = _hexDigit(CharString_getAt(text, groupStart + g));

			if(digit < 0)
				return false;
			value = value * 16 + (U32) digit;
		}

		if(groupCount >= 8)
			return false;
		groups[groupCount++] = value;
	}

	if(groupCount > 8)
		return false;

	//Without a compression the address must carry exactly 8 groups.
	if(compressionAt < 0) {

		if(groupCount != 8)
			return false;

		for(U32 g = 0; g < 8; ++g) {

			bytes[g * 2] = (U8) (groups[g] >> 8);
			bytes[g * 2 + 1] = (U8) groups[g];
		}

		return true;
	}

	//"::" stands in for the groups between the ones before and after it; at least one group
	// must be missing, so the explicit groups must leave room for it.
	const U32 before = (U32) compressionAt;
	const U32 after = groupCount - before;

	if(before + after >= 8)
		return false;

	for(U32 g = 0; g < before; ++g) {

		bytes[g * 2] = (U8) (groups[g] >> 8);
		bytes[g * 2 + 1] = (U8) groups[g];
	}

	for(U32 g = 0; g < after; ++g) {

		const U32 slot = 8 - after + g;

		bytes[slot * 2] = (U8) (groups[before + g] >> 8);
		bytes[slot * 2 + 1] = (U8) groups[before + g];
	}

	return true;
}

Bool IpAddress_parse(CharString text, IpAddress *address, Error *e_rr) {

	Bool s_uccess = true;

	if(!address)
		retError(clean, Error_nullPointer(0, "IpAddress_parse()::address NULL"));

	//A CharString carries its length, so text may hold NUL bytes; every form below reads the
	// text as a whole, and an embedded NUL would silently cut a host in half ("[::1\0junk]:80"
	// must not parse as "::1"), so any NUL anywhere refuses the address.
	for(U64 i = 0; i < CharString_length(text); ++i) {
		if(CharString_getAt(text, i) == '\0')
			retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() embedded NUL in address text"));
	}

	CharString host = CharString_createNull();

	CharString port = CharString_createNull();

	gotoIfError3(clean, _splitHostPort(text, &host, &port, e_rr));

	U64 portValue = 0;

	if(!CharString_parseDec(port, &portValue) || portValue > 65535)
		retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() port out of range or not numeric"));

	//The result is built locally and written to *address only on success: a failed parse leaves
	// the caller's address untouched, so a kept previous value stays a valid address (network.h).
	IpAddress parsed = { .family = EAddressFamily_IPv4, .port = (U16) portValue };

	Bool bracketed = CharString_getAt(host, 0) == '[';

	if(bracketed) {

		if(CharString_getAt(host, CharString_length(host) - 1) != ']')
			retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() unterminated IPv6 bracket"));
		host = CharString_createRefAutoConst(host.ptr + 1, CharString_length(host) - 2);
	}

	//A zone (fe80::1%2) is supported only as a numeric scope id, and only after stripping
	// brackets; names are not resolved anywhere in this API.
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

	if(CharString_length(host) >= MAX_ADDRESS_TEXT)
		retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() address text too long"));

	U8 bytes[16];

	if(_parseIPv6Text(host, bytes)) {

		if(!bracketed)
			retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() IPv6 with a port needs brackets"));

		parsed.family = EAddressFamily_IPv6;
		for(U64 i = 0; i < 16; ++i)
			parsed.bytes[i] = bytes[i];

		if(percent) {

			U64 scope = 0;

			if(CharString_isEmpty(zone) || !CharString_parseDec(zone, &scope) || scope > 0xFFFFFFFF)
				retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() zone is not a numeric scope id"));
			parsed.scopeId = (U32) scope;
		}
	}
	else if(_parseIPv4Text(host, bytes)) {

		if(bracketed || percent)
			retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() IPv4 cannot be bracketed or zoned"));

		for(U64 i = 0; i < 4; ++i)
			parsed.bytes[i] = bytes[i];
	}
	else
		retError(clean, Error_invalidParameter(0, 0, "IpAddress_parse() not a numeric IPv4 or IPv6 address"));

	*address = parsed;
	return true;

clean:
	return s_uccess;
}

//IPv6 groups in lowercase hex with leading zeros stripped, the longest run of zero groups (2 or
// more, leftmost on a tie) compressed to "::", which is the form the parse rows pin.
static Bool _appendIPv6Text(const U8 bytes[16], CharString *result, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	//The longest run of all-zero groups worth compressing (2 or more); on a tie the leftmost
	// wins, matching the inet_ntop output the rows were pinned against.
	I32 bestStart = -1;
	U32 bestLength = 0;
	I32 runStart = -1;

	for(U32 g = 0; g <= 8; ++g) {

		const Bool zero = g < 8 && bytes[g * 2] == 0 && bytes[g * 2 + 1] == 0;

		if(zero) {

			if(runStart < 0)
				runStart = (I32) g;
			continue;
		}

		if(runStart >= 0) {

			const U32 runLength = (U32) (g - runStart);

			if(runLength >= 2 && runLength > bestLength) {

				bestStart = runStart;
				bestLength = runLength;
			}
		}

		runStart = -1;
	}

	static const C8 hexDigits[] = "0123456789abcdef";
	Bool first = true;
	Bool skipSeparator = false;

	for(U32 g = 0; g < 8; ++g) {

		//At the start of the compressed run emit "::"; the separator before the first group
		// after the run is then suppressed, because "::" already ends in a colon.
		if(bestStart >= 0 && (U32) g == (U32) bestStart) {

			gotoIfError3(clean, CharString_append(result, ':', alloc, e_rr));
			gotoIfError3(clean, CharString_append(result, ':', alloc, e_rr));
			skipSeparator = true;
			continue;
		}

		//Groups inside the compressed run are not printed.
		if(bestStart >= 0 && (U32) g > (U32) bestStart && (U32) g < (U32) bestStart + bestLength)
			continue;

		if(!first && !skipSeparator)
			gotoIfError3(clean, CharString_append(result, ':', alloc, e_rr));

		first = false;
		skipSeparator = false;

		const U32 value = ((U32) bytes[g * 2] << 8) | bytes[g * 2 + 1];

		//Leading zeros are stripped and at least one digit remains: "db8" and "0", never
		// "0db8" and "".
		C8 digits[4];
		U64 digitCount = 0;
		U32 digit = value;

		do {
			digits[digitCount++] = hexDigits[digit & 0xF];
			digit >>= 4;
		} while(digit != 0);

		while(digitCount > 0)
			gotoIfError3(clean, CharString_append(result, digits[--digitCount], alloc, e_rr));
	}

	return true;

clean:
	return s_uccess;
}

Bool IpAddress_toString(const IpAddress *address, const Allocator *alloc, CharString *result, Error *e_rr) {

	Bool s_uccess = true;

	*result = CharString_createNull();
	CharString portText = CharString_createNull();
	CharString scopeText = CharString_createNull();
	CharString partText = CharString_createNull();

	gotoIfError3(clean, CharString_create('\0', 0, alloc, result, e_rr));

	if(address->family == EAddressFamily_IPv4) {

		//Dotted decimal, one createDec per byte; the inet_ntop output the rows were pinned
		// against carries no leading zeros, so this matches it byte for byte.
		for(U64 i = 0; i < 4; ++i) {

			if(i > 0)
				gotoIfError3(clean, CharString_append(result, '.', alloc, e_rr));

			const CharStringCreateNumber part = { .v = address->bytes[i], .allocator = alloc, .result = &partText };

			gotoIfError3(clean, CharString_createDec(&part, e_rr));
			gotoIfError3(clean, CharString_appendString(result, &partText, alloc, e_rr));
			CharString_free(&partText, alloc);
		}
	}
	else {

		gotoIfError3(clean, CharString_append(result, '[', alloc, e_rr));
		gotoIfError3(clean, _appendIPv6Text(address->bytes, result, alloc, e_rr));

		//The scope is not part of the numeric form inet_ntop prints; parse accepts %<scopeId>,
		// so print it back inside the brackets.
		if(address->scopeId) {

			const CharStringCreateNumber scopeNumber = { .v = address->scopeId, .allocator = alloc, .result = &scopeText };

			gotoIfError3(clean, CharString_append(result, '%', alloc, e_rr));
			gotoIfError3(clean, CharString_createDec(&scopeNumber, e_rr));
			gotoIfError3(clean, CharString_appendString(result, &scopeText, alloc, e_rr));
		}

		gotoIfError3(clean, CharString_append(result, ']', alloc, e_rr));
	}

	const CharStringCreateNumber portNumber = { .v = address->port, .allocator = alloc, .result = &portText };

	gotoIfError3(clean, CharString_createDec(&portNumber, e_rr));
	gotoIfError3(clean, CharString_append(result, ':', alloc, e_rr));
	gotoIfError3(clean, CharString_appendString(result, &portText, alloc, e_rr));

	CharString_free(&portText, alloc);
	CharString_free(&scopeText, alloc);
	return true;

clean:
	CharString_free(result, alloc);
	CharString_free(&portText, alloc);
	CharString_free(&scopeText, alloc);
	CharString_free(&partText, alloc);
	return s_uccess;
}
