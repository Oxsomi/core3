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
//Pure endpoint text with no sockets in sight, so the same on every platform. The parsing is hand-written: the numeric
// forms are this API's own contract (network.h), not whatever the platform's inet_pton accepts.

#include "platforms/network.h"
#include "types/base/string_read_helper.h"

//The largest numeric endpoint text: IPv6 full form, zone, brackets, port.
static const U32 MAX_ADDRESS_TEXT = 64;

//The last colon separates the port; brackets make the IPv6 form unambiguous.
static Bool _splitHostPort(CharString text, CharString *host, CharString *port, Error *e_rr) {

	Bool s_uccess = true;

	if(CharString_isEmpty(text))
		retError(clean, Error_invalidParameter(0, 0, "_splitHostPort() empty address text"));

	const U64 last = CharString_findLastSensitive(&text, ':', 0, 0);

	if(!last || last == U64_MAX || last + 1 >= CharString_length(text))
		retError(clean, Error_invalidParameter(0, 1, "_splitHostPort() missing or empty port"));

	*host = CharString_createRefAutoConst(text.ptr, last);
	*port = CharString_createRefAutoConst(text.ptr + last + 1, CharString_length(text) - last - 1);

	return true;

clean:
	return s_uccess;
}

static Bool _parseIPv4Text(CharString text, U8 bytes[4]) {

	U64 start = 0;

	for(U32 i = 0; i < 4; ++i) {

		const U64 dot = CharString_findFirstSensitive(&text, '.', start, 0);

		if((i == 3) != (dot == U64_MAX))
			return false;

		const U64 end = dot == U64_MAX ? CharString_length(text) : dot;
		const CharString part = CharString_createRefSizedConst(text.ptr + start, end - start, false);
		U64 value = 0;

		if(end - start > 3 || !CharString_parseDec(part, &value) || value > U8_MAX)
			return false;

		bytes[i] = (U8) value;
		start = end + 1;
	}

	return true;
}

