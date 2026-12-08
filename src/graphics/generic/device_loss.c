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

//graphics/generic/device_loss.c

#include "types/container/list_impl.h"
#include "types/container/hash_set_impl.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/resource.h"
#include "graphics/generic/texture.h"
#include "graphics/generic/device_buffer.h"
#include "types/base/time.h"
#include "platforms/logx.h"
#include "types/base/constants.h"

TListImpl(LiveResource);
THashSetImplKeyField(LiveResource, U64, resource);
TListImpl(GraphicsLossScope);
TListImpl(GraphicsLossFault);
TListImpl(GraphicsLossVendor);
TListImpl(GraphicsLossAllocation);
TListImpl(GraphicsLossBreadcrumbs);

const GraphicsResource *LiveResource_res(const LiveResource *live) {
	const UnifiedTexture *tex = TextureRef_getUnifiedTextureFast(live->resource);
	return tex ? &tex->resource : &DeviceBufferRef_ptr(live->resource)->resource;
}

Bool GraphicsDevice_registerResource(
	GraphicsDevice *device,
	RefPtr *resource,
	U64 apiObject,
	const CharString *name,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDevice_getAlloc(device);
	ELockAcquire acq = ELockAcquire_Invalid;
	U64 existing = U64_MAX;

	LiveResource live = (LiveResource) { .resource = resource, .apiObject = apiObject };

	if(name && CharString_length(*name))
		gotoIfError3(clean, CharString_createCopy(*name, alloc, &live.name, e_rr));

	acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "GraphicsDevice_registerResource() couldn't acquire the device lock"));

	gotoIfError3(clean, HashSetLiveResource_insert(&device->liveResources, live, &existing, alloc, e_rr));

	//A resource registers once, so a hit is a double registration, and clean frees the name the new entry would have owned.

	if(existing != U64_MAX)
		retError(clean, Error_alreadyDefined(1, "GraphicsDevice_registerResource()::resource is already registered"));

	live.name = CharString_createNull();

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	CharString_free(&live.name, alloc);
	return s_uccess;
}

void GraphicsDevice_unregisterResource(GraphicsDevice *device, const RefPtr *resource) {

	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return;

	//The entry moves to the freed ring, where the oldest makes room; it keeps its name there for a fault in its old
	// memory to name.

	LiveResource live = (LiveResource) { 0 };
	const U64 i = HashSetLiveResource_find(&device->liveResources, &resource);

	if(i != U64_MAX && HashSetLiveResource_eraseSwap(&device->liveResources, i, &live, NULL)) {

		FreedResource *freed = &device->freedResources[device->freedResourceNext];
		device->freedResourceNext = (device->freedResourceNext + 1) % GRAPHICS_FREED_RESOURCES;

		CharString_free(&freed->name, GraphicsDevice_getAlloc(device));

		const GraphicsResource *res = LiveResource_res(&live);

		*freed = (FreedResource) {
			.apiObject = live.apiObject,
			.address = res->deviceAddress,
			.size = res->deviceAddress ? res->size : 0,
			.blockOffset = res->blockOffset,
			.freedAt = Time_now(),
			.name = live.name,
			.blockId = res->allocated ? res->blockId : U32_MAX,
			.type = res->type
		};
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);
}

//What a live entry reads from its resource and a freed one copied, so both describe the same way.

static FreedResource LiveResource_info(const LiveResource *live) {
	const GraphicsResource *res = LiveResource_res(live);
	return (FreedResource) {
		.apiObject = live->apiObject,
		.address = res->deviceAddress,
		.size = res->deviceAddress ? res->size : 0,
		.blockOffset = res->blockOffset,
		.name = live->name,
		.blockId = res->allocated ? res->blockId : U32_MAX,
		.type = res->type
	};
}

static Bool LiveResource_matches(const FreedResource *live, U64 address, U64 apiObject) {
	return
		(apiObject && live->apiObject == apiObject) ||
		(address && live->size && address >= live->address && address - live->address < live->size);
}

//address is the one being resolved, 0 for a resource named by what it is rather than where.

