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

//tools/windows/warp_blended_mrt_repro.cpp
//
//Standalone D3D12 repro for WARP 1.65535.20-preview: one draw into two RGBA8 targets, without and with blending.
//On x64 CPUs with AVX-512 the blended draw leaves the right half (x >= 4) of both targets at the clear value.
//Exit code 0: every pixel of both targets matches in both passes. 1: a mismatch. 2: setup failure.
//
//Build in a Visual Studio developer prompt (the libraries come from pragmas), with <agility> the extracted nuget
// Microsoft.Direct3D.D3D12 1.722.0-preview, whose d3d12.h has the device factory this uses:
//    cl.exe /nologo /std:c++17 /EHsc /O2 /W4 /I <agility>\build\native\include warp_blended_mrt_repro.cpp
//    clang-cl.exe /std:c++17 /EHsc /O2 /I <agility>\build\native\include warp_blended_mrt_repro.cpp
//
//Run from the folder holding the exe, next to which the same WARP as CI is deployed:
//    d3d10warp.dll: nuget Microsoft.Direct3D.WARP 1.65535.20-preview, build\native\bin\x64
//    D3D12\D3D12Core.dll: nuget Microsoft.Direct3D.D3D12 1.722.0-preview, build\native\bin\x64 (needs Developer Mode)
//    dxcompiler.dll and dxil.dll: Windows SDK, bin\<version>\x64
//
//    warp_blended_mrt_repro.exe [-sdk <version, 0 uses the inbox D3D12 runtime>] [-dxbc] [-indep]
//    -sdk 722 is the default. -dxbc compiles the shaders as SM5.1 DXBC instead of SM6.6 DXIL.
//    -indep sets IndependentBlendEnable and enables blending on the two used targets only.

#define INITGUID
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <dxcapi.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>

#ifdef _MSC_VER
	#include <intrin.h>
	#pragma comment(lib, "d3d12.lib")
	#pragma comment(lib, "dxgi.lib")
	#pragma comment(lib, "d3dcompiler.lib")
	#pragma comment(lib, "version.lib")
	#pragma comment(lib, "user32.lib")
#else
	#include <cpuid.h>
#endif

//The processor feature number of AVX-512F, which older Windows SDKs have no name for

static const DWORD processorFeatureAvx512f = 41;

//A minimal owning COM pointer, so the file needs nothing but the Windows headers.

template<class T>
struct ComPtr {

	T *ptr = nullptr;

	ComPtr() = default;
	ComPtr(const ComPtr&) = delete;
	ComPtr &operator=(const ComPtr&) = delete;

	~ComPtr() {
		if(ptr)
			ptr->Release();
	}

	T *Get() const { return ptr; }
	T *operator->() const { return ptr; }
	T **operator&() { return &ptr; }
	explicit operator bool() const { return ptr != nullptr; }

};

static const UINT targetSize = 8;
static const UINT targetCount = 2;

static const uint32_t expectedPixels[targetCount] = { 0xFF3366FFu, 0xFF00CC00u };

static const char *shaderSource = R"(
struct Output {
	float4 a : SV_Target0;
	float4 b : SV_Target1;
};

float4 vsMain(uint id : SV_VertexID) : SV_Position {
	uint corner = id % 3;
	return float4(corner == 1 ? 3 : -1, corner == 2 ? 3 : -1, 0, 1);
}

Output psMain(float4 pos : SV_Position) {
	Output o;
	o.a = float4(1, 102.0 / 255, 51.0 / 255, 1);
	o.b = float4(0, 204.0 / 255, 0, 1);
	return o;
}
)";

struct Options {
	UINT sdkVersion = 722;
	bool dxbc = false;
	bool independent = false;
};

static void say(const char *fmt, ...) {

	char text[1024];

	va_list args;
	va_start(args, fmt);
	const int len = wvsprintfA(text, fmt, args);
	va_end(args);

	DWORD written = 0;
	WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), text, (DWORD) len, &written, nullptr);
}

static bool check(HRESULT hr, const char *what) {

	if(SUCCEEDED(hr))
		return true;

	say("setup failure: %s returned 0x%08X\n", what, (unsigned) hr);
	return false;
}

static void cpuid(int leaf, int regs[4]) {
	#ifdef _MSC_VER
		__cpuidex(regs, leaf, 0);
	#else
		__cpuid_count(leaf, 0, regs[0], regs[1], regs[2], regs[3]);
	#endif
}

