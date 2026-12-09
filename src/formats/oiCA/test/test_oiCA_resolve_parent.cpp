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

//formats/oiCA/test/test_oiCA_resolve_parent.cpp

//string.hpp leads so the wrapper discipline holds; <stdlib.h> must first appear at global
// scope, since the vec4.h chain would otherwise pull it into the namespace block below
#include "types/container/string.hpp"
#include <stdlib.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/container/file_base.h"
	#include "types/base/string_read_helper.h"
	#include "types/container/test/basic_alloc.h"
	#include "formats/oiCA/ca_file.h"
	#include "formats/oiCA/ca_edit.h"
	#include "formats/oiCA/ca_lookup.h"
	#include "formats/oiCA/ca_props.h"
}}

using namespace oxc::c;

extern "C" const CASettings kCASettings;

extern "C" CAHandle addFile(Test *t, CAFile *ca, CAHandle parent,
	const C8 *name, Ns time, Bool failIsSuccess);
extern "C" CAHandle addFolder(Test *t, CAFile *ca, CAHandle parent, const C8 *name, Bool failIsSuccess);

//Tree ids and parent ids computed by oracle_resolve_parent.py, kept as literals so the asserts stay readable

static const U64 kFolderSrc             = 1;
static const U64 kFolderInc             = 2;
static const U64 kFileMain              = 0;
static const U64 kFileApp               = 1;
static const U64 kFileReadme            = 2;
static const U64 kParentMain            = 1;
static const U64 kParentApp             = 2;
static const U64 kParentReadme          = 0;
static const U64 kParentSrc             = 0;
static const U64 kParentInc             = 1;
static const U64 kParentMainMovedToInc  = 2;
static const U64 kParentMainMovedToRoot = 0;

static const U64 kSceneKipFile          = 0;
static const U64 kSceneATxtFile         = 1;
static const U64 kSceneDocsFolder       = 1;

//Hand built for the empty folder scene with the same layout rule as the oracle tree: the first file
// added gets file id 0 and the first folder after the root gets folder id 1

static const U64 kSceneEmptyFile        = 0;
static const U64 kSceneEmptyFolder      = 1;

//Every folder of the test archives fits in this many snapshots; the cap keeps the state small

enum { kFolderSnapMax = 32 };

typedef struct CAFolderSnap {
	U16 parent;
	U16 dirOffset;
	U16 dirCount;
	U16 fileCount;
	U64 fileOffset;
} CAFolderSnap;

typedef struct CAAddState {
	U64 folders, files, names, content;
	U32 version;
	U64 folderSnapCount;
	CAFolderSnap folderSnaps[kFolderSnapMax];
} CAAddState;

//The archive state a refusal must not change: the four entry counts, the version and every folder's
// link fields, so a refusal that writes into a folder info before it quits is caught

static CAAddState snapshotCAAdd(const CAFile *ca) {

	CAAddState state = { };

	state.folders = ca->folders.length;
	state.files   = ca->files.length;
	state.names   = DLFile_entryCount(&ca->names);
	state.content = DLFile_entryCount(&ca->content);
	state.version = ca->version;

	U64 snapCount = ca->folders.length;

	if (snapCount > kFolderSnapMax)
		snapCount = kFolderSnapMax;

	for (U64 i = 0; i < snapCount; ++i) {

		const CAFolderInfo *folder = &ca->folders.ptr[i];

		CAFolderSnap snap = {
			.parent     = folder->parent,
			.dirOffset  = folder->dirOffset,
			.dirCount   = folder->dirCount,
			.fileCount  = folder->fileCount,
			.fileOffset = folder->fileOffset
		};
		state.folderSnaps[i] = snap;
	}

	state.folderSnapCount = snapCount;

	return state;
}

static Bool caAddStateSame(CAAddState a, CAAddState b) {

	if (
		a.folders != b.folders || a.files != b.files || a.names != b.names || a.content != b.content ||
		a.version != b.version || a.folderSnapCount != b.folderSnapCount
	)
		return false;

	for (U64 i = 0; i < a.folderSnapCount; ++i) {

		const CAFolderSnap *x = &a.folderSnaps[i];
		const CAFolderSnap *y = &b.folderSnaps[i];

		if (
			x->parent != y->parent || x->dirOffset != y->dirOffset || x->dirCount != y->dirCount ||
			x->fileCount != y->fileCount || x->fileOffset != y->fileOffset
		)
			return false;
	}

	return true;
}