static Bool GraphicsLossResource_fill(
	const FreedResource *info, U64 address, GraphicsLossResource *res, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;

	*res = (GraphicsLossResource) {
		.match = info->freedAt ? EGraphicsLossMatch_Freed : EGraphicsLossMatch_Live,
		.type = info->type,
		.blockId = info->blockId,
		.size = info->size,
		.blockOffset = info->blockOffset
	};

	if(info->freedAt)
		res->freedAgo = Time_now() - info->freedAt;

	if(address && info->size && address >= info->address) {
		res->hasOffset = true;
		res->offset = address - info->address;
	}

	if(CharString_length(info->name))
		gotoIfError3(clean, CharString_createCopy(info->name, alloc, &res->name, e_rr));

clean:

	if(!s_uccess)
		*res = (GraphicsLossResource) { 0 };

	return s_uccess;
}

static void GraphicsLossResource_free(GraphicsLossResource *res, const Allocator *alloc) {
	CharString_free(&res->name, alloc);
}

//Live entries first, then the freed ring newest first, since a recent free is the likelier culprit when an address was
// reused. Returns false only when it couldn't look or couldn't copy a name; nothing matching leaves match None.

Bool GraphicsDevice_resolveResource(
	GraphicsDevice *device, U64 address, U64 apiObject, GraphicsLossResource *res, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;
	*res = (GraphicsLossResource) { 0 };

	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "GraphicsDevice_resolveResource() couldn't acquire the device lock"));

	for(U64 i = 0; i < device->liveResources.list.length; ++i) {

		const FreedResource live = LiveResource_info(&device->liveResources.list.ptr[i]);

		if(LiveResource_matches(&live, address, apiObject)) {
			gotoIfError3(clean, GraphicsLossResource_fill(&live, address, res, alloc, e_rr));
			goto clean;
		}
	}

	for(U32 j = 0; j < GRAPHICS_FREED_RESOURCES; ++j) {

		const U32 k = (device->freedResourceNext + GRAPHICS_FREED_RESOURCES - 1 - j) % GRAPHICS_FREED_RESOURCES;
		const FreedResource *freed = &device->freedResources[k];

		if(freed->freedAt && LiveResource_matches(freed, address, apiObject)) {
			gotoIfError3(clean, GraphicsLossResource_fill(freed, address, res, alloc, e_rr));
			goto clean;
		}
	}

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

static Bool GraphicsLossResource_append(
	const GraphicsLossResource *res, CharString *str, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;

	const C8 *kind = res->type < EResourceType_Count ? EResourceType_names[res->type] : "resource";
	const C8 *name = CharString_length(res->name) ? res->name.ptr : "(unnamed)";

	if(res->match == EGraphicsLossMatch_Freed) {
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "freed %s '%s', %.1f s ago", kind, name, (F64) res->freedAgo / SECOND
		));
	}

	else gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "%s '%s'", kind, name));

	if(res->hasOffset) {
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, " at +0x%" PRIx64 " of 0x%" PRIx64, res->offset, res->size
		));
	}

	else if(res->blockId != U32_MAX)
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, " in memory block %" PRIu32 " at 0x%" PRIx64, res->blockId, res->blockOffset
		));

clean:
	return s_uccess;
}

Bool GraphicsDevice_describeResource(
	GraphicsDevice *device, U64 address, U64 apiObject, CharString *str, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;
	GraphicsLossResource res = (GraphicsLossResource) { 0 };

	gotoIfError3(clean, GraphicsDevice_resolveResource(device, address, apiObject, &res, alloc, e_rr));

	if(res.match != EGraphicsLossMatch_None)
		gotoIfError3(clean, GraphicsLossResource_append(&res, str, alloc, e_rr));

clean:
	GraphicsLossResource_free(&res, alloc);
	return s_uccess && res.match != EGraphicsLossMatch_None;
}

//The registered ranges (live or recently freed) nearest below and above address, as neighbours 0 and 1.