static void printCpu() {

	int regs[4] = {};
	cpuid(0, regs);

	const int maxLeaf = regs[0];

	char brand[49] = {};

	for(int i = 0; i < 3; ++i) {
		cpuid(0x80000002 + i, regs);
		CopyMemory(brand + i * 16, regs, 16);
	}

	say("cpu: %s\n", brand);

	if(maxLeaf < 7) {
		say("cpu avx-512: no cpuid leaf 7\n");
		return;
	}

	cpuid(7, regs);

	const unsigned ebx = (unsigned) regs[1];

	say(
		"cpu avx-512 cpuid: F=%d DQ=%d CD=%d BW=%d VL=%d, enabled by the OS: %d\n",
		(ebx >> 16) & 1, (ebx >> 17) & 1, (ebx >> 28) & 1, (ebx >> 30) & 1, (ebx >> 31) & 1,
		IsProcessorFeaturePresent(processorFeatureAvx512f) ? 1 : 0
	);
}

static void printModule(const wchar_t *name) {

	HMODULE module = GetModuleHandleW(name);

	if(!module) {
		say("module %S: not loaded\n", name);
		return;
	}

	wchar_t path[MAX_PATH] = {};
	GetModuleFileNameW(module, path, MAX_PATH);

	char versionText[64] = "unknown";
	const DWORD size = GetFileVersionInfoSizeW(path, nullptr);

	if(size) {

		static BYTE data[4096];
		VS_FIXEDFILEINFO *info = nullptr;
		UINT infoLen = 0;

		if (
			size <= sizeof(data) && GetFileVersionInfoW(path, 0, size, data) &&
			VerQueryValueW(data, L"\\", (void**) &info, &infoLen) && info
		)
			wsprintfA(
				versionText, "%u.%u.%u.%u",
				(unsigned) HIWORD(info->dwFileVersionMS), (unsigned) LOWORD(info->dwFileVersionMS),
				(unsigned) HIWORD(info->dwFileVersionLS), (unsigned) LOWORD(info->dwFileVersionLS)
			);
	}

	say("module %S: version %s, %S\n", name, versionText, path);
}

static bool parseOptions(int argc, char **argv, Options &options) {

	for(int i = 1; i < argc; ++i) {

		if(!lstrcmpA(argv[i], "-dxbc"))
			options.dxbc = true;

		else if(!lstrcmpA(argv[i], "-indep"))
			options.independent = true;

		else if(!lstrcmpA(argv[i], "-sdk") && i + 1 < argc) {
			options.sdkVersion = 0;
			for(const char *c = argv[++i]; *c >= '0' && *c <= '9'; ++c)
				options.sdkVersion = options.sdkVersion * 10 + (UINT) (*c - '0');
		}

		else {
			say("unknown argument %s\n", argv[i]);
			return false;
		}
	}

	return true;
}

//Compiles one entry point to a bytecode blob: DXIL through dxcompiler.dll, or DXBC through D3DCompile.
//DXIL is the default because it is what the engine hands the driver; D3DCompile can only emit DXBC.