//The supplied array is zeroed for the compressed groups. A final dotted quad occupies two groups.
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

			U8 quad[4];
			const CharString tail = CharString_createRefSizedConst(text.ptr + groupStart, length - groupStart, false);

			if(groupCount > 6 || !_parseIPv4Text(tail, quad))
				return false;

			groups[groupCount++] = (quad[0] << 8) | quad[1];
			groups[groupCount++] = (quad[2] << 8) | quad[3];
			i = length;
			continue;
		}

		//A plain hex group of 1 to 4 digits.
		const U64 groupLength = i - groupStart;

		if(groupLength == 0 || groupLength > 4)
			return false;

		U32 value = 0;

		for(U64 g = 0; g < groupLength; ++g) {

			const U8 digit = C8_hex(CharString_getAt(text, groupStart + g));

			if(digit == U8_MAX)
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
		retError(clean, Error_nullPointer(1, "IpAddress_parse()::address NULL"));

	if(!text.ptr && CharString_length(text))
		retError(clean, Error_nullPointer(0, "IpAddress_parse() missing text"));

	//A NUL would silently cut a host in half ("[::1\0junk]:80" must not parse as "::1").
	if(CharString_containsSensitive(&text, '\0', 0, 0))
		retError(clean, Error_invalidParameter(0, 2, "IpAddress_parse() embedded NUL in address text"));

	CharString host = CharString_createNull();
	CharString port = CharString_createNull();

	gotoIfError3(clean, _splitHostPort(text, &host, &port, e_rr));

	U64 portValue = 0;

	if(!CharString_parseDec(port, &portValue) || portValue > 65535)
		retError(clean, Error_invalidParameter(0, 3, "IpAddress_parse() port out of range or not numeric"));

	IpAddress parsed = { .family = EAddressFamily_IPv4, .port = (U16) portValue };

	Bool bracketed = CharString_getAt(host, 0) == '[';

	if(bracketed) {
		if(CharString_getAt(host, CharString_length(host) - 1) != ']')
			retError(clean, Error_invalidParameter(0, 4, "IpAddress_parse() unterminated IPv6 bracket"));
		host = CharString_createRefSizedConst(host.ptr + 1, CharString_length(host) - 2, false);
	}

	//A zone (fe80::1%2) is supported only as a numeric scope id; names are not resolved.
	CharString zone = CharString_createNull();
	const U64 percent = CharString_findFirstSensitive(&host, '%', 0, 0);

	if(percent != U64_MAX) {
		zone = CharString_createRefSizedConst(host.ptr + percent + 1, CharString_length(host) - percent - 1, false);
		host = CharString_createRefSizedConst(host.ptr, percent, false);
	}

	if(CharString_length(host) >= MAX_ADDRESS_TEXT)
		retError(clean, Error_invalidParameter(0, 5, "IpAddress_parse() address text too long"));

	if(_parseIPv6Text(host, parsed.bytes)) {

		if(!bracketed)
			retError(clean, Error_invalidParameter(0, 6, "IpAddress_parse() IPv6 with a port needs brackets"));

		parsed.family = EAddressFamily_IPv6;

		if(percent != U64_MAX) {

			U64 scope = 0;

			if(CharString_isEmpty(zone) || !CharString_parseDec(zone, &scope) || scope > 0xFFFFFFFF)
				retError(clean, Error_invalidParameter(0, 7, "IpAddress_parse() zone is not a numeric scope id"));
			parsed.scopeId = (U32) scope;
		}
	}

	else if(_parseIPv4Text(host, parsed.bytes)) {

		if(bracketed || percent != U64_MAX)
			retError(clean, Error_invalidParameter(0, 8, "IpAddress_parse() IPv4 cannot be bracketed or zoned"));
	}

	else retError(clean, Error_invalidParameter(0, 9, "IpAddress_parse() not a numeric IPv4 or IPv6 address"));

	*address = parsed;
	return true;

clean:
	return s_uccess;
}

//Compress the leftmost longest run of at least two zero groups.
static Bool _appendIPv6Text(const U8 bytes[16], CharString *result, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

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

		gotoIfError3(clean, CharString_appendFormat(alloc, result, e_rr, "%x", value));
	}

	return true;

clean:
	return s_uccess;
}

Bool IpAddress_toString(const IpAddress *address, const Allocator *alloc, CharString *result, Error *e_rr) {

	Bool s_uccess = true;

	CharString text = CharString_createNull();

	if(!address || !alloc || !result)
		retError(clean, Error_nullPointer(!address ? 0 : !alloc ? 1 : 2, "IpAddress_toString() missing argument"));

	if(result->ptr)
		retError(clean, Error_invalidOperation(0, "IpAddress_toString() result is already in use"));

	if(address->family == EAddressFamily_IPv4) {

		const U8 *bytes = address->bytes;
		gotoIfError3(clean, CharString_format(
			alloc, &text, e_rr, "%u.%u.%u.%u:%u",
			(U32) bytes[0], (U32) bytes[1], (U32) bytes[2], (U32) bytes[3], (U32) address->port
		));
	}

	else if(address->family == EAddressFamily_IPv6) {

		gotoIfError3(clean, CharString_append(&text, '[', alloc, e_rr));
		gotoIfError3(clean, _appendIPv6Text(address->bytes, &text, alloc, e_rr));

		if(address->scopeId)
			gotoIfError3(clean, CharString_appendFormat(alloc, &text, e_rr, "%%%u", address->scopeId));

		gotoIfError3(clean, CharString_appendFormat(alloc, &text, e_rr, "]:%u", (U32) address->port));
	}

	else retError(clean, Error_invalidEnum(0, address->family, EAddressFamily_IPv6, "IpAddress_toString() family"));

	*result = text;
	return true;

clean:
	if(text.ptr)
		CharString_free(&text, alloc);
	return s_uccess;
}
