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

//tools/oxc3_cli/profile_record.h
//
//What `OxC3 profile record` and `OxC3 profile check` are made of: the rows profile all reports, their medians over several
// runs and the record a machine keeps them in. A row is a value per (profile, device, label), kept in base units:
// nanoseconds for a time and per second for a rate.

#pragma once
#include "types/container/list.h"
#include "types/container/string.h"
#include "types/base/error.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct ProfileRecordRow {
	CharString profile, device, label, unit;
	F64 value;                  //In base units: nanoseconds for a time, per second for a rate
	F64 spread;                 //(max - min) / median over the runs; a row read from a record has the spread it is marked with
	Bool higher;                //More is better: a rate. A time is better lower.
	U8 padding[7];
} ProfileRecordRow;

TList(ProfileRecordRow);

void ProfileRecordRows_free(ListProfileRecordRow *rows, const Allocator *alloc);

//The index of the row with this profile, device and label, or U64_MAX
U64 ProfileRecordRows_find(
	ListProfileRecordRow rows, const CharString *profile, const CharString *device, const CharString *label
);

//Appends a row with copies of its texts. A label the profile and device already have gets " #2", " #3" and so on.
Bool ProfileRecordRows_add(
	ListProfileRecordRow *rows, const ProfileRecordRow *row, const Allocator *alloc, Error *e_rr
);

//While a record is taken the profiles hand it every row they print, all from one thread, as the hooks take no lock.
//Without a record they do nothing.

void ProfileRecord_begin(ListProfileRecordRow *rows, const Allocator *alloc);
Bool ProfileRecord_end(Error *e_rr);                                       //False when a row couldn't be kept

void ProfileRecord_profile(const C8 *name);                                //"Profile <name>": the rows after it are its own
void ProfileRecord_device(const C8 *api, U64 index, const C8 *name);       //The rows after it are "<api> <index>: <name>"

//A non finite value is no result, and isn't kept. unit is a base unit: "ns" for a time, a rate such as "B/s" or "FLOPS".
void ProfileRecord_row(CharString label, F64 value, const C8 *unit, Bool higher);

//Reads a value and the unit it is printed with (such as 1.5 us, 2 GFLOPS or 3.2 B/s) as a base value and unit. baseUnit
// refers to a constant or into unit, so it must not outlive either. False for a unit that is neither a time nor a rate.
Bool ProfileRecord_rank(F64 value, const CharString *unit, F64 *base, CharString *baseUnit, Bool *higher);

//Appends a base value with the SI prefix (or time unit) that keeps it under 1000, to three decimals: "1.500 KFLOPS"
Bool ProfileRecord_scaled(
	F64 value, const CharString *baseUnit, Bool higher, CharString *out, const Allocator *alloc, Error *e_rr
);

//The median of count values, which it sorts. The mean of the two middle values for an even count.
F64 ProfileRecord_median(F64 *values, U64 count);

//Each row's median over the runs that have it, with how far apart they were, in the order rows first appear
Bool ProfileRecord_combine(
	const ListProfileRecordRow *runs, U64 runCount, ListProfileRecordRow *rows, const Allocator *alloc, Error *e_rr
);

//The fields of a record. gpus holds "<name>, driver <driver>" per GPU, sorted.

typedef struct ProfileRecordEnv {
	CharString version, build, commit, os, cpu, power, runs, note;
	ListCharString gpus;
} ProfileRecordEnv;

void ProfileRecordEnv_free(ProfileRecordEnv *env, const Allocator *alloc);

//The file name of a machine's record: the system, CPU and the GPUs that are hardware, in lower case words joined by
// underscores, without trademark marks or the words CPU and GPU, with the extension .txt. Sorts gpus in place.
Bool ProfileRecord_name(
	const CharString *system, const CharString *cpu, ListCharString gpus, CharString *name,
	const Allocator *alloc, Error *e_rr
);

//A record: a line per field, a blank line, then the rows under "Profile <name>" and their device. A row whose spread is more
// than tolerance is marked "(runs differ by X%)".
Bool ProfileRecord_write(
	const ProfileRecordEnv *env, ListProfileRecordRow rows, F64 tolerance, CharString *text, const Allocator *alloc,
	Error *e_rr
);

//Fails on a line that is neither a field, a heading nor a row
Bool ProfileRecord_read(
	CharString text, ProfileRecordEnv *env, ListProfileRecordRow *rows, const Allocator *alloc, Error *e_rr
);

typedef enum EProfileRecordChange {
	EProfileRecordChange_Same,              //Moved no more than allowed, or the old value is 0
	EProfileRecordChange_Worse,
	EProfileRecordChange_Better,
	EProfileRecordChange_Added              //Not in the old rows, or in another unit there
} EProfileRecordChange;

//How a row moved from the old rows. It may move by the tolerance, or the spread the old row is marked with where that is
// more; *oldIndex is the old row's index, or U64_MAX.
EProfileRecordChange ProfileRecord_compare(
	ListProfileRecordRow old, const ProfileRecordRow *row, F64 tolerance, U64 *oldIndex
);

//Prints how rows compare with the record at path. A regression is a row worse than allowed or missing, while the build, OS,
// CPU, GPUs and power are the record's: when one of those changed, the rows that moved are only listed.
Bool ProfileRecord_report(
	CharString path, const ProfileRecordEnv *oldEnv, ListProfileRecordRow oldRows, const ProfileRecordEnv *env,
	ListProfileRecordRow rows, F64 tolerance, Bool *regression, const Allocator *alloc, Error *e_rr
);

#ifdef __cplusplus
	}
#endif
