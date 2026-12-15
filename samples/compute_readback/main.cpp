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
//Headless compute readback: a compute shader fills 256 U32 words (word i = i * 3 + 1) in a bindless GPU
// buffer; the sample pulls it back, checks every word, prints one line and exits 0 on success.

#include "graphics/graphics.hpp"
#include "platforms/file.hpp"
#include "formats/oiSH.hpp"
#include "types/container/log.hpp"

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {
	//The shader stores id * 3 + 1; keep the two in step.
	constexpr U32 wordCount = 256;
	constexpr U32 threadsPerGroup = 64;
	constexpr U32 expectedWord(U32 i) { return i * 3 + 1; }

	Bool run(const Allocator *alloc, Error *e_rr) {
		GraphicsApplicationInfo appInfo = {.name = CharString_createRefCStrConst("compute_readback"), .version = 1};
		Instance instance;

		if(!Instance::create(appInfo, EGraphicsApi_Count, EGraphicsInstanceFlags_None, alloc, instance, e_rr)) return false;

		const GraphicsDeviceCapabilities required{};
		GraphicsDeviceInfo deviceInfo{};

		if(!instance.getPreferredDevice(
			required, deviceInfo, nullptr, GraphicsInstance_vendorMaskAll, GraphicsInstance_deviceTypeAll, e_rr
		))
			return false;

		Device device;

		if(!Device::create(
			instance, deviceInfo, EGraphicsDeviceFlags_None, device, EGraphicsBufferingMode_Default, nullptr, nullptr,
			e_rr
		))
			return false;

		//The compiled shader ships in the sample's virtual section; SHFile reads it off a memory stream.
		file::Types types(alloc);
		if(!file::loadVirtual("//sample", types, alloc, e_rr)) return false;

		oxc::Buffer data(*alloc);
		if(!file::read("//sample/shaders/compute.oiSH", types, data, 0, 0, 0, e_rr)) return false;

		oxc::MemoryStream stream;
		if(!oxc::MemoryStream::fromBufferRegion(data, types.memStream, stream, 0, 0, e_rr)) return false;

		U64 streamOffset = 0;
		oxc::SHFile shFile(*device.alloc());
		if(!shFile.read(stream, &streamOffset, false, e_rr)) return false;

		const U32 entryId = device.getFirstShaderEntry(shFile.handle(), "main");

		if(entryId == U32_MAX) {
			*e_rr = Error_notFound(0, 0, "compute_readback: shader entry main not found");
			return false;
		}

		//The bindless write handle is a push constant, so the layout declares it on top of the device's defaults.
		DescriptorBinding pushConstants{};
		OwnedList<DescriptorLayoutInfo> layoutInfo(device.alloc());

		if(!device.detectLayout(
			shFile.handle(), entryId, layoutInfo.list, nullptr, &pushConstants, {}, nullptr,
			EDescriptorLayoutFlags_None, EDetectDescriptorLayoutFlags_AssumePushConstants, e_rr
		))
			return false;

		if(!pushConstants.count) {
			*e_rr = Error_invalidState(0, "compute_readback: shader declares no push constants");
			return false;
		}

		pushConstants.visibility = (U32) 1 << EGfxPipelineStage_Compute;

		PipelineLayoutInfo pipelineLayoutInfo{};
		pipelineLayoutInfo.bindings = device.defaultDescLayout();
		pipelineLayoutInfo.pushDescriptors = device.defaultCBufferLayout();
		pipelineLayoutInfo.pushConstants = pushConstants;
		gfx::PipelineLayout layout;
		if(!device.createPipelineLayout(pipelineLayoutInfo, "compute pipeline layout", layout, e_rr)) return false;

		gfx::Pipeline pipeline;
		if(!device.createComputePipeline(shFile.handle(), "main", "compute pipeline", pipeline, {}, &layout, e_rr))
			return false;

		//Bindless write + CPU readback: the shader writes through the bindless table, the pull reads it back.
		gfx::DeviceBuffer buffer;
		if(!device.createBuffer(
			EDeviceBufferUsage_None,
			(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked),
			"compute output", wordCount * sizeof(U32), buffer, nullptr, e_rr
		))
			return false;

		gfx::CommandList commandList;
		if(!device.createCommandList(2 * KIBI, 32, 16, commandList, true, e_rr)) return false;
		if(!commandList.begin(true, e_rr)) return false;

		const U32 pushData[2] = {buffer.writeHandle(), 0};
		const Transition transition = {.resource = buffer.handle(), .stage = EPipelineStage_Compute, .isWrite = true};
		gfx::CommandScope scope = commandList.scope({transition}, 1, {}, e_rr);
		if(!scope) return false;
		if(!scope.setComputePipeline(pipeline, e_rr)) return false;
		if(!scope.setPushConstants(pushData, e_rr)) return false;
		if(!scope.dispatch1D(wordCount / threadsPerGroup, e_rr)) return false;
		if(!scope.end(e_rr)) return false;
		if(!commandList.end(e_rr)) return false;

		//Queued before the submit, the pull's copy records after the dispatch; the wait covers it.
		if(!buffer.pullRegion(0, 0, nullptr, nullptr, e_rr)) return false;
		if(!device.submit({&commandList}, {}, 0, 0, e_rr)) return false;
		if(!device.wait(e_rr)) return false;

		const U32 *values = (const U32*) buffer.data()->cpuData.ptr;

		for(U32 i = 0; i < wordCount; ++i)
			if(values[i] != expectedWord(i)) {
				*e_rr = Error_invalidState(1, "compute_readback: a read back word differs from the expected value");
				return false;
			}

		Log::debugLn(*alloc, "compute_readback: 256 words ok");
		return true;
	}
}

Platform_defineEntrypoint() {
	Error error = Error_none();

	if(!Platform_create(Platform_argc, Platform_argv, Platform_getData(), NULL, true, &error))
		Platform_return(1);

	const Allocator *alloc = Platform_instance->alloc;
	const Bool success = run(alloc, &error);

	if(!success)
		Log::print(*alloc, error, ELogLevel_Error, (ELogOptions) (c::ELogOptions_NewLine | c::ELogOptions_NoBreak));

	Platform_cleanup();
	Platform_return(success ? 0 : 1);
}