static bool compileShader(const Options &options, const char *entry, const char *target, ComPtr<ID3DBlob> &bytecode) {

	const UINT sourceLen = (UINT) lstrlenA(shaderSource);

	if(options.dxbc) {

		ComPtr<ID3DBlob> errors;
		const char *dxbcTarget = target[0] == 'v' ? "vs_5_1" : "ps_5_1";

		const HRESULT hr = D3DCompile(
			shaderSource, sourceLen, nullptr, nullptr, nullptr, entry, dxbcTarget, 0, 0, &bytecode, &errors
		);

		if(FAILED(hr) && errors)
			say("D3DCompile: %s\n", (const char*) errors->GetBufferPointer());

		return check(hr, "D3DCompile");
	}

	HMODULE dxc = LoadLibraryW(L"dxcompiler.dll");
	DxcCreateInstanceProc create = dxc ? (DxcCreateInstanceProc) GetProcAddress(dxc, "DxcCreateInstance") : nullptr;

	if(!create) {
		say("setup failure: dxcompiler.dll is not next to the exe or on the PATH\n");
		return false;
	}

	ComPtr<IDxcCompiler3> compiler;

	if(!check(create(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler)), "DxcCreateInstance"))
		return false;

	wchar_t entryW[32] = {}, targetW[16] = {};
	MultiByteToWideChar(CP_ACP, 0, entry, -1, entryW, 32);
	MultiByteToWideChar(CP_ACP, 0, target, -1, targetW, 16);

	LPCWSTR args[] = { L"-E", entryW, L"-T", targetW, L"-O3" };
	const DxcBuffer source = { shaderSource, sourceLen, DXC_CP_UTF8 };

	ComPtr<IDxcResult> result;

	if(!check(compiler->Compile(&source, args, 5, nullptr, IID_PPV_ARGS(&result)), "IDxcCompiler3::Compile"))
		return false;

	HRESULT status = E_FAIL;
	result->GetStatus(&status);

	if(FAILED(status)) {

		ComPtr<IDxcBlobUtf8> errors;

		if(SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr)) && errors)
			say("dxc: %s\n", errors->GetStringPointer());

		return check(status, "dxc compile");
	}

	ComPtr<IDxcBlob> object;

	if(!check(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr), "dxc object"))
		return false;

	//The dxc blob and the D3D blob are both a pointer and a size, so the bytes are copied into a D3D blob.

	if(!check(D3DCreateBlob(object->GetBufferSize(), &bytecode), "D3DCreateBlob"))
		return false;

	CopyMemory(bytecode->GetBufferPointer(), object->GetBufferPointer(), object->GetBufferSize());
	return true;
}

//Creates the device on the WARP adapter, through the Agility SDK device factory when a version was asked for.

static bool createDevice(const Options &options, IDXGIAdapter *adapter, ComPtr<ID3D12Device> &device) {

	if(options.sdkVersion) {

		ComPtr<ID3D12SDKConfiguration1> config;
		ComPtr<ID3D12DeviceFactory> factory;

		if (
			SUCCEEDED(D3D12GetInterface(CLSID_D3D12SDKConfiguration, IID_PPV_ARGS(&config))) &&
			SUCCEEDED(config->CreateDeviceFactory(options.sdkVersion, ".\\D3D12\\", IID_PPV_ARGS(&factory))) &&
			SUCCEEDED(factory->CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))
		) {
			say("device: Agility SDK %u from .\\D3D12\\\n", options.sdkVersion);
			return true;
		}

		say("device: Agility SDK %u is not usable here (Developer Mode off or no D3D12Core.dll)\n", options.sdkVersion);
	}

	else say("device: inbox D3D12 runtime\n");

	return check(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)), "D3D12CreateDevice");
}

//MinGW headers declare methods returning a struct with an out parameter instead of by value.

static D3D12_CPU_DESCRIPTOR_HANDLE heapStart(ID3D12DescriptorHeap *heap) {

	D3D12_CPU_DESCRIPTOR_HANDLE start = {};

	#if defined(_MSC_VER) || !defined(_WIN32)
		start = heap->GetCPUDescriptorHandleForHeapStart();
	#else
		heap->GetCPUDescriptorHandleForHeapStart(&start);
	#endif

	return start;
}

struct Context {

	ComPtr<ID3D12Device> device;
	ComPtr<ID3D12CommandQueue> queue;
	ComPtr<ID3D12CommandAllocator> allocator;
	ComPtr<ID3D12GraphicsCommandList> list;
	ComPtr<ID3D12Fence> fence;
	ComPtr<ID3D12RootSignature> rootSignature;
	ComPtr<ID3D12DescriptorHeap> rtvHeap;
	ComPtr<ID3D12Resource> targets[targetCount];
	ComPtr<ID3D12Resource> readback;
	ComPtr<ID3DBlob> vertexShader, pixelShader;

	D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint = {};
	UINT64 fenceValue = 0;
	UINT rtvStride = 0;
};