static Bool GraphicsDevice_findNeighbours(
	GraphicsDevice *device, U64 address, GraphicsLossNeighbour neighbours[2], const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;

	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "GraphicsDevice_findNeighbours() couldn't acquire the device lock"));

	FreedResource below = { 0 }, above = { 0 };
	Bool hasBelow = false, hasAbove = false;

	for(U64 i = 0; i < device->liveResources.list.length + GRAPHICS_FREED_RESOURCES; ++i) {

		const Bool isLive = i < device->liveResources.list.length;

		const FreedResource r =
			isLive ? LiveResource_info(&device->liveResources.list.ptr[i]) :
			device->freedResources[i - device->liveResources.list.length];

		if(!r.size || (!isLive && !r.freedAt))
			continue;

		if(r.address + r.size <= address && (!hasBelow || r.address + r.size > below.address + below.size)) {
			below = r;
			hasBelow = true;
		}

		else if(r.address > address && (!hasAbove || r.address < above.address)) {
			above = r;
			hasAbove = true;
		}
	}

	if(hasBelow) {

		neighbours[0] = (GraphicsLossNeighbour) {
			.present = true,
			.address = below.address,
			.size = below.size,
			.distance = address - (below.address + below.size)
		};

		gotoIfError3(clean, GraphicsLossResource_fill(&below, 0, &neighbours[0].object.resource, alloc, e_rr));
	}

	if(hasAbove) {

		neighbours[1] = (GraphicsLossNeighbour) {
			.present = true,
			.address = above.address,
			.size = above.size,
			.distance = above.address - address
		};

		gotoIfError3(clean, GraphicsLossResource_fill(&above, 0, &neighbours[1].object.resource, alloc, e_rr));
	}

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

//A fault names its resource by address, else by the object whose binding holds it. What neither finds gets the
// ranges around it, from the registry and from the API's reported bindings.

static Bool GraphicsDevice_resolveFault(
	GraphicsDevice *device, GraphicsLossFault *fault, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;

	gotoIfError3(clean, GraphicsDevice_resolveResource(device, fault->address, 0, &fault->object.resource, alloc, e_rr));

	if(fault->object.resource.match == EGraphicsLossMatch_None && fault->object.apiObject) {

		gotoIfError3(clean, GraphicsDevice_resolveResource(
			device, 0, fault->object.apiObject, &fault->object.resource, alloc, e_rr
		));

		fault->viaBinding = fault->object.resource.match != EGraphicsLossMatch_None;
	}

	//The backend reports the bindings around the address whatever it resolves to, which a resolved fault does not carry.

	if(fault->object.resource.match != EGraphicsLossMatch_None) {
		fault->bound[0] = fault->bound[1] = (GraphicsLossNeighbour) { 0 };
		goto clean;
	}

	gotoIfError3(clean, GraphicsDevice_findNeighbours(device, fault->address, fault->registered, alloc, e_rr));

	for(U32 i = 0; i < 2; ++i)
		if(fault->bound[i].present)
			gotoIfError3(clean, GraphicsDevice_resolveResource(
				device, 0, fault->bound[i].object.apiObject, &fault->bound[i].object.resource, alloc, e_rr
			));

clean:
	return s_uccess;
}

Bool GraphicsDevice_resolveLossReport(GraphicsDevice *device, GraphicsDeviceLossReport *report, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDevice_getAlloc(device);

	for(U64 i = 0; i < report->faults.length; ++i)
		gotoIfError3(clean, GraphicsDevice_resolveFault(device, &report->faults.ptrNonConst[i], alloc, e_rr));

	for(U64 i = 0; i < report->allocations.length; ++i) {

		GraphicsLossAllocation *allocation = &report->allocations.ptrNonConst[i];

		gotoIfError3(clean, GraphicsDevice_resolveResource(
			device, 0, allocation->object.apiObject, &allocation->object.resource, alloc, e_rr
		));
	}

clean:
	return s_uccess;
}

