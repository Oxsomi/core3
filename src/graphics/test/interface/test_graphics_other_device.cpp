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

//graphics/test/interface/test_graphics_other_device.cpp

//Coverage group 39h: objects of another device are refused by the pipeline layout, descriptor layout,
// table and descriptors.

#include "graphics/graphics.hpp"

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
	#include "platforms/platform.h"
}}

extern "C" void Test_graphicsOtherDevice(
	oxc::c::Test *t, oxc::c::GraphicsInstanceRef *instRef, const oxc::c::GraphicsDeviceInfo *info,
	oxc::c::GraphicsDeviceRef *baseDevRef
) {

	using namespace oxc;
	using namespace oxc::c;
	using namespace oxc::gfx;
	using namespace oxc::gfxtest;

	Device baseDev = Device::share(baseDevRef);
	const GraphicsDeviceCapabilities base = baseDev.info().capabilities;

	if(!(base.flags.features & EGraphicsFeatures_Bindless))
		return;

	const Bool isSpirv = RefPtr_data(instRef, GraphicsInstance)->api == EGraphicsApi_Vulkan;

	Device other = Test_createConfigDevice(
		t, instRef, info, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default, "configOtherCreate"
	);

	if(!other)
		return;

	SamplerInfo otherSamplerInfo = {
		.filter = ESamplerFilterMode_Nearest,
		.addressU = ESamplerAddressMode_ClampToEdge,
		.addressV = ESamplerAddressMode_ClampToEdge,
		.addressW = ESamplerAddressMode_ClampToEdge
	};

	gfx::DeviceBuffer otherBuf;
	gfx::Sampler otherSampler;
	gfx::DescriptorLayout otherLayout, otherPushLayout, immLayout, baseLayout, rowsLayout;
	gfx::PipelineLayout bindingsPl, pushPl;

	OwnedLayoutInfo otherInfo(other.alloc());

	OwnedLayoutInfo pushInfo(other.alloc());
	pushInfo.list.flags = EDescriptorLayoutFlags_HasPushDescriptors;

	DescriptorBinding bufferBinding = {
		.registerType = EGfxRegisterType_ByteAddressBuffer,
		.count = 1,
		.binding = {
			.space = 0,
			.binding = 1
		},
		.visibility = U32_MAX
	};

	const CharString bufferName = name("_otherBuffer");
	const CharString otherSamplerName = name("_otherSampler");

	if (
		Test_assert(t, "otherBufferCreate", other.createBuffer(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_CPUBacked),
			"Other device buffer", 64, otherBuf, nullptr, &t->err
		)) &&
		Test_assert(t, "otherSamplerCreate", other.createSampler(
			otherSamplerInfo, "Other device sampler", otherSampler, nullptr, true, &t->err
		)) &&
		Test_assert(t, "otherLayoutBinding", ListDescriptorBinding_pushBack(
			&otherInfo.list.bindings, bufferBinding, other.alloc(), &t->err
		)) &&
		Test_assert(t, "otherLayoutName", ListCharString_pushBack(
			&otherInfo.list.bindingNames, bufferName, other.alloc(), &t->err
		)) &&
		Test_assert(t, "otherLayoutCreate", other.createDescriptorLayout(
			otherInfo.list, "Other buffer layout", otherLayout, &t->err
		)) &&
		Test_assert(t, "otherPushBinding", ListDescriptorBinding_pushBack(
			&pushInfo.list.bindings, bufferBinding, other.alloc(), &t->err
		)) &&
		Test_assert(t, "otherPushName", ListCharString_pushBack(
			&pushInfo.list.bindingNames, bufferName, other.alloc(), &t->err
		)) &&
		Test_assert(t, "otherPushLayoutCreate", other.createDescriptorLayout(
			pushInfo.list, "Other push layout", otherPushLayout, &t->err
		))
	) {

		Error refusedBind = Error_none();
		const Bool createdBind = baseDev.createPipelineLayout(
			{ .bindings = otherLayout.handle() }, "Other bindings layout", bindingsPl, &refusedBind
		);

		Test_assert(t, "otherDevicePipelineBindings", !createdBind);
		Test_assert(t, "otherDevicePipelineBindingsError",
			refusedBind.genericError == EGenericError_UnsupportedOperation && refusedBind.errorSubId == 0
		);

		Error refusedPush = Error_none();
		const Bool createdPush = baseDev.createPipelineLayout(
			{ .pushDescriptors = otherPushLayout.handle() }, "Other push pipeline layout", pushPl, &refusedPush
		);

		Test_assert(t, "otherDevicePipelinePush", !createdPush);
		Test_assert(t, "otherDevicePipelinePushError",
			refusedPush.genericError == EGenericError_UnsupportedOperation && refusedPush.errorSubId == 1
		);

		OwnedLayoutInfo immInfo(other.alloc());
		U32 immId = 0;

		DescriptorBinding immBinding = {
			.registerType = EGfxRegisterType_Sampler,
			.count = 1,
			.binding = {
				.space = 0,
				.binding = isSpirv ? 1u : 0u
			},
			.visibility = U32_MAX
		};

		const Bool immAdded = Test_assert(t, "otherImmAdd", DescriptorLayoutInfo_addImmutableSampler(
			&immInfo.list, otherSampler.handle(), &immId, other.alloc(), &t->err
		));

		if(immAdded) {

			immBinding.immutableSamplerId = immId;

			Test_assert(t, "otherImmBinding", ListDescriptorBinding_pushBack(
				&immInfo.list.bindings, immBinding, other.alloc(), &t->err
			));

			Test_assert(t, "otherImmName", ListCharString_pushBack(
				&immInfo.list.bindingNames, otherSamplerName, other.alloc(), &t->err
			));

			Error refusedImm = Error_none();
			const Bool createdImm = baseDev.createDescriptorLayout(
				immInfo.list, "Other sampler layout", immLayout, &refusedImm
			);

			Test_assert(t, "otherDeviceImmutableSampler", !createdImm);
			Test_assert(t, "otherDeviceImmutableSamplerError",
				refusedImm.genericError == EGenericError_UnsupportedOperation && refusedImm.errorSubId == 0
			);

			const Bool controlCreated = other.createDescriptorLayout(
				immInfo.list, "Other sampler layout", immLayout, &t->err
			);

			Test_assert(t, "otherSamplerLayoutControl", controlCreated);
		}

		//The immutableSamplers list is public, so an entry can be NULL or a ref that is not a Sampler; the layout
		// creation refuses such an entry before it reads it as one.

		OwnedLayoutInfo bakedInfo(other.alloc());
		OwnedLayoutInfo nullInfo(other.alloc());

		DescriptorBinding bakedBinding = immBinding;
		bakedBinding.immutableSamplerId = 1;

		const Bool bakedPushed = Test_assert(t, "otherBakedPush", ListRefPtr_pushBack(
			&bakedInfo.list.immutableSamplers, otherBuf.handle(), other.alloc(), &t->err
		));

		if(bakedPushed)
			(void) RefPtr_inc(otherBuf.handle());

		Test_assert(t, "otherBakedBinding", ListDescriptorBinding_pushBack(
			&bakedInfo.list.bindings, bakedBinding, other.alloc(), &t->err
		));

		Test_assert(t, "otherBakedName", ListCharString_pushBack(
			&bakedInfo.list.bindingNames, otherSamplerName, other.alloc(), &t->err
		));

		Error refusedBaked = Error_none();
		const Bool createdBaked = baseDev.createDescriptorLayout(
			bakedInfo.list, "Other buffer as sampler layout", immLayout, &refusedBaked
		);

		Test_assert(t, "otherDeviceBakedSamplerType", !createdBaked);
		Test_assert(t, "otherDeviceBakedSamplerTypeError",
			refusedBaked.genericError == EGenericError_InvalidParameter && refusedBaked.paramId == 1 &&
			refusedBaked.errorSubId == 0
		);

		Test_assert(t, "otherNullPush", ListRefPtr_pushBack(
			&nullInfo.list.immutableSamplers, nullptr, other.alloc(), &t->err
		));

		Test_assert(t, "otherNullBinding", ListDescriptorBinding_pushBack(
			&nullInfo.list.bindings, bakedBinding, other.alloc(), &t->err
		));

		Test_assert(t, "otherNullName", ListCharString_pushBack(
			&nullInfo.list.bindingNames, otherSamplerName, other.alloc(), &t->err
		));

		Error refusedNull = Error_none();
		const Bool createdNull = baseDev.createDescriptorLayout(
			nullInfo.list, "Null sampler layout", immLayout, &refusedNull
		);

		Test_assert(t, "otherDeviceBakedSamplerNull", !createdNull);
		Test_assert(t, "otherDeviceBakedSamplerNullError",
			refusedNull.genericError == EGenericError_InvalidParameter && refusedNull.paramId == 1 &&
			refusedNull.errorSubId == 0
		);

		gfx::DescriptorHeap baseHeap;

		//The pool has to cover the base table's buffer and the counter row.

		const Bool heapCreated = Test_assert(t, "otherHeapCreate", baseDev.createDescriptorHeap(
			{ .maxBuffersRW = 2, .maxDescriptorTables = 2 },
			"Other device heap", baseHeap, &t->err
		));

		if(heapCreated) {
			gfx::DescriptorTable refusedTable, baseTable, rowsTable;
			TableGuard tableGuard{ { &baseTable, &rowsTable } };

			Error refusedTab = Error_none();
			const Bool createdTab = baseHeap.createTable(
				otherLayout, "Other layout table", refusedTable, EDescriptorTableFlags_None, &refusedTab
			);

			Test_assert(t, "otherDeviceTable", !createdTab);
			Test_assert(t, "otherDeviceTableError",
				refusedTab.genericError == EGenericError_UnsupportedOperation && refusedTab.errorSubId == 0
			);

			OwnedLayoutInfo baseInfo(baseDev.alloc());

			if (
				Test_assert(t, "otherBaseBinding", ListDescriptorBinding_pushBack(
					&baseInfo.list.bindings, bufferBinding, baseDev.alloc(), &t->err
				)) &&
				Test_assert(t, "otherBaseName", ListCharString_pushBack(
					&baseInfo.list.bindingNames, bufferName, baseDev.alloc(), &t->err
				)) &&
				Test_assert(t, "otherBaseLayoutCreate", baseDev.createDescriptorLayout(
					baseInfo.list, "Base buffer layout", baseLayout, &t->err
				)) &&
				Test_assert(t, "otherBaseTable", baseHeap.createTable(
					baseLayout, "Base layout table", baseTable, EDescriptorTableFlags_None, &t->err
				))
			) {
				const Descriptor desc = Descriptor_buffer(otherBuf.handle(), 0, 0, NULL, 0);

				Error refusedSet = Error_none();
				const Bool setDone = baseTable.setRange(0, 0, { desc }, false, &refusedSet);

				Test_assert(t, "otherDeviceSetDescriptors", !setDone);
				Test_assert(t, "otherDeviceSetDescriptorsError",
					refusedSet.genericError == EGenericError_UnsupportedOperation && refusedSet.errorSubId == 1
				);
			}

			OwnedLayoutInfo rowsInfo(baseDev.alloc());

			DescriptorBinding counterBinding = {
				.registerType = EGfxRegisterType_StructuredBufferAtomic,
				.count = 1,
				.binding = {
					.space = 0,
					.binding = 4
				},
				.visibility = U32_MAX,
				.structedBufferStride = 4
			};

			if (
				Test_assert(t, "otherRowsCounterBinding", ListDescriptorBinding_pushBack(
					&rowsInfo.list.bindings, counterBinding, baseDev.alloc(), &t->err
				)) &&
				Test_assert(t, "otherRowsCounterName", ListCharString_pushBack(
					&rowsInfo.list.bindingNames, name("_otherCounter"), baseDev.alloc(), &t->err
				)) &&
				Test_assert(t, "otherRowsLayoutCreate", baseDev.createDescriptorLayout(
					rowsInfo.list, "Base rows layout", rowsLayout, &t->err
				)) &&
				Test_assert(t, "otherRowsTable", baseHeap.createTable(
					rowsLayout, "Base rows table", rowsTable, EDescriptorTableFlags_None, &t->err
				))
			) {
				gfx::DeviceBuffer baseBuf;

				if(Test_assert(t, "otherBaseBufCreate", baseDev.createBuffer(
					EDeviceBufferUsage_None,
					(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_CPUBacked),
					"Base device buffer", 64, baseBuf, nullptr, &t->err
				))) {

					//The buffer belongs to the table's device, the counter to the other one.

					const Descriptor counterDesc = Descriptor_buffer(baseBuf.handle(), 0, 0, otherBuf.handle(), 0);

					Error refusedCounterSet = Error_none();
					const Bool counterSetDone =
						rowsTable.setRange(0, 0, { counterDesc }, false, &refusedCounterSet);

					Test_assert(t, "otherDeviceCounterSetDescriptors", !counterSetDone);
					Test_assert(t, "otherDeviceCounterSetDescriptorsError",
						refusedCounterSet.genericError == EGenericError_UnsupportedOperation &&
						refusedCounterSet.paramId == 0 && refusedCounterSet.errorSubId == 2
					);
				}
			}
		}
	}

	(void) other.wait();
}
