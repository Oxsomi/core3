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

//samples/compute_readback/main.cpp
//Dispatch a compute shader and verify each word read back from its bindless buffer.

#include "graphics/graphics.hpp"
#include "platforms/file.hpp"
#include "formats/oiSH.hpp"
#include "types/container/log.hpp"

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	constexpr U32 wordCount = 256;
	constexpr U32 threadsPerGroup = 64;
	constexpr U32 expectedWord(U32 i) { return i * 3 + 1; }

	Bool run(const Allocator *alloc, Error *e_rr) {

		Bool s_uccess = true;

		{
			GraphicsApplicationInfo appInfo = { .name = StringView("compute_readback").handle(), .version = 1 };
			Instance instance;

			gotoIfError3(clean, Instance::create(
				appInfo, EGraphicsApi_Count, EGraphicsInstanceFlags_None, alloc, instance, e_rr
			));

			const GraphicsDeviceCapabilities required = { .flags = { .features = EGraphicsFeatures_Bindless } };
			GraphicsDeviceInfo deviceInfo{};

			gotoIfError3(clean, instance.getPreferredDevice(
				required, deviceInfo, nullptr, GraphicsInstance_vendorMaskAll, GraphicsInstance_deviceTypeAll, e_rr
			));

			Device device;

			gotoIfError3(clean, Device::create(
				instance, deviceInfo, EGraphicsDeviceFlags_None, device, EGraphicsBufferingMode_Default, nullptr, nullptr,
				e_rr
			));

			//Read the compiled shader from the sample section.
			file::Types types(alloc);
			gotoIfError3(clean, file::loadVirtual("//sample", types, alloc, e_rr));

			oxc::Buffer data(*alloc);
			gotoIfError3(clean, file::read("//sample/shaders/compute.oiSH", types, data, 0, 0, 0, e_rr));

			oxc::MemoryStream stream;
			gotoIfError3(clean, oxc::MemoryStream::fromBufferRegion(data, types.memStream, stream, 0, 0, e_rr));

			U64 streamOffset = 0;
			oxc::SHFile shFile(*device.alloc());
			gotoIfError3(clean, shFile.read(stream, &streamOffset, false, e_rr));

			const U32 entryId = device.getFirstShaderEntry(shFile.handle(), "main");

			if(entryId == U32_MAX)
				retError(clean, Error_notFound(0, 0, "run() shader entry main not found"));

			//The bindless write handle is a push constant, so the layout declares it on top of the device's defaults.
			DescriptorBinding pushConstants{};
			OwnedList<DescriptorLayoutInfo> layoutInfo(device.alloc());

			gotoIfError3(clean, device.detectLayout(
				shFile.handle(), entryId, layoutInfo.list, nullptr, &pushConstants, {}, nullptr,
				EDescriptorLayoutFlags_None, EDetectDescriptorLayoutFlags_AssumePushConstants, e_rr
			));

			if(!pushConstants.count)
				retError(clean, Error_invalidState(0, "run() shader declares no push constants"));

			pushConstants.visibility = (U32) 1 << EGfxPipelineStage_Compute;

			PipelineLayoutInfo pipelineLayoutInfo{};
			pipelineLayoutInfo.bindings = device.defaultDescLayout();
			pipelineLayoutInfo.pushDescriptors = device.defaultCBufferLayout();
			pipelineLayoutInfo.pushConstants = pushConstants;
			gfx::PipelineLayout layout;
			gotoIfError3(clean, device.createPipelineLayout(pipelineLayoutInfo, "compute pipeline layout", layout, e_rr));

			gfx::Pipeline pipeline;
			gotoIfError3(clean, device.createComputePipeline(
				shFile.handle(), "main", "compute pipeline", pipeline, {}, &layout, e_rr
			));

			gfx::DeviceBuffer buffer;
			gotoIfError3(clean, device.createBuffer(
				EDeviceBufferUsage_None,
				(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked),
				"compute output", wordCount * sizeof(U32), buffer, nullptr, e_rr
			));

			gfx::CommandList commandList;
			gotoIfError3(clean, device.createCommandList(2 * KIBI, 32, 16, commandList, true, e_rr));
			gotoIfError3(clean, commandList.begin(true, e_rr));

			const U32 pushData[2] = { buffer.writeHandle(), 0 };
			const Transition transition = { .resource = buffer.handle(), .stage = EPipelineStage_Compute, .isWrite = true };
			gfx::CommandScope scope = commandList.scope({ transition }, 1, {}, e_rr);
			gotoIfError3(clean, (Bool) scope);
			gotoIfError3(clean, scope.setComputePipeline(pipeline, e_rr));
			gotoIfError3(clean, scope.setPushConstants(pushData, e_rr));
			gotoIfError3(clean, scope.dispatch1D(wordCount / threadsPerGroup, e_rr));
			gotoIfError3(clean, scope.end(e_rr));
			gotoIfError3(clean, commandList.end(e_rr));

			//The submit records the pull after the dispatch.
			gotoIfError3(clean, buffer.pullRegion(0, 0, nullptr, nullptr, e_rr));
			gotoIfError3(clean, device.submit({ &commandList }, {}, 0, 0, e_rr));
			gotoIfError3(clean, device.wait(e_rr));

			const U32 *values = (const U32*) buffer.data()->cpuData.ptr;

			for(U32 i = 0; i < wordCount; ++i)
				if(values[i] != expectedWord(i))
					retError(clean, Error_invalidState(1, "run() unexpected compute result"));

			Log::debugLn(*alloc, "compute_readback verified %u words", wordCount);
		}

	clean:
		return s_uccess;
	}
}

Platform_defineEntrypoint() {
	Error error = Error_none();

	if(!Platform_create(Platform_argc, Platform_argv, Platform_getData(), NULL, true, &error))
		Platform_return(1);

	const Allocator *alloc = Platform_instance->alloc;
	const Bool success = run(alloc, &error);

	if(!success)
		Log::print(*alloc, error, ELogLevel_Error, (ELogOptions) (c::ELogOptions_NewLine | ELogOptions_NoBreak));

	Platform_cleanup();
	Platform_return(success ? 0 : 1);
}