static CharString nameFromCStr(Test *t, const C8 *str) {

	CharString s = CharString_createNull();

	if (!CharString_createCopy(CharString_createRefCStrConst(str), t->alloc, &s, &t->err))
		Test_assert(t, "CharString_createCopy nameFromCStr", false);

	return s;
}

//Runs one refused CAFile_add row: the handle must come back invalid, the error kind must match and
// the archive must be unchanged, both with e_rr set and with e_rr NULL

static void refuseAddRow(
	Test *t, CAFile *ca, CAHandle parent, const C8 *name,
	Bool isFile, EGenericError kind, const C8 *label
) {

	CAAddState before = snapshotCAAdd(ca);

	Error err = Error_none();
	CharString s = nameFromCStr(t, name);

	CAHandle h = CAFile_add(ca, parent, &s, 0, isFile, t->alloc, &err);

	Test_assert(t, label, h == CAHandle_Invalid);
	Test_assert(t, label, err.genericError == kind);
	Test_assert(t, label, caAddStateSame(before, snapshotCAAdd(ca)));

	h = CAFile_add(ca, parent, &s, 0, isFile, t->alloc, NULL);

	Test_assert(t, label, h == CAHandle_Invalid);
	Test_assert(t, label, caAddStateSame(before, snapshotCAAdd(ca)));

	CharString_free(&s, t->alloc);
}

//Wrapper around the tracked test allocator that fails the Nth allocation and lets the others through,
// so CAFile_add can be run against a failing allocator at any allocation point of one add

typedef struct CAAddFailNAllocator {
	const Allocator *alloc;
	U64 failAt, calls;
} CAAddFailNAllocator;

extern "C" {

static Bool CAAddFailN_alloc(void *allocator, U64 length, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;
	CAAddFailNAllocator *state = (CAAddFailNAllocator*) allocator;

	++state->calls;

	if (state->calls == state->failAt)
		retError(clean, Error_outOfMemory(0, "CAAddFailN_alloc() injected failure"));

	gotoIfError3(clean, state->alloc->alloc(state->alloc->ptr, length, output, e_rr));

clean:
	return s_uccess;
}

static void CAAddFailN_free(void *allocator, Buffer buffer) {

	CAAddFailNAllocator *state = (CAAddFailNAllocator*) allocator;

	state->alloc->free(state->alloc->ptr, buffer);
}

}

