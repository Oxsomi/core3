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

//formats/tags/tags.c

#include "tags_internal.h"

//The genre table: 0-79 from the ID3v1 specification, 80-147 from the Winamp extension of 1998 and 148-191
// from Winamp 5.6. ID3v1 genre bytes and ID3v2 "(NN)" references both index it; 255 means unset and every
// index past the table answers NULL.
static const C8 *genreNames[] = {
	"Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop",
	"Jazz", "Metal", "New Age", "Oldies", "Other", "Pop", "R&B", "Rap",
	"Reggae", "Rock", "Techno", "Industrial", "Alternative", "Ska", "Death Metal", "Pranks",
	"Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal", "Jazz+Funk", "Fusion", "Trance",
	"Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise",
	"Alternative Rock", "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop", "Instrumental Rock",
	"Ethnic", "Gothic", "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance", "Dream",
	"Southern Rock", "Comedy", "Cult", "Gangsta", "Top 40", "Christian Rap", "Pop/Funk", "Jungle",
	"Native US", "Cabaret", "New Wave", "Psychedelic", "Rave", "Showtunes", "Trailer", "Lo-Fi",
	"Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical", "Rock 'n' Roll", "Hard Rock",
	"Folk", "Folk-Rock", "National Folk", "Swing", "Fast Fusion", "Bebop", "Latin", "Revival",
	"Celtic", "Bluegrass", "Avantgarde", "Gothic Rock", "Progressive Rock", "Psychedelic Rock", "Symphonic Rock", "Slow Rock",
	"Big Band", "Chorus", "Easy Listening", "Acoustic", "Humour", "Speech", "Chanson", "Opera",
	"Chamber Music", "Sonata", "Symphony", "Booty Bass", "Primus", "Porn Groove", "Satire", "Slow Jam",
	"Club", "Tango", "Samba", "Folklore", "Ballad", "Power Ballad", "Rhythmic Soul", "Freestyle",
	"Duet", "Punk Rock", "Drum Solo", "A cappella", "Euro-House", "Dance Hall", "Goa", "Drum & Bass",
	"Club-House", "Hardcore Techno", "Terror", "Indie", "Britpop", "Negerpunk", "Polsk Punk", "Beat",
	"Christian Gangsta Rap", "Heavy Metal", "Black Metal", "Crossover", "Contemporary Christian", "Christian Rock", "Merengue",
	"Salsa", "Thrash Metal", "Anime", "Jpop", "Synthpop", "Abstract", "Art Rock", "Baroque", "Bhangra",
	"Big Beat", "Breakbeat", "Chillout", "Downtempo", "Dub", "EBM", "Eclectic", "Electro",
	"Electroclash", "Emo", "Experimental", "Garage", "Global", "IDM", "Illbient", "Industro-Goth",
	"Jam Band", "Krautrock", "Leftfield", "Lounge", "Math Rock", "New Romantic", "Nu-breakz", "Post-punk",
	"Post-rock", "Psytrance", "Shoegaze", "Space Rock", "Trop Rock", "World Music", "Neoclassical", "Audiobook",
	"Audio Theatre", "Neue Deutsche Welle", "Podcast", "Indie Rock", "G-Funk", "Dubstep", "Garage Rock", "Psybient"
};

const C8 *Tags_id3v1Genre(U8 index) {
	return index < sizeof(genreNames) / sizeof(genreNames[0]) ? genreNames[index] : NULL;
}

void Tags_clear(Tags *tags, const Allocator *alloc) {

	if(!tags)
		return;

	Buffer *ledger = (Buffer*) tags->allocations.ptrNonConst;

	for (U64 i = 0; i < tags->allocationCount; ++i)
		alloc->free(alloc->ptr, ledger[i]);

	if(tags->allocations.ptr)
		alloc->free(alloc->ptr, tags->allocations);

	if(tags->pictureStorage.ptr)
		alloc->free(alloc->ptr, tags->pictureStorage);

	*tags = (Tags) { 0 };
}

Bool Tags_isEmpty(const Tags *tags) {

	return !tags->title && !tags->artist && !tags->albumArtist && !tags->album && !tags->genre &&
		!tags->composer && !tags->comment && !tags->year && !tags->trackNumber && !tags->trackTotal &&
		!tags->discNumber && !tags->discTotal && !tags->pictureCount;
}

