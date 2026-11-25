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

//graphics/generic/device_loss.h

#pragma once
#include "graphics/generic/device_info.h"
#include "types/container/list.h"
#include "types/container/string.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;

//What a lost device can say about itself, as data (the "Device loss" section of the graphics API doc).
//A field the backend or the device could not know is absent, never zero or empty: its bit in `fields` says whether
// it was known. An empty list under a present bit is a known nothing (a timeout faults no address).

typedef enum EGraphicsLossFields {
	EGraphicsLossFields_None            = 0,
	EGraphicsLossFields_Reason          = 1 << 0,       //reasonCode and reasonName
	EGraphicsLossFields_State           = 1 << 1,       //state
	EGraphicsLossFields_Description     = 1 << 2,       //description
	EGraphicsLossFields_Faults          = 1 << 3,       //faults
	EGraphicsLossFields_VendorInfo      = 1 << 4,       //vendorInfo
	EGraphicsLossFields_Allocations     = 1 << 5,       //allocations
	EGraphicsLossFields_Breadcrumbs     = 1 << 6,       //breadcrumbs
	EGraphicsLossFields_DriverInfo      = 1 << 7        //driverInfo
} EGraphicsLossFields;

typedef enum EGraphicsLossState {
	EGraphicsLossState_Hung,                            //A timeout: the work took too long, nothing faulted
	EGraphicsLossState_Fault,
	EGraphicsLossState_PageFault,
	EGraphicsLossState_Unknown                          //The API doesn't tell hung from faulted
} EGraphicsLossState;

typedef enum EGraphicsLossFaultKind {
	EGraphicsLossFaultKind_Unknown,                     //An address the API doesn't classify
	EGraphicsLossFaultKind_ReadInvalid,
	EGraphicsLossFaultKind_WriteInvalid,
	EGraphicsLossFaultKind_ExecuteInvalid,
	EGraphicsLossFaultKind_IPUnknown,
	EGraphicsLossFaultKind_IPInvalid,
	EGraphicsLossFaultKind_IPFault
} EGraphicsLossFaultKind;

typedef enum EGraphicsLossMatch {
	EGraphicsLossMatch_None,                            //Nothing this device registered
	EGraphicsLossMatch_Live,
	EGraphicsLossMatch_Freed
} EGraphicsLossMatch;

//A buffer or texture as the registry names it. The name is this device's own copy.

typedef struct GraphicsLossResource {

	EGraphicsLossMatch match;
	U8 type;                                            //EResourceType
	U8 hasOffset;                                       //offset is into the device address range of size bytes
	U16 padding;

	U32 blockId;                                        //The memory block it lived in, U32_MAX if none
	U32 padding1;

	U64 offset;
	U64 size;                                           //Device address range, 0 where the API gives none (a texture)
	U64 blockOffset;

	Ns freedAgo;                                        //Freed: how long before the report it was freed

	CharString name;                                    //Empty if it was never named

} GraphicsLossResource;

//An API object resolved against the registry. The backend names it by apiObject, the device fills resource.

typedef struct GraphicsLossObject {
	U64 apiObject;                                      //0 if the API gave none
	GraphicsLossResource resource;                      //match None: not an object this device registered
} GraphicsLossObject;

//The registered range, or reported memory binding, nearest to an address that nothing holds.
//A registered one is resolved by its range; a bound one by object.apiObject.

typedef struct GraphicsLossNeighbour {

	U8 present;
	U8 padding[7];

	U64 address, size;
	U64 distance;                                       //Bytes between the faulting address and the range

	GraphicsLossObject object;

} GraphicsLossNeighbour;