Bool GraphicsDeviceRef_findResourceByAddress(GraphicsDeviceRef *deviceRef, U64 address, WeakRefPtr **resource, U64 *offset) {

	if(!deviceRef || !address || !resource)
		return false;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return false;

	Bool found = false;

	for(U64 i = 0; i < device->liveResources.list.length; ++i) {

		const FreedResource live = LiveResource_info(&device->liveResources.list.ptr[i]);

		if(LiveResource_matches(&live, address, 0)) {

			*resource = device->liveResources.list.ptr[i].resource;

			if(offset)
				*offset = address - live.address;

			found = true;
			break;
		}
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return found;
}

void GraphicsDeviceLossReport_free(GraphicsDeviceLossReport *report, const Allocator *alloc) {

	if(!report)
		return;

	for(U64 i = 0; i < report->faults.length; ++i) {

		GraphicsLossFault *fault = &report->faults.ptrNonConst[i];
		GraphicsLossResource_free(&fault->object.resource, alloc);

		for(U32 j = 0; j < 2; ++j) {
			GraphicsLossResource_free(&fault->registered[j].object.resource, alloc);
			GraphicsLossResource_free(&fault->bound[j].object.resource, alloc);
		}
	}

	for(U64 i = 0; i < report->vendorInfo.length; ++i)
		CharString_free(&report->vendorInfo.ptrNonConst[i].description, alloc);

	for(U64 i = 0; i < report->allocations.length; ++i) {
		CharString_free(&report->allocations.ptrNonConst[i].apiName, alloc);
		GraphicsLossResource_free(&report->allocations.ptrNonConst[i].object.resource, alloc);
	}

	ListGraphicsLossFault_free(&report->faults, alloc);
	ListGraphicsLossVendor_free(&report->vendorInfo, alloc);
	ListGraphicsLossAllocation_free(&report->allocations, alloc);
	ListGraphicsLossBreadcrumbs_free(&report->breadcrumbs, alloc);
	ListGraphicsLossScope_free(&report->openScopes, alloc);
	CharString_free(&report->description, alloc);

	*report = (GraphicsDeviceLossReport) { 0 };
}

static const C8 *EGraphicsLossFaultKind_name(EGraphicsLossFaultKind kind) {
	switch(kind) {
		case EGraphicsLossFaultKind_ReadInvalid:        return "invalid read";
		case EGraphicsLossFaultKind_WriteInvalid:       return "invalid write";
		case EGraphicsLossFaultKind_ExecuteInvalid:     return "invalid execute";
		case EGraphicsLossFaultKind_IPUnknown:          return "instruction pointer";
		case EGraphicsLossFaultKind_IPInvalid:          return "invalid instruction pointer";
		case EGraphicsLossFaultKind_IPFault:            return "faulting instruction";
		default:                                        return "fault address";
	}
}

//A scope as the report names it: the id an app recorded it with, or the phase of the submit it covers.

static Bool GraphicsLoss_appendScope(CharString *str, U32 id, const Allocator *alloc, Error *e_rr) {

	if(id == GRAPHICS_BREADCRUMB_UPLOADS)
		return CharString_appendFormat(alloc, str, e_rr, "uploads");

	if(id == GRAPHICS_BREADCRUMB_READBACKS)
		return CharString_appendFormat(alloc, str, e_rr, "readbacks");

	return CharString_appendFormat(alloc, str, e_rr, "scope %" PRIu32, id);
}

static Bool GraphicsLossFault_append(const GraphicsLossFault *fault, CharString *str, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	gotoIfError3(clean, CharString_appendFormat(
		alloc, str, e_rr, "\n\t%s at 0x%" PRIx64, EGraphicsLossFaultKind_name(fault->kind), fault->address
	));

	if(fault->precision)
		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, " (precision 0x%" PRIx64 ")", fault->precision));

	if(fault->object.resource.match != EGraphicsLossMatch_None) {

		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, ", in "));
		gotoIfError3(clean, GraphicsLossResource_append(&fault->object.resource, str, alloc, e_rr));

		if(fault->viaBinding)
			gotoIfError3(clean, CharString_appendFormat(
				alloc, str, e_rr, ", +0x%" PRIx64 " into its binding", fault->boundOffset
			));

		goto clean;
	}

	gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, ", in nothing this device registered"));

	//The reported bindings also cover images and anything the registry has no address for.

	if(fault->registered[0].present || fault->registered[1].present)
		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "\n\t\tnearest registered: "));

	if(fault->registered[0].present) {

		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "0x%" PRIx64 " past the end of ", fault->registered[0].distance
		));

		gotoIfError3(clean, GraphicsLossResource_append(&fault->registered[0].object.resource, str, alloc, e_rr));
	}

	if(fault->registered[1].present) {

		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "%s0x%" PRIx64 " before ", fault->registered[0].present ? "; " : "",
			fault->registered[1].distance
		));

		gotoIfError3(clean, GraphicsLossResource_append(&fault->registered[1].object.resource, str, alloc, e_rr));
	}

	if(fault->boundCount)
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\t\t%" PRIu64 " bindings reported", fault->boundCount
		));

	for(U32 i = 0; i < 2; ++i) {

		const GraphicsLossNeighbour *bound = &fault->bound[i];

		if(!bound->present)
			continue;

		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\t\tnearest binding %s: 0x%" PRIx64 " to 0x%" PRIx64 " (0x%" PRIx64 " away), ",
			i ? "above" : "below", bound->address, bound->address + bound->size, bound->distance
		));

		if(bound->object.resource.match != EGraphicsLossMatch_None)
			gotoIfError3(clean, GraphicsLossResource_append(&bound->object.resource, str, alloc, e_rr));

		else gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "not a registered object"));
	}