static bool createResources(const Options &options, Context &ctx) {

	ID3D12Device *device = ctx.device.Get();

	const D3D12_COMMAND_QUEUE_DESC queueDesc = { D3D12_COMMAND_LIST_TYPE_DIRECT, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0 };

	if (
		!check(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&ctx.queue)), "CreateCommandQueue") ||
		!check(device->CreateCommandAllocator(
			D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&ctx.allocator)
		), "CreateCommandAllocator") ||
		!check(device->CreateCommandList(
			0, D3D12_COMMAND_LIST_TYPE_DIRECT, ctx.allocator.Get(), nullptr, IID_PPV_ARGS(&ctx.list)
		), "CreateCommandList") ||
		!check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&ctx.fence)), "CreateFence")
	)
		return false;

	ctx.list->Close();

	//One block of 16 root constants, the same shape as the engine's push constants, visible to every stage.

	D3D12_ROOT_PARAMETER rootParam = {};
	rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParam.Constants = { 0, 0, 16 };
	rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

	D3D12_ROOT_SIGNATURE_DESC rootDesc = {};
	rootDesc.NumParameters = 1;
	rootDesc.pParameters = &rootParam;
	rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	ComPtr<ID3DBlob> rootBlob, rootErrors;

	if (
		!check(D3D12SerializeRootSignature(
			&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1_0, &rootBlob, &rootErrors
		), "D3D12SerializeRootSignature") ||
		!check(device->CreateRootSignature(
			0, rootBlob->GetBufferPointer(), rootBlob->GetBufferSize(), IID_PPV_ARGS(&ctx.rootSignature)
		), "CreateRootSignature")
	)
		return false;

	if (
		!compileShader(options, "vsMain", "vs_6_6", ctx.vertexShader) ||
		!compileShader(options, "psMain", "ps_6_6", ctx.pixelShader)
	)
		return false;

	const D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {
		D3D12_DESCRIPTOR_HEAP_TYPE_RTV, targetCount, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0
	};

	if(!check(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&ctx.rtvHeap)), "CreateDescriptorHeap"))
		return false;

	ctx.rtvStride = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

	D3D12_HEAP_PROPERTIES defaultHeap = {};
	defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_RESOURCE_DESC textureDesc = {};
	textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	textureDesc.Width = targetSize;
	textureDesc.Height = targetSize;
	textureDesc.DepthOrArraySize = 1;
	textureDesc.MipLevels = 1;
	textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	textureDesc.SampleDesc.Count = 1;
	textureDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

	for(UINT i = 0; i < targetCount; ++i) {

		if(!check(device->CreateCommittedResource(
			&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc, D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr,
			IID_PPV_ARGS(&ctx.targets[i])
		), "CreateCommittedResource(target)"))
			return false;

		D3D12_RENDER_TARGET_VIEW_DESC rtv = {};
		rtv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		rtv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

		D3D12_CPU_DESCRIPTOR_HANDLE handle = heapStart(ctx.rtvHeap.Get());
		handle.ptr += (SIZE_T) i * ctx.rtvStride;

		device->CreateRenderTargetView(ctx.targets[i].Get(), &rtv, handle);
	}

	UINT64 totalBytes = 0;
	device->GetCopyableFootprints(&textureDesc, 0, 1, 0, &ctx.footprint, nullptr, nullptr, &totalBytes);

	D3D12_HEAP_PROPERTIES readbackHeap = {};
	readbackHeap.Type = D3D12_HEAP_TYPE_READBACK;

	D3D12_RESOURCE_DESC bufferDesc = {};
	bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufferDesc.Width = totalBytes;
	bufferDesc.Height = 1;
	bufferDesc.DepthOrArraySize = 1;
	bufferDesc.MipLevels = 1;
	bufferDesc.SampleDesc.Count = 1;
	bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	return check(device->CreateCommittedResource(
		&readbackHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
		IID_PPV_ARGS(&ctx.readback)
	), "CreateCommittedResource(readback)");
}

//The state the engine builds for a two target draw: eight identical blend descs (independent blend off),
// source factors One and destination factors Zero with Add, all channels written, no logic op.

static void fillBlendState(const Options &options, bool blend, D3D12_BLEND_DESC &state) {

	state = {};
	state.IndependentBlendEnable = options.independent ? TRUE : FALSE;

	for(UINT i = 0; i < 8; ++i) {

		D3D12_RENDER_TARGET_BLEND_DESC &rt = state.RenderTarget[i];

		const bool enabled = blend && (!options.independent || i < targetCount);

		rt.BlendEnable = enabled ? TRUE : FALSE;
		rt.LogicOpEnable = FALSE;
		rt.SrcBlend = enabled ? D3D12_BLEND_ONE : D3D12_BLEND_ZERO;
		rt.DestBlend = D3D12_BLEND_ZERO;
		rt.BlendOp = D3D12_BLEND_OP_ADD;
		rt.SrcBlendAlpha = enabled ? D3D12_BLEND_ONE : D3D12_BLEND_ZERO;
		rt.DestBlendAlpha = D3D12_BLEND_ZERO;
		rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
		rt.LogicOp = D3D12_LOGIC_OP_CLEAR;
		rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	}
}