extern "C" void Test_CAFileParent(Test *t) {

	Test_setModule(t, "CAFile_fileParent");

	CAFile ca = { };

	if (!CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)) {
		Test_assert(t, "create ca for fileParent", false);
		return;
	}

	//Tree from the oracle: root holds src and readme.txt, src holds main.c and inc, inc holds app.h

	CAHandle src    = addFolder(t, &ca, CAHandle_Root, "src", false);
	CAHandle mainC  = addFile(t, &ca, src, "main.c", 0, false);
	CAHandle inc    = addFolder(t, &ca, src, "inc", false);
	CAHandle app    = addFile(t, &ca, inc, "app.h", 0, false);
	CAHandle readme = addFile(t, &ca, CAHandle_Root, "readme.txt", 0, false);

	Test_assert(t, "tree: src id",    CAHandle_getId(src)    == kFolderSrc);
	Test_assert(t, "tree: inc id",    CAHandle_getId(inc)    == kFolderInc);
	Test_assert(t, "tree: main id",   CAHandle_getId(mainC)  == kFileMain);
	Test_assert(t, "tree: app id",    CAHandle_getId(app)    == kFileApp);
	Test_assert(t, "tree: readme id", CAHandle_getId(readme) == kFileReadme);

	Test_assert(t, "fileParent: root level file",     CAFile_fileParent(&ca, readme) == kParentReadme);
	Test_assert(t, "fileParent: file in top folder",  CAFile_fileParent(&ca, mainC)  == kParentMain);
	Test_assert(t, "fileParent: file in nested folder", CAFile_fileParent(&ca, app)  == kParentApp);
	Test_assert(t, "fileParent: top folder",          CAFile_fileParent(&ca, src)    == kParentSrc);
	Test_assert(t, "fileParent: nested folder",       CAFile_fileParent(&ca, inc)    == kParentInc);
	Test_assert(t, "fileParent: root folder",         CAFile_fileParent(&ca, CAHandle_Root) == 0);

	//These four rows pin current behaviour, the CAHandle_Root sentinel for bad input; the header does not document it

	Test_assert(t, "fileParent: invalid handle",      CAFile_fileParent(&ca, CAHandle_Invalid) == CAHandle_Root);
	Test_assert(t, "fileParent: folder out of range",
		CAFile_fileParent(&ca, CAHandle_makeFolder(9999)) == CAHandle_Root
	);

	Test_assert(t, "fileParent: file out of range",
		CAFile_fileParent(&ca, CAHandle_makeFile(9999)) == CAHandle_Root
	);

	Test_assert(t, "fileParent: null caFile",         CAFile_fileParent(NULL, mainC) == CAHandle_Root);

	//Moving a file updates its parent link, and fileParent reports the new parent

	Error err = Error_none();
	CAHandle moved = CAHandle_Invalid;

	if (!CAFile_move(&ca, mainC, inc, t->alloc, &err)) {
		Test_assert(t, "move main to inc", false);
		goto doneParent;
	}

	moved = CAFile_resolve(&ca, CharString_createRefCStrConst("src/inc/main.c"));

	Test_assert(t, "move to inc: resolved", moved != CAHandle_Invalid);
	Test_assert(t, "fileParent: after move to inc", CAFile_fileParent(&ca, moved) == kParentMainMovedToInc);

	if (!CAFile_move(&ca, moved, CAHandle_Root, t->alloc, &err)) {
		Test_assert(t, "move main to root", false);
		goto doneParent;
	}

	moved = CAFile_resolve(&ca, CharString_createRefCStrConst("main.c"));

	Test_assert(t, "move to root: resolved", moved != CAHandle_Invalid);
	Test_assert(t, "fileParent: after move to root", CAFile_fileParent(&ca, moved) == kParentMainMovedToRoot);

doneParent:
	CAFile_free(&ca, t->alloc);
}