clean:
	return s_uccess;
}

static Bool GraphicsLossBreadcrumbs_append(
	const GraphicsLossBreadcrumbs *crumbs, const GraphicsLossScope *openScopes, CharString *str, const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(crumbs->unfinishedReuse)
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\tunfinished when its frame was reused, so likely where it was lost:"
		));

	if(crumbs->failed) {

		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr,
			"\n\tsubmit %" PRIu64 ": failed before it all reached the GPU, so its scopes say nothing about the loss",
			crumbs->submit
		));

		goto clean;
	}

	gotoIfError3(clean, CharString_appendFormat(
		alloc, str, e_rr, "\n\tsubmit %" PRIu64 ": %" PRIu32 " of %" PRIu32 " scopes ended, %" PRIu64 " began without ending",
		crumbs->submit, crumbs->ended, crumbs->scopeCount, (U64) crumbs->openCount
	));

	for(U32 i = 0; i < crumbs->openCount && i < 8; ++i) {

		const GraphicsLossScope scope = openScopes[crumbs->openStart + i];

		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "\n\t\t"));
		gotoIfError3(clean, GraphicsLoss_appendScope(str, scope.id, alloc, e_rr));

		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, " began and never ended (%" PRIu32 " of the submit)", scope.slot
		));
	}

	if(crumbs->lastEnded.id != U32_MAX) {

		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "\n\t\tlast that ended: "));
		gotoIfError3(clean, GraphicsLoss_appendScope(str, crumbs->lastEnded.id, alloc, e_rr));

		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, " (%" PRIu32 " of the submit)", crumbs->lastEnded.slot
		));
	}

clean:
	return s_uccess;
}

//Text the report didn't write itself, on one line: a driver's own words can span several.

static Bool GraphicsLoss_appendFlat(CharString *str, const C8 *text, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	CharString copy = CharString_createNull();

	gotoIfError3(clean, CharString_createCopy(CharString_createRefCStrConst(text), alloc, &copy, e_rr));

	for(U64 i = 0; i < CharString_length(copy); ++i)
		if((U8) copy.ptr[i] < ' ')
			copy.ptrNonConst[i] = ' ';

	gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "%s", copy.ptr ? copy.ptr : ""));

clean:
	CharString_free(&copy, alloc);
	return s_uccess;
}