static bool createPipeline(const Options &options, Context &ctx, bool blend, ComPtr<ID3D12PipelineState> &pipeline) {

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
	desc.pRootSignature = ctx.rootSignature.Get();
	desc.VS = { ctx.vertexShader->GetBufferPointer(), ctx.vertexShader->GetBufferSize() };
	desc.PS = { ctx.pixelShader->GetBufferPointer(), ctx.pixelShader->GetBufferSize() };

	fillBlendState(options, blend, desc.BlendState);

	desc.SampleMask = UINT_MAX;

	desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
	desc.RasterizerState.FrontCounterClockwise = TRUE;
	desc.RasterizerState.DepthClipEnable = FALSE;

	desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
	desc.DepthStencilState.StencilReadMask = 0xFF;
	desc.DepthStencilState.StencilWriteMask = 0xFF;

	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.NumRenderTargets = targetCount;
	desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.RTVFormats[1] = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.SampleDesc.Count = 1;

	return check(ctx.device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline)), "CreateGraphicsPipelineState");
}

static bool waitForQueue(Context &ctx) {

	if(!check(ctx.queue->Signal(ctx.fence.Get(), ++ctx.fenceValue), "Signal"))
		return false;

	if(ctx.fence->GetCompletedValue() >= ctx.fenceValue)
		return true;

	HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);

	if(!event || !check(ctx.fence->SetEventOnCompletion(ctx.fenceValue, event), "SetEventOnCompletion"))
		return false;

	const bool done = WaitForSingleObject(event, 60 * 1000) == WAIT_OBJECT_0;
	CloseHandle(event);

	if(!done)
		say("setup failure: the GPU did not finish within 60 seconds\n");

	return done;
}

static D3D12_RESOURCE_BARRIER transition(
	ID3D12Resource *resource,
	D3D12_RESOURCE_STATES before,
	D3D12_RESOURCE_STATES after
) {

	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = resource;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = before;
	barrier.Transition.StateAfter = after;
	return barrier;
}

//Clears both targets to zero, draws one fullscreen triangle into them and copies each one to the readback buffer.
//The result is the 8x8 pixels of every target, row by row.

static bool drawAndRead(Context &ctx, ID3D12PipelineState *pipeline, uint32_t pixels[targetCount][targetSize * targetSize]) {

	if(!check(ctx.allocator->Reset(), "allocator Reset") || !check(ctx.list->Reset(ctx.allocator.Get(), nullptr), "list Reset"))
		return false;

	ID3D12GraphicsCommandList *list = ctx.list.Get();

	const D3D12_CPU_DESCRIPTOR_HANDLE rtvStart = heapStart(ctx.rtvHeap.Get());

	const float clear[4] = {};

	for(UINT i = 0; i < targetCount; ++i) {
		D3D12_CPU_DESCRIPTOR_HANDLE handle = rtvStart;
		handle.ptr += (SIZE_T) i * ctx.rtvStride;
		list->ClearRenderTargetView(handle, clear, 0, nullptr);
	}

	list->OMSetRenderTargets(targetCount, &rtvStart, TRUE, nullptr);

	const D3D12_VIEWPORT viewport = { 0, 0, (float) targetSize, (float) targetSize, 0, 1 };
	const D3D12_RECT scissor = { 0, 0, (LONG) targetSize, (LONG) targetSize };
	const UINT constants[16] = {};

	list->SetPipelineState(pipeline);
	list->SetGraphicsRootSignature(ctx.rootSignature.Get());
	list->SetGraphicsRoot32BitConstants(0, 16, constants, 0);
	list->RSSetViewports(1, &viewport);
	list->RSSetScissorRects(1, &scissor);
	list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	list->DrawInstanced(3, 1, 0, 0);

	for(UINT i = 0; i < targetCount; ++i) {

		const D3D12_RESOURCE_BARRIER toCopy = transition(
			ctx.targets[i].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE
		);

		list->ResourceBarrier(1, &toCopy);

		D3D12_TEXTURE_COPY_LOCATION dst = {};
		dst.pResource = ctx.readback.Get();
		dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
		dst.PlacedFootprint = ctx.footprint;

		D3D12_TEXTURE_COPY_LOCATION src = {};
		src.pResource = ctx.targets[i].Get();
		src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;

		list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

		//One readback buffer, so each target is copied, submitted and read before the next one.

		const D3D12_RESOURCE_BARRIER back = transition(
			ctx.targets[i].Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET
		);

		list->ResourceBarrier(1, &back);

		if(!check(list->Close(), "list Close"))
			return false;

		ID3D12CommandList *lists[] = { list };
		ctx.queue->ExecuteCommandLists(1, lists);

		if(!waitForQueue(ctx))
			return false;

		void *mapped = nullptr;
		const D3D12_RANGE readRange = { 0, (SIZE_T) ctx.footprint.Footprint.RowPitch * targetSize };

		if(!check(ctx.readback->Map(0, &readRange, &mapped), "Map"))
			return false;

		for(UINT y = 0; y < targetSize; ++y)
			CopyMemory(
				&pixels[i][y * targetSize],
				(const BYTE*) mapped + (SIZE_T) y * ctx.footprint.Footprint.RowPitch,
				targetSize * sizeof(uint32_t)
			);

		const D3D12_RANGE noWrite = { 0, 0 };
		ctx.readback->Unmap(0, &noWrite);

		//The command list is reused for the next target's copy, which has to start from a clean list.

		if(i + 1 < targetCount) {

			if (
				!check(ctx.allocator->Reset(), "allocator Reset") ||
				!check(list->Reset(ctx.allocator.Get(), nullptr), "list Reset")
			)
				return false;
		}
	}

	return true;
}