Bool Tags_recordAlloc(Tags *tags, const Allocator *alloc, U64 length, Buffer *out, Error *e_rr) {

	Bool s_uccess = true;

	if (tags->allocationCount == tags->allocationsCapacity) {

		const U64 newCapacity = tags->allocationsCapacity ? tags->allocationsCapacity * 2 : 16;

		Buffer grown = Buffer_createNull();

		gotoIfError3(clean, alloc->alloc(alloc->ptr, newCapacity * sizeof(Buffer), &grown, e_rr));

		Buffer old = tags->allocations;

		if (old.ptr && !Buffer_memcpy(grown, Buffer_createRef(old.ptrNonConst, tags->allocationCount * sizeof(Buffer)))) {

			alloc->free(alloc->ptr, grown);
			retError(clean, Error_invalidOperation(0, "Tags_recordAlloc()::ledger copy failed"));
		}

		tags->allocations = grown;
		tags->allocationsCapacity = newCapacity;

		if(old.ptr)
			alloc->free(alloc->ptr, old);
	}

	Buffer *entry = &((Buffer*) tags->allocations.ptrNonConst)[tags->allocationCount];

	gotoIfError3(clean, alloc->alloc(alloc->ptr, length, entry, e_rr));

	++tags->allocationCount;

	if(out)
		*out = *entry;

clean:
	return s_uccess;
}

C8 *Tags_dupTracked(Tags *tags, const U8 *bytes, U64 length, const Allocator *alloc, Error *e_rr) {

	Buffer buf = Buffer_createNull();

	if(!Tags_recordAlloc(tags, alloc, length + 1, &buf, e_rr))
		return NULL;

	C8 *out = (C8*) buf.ptrNonConst;

	Buffer_memcpy(buf, Buffer_createRefConst(bytes, length));

	out[length] = '\0';
	return out;
}

TagPicture *Tags_addPicture(Tags *tags, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	//Readers skip pictures past the cap, so the count never exceeds it here.

	if (tags->pictureCount == tags->pictureCapacity) {

		const U64 oldCapacity = tags->pictureCapacity;
		const U64 newCapacity = oldCapacity ? oldCapacity * 2 : 4;

		Buffer grown = Buffer_createNull();

		gotoIfError3(clean, alloc->alloc(alloc->ptr, newCapacity * sizeof(TagPicture), &grown, e_rr));

		Buffer old = tags->pictureStorage;

		if (old.ptr && !Buffer_memcpy(grown, Buffer_createRef(old.ptrNonConst, tags->pictureCount * sizeof(TagPicture)))) {

			alloc->free(alloc->ptr, grown);
			retError(clean, Error_invalidOperation(0, "Tags_addPicture()::array copy failed"));
		}

		tags->pictureStorage = grown;
		tags->pictures = (TagPicture*) grown.ptrNonConst;
		tags->pictureCapacity = newCapacity;

		//Only the slots this grow adds are zeroed; the earlier ones were zeroed when they arrived.

		for (U64 i = oldCapacity; i < newCapacity; ++i)
			tags->pictures[i] = (TagPicture) { 0 };

		if(old.ptr)
			alloc->free(alloc->ptr, old);
	}

clean:

	if(!s_uccess)
		return NULL;

	return &tags->pictures[tags->pictureCount++];
}

Bool Tags_read(
	DecodeFormat format,
	StreamRef *stream,
	U64 off,
	U64 length,
	const Allocator *alloc,
	Tags *out,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!out)
		retError(clean, Error_nullPointer(5, "Tags_read()::out is required"));

	*out = (Tags) { 0 };

	if(!stream)
		retError(clean, Error_nullPointer(1, "Tags_read()::stream is required"));

	if (!alloc || !alloc->alloc || !alloc->free)
		retError(clean, Error_nullPointer(4, "Tags_read()::alloc is required"));

	if(format >= EDecodeFormat_Count)
		retError(clean, Error_invalidParameter(0, format, "Tags_read()::format is not an EDecodeFormat"));

	if (format == EDecodeFormat_Unknown)
		gotoIfError3(clean, DecodeFormat_probeStream(stream, off, length, alloc, &format, e_rr));

	if (format == EDecodeFormat_Mp3)
		gotoIfError3(clean, Tags_readMp3(stream, off, length, alloc, out, e_rr));

	else if (format == EDecodeFormat_Flac)
		gotoIfError3(clean, Tags_readFlac(stream, off, length, alloc, out, NULL, e_rr));

	else
		retError(clean, Error_invalidParameter(0, format, "Tags_read()::no tag reader for this format"));

clean:

	if(!s_uccess)
		Tags_clear(out, alloc);

	return s_uccess;
}