Bool GraphicsDeviceLossReport_format(
	const GraphicsDeviceLossReport *report, const Allocator *alloc, CharString *str, Error *e_rr
) {

	Bool s_uccess = true;

	const C8 *api = report->api < EGraphicsApi_Count ? EGraphicsApi_name[report->api] : "Graphics";

	gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "%s: device \"%s\" was lost", api, report->deviceName));

	if(report->fields & EGraphicsLossFields_Reason) {

		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, ", reason 0x%08" PRIX32, report->reasonCode));

		if(report->reasonName)
			gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, " (%s)", report->reasonName));
	}

	if(report->api == EGraphicsApi_Vulkan)
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\tVulkan %" PRIu32 ".%" PRIu32 ".%" PRIu32,
			(report->apiVersion >> 22) & 0x7F, (report->apiVersion >> 12) & 0x3FF, report->apiVersion & 0xFFF
		));

	else gotoIfError3(clean, CharString_appendFormat(
		alloc, str, e_rr, "\n\tAgility SDK version %" PRIu32, report->apiVersion
	));

	if(report->fields & EGraphicsLossFields_DriverInfo) {
		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, ", driver \""));
		gotoIfError3(clean, GraphicsLoss_appendFlat(str, report->driverInfo, alloc, e_rr));
		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "\""));
	}

	gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, ", device id 0x%" PRIx64, report->deviceId));

	if(report->fields & EGraphicsLossFields_State) {

		const C8 *state = "unknown";

		switch(report->state) {
			case EGraphicsLossState_Hung:       state = "hung (a timeout, nothing faulted)";    break;
			case EGraphicsLossState_Fault:      state = "fault";                                break;
			case EGraphicsLossState_PageFault:  state = "page fault";                           break;
			default:                                                                            break;
		}

		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "\n\tstate: %s", state));
	}

	if(report->fields & EGraphicsLossFields_Description) {
		gotoIfError3(clean, CharString_appendFormat(alloc, str, e_rr, "\n\t"));
		gotoIfError3(clean, GraphicsLoss_appendFlat(str, report->description.ptr, alloc, e_rr));
	}

	if(!(report->fields & (EGraphicsLossFields_State | EGraphicsLossFields_Description | EGraphicsLossFields_Faults)))
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\tnothing is known about what it faulted on (EGraphicsFeatures2_DeviceFault)"
		));

	if((report->fields & EGraphicsLossFields_Faults) && !report->faults.length)
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\tno fault address reported"
		));

	for(U64 i = 0; i < report->faults.length; ++i)
		gotoIfError3(clean, GraphicsLossFault_append(&report->faults.ptr[i], str, alloc, e_rr));

	for(U64 i = 0; i < report->vendorInfo.length; ++i) {

		const GraphicsLossVendor *vendor = &report->vendorInfo.ptr[i];

		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\tvendor: %.*s (code 0x%" PRIx64 ", data 0x%" PRIx64 ")",
			(int) CharString_length(vendor->description), vendor->description.ptr, vendor->code, vendor->data
		));
	}

	for(U64 i = 0; i < report->allocations.length; ++i) {

		const GraphicsLossAllocation *allocation = &report->allocations.ptr[i];

		//A resolved freed allocation already says it was freed

		const Bool unresolvedFreed = allocation->freed && allocation->object.resource.match == EGraphicsLossMatch_None;

		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\t%s: ", unresolvedFreed ? "freed allocation there" : "allocation there"
		));

		if(allocation->object.resource.match != EGraphicsLossMatch_None)
			gotoIfError3(clean, GraphicsLossResource_append(&allocation->object.resource, str, alloc, e_rr));

		else gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "%s (allocation type %" PRIu32 ")",
			CharString_length(allocation->apiName) ? allocation->apiName.ptr : "an object this device didn't register",
			allocation->apiType
		));
	}

	if(!(report->fields & EGraphicsLossFields_Breadcrumbs))
		gotoIfError3(clean, CharString_appendFormat(
			alloc, str, e_rr, "\n\tno breadcrumbs to say which scope it was in (EGraphicsDeviceFlags_Breadcrumbs)"
		));

	for(U64 i = 0; i < report->breadcrumbs.length; ++i)
		gotoIfError3(clean, GraphicsLossBreadcrumbs_append(
			&report->breadcrumbs.ptr[i], report->openScopes.ptr, str, alloc, e_rr
		));

clean:
	return s_uccess;
}

//One log line per line of the formatted report. An allocation failure still logs what was formatted before it.

static void GraphicsDeviceLossReport_log(const GraphicsDeviceLossReport *report, const Allocator *alloc) {

	CharString str = CharString_createNull();
	GraphicsDeviceLossReport_format(report, alloc, &str, NULL);

	const U64 length = CharString_length(str);

	if(!length)
		Log_errorLnx("%s: device \"%s\" was lost", EGraphicsApi_name[report->api], report->deviceName);

	for(U64 i = 0, start = 0; i <= length; ++i)
		if(i == length ? start < length : str.ptr[i] == '\n') {
			Log_errorLnx("%.*s", (int) (i - start), str.ptr + start);
			start = i + 1;
		}

	CharString_free(&str, alloc);
}

U32 GraphicsDevice_claimBreadcrumb(GraphicsDevice *device, U32 scopeId) {

	ListU32 *scopes = &device->breadcrumbScopes[device->fifId];

	if(!device->breadcrumbs || scopes->length >= GRAPHICS_BREADCRUMBS)
		return U32_MAX;

	if(!ListU32_pushBack(scopes, scopeId, GraphicsDevice_getAlloc(device), NULL))
		return U32_MAX;

	return (U32) scopes->length - 1;
}

//Newest frame first: the scopes the GPU began and never ended are where it was when it was lost.