static void printTarget(const char *pass, UINT target, const uint32_t *pixels, uint32_t expected, UINT &mismatches) {

	UINT matching = 0;
	int firstMismatch = -1;

	for(UINT i = 0; i < targetSize * targetSize; ++i) {

		if(pixels[i] == expected)
			++matching;

		else if(firstMismatch < 0)
			firstMismatch = (int) i;
	}

	const UINT bad = targetSize * targetSize - matching;
	mismatches += bad;

	say(
		"%s target %u: expected %08X, %u of %u match, %u mismatch", pass, target, expected, matching,
		targetSize * targetSize, bad
	);

	if(firstMismatch >= 0)
		say(", first mismatch at pixel %d is %08X", firstMismatch, pixels[firstMismatch]);

	say("\n");

	if(!bad)
		return;

	for(UINT y = 0; y < targetSize; ++y) {

		say("  row %u:", y);

		for(UINT x = 0; x < targetSize; ++x)
			say(" %08X", pixels[y * targetSize + x]);

		say("\n");
	}
}

int main(int argc, char **argv) {

	Options options;

	if(!parseOptions(argc, argv, options))
		return 2;

	printCpu();

	ComPtr<IDXGIFactory4> factory;
	ComPtr<IDXGIAdapter1> adapter;

	if (
		!check(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)), "CreateDXGIFactory2") ||
		!check(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)), "EnumWarpAdapter")
	)
		return 2;

	DXGI_ADAPTER_DESC1 adapterDesc = {};
	adapter->GetDesc1(&adapterDesc);

	LARGE_INTEGER umd = {};
	adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd);

	say(
		"adapter: %S, vendor %04X, device %04X, driver version %u.%u.%u.%u\n", adapterDesc.Description,
		adapterDesc.VendorId, adapterDesc.DeviceId,
		(unsigned) HIWORD(umd.HighPart), (unsigned) LOWORD(umd.HighPart),
		(unsigned) HIWORD(umd.LowPart), (unsigned) LOWORD(umd.LowPart)
	);

	Context ctx;

	if(!createDevice(options, adapter.Get(), ctx.device))
		return 2;

	printModule(L"d3d10warp.dll");
	printModule(L"D3D12Core.dll");

	if(!createResources(options, ctx))
		return 2;

	UINT mismatches = 0;

	for(UINT pass = 0; pass < 2; ++pass) {

		const char *name = pass ? "blended" : "unblended";

		ComPtr<ID3D12PipelineState> pipeline;
		uint32_t pixels[targetCount][targetSize * targetSize] = {};

		if(!createPipeline(options, ctx, pass != 0, pipeline) || !drawAndRead(ctx, pipeline.Get(), pixels))
			return 2;

		for(UINT target = 0; target < targetCount; ++target)
			printTarget(name, target, pixels[target], expectedPixels[target], mismatches);
	}

	say(mismatches ? "result: MISMATCH, %u pixels differ\n" : "result: all pixels match\n", mismatches);
	return mismatches ? 1 : 0;
}