extern "C" void Test_CAAddErrors(Test *t) {

	Test_setModule(t, "CAFile_add");

	{       //Null caFile is refused before anything else

		Error err = Error_none();
		CharString s = nameFromCStr(t, "x.txt");

		CAHandle h = CAFile_add(NULL, CAHandle_Root, &s, 0, true, t->alloc, &err);

		Test_assert(t, "null caFile refused", h == CAHandle_Invalid);
		Test_assert(t, "null caFile error kind", err.genericError == EGenericError_NullPointer);

		h = CAFile_add(NULL, CAHandle_Root, &s, 0, true, t->alloc, NULL);

		Test_assert(t, "null caFile null e_rr", h == CAHandle_Invalid);

		CharString_free(&s, t->alloc);
	}

	{       //Null name is refused and leaves the archive unchanged

		CAFile ca = { };

		{
			if (!CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)) {
				Test_assert(t, "create ca for null name", false);
				goto doneNullName;
			}

			CAAddState before = snapshotCAAdd(&ca);

			Error err = Error_none();

			CAHandle h = CAFile_add(&ca, CAHandle_Root, NULL, 0, true, t->alloc, &err);

			Test_assert(t, "null name refused", h == CAHandle_Invalid);
			Test_assert(t, "null name error kind", err.genericError == EGenericError_NullPointer);
			Test_assert(t, "null name leaves tree", caAddStateSame(before, snapshotCAAdd(&ca)));

			h = CAFile_add(&ca, CAHandle_Root, NULL, 0, true, t->alloc, NULL);

			Test_assert(t, "null name null e_rr", h == CAHandle_Invalid);
			Test_assert(t, "null name null e_rr leaves tree", caAddStateSame(before, snapshotCAAdd(&ca)));
		}

	doneNullName:
		CAFile_free(&ca, t->alloc);
	}

	{       //Name rule refusals, per parent duplicates and parent refusals on one tree

		CAFile ca = { };

		{
			if (!CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)) {
				Test_assert(t, "create ca for add errors", false);
				goto doneAddErrors;
			}

			C8 longName[98] = { };        //97 characters + NUL, one more than the 96 character limit

			for (U64 i = 0; i < 97; ++i)
				longName[i] = 'x';

			//dotlessName is kip.txt where the i is U+0131 (UTF-8 C4 B1), which case folds to kip.txt

			C8 dotlessName[] = "k\xC4\xB1p.txt";

			CAHandle kip  = addFile(t, &ca, CAHandle_Root, "kip.txt", 0, false);
			CAHandle aTxt = addFile(t, &ca, CAHandle_Root, "a.txt", 0, false);
			CAHandle docs = addFolder(t, &ca, CAHandle_Root, "docs", false);

			Test_assert(t, "tree: kip id",    CAHandle_getId(kip)    == kSceneKipFile);
			Test_assert(t, "tree: a.txt id",  CAHandle_getId(aTxt)   == kSceneATxtFile);
			Test_assert(t, "tree: docs id",   CAHandle_getId(docs)   == kSceneDocsFolder);

			refuseAddRow(t, &ca, CAHandle_Root, "",           true, EGenericError_InvalidParameter, "empty name refused");
			refuseAddRow(t, &ca, CAHandle_Root, "a/b",
				true, EGenericError_InvalidParameter, "slash in name refused"
			);

			refuseAddRow(t, &ca, CAHandle_Root, "a\\b",
				true, EGenericError_InvalidParameter, "backslash in name refused"
			);

			refuseAddRow(t, &ca, CAHandle_Root, "a.txt.",
				true, EGenericError_InvalidParameter, "trailing dot refused"
			);

			refuseAddRow(t, &ca, CAHandle_Root, "CON",
				true, EGenericError_InvalidParameter, "device name refused"
			);

			refuseAddRow(t, &ca, CAHandle_Root, "a.txt ",
				true, EGenericError_InvalidParameter, "trailing space refused"
			);

			refuseAddRow(t, &ca, CAHandle_Root, longName,
				true, EGenericError_InvalidParameter, "name over 96 refused"
			);

			refuseAddRow(t, &ca, CAHandle_Root, "a.txt",
				true, EGenericError_AlreadyDefined,   "exact duplicate refused"
			);

			refuseAddRow(t, &ca, CAHandle_Root, "A.TXT",
				true, EGenericError_AlreadyDefined,   "case duplicate refused"
			);

			refuseAddRow(t, &ca, CAHandle_Root, dotlessName,
				true, EGenericError_AlreadyDefined, "dotless i duplicate refused"
			);

			refuseAddRow(t, &ca, aTxt,          "x",
				true, EGenericError_InvalidParameter, "file as parent refused"
			);

			refuseAddRow(t, &ca, CAHandle_Invalid, "x",
				true, EGenericError_OutOfBounds,      "invalid parent refused"
			);

			refuseAddRow(t, &ca, CAHandle_makeFolder(9999), "x",
				true, EGenericError_OutOfBounds,   "parent out of range refused"
			);

			//SUCCESS rows with e_rr NULL: the handles are valid, the counts grew and the archive resolves both

			CAAddState beforeNull = snapshotCAAdd(&ca);
			CharString nullFile   = nameFromCStr(t, "null.txt");
			CharString nullFolder = nameFromCStr(t, "nulldir");

			CAHandle nullF = CAFile_add(&ca, CAHandle_Root, &nullFile, 0, true, t->alloc, NULL);
			CAHandle nullD = CAFile_add(&ca, CAHandle_Root, &nullFolder, 0, false, t->alloc, NULL);

			Test_assert(t, "null e_rr file add succeeds",   nullF != CAHandle_Invalid);
			Test_assert(t, "null e_rr folder add succeeds", nullD != CAHandle_Invalid);
			Test_assert(t, "null e_rr file count",          ca.files.length   == beforeNull.files + 1);
			Test_assert(t, "null e_rr folder count",        ca.folders.length == beforeNull.folders + 1);

			CAHandle nullFileFound   = CAFile_resolve(&ca, CharString_createRefCStrConst("null.txt"));
			CAHandle nullFolderFound = CAFile_resolve(&ca, CharString_createRefCStrConst("nulldir"));

			Test_assert(t, "null e_rr file resolves",   nullFileFound   == nullF);
			Test_assert(t, "null e_rr folder resolves", nullFolderFound == nullD);

			CharString_free(&nullFile, t->alloc);
			CharString_free(&nullFolder, t->alloc);

			//The same name under a different parent is fine, duplicates are per parent

			CAHandle inDocs = addFile(t, &ca, docs, "a.txt", 0, false);

			Test_assert(t, "same name other parent succeeds", inDocs != CAHandle_Invalid);

			//Refusals leave the tree resolvable and unchanged

			Test_assert(t, "tree intact after refusals",
				CAFile_resolve(&ca, CharString_createRefCStrConst("kip.txt")) == kip
			);
		}

	doneAddErrors:
		CAFile_free(&ca, t->alloc);
	}

	{       //Path length limit: a 96 character name under a 96 character folder needs 193 and is refused, 95 fits exactly

		CAFile ca = { };

		{
			if (!CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)) {
				Test_assert(t, "create ca for path limit", false);
				goto donePathLimit;
			}

			C8 name96[97] = { };        //96 characters + NUL, exactly the name limit
			C8 name95[96] = { };        //95 characters + NUL, one less than the limit

			for (U64 i = 0; i < 96; ++i)
				name96[i] = 'a';

			for (U64 i = 0; i < 95; ++i)
				name95[i] = 'b';

			CAHandle deep = addFolder(t, &ca, CAHandle_Root, name96, false);

			Test_assert(t, "path: 96 char folder added", deep != CAHandle_Invalid);

			refuseAddRow(t, &ca, deep, name96, true, EGenericError_InvalidParameter, "path over 192 (193) refused");

			CAHandle fits = addFile(t, &ca, deep, name95, 0, false);

			Test_assert(t, "path: exactly 192 succeeds", fits != CAHandle_Invalid);
		}

	donePathLimit:
		CAFile_free(&ca, t->alloc);
	}

	{       //An empty folder next to files elsewhere: a refusal against it must not touch any folder
		//info, which the per-folder snapshot catches if CAFile_add ever writes fileOffset before it quits

		CAFile ca = { };

		{
			if (!CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)) {
				Test_assert(t, "create ca for empty folder scene", false);
				goto doneEmptyFolder;
			}

			CAHandle oneTxt = addFile(t, &ca, CAHandle_Root, "one.txt", 0, false);
			CAHandle empty  = addFolder(t, &ca, CAHandle_Root, "empty", false);

			Test_assert(t, "empty folder scene: file id",   CAHandle_getId(oneTxt) == kSceneEmptyFile);
			Test_assert(t, "empty folder scene: folder id", CAHandle_getId(empty)  == kSceneEmptyFolder);

			refuseAddRow(t, &ca, empty, "a/b",
				true, EGenericError_InvalidParameter, "slash refusal in empty folder keeps tree"
			);

			CAHandle sub = addFolder(t, &ca, empty, "sub", false);

			Test_assert(t, "empty folder scene: sub folder added", sub != CAHandle_Invalid);

			refuseAddRow(t, &ca, empty, "sub",
				true, EGenericError_AlreadyDefined, "duplicate refusal in empty folder keeps tree"
			);
		}

	doneEmptyFolder:
		CAFile_free(&ca, t->alloc);
	}

	//Fail the Nth allocation of one CAFile_add until the add succeeds, checking the refusal and success rows
	{
		Bool fileLoopDone = false;
		U64 fileLoopFailures = 0;

		for (U64 failN = 1; failN <= 16 && !fileLoopDone; ++failN) {

			CAFile ca = { };

			if (!CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)) {
				Test_assert(t, "alloc loop: create ca", false);
				break;
			}

			CAAddFailNAllocator state = { .alloc = t->alloc, .failAt = failN };
			const Allocator alloc = { .ptr = &state, .alloc = CAAddFailN_alloc, .free = CAAddFailN_free };
			CharString s = nameFromCStr(t, "x.txt");
			CAAddState before = snapshotCAAdd(&ca);
			Error err = Error_none();

			CAHandle h = CAFile_add(&ca, CAHandle_Root, &s, 0, true, &alloc, &err);

			if (h != CAHandle_Invalid) {

				CAHandle found = CAFile_resolve(&ca, CharString_createRefCStrConst("x.txt"));

				fileLoopFailures += failN <= 1;
				fileLoopFailures += !(ca.version == before.version + 1);
				fileLoopFailures += !(ca.files.length == before.files + 1);
				fileLoopFailures += !(found == h);

				CAFile_free(&ca, t->alloc);
				fileLoopDone = true;
				continue;
			}

			fileLoopFailures += !(h == CAHandle_Invalid);
			fileLoopFailures += !(err.genericError == EGenericError_OutOfMemory);
			fileLoopFailures += !(state.calls == failN);
			fileLoopFailures += !caAddStateSame(before, snapshotCAAdd(&ca));

			//The null e_rr variant must fail at the same allocation point; the counter restarts,
			// so the injection check proves the refusal came from the Nth allocation

			state.calls = 0;

			h = CAFile_add(&ca, CAHandle_Root, &s, 0, true, &alloc, NULL);

			fileLoopFailures += !(h == CAHandle_Invalid);
			fileLoopFailures += !(state.calls == failN);

			CharString_free(&s, t->alloc);

			CAFile_free(&ca, t->alloc);
		}

		Test_assert(t, "alloc loop file: every row holds", fileLoopFailures == 0);
		Test_assert(t, "alloc loop file: an add succeeded", fileLoopDone);
	}

	{
		Bool folderLoopDone = false;
		U64 folderLoopFailures = 0;

		for (U64 failN = 1; failN <= 16 && !folderLoopDone; ++failN) {

			CAFile ca = { };

			if (!CAFile_create(&kCASettings, 0, 0, t->alloc, &ca, &t->err)) {
				Test_assert(t, "alloc loop: create ca", false);
				break;
			}

			CAAddFailNAllocator state = { .alloc = t->alloc, .failAt = failN };
			const Allocator alloc = { .ptr = &state, .alloc = CAAddFailN_alloc, .free = CAAddFailN_free };
			CharString s = nameFromCStr(t, "xdir");
			CAAddState before = snapshotCAAdd(&ca);
			Error err = Error_none();

			CAHandle h = CAFile_add(&ca, CAHandle_Root, &s, 0, false, &alloc, &err);

			if (h != CAHandle_Invalid) {

				CAHandle found = CAFile_resolve(&ca, CharString_createRefCStrConst("xdir"));

				folderLoopFailures += failN <= 1;
				folderLoopFailures += !(ca.version == before.version + 1);
				folderLoopFailures += !(ca.folders.length == before.folders + 1);
				folderLoopFailures += !(found == h);

				CAFile_free(&ca, t->alloc);
				folderLoopDone = true;
				continue;
			}

			folderLoopFailures += !(h == CAHandle_Invalid);
			folderLoopFailures += !(err.genericError == EGenericError_OutOfMemory);
			folderLoopFailures += !(state.calls == failN);

			//The null e_rr variant must fail at the same allocation point; the counter restarts,
			// so the injection check proves the refusal came from the Nth allocation

			state.calls = 0;

			h = CAFile_add(&ca, CAHandle_Root, &s, 0, false, &alloc, NULL);

			folderLoopFailures += !(h == CAHandle_Invalid);
			folderLoopFailures += !(state.calls == failN);

			CharString_free(&s, t->alloc);

			CAFile_free(&ca, t->alloc);
		}

		Test_assert(t, "alloc loop folder: every row holds", folderLoopFailures == 0);
		Test_assert(t, "alloc loop folder: an add succeeded", folderLoopDone);
	}
}