void GraphicsDevice_startBreadcrumbs(GraphicsDevice *device) {

	if(!device->breadcrumbs)
		return;

	U32 *slots = device->breadcrumbs + (U64) device->fifId * GRAPHICS_BREADCRUMBS;
	const ListU32 scopes = device->breadcrumbScopes[device->fifId];

	//A finished frame has every slot at 2. One with a slot at 1 was entered and never left, which only a lost device
	// does, so it is kept for the report; one with slots still at 0 and none at 1 never reached the GPU at all (its
	// submit failed), which says nothing about a loss.
	//Nor does a frame whose submit failed without a loss (breadcrumbFailedFrames), even with a slot at 1:
	// a flush can have run its begins while their ends sat in the part that never executed, so it is never kept.
	//Keeping only frames reused after a reported loss would fail the other way:
	// a driver can signal a lost device's fence, so the loss only shows submits after the frame it happened in.

	const U64 failedBit = (U64) 1 << device->fifId;
	const Bool failed = !!(device->breadcrumbFailedFrames & failedBit);
	device->breadcrumbFailedFrames &= ~failedBit;

	Bool entered = false;

	if(!failed)
		for(U64 i = 0; i < scopes.length && !entered; ++i)
			entered = slots[i] == 1;

	if(entered && !device->breadcrumbUnfinishedScopes.length) {

		const Allocator *alloc = GraphicsDevice_getAlloc(device);

		if (
			ListU32_resize(&device->breadcrumbUnfinishedSlots, scopes.length, alloc, NULL) &&
			ListU32_createCopy(scopes, alloc, &device->breadcrumbUnfinishedScopes, NULL)
		) {
			for(U64 i = 0; i < scopes.length; ++i)
				device->breadcrumbUnfinishedSlots.ptrNonConst[i] = slots[i];

			device->breadcrumbUnfinishedSubmit = device->breadcrumbSubmit[device->fifId];
		}
	}

	for(U32 i = 0; i < scopes.length; ++i)
		slots[i] = 0;

	ListU32_clear(&device->breadcrumbScopes[device->fifId], NULL);
	device->breadcrumbSubmit[device->fifId] = device->submitId;
}

//One submit's scopes as the report holds them: how many ended, the ones that began without ending, and the last that
// ended. A submit that failed before it all reached the GPU keeps only its count, since its slots say nothing.

static Bool GraphicsDevice_pushBreadcrumbs(
	GraphicsDeviceLossReport *report, U64 submit, const ListU32 scopes, const U32 *slots,
	Bool unfinishedReuse, Bool failed, const Allocator *alloc
) {

	GraphicsLossBreadcrumbs crumbs = (GraphicsLossBreadcrumbs) {
		.submit = submit,
		.openStart = (U32) report->openScopes.length,
		.scopeCount = (U32) scopes.length,
		.lastEnded = (GraphicsLossScope) { .id = U32_MAX, .slot = U32_MAX },
		.unfinishedReuse = unfinishedReuse,
		.failed = failed
	};

	if(!failed)
		for(U32 j = 0; j < scopes.length; ++j) {

			const GraphicsLossScope scope = (GraphicsLossScope) { .id = scopes.ptr[j], .slot = j };

			if(slots[j] == 2) {
				++crumbs.ended;
				crumbs.lastEnded = scope;
			}

			else if(slots[j] == 1) {

				if(!ListGraphicsLossScope_pushBack(&report->openScopes, scope, alloc, NULL))
					return false;

				++crumbs.openCount;
			}
		}

	return ListGraphicsLossBreadcrumbs_pushBack(&report->breadcrumbs, crumbs, alloc, NULL);
}

//The submit the device was lost in, when a later one reused its frame before the loss showed, then each frame in
// flight newest first. Takes the kept submit out of the device, which reports it once.