typedef struct GraphicsLossFault {

	U64 address;
	U64 precision;                                      //Address bits the API says are exact, 0 where it gives none

	EGraphicsLossFaultKind kind;
	U8 viaBinding;                                      //object.resource was found through object.apiObject, not the address
	U8 padding[3];

	//Backend: object.apiObject is the object whose reported memory binding holds the address
	// (a Vulkan image has no device address), 0 if none, and boundOffset the address's offset into that binding.
	//Device: object.resource is what holds the address.

	U64 boundOffset;
	GraphicsLossObject object;

	//Set where nothing holds the address: what lies around it, since a read past a buffer's end lands right after it.
	//Index 0 is below the address and 1 above. The backend fills bound, the device fills registered.

	GraphicsLossNeighbour registered[2];
	GraphicsLossNeighbour bound[2];
	U64 boundCount;                                     //How many bindings the API reported, where it reports any

} GraphicsLossFault;

typedef struct GraphicsLossVendor {
	U64 code, data;
	CharString description;
} GraphicsLossVendor;

//An allocation the API found at a faulting address: existing, or freed shortly before.
//Resolved against the registry by object.apiObject, else known only by the API's own name and type.

typedef struct GraphicsLossAllocation {

	U8 freed;
	U8 padding[3];
	U32 apiType;                                        //D3D12: D3D12_DRED_ALLOCATION_TYPE

	CharString apiName;                                 //Empty if the API has none

	GraphicsLossObject object;

} GraphicsLossAllocation;

//A scope that began and never ended. Slot is where it sits in its submit.

typedef struct GraphicsLossScope {
	U32 id;                                             //As the app recorded it, or GRAPHICS_BREADCRUMB_UPLOADS / READBACKS
	U32 slot;
} GraphicsLossScope;

TList(GraphicsLossScope);

//One submit's scopes (EGraphicsDeviceFlags_Breadcrumbs). Its open scopes are a range of the report's openScopes.

typedef struct GraphicsLossBreadcrumbs {

	U64 submit;

	U32 scopeCount;
	U32 ended;
	GraphicsLossScope lastEnded;                        //id U32_MAX if none ended

	U8 unfinishedReuse;                                 //Kept when its frame was reused unfinished: likely where it was lost
	U8 failed;                                          //It failed before it all reached the GPU, so its scopes say nothing
	U8 padding[6];

	U32 openStart, openCount;                           //Scopes that began and never ended, in slot order

} GraphicsLossBreadcrumbs;

TList(GraphicsLossFault);
TList(GraphicsLossVendor);
TList(GraphicsLossAllocation);
TList(GraphicsLossBreadcrumbs);

typedef struct GraphicsDeviceLossReport {

	EGraphicsLossFields fields;

	//Always known

	EGraphicsApi api;
	U32 apiVersion;                                     //Vulkan: packed VK_MAKE_API_VERSION of the instance; D3D12: Agility SDK
	EGraphicsVendorId vendorId;
	U64 deviceId;                                       //GraphicsDeviceInfo::id
	Ns time;                                            //When the loss was reported
	C8 deviceName[256];

	//The API's own code (an HRESULT, a VkResult) and its name where OxC3 knows it

	U32 reasonCode;
	EGraphicsLossState state;
	const C8 *reasonName;                               //Static, NULL if unknown

	C8 driverInfo[256];
	CharString description;                             //The driver's own words (VK_EXT_device_fault)

	ListGraphicsLossFault faults;
	ListGraphicsLossVendor vendorInfo;
	ListGraphicsLossAllocation allocations;
	ListGraphicsLossBreadcrumbs breadcrumbs;            //Newest frame first
	ListGraphicsLossScope openScopes;                   //Every submit's open scopes, one range per breadcrumbs entry

} GraphicsDeviceLossReport;

//Frees a report and everything it owns, with the allocator its lists were made with.

void GraphicsDeviceLossReport_free(GraphicsDeviceLossReport *report, const Allocator *alloc);

//The report as the device logs it, one line per fact; only what is present. Appends to str, which the caller owns.

Bool GraphicsDeviceLossReport_format(
	const GraphicsDeviceLossReport *report, const Allocator *alloc, CharString *str, Error *e_rr
);

#ifdef __cplusplus
	}
#endif