Bool GraphicsDevice_fillLossBreadcrumbs(GraphicsDevice *device, GraphicsDeviceLossReport *report) {

	if(!device->breadcrumbs)
		return true;

	const Allocator *alloc = GraphicsDevice_getAlloc(device);
	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return false;

	Bool ok = true;

	if(device->breadcrumbUnfinishedScopes.length) {

		ok = GraphicsDevice_pushBreadcrumbs(
			report, device->breadcrumbUnfinishedSubmit, device->breadcrumbUnfinishedScopes,
			device->breadcrumbUnfinishedSlots.ptr, true, false, alloc
		);

		ListU32_clear(&device->breadcrumbUnfinishedScopes, NULL);
		ListU32_clear(&device->breadcrumbUnfinishedSlots, NULL);
	}

	U32 order[MAX_FRAMES_IN_FLIGHT];

	for(U32 i = 0; i < device->framesInFlight; ++i)
		order[i] = i;

	for(U32 i = 0; i < device->framesInFlight; ++i)
		for(U32 j = i + 1; j < device->framesInFlight; ++j)
			if(device->breadcrumbSubmit[order[j]] > device->breadcrumbSubmit[order[i]]) {
				const U32 tmp = order[i];
				order[i] = order[j];
				order[j] = tmp;
			}

	for(U32 i = 0; i < device->framesInFlight && ok; ++i) {

		const U32 fif = order[i];
		const ListU32 scopes = device->breadcrumbScopes[fif];

		if(scopes.length)
			ok = GraphicsDevice_pushBreadcrumbs(
				report, device->breadcrumbSubmit[fif], scopes, device->breadcrumbs + (U64) fif * GRAPHICS_BREADCRUMBS,
				false, !!(device->breadcrumbFailedFrames & ((U64) 1 << fif)), alloc
			);
	}

	if(ok)
		report->fields |= EGraphicsLossFields_Breadcrumbs;

	else {
		ListGraphicsLossBreadcrumbs_free(&report->breadcrumbs, alloc);
		ListGraphicsLossScope_free(&report->openScopes, alloc);
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return ok;
}

//What the device knows without asking the API: which one it is, and which driver.

void GraphicsDevice_fillLossIdentity(GraphicsDevice *device, GraphicsDeviceLossReport *report) {

	const GraphicsInstance *instance = GraphicsInstanceRef_ptr(device->instance);

	report->api = instance->api;
	report->apiVersion = instance->apiVersion;
	report->vendorId = device->info.vendor;
	report->deviceId = device->info.id;
	report->time = Time_now();

	Buffer_memcpy(
		Buffer_createRef(report->deviceName, sizeof(report->deviceName)),
		Buffer_createRefConst(device->info.name, sizeof(device->info.name))
	);

	if(!device->info.driverInfo[0])
		return;

	Buffer_memcpy(
		Buffer_createRef(report->driverInfo, sizeof(report->driverInfo)),
		Buffer_createRefConst(device->info.driverInfo, sizeof(device->info.driverInfo))
	);

	report->fields |= EGraphicsLossFields_DriverInfo;
}

void GraphicsDeviceRef_reportLoss(GraphicsDeviceRef *deviceRef) {

	if(!deviceRef)
		return;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return;

	//The backend says whether the device is lost at all; a submit or wait fails for other reasons too.
	//Checked and set under the lock, so two threads seeing the failure report it once.

	if(!AtomicI64_load(&device->lossReported)) {

		const Allocator *alloc = GraphicsDevice_getAlloc(device);
		GraphicsDeviceLossReport report = (GraphicsDeviceLossReport) { 0 };

		if(GraphicsDeviceRef_reportLossExt(deviceRef, &report)) {

			GraphicsDevice_fillLossIdentity(device, &report);
			GraphicsDevice_fillLossBreadcrumbs(device, &report);
			GraphicsDevice_resolveLossReport(device, &report, NULL);
			GraphicsDeviceLossReport_log(&report, alloc);

			device->lossReport = report;
			report = (GraphicsDeviceLossReport) { 0 };
			AtomicI64_store(&device->lossReported, 1);
		}

		GraphicsDeviceLossReport_free(&report, alloc);
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);
}

Bool GraphicsDeviceRef_simulateLoss(GraphicsDeviceRef *deviceRef, Error *e_rr) {
	return GraphicsDeviceRef_simulateLossExt(deviceRef, e_rr);
}

const GraphicsDeviceLossReport *GraphicsDeviceRef_getLossReport(GraphicsDeviceRef *deviceRef) {

	if(!deviceRef)
		return NULL;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if(!AtomicI64_load(&device->lossReported))
		GraphicsDeviceRef_reportLoss(deviceRef);

	return AtomicI64_load(&device->lossReported) ? &device->lossReport : NULL;
}

Bool GraphicsDeviceRef_isLost(GraphicsDeviceRef *deviceRef) {
	return deviceRef && AtomicI64_load(&GraphicsDeviceRef_ptr(deviceRef)->lossReported);
}

void GraphicsDevice_freeResourceRegistry(GraphicsDevice *device, const Allocator *alloc) {

	for(U64 i = 0; i < device->liveResources.list.length; ++i)
		CharString_free(&device->liveResources.list.ptrNonConst[i].name, alloc);

	HashSetLiveResource_free(&device->liveResources, alloc);

	for(U32 i = 0; i < GRAPHICS_FREED_RESOURCES; ++i)
		CharString_free(&device->freedResources[i].name, alloc);

	for(U32 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
		ListU32_free(&device->breadcrumbScopes[i], alloc);

	ListU32_free(&device->breadcrumbUnfinishedScopes, alloc);
	ListU32_free(&device->breadcrumbUnfinishedSlots, alloc);
	GraphicsDeviceLossReport_free(&device->lossReport, alloc);
}
