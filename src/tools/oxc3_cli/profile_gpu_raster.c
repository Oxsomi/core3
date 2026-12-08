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

//tools/oxc3_cli/profile_gpu_raster.c
//
//`OxC3 profile gpu_raster`: a shadow map pass, depth only and without a pixel shader, at four triangle sizes, in
// triangles and in depth samples per second. Every size covers the same pixels of the map, so only its triangle count
// differs.
//The map is 16 x 16 tiles and an instance draws the tile mesh on one of them, so 256 instances are a layer over the
// whole map, each nearer than the one before.

#include "tools/oxc3_cli/profile_gpu.h"

#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

#include "platforms/platform.h"
#include "platforms/logx.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/depth_stencil.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/commands.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/pipeline_layout.h"
#include "types/container/buffer.h"
#include "types/container/texture_format.h"
#include "types/math/vec2i.h"
#include "types/base/constants.h"
#include "types/base/error.h"

#define PROFILE_GPU_RASTER_TILE 128                //A tile's side in pixels
#define PROFILE_GPU_RASTER_TILE_SHIFT 4            //16 x 16 tiles
#define PROFILE_GPU_RASTER_LAYER_SHIFT 12          //A pass draws at most 4096 layers
#define PROFILE_GPU_RASTER_BAND 4                  //Quads across a band of the index order, see ProfileGpuRaster_fillMesh

#define PROFILE_GPU_RASTER_SIZE (PROFILE_GPU_RASTER_TILE << PROFILE_GPU_RASTER_TILE_SHIFT)
#define PROFILE_GPU_RASTER_LAYERS (1 << PROFILE_GPU_RASTER_LAYER_SHIFT)
#define PROFILE_GPU_RASTER_MAX_TILES (1 << (PROFILE_GPU_RASTER_LAYER_SHIFT + 2 * PROFILE_GPU_RASTER_TILE_SHIFT))

//Mirrors the HLSL ProfileRasterPush, which says what each field does.

typedef struct ProfileGpuRasterPush {
	F32 tileScale;
	F32 depthStep;
	F32 heightScale;
	U32 tileShift;
} ProfileGpuRasterPush;

//The triangle sizes, each a grid of quads over the whole tile, two triangles a quad, named by a triangle's area.
//Their grids are stored in this order in one index buffer.

typedef struct ProfileGpuRasterSize {
	const C8 *triangles, *depth;                  //The labels of its two rates
	U8 quadWidth, quadHeight;                     //In pixels
	U8 padding[6];
} ProfileGpuRasterSize;

static const ProfileGpuRasterSize ProfileGpuRaster_sizes[] = {
	{ "1 px triangles", "depth of 1 px triangles", 2, 1, { 0 } },
	{ "8 px triangles", "depth of 8 px triangles", 4, 4, { 0 } },
	{ "128 px triangles", "depth of 128 px triangles", 16, 16, { 0 } },
	{ "8192 px triangles", "depth of 8192 px triangles", 128, 128, { 0 } }
};

static U32 ProfileGpuRaster_triangles(const ProfileGpuRasterSize *size) {
	return 2 * (U32) (PROFILE_GPU_RASTER_TILE / size->quadWidth) * (U32) (PROFILE_GPU_RASTER_TILE / size->quadHeight);
}

//What a device's passes share, and the size being timed

typedef struct ProfileGpuRaster {

	GraphicsDeviceRef *dev;
	DeviceBufferRef *vertices, *indices;
	DepthStencilRef *map;
	PipelineLayoutRef *layout;
	PipelineRef *pipeline;
	CommandListRef *list;
	const C8 *label;

	ProfileGpuRasterPush push;

	U32 indexOffset, indexCount;                  //The size's grid in the index buffer
	U32 tiles;                                    //Instances a pass draws
	U32 padding;

} ProfileGpuRaster;

static void ProfileGpuRaster_free(ProfileGpuRaster *raster) {
	RefPtr_dec(&raster->list);
	RefPtr_dec(&raster->pipeline);
	RefPtr_dec(&raster->layout);
	RefPtr_dec(&raster->map);
	RefPtr_dec(&raster->indices);
	RefPtr_dec(&raster->vertices);
}

//A vertex on every pixel corner of the tile, which every size's grid indexes. The height is a quadratic in x and y
// modulo 17, so no two triangles that share an edge lie in one plane, as on a real caster.
//A quad splits from its corner (w, 0) to (0, h), so each triangle of a 2 x 1 quad holds one pixel center and none on
// its edges. The quads go row by row in bands PROFILE_GPU_RASTER_BAND wide, so a row reuses most vertices of the one
// before, as a mesh's index order does.

static void ProfileGpuRaster_fillMesh(Buffer vertices, Buffer indices) {

	const U32 side = PROFILE_GPU_RASTER_TILE + 1;
	F32 *v = (F32*) vertices.ptr;

	for(U32 y = 0; y < side; ++y)
		for(U32 x = 0; x < side; ++x) {
			F32 *vert = v + ((U64) y * side + x) * 3;
			vert[0] = (F32) x / PROFILE_GPU_RASTER_TILE;
			vert[1] = (F32) y / PROFILE_GPU_RASTER_TILE;
			vert[2] = (F32) ((x * x * 3 + y * y * 5 + x * y * 7) % 17) / 17;
		}

	U16 *ind = (U16*) indices.ptr;

	for (U8 s = 0; s < ProfileGpu_count(ProfileGpuRaster_sizes); ++s) {

		const U32 w = ProfileGpuRaster_sizes[s].quadWidth, h = ProfileGpuRaster_sizes[s].quadHeight;
		const U32 quadsX = PROFILE_GPU_RASTER_TILE / w, quadsY = PROFILE_GPU_RASTER_TILE / h;

		for(U32 band = 0; band < quadsX; band += PROFILE_GPU_RASTER_BAND)
			for(U32 y = 0; y < quadsY; ++y)
				for(U32 x = band; x < quadsX && x < band + PROFILE_GPU_RASTER_BAND; ++x) {

					const U16 i0 = (U16) (y * h * side + x * w), i1 = (U16) (i0 + w);
					const U16 i2 = (U16) (i0 + h * side), i3 = (U16) (i2 + w);

					ind[0] = i0;
					ind[1] = i1;
					ind[2] = i2;
					ind[3] = i1;
					ind[4] = i3;
					ind[5] = i2;
					ind += 6;
				}
	}
}

//The mesh, the map and the depth only pipeline. pipeline stays NULL when the device can't run the vertex shader.

static Bool ProfileGpuRaster_create(ProfileGpuRaster *raster, const SHFile *file, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	GraphicsDeviceRef *dev = raster->dev;

	const CharString entry = CharString_createRefCStrConst("shadowDepth");
	const CharString name = CharString_createRefCStrConst("Profile shadow map pass");
	const CharString verticesName = CharString_createRefCStrConst("Profile shadow mesh vertices");
	const CharString indicesName = CharString_createRefCStrConst("Profile shadow mesh indices");
	const CharString mapName = CharString_createRefCStrConst("Profile shadow map");
	const U32 entryId = GraphicsDeviceRef_getFirstShaderEntry(dev, file, &entry, NULL, NULL, 0, 0);
	const U32 side = PROFILE_GPU_RASTER_TILE + 1;

	Buffer vertices = Buffer_createNull(), indices = Buffer_createNull();
	ListSHFile files = (ListSHFile) { 0 };
	ListPipelineStage stages = (ListPipelineStage) { 0 };
	U64 indexCount = 0;
	U32 pushSize = 0;

	//Reverse Z: the clear is 0 and nearer is greater, with the last layer under 1

	const F32 depthStep = 1.f / (PROFILE_GPU_RASTER_LAYERS + 1);

	raster->push = (ProfileGpuRasterPush) {
		.tileScale = 2.f / (1 << PROFILE_GPU_RASTER_TILE_SHIFT),
		.depthStep = depthStep,
		.heightScale = depthStep / 2,
		.tileShift = PROFILE_GPU_RASTER_TILE_SHIFT
	};

	if(!ProfileGpu_holdsBinary(file, &entry, NULL))
		retError(clean, Error_invalidState(0, "ProfileGpuRaster_create() the file has no binary of shadowDepth"));

	if(entryId == U32_MAX)
		goto clean;

	for(U8 s = 0; s < ProfileGpu_count(ProfileGpuRaster_sizes); ++s)
		indexCount += 3 * ProfileGpuRaster_triangles(&ProfileGpuRaster_sizes[s]);

	gotoIfError3(clean, Buffer_createUninitializedBytes((U64) side * side * 3 * sizeof(F32), alloc, &vertices, e_rr));
	gotoIfError3(clean, Buffer_createUninitializedBytes(indexCount * sizeof(U16), alloc, &indices, e_rr));

	ProfileGpuRaster_fillMesh(vertices, indices);

	//Refs, so the data stays this function's to free

	Buffer vertexRef = Buffer_createRefFromBuffer(vertices, true);
	Buffer indexRef = Buffer_createRefFromBuffer(indices, true);

	gotoIfError3(clean, GraphicsDeviceRef_createBufferData(
		dev, EDeviceBufferUsage_Vertex, EGraphicsResourceFlag_None, NULL, &verticesName, &vertexRef, &raster->vertices, e_rr
	));

	gotoIfError3(clean, GraphicsDeviceRef_createBufferData(
		dev, EDeviceBufferUsage_Index, EGraphicsResourceFlag_None, NULL, &indicesName, &indexRef, &raster->indices, e_rr
	));

	//Shader readable, as a shadow map is

	gotoIfError3(clean, GraphicsDeviceRef_createDepthStencil(
		dev, PROFILE_GPU_RASTER_SIZE, PROFILE_GPU_RASTER_SIZE, EDepthStencilFormat_D32, true, EMSAASamples_Off, NULL,
		&mapName, &raster->map, e_rr
	));

	gotoIfError3(clean, ProfileGpu_createLayout(
		dev, file, entryId, (U32) 1 << EGfxPipelineStage_Vertex, "Profile shadow map pass", &pushSize, &raster->layout, e_rr
	));

	if(pushSize != sizeof(ProfileGpuRasterPush))
		retError(clean, Error_invalidState(0, "ProfileGpuRaster_create() the push constants aren't ProfileGpuRasterPush"));

	const PipelineStage stage = (PipelineStage) { .binaryId = entryId };

	gotoIfError3(clean, ListSHFile_createRefConst(file, 1, &files, e_rr));
	gotoIfError3(clean, ListPipelineStage_createRefConst(&stage, 1, &stages, e_rr));

	//Nothing is culled, so every triangle a pass draws is rasterized whichever way an API winds it

	const PipelineGraphicsInfo info = (PipelineGraphicsInfo) {
		.vertexLayout = {
			.bufferStrides12_isInstance1 = { (U16) (3 * sizeof(F32)) },
			.attributes = { { .format = (U8) ETextureFormatId_RGB32f } }
		},
		.rasterizer = { .cullMode = ECullMode_None },
		.depthStencil = { .flags = EDepthStencilFlags_DepthWrite, .depthCompare = ECompareOp_Gt },
		.depthFormatExt = EDepthStencilFormat_D32
	};

	gotoIfError3(clean, GraphicsDeviceRef_createPipelineGraphics(
		dev, &files, &stages, &info, &name, EPipelineFlags_None, raster->layout, &raster->pipeline, e_rr
	));

clean:
	Buffer_free(&indices, alloc);
	Buffer_free(&vertices, alloc);
	return s_uccess;
}

//One pass: the cleared map, then raster->tiles instances of the size's grid

static Bool ProfileGpuRaster_record(CommandListRef *list, U32 run, void *user, Error *e_rr) {

	(void) run;

	Bool s_uccess = true;
	const ProfileGpuRaster *raster = (const ProfileGpuRaster*) user;

	//Depth only, so an empty list of color attachments

	const ListAttachmentInfo colors = (ListAttachmentInfo) { 0 };

	const DepthStencilAttachmentInfo map = (DepthStencilAttachmentInfo) {
		.image = raster->map,
		.depthLoad = ELoadAttachmentType_Clear
	};

	const SetPrimitiveBuffersCmd buffers = (SetPrimitiveBuffersCmd) {
		.vertexBuffers = { raster->vertices },
		.indexBuffer = raster->indices
	};

	const Buffer push = Buffer_createRefConst(&raster->push, sizeof(raster->push));

	gotoIfError3(clean, CommandListRef_startRenderExt(list, I32x2_zero, I32x2_zero, &colors, &map, e_rr));
	gotoIfError3(clean, CommandListRef_setViewportAndScissor(list, I32x2_zero, I32x2_zero, e_rr));
	gotoIfError3(clean, CommandListRef_setGraphicsPipeline(list, raster->pipeline, e_rr));
	gotoIfError3(clean, CommandListRef_setPushConstants(list, push, e_rr));
	gotoIfError3(clean, CommandListRef_setPrimitiveBuffers(list, &buffers, e_rr));

	gotoIfError3(clean, CommandListRef_drawIndexedAdv(
		list, raster->indexCount, raster->tiles, raster->indexOffset, 0, 0, e_rr
	));

	gotoIfError3(clean, CommandListRef_endRenderExt(list, e_rr));

clean:
	return s_uccess;
}

static Bool ProfileGpuRaster_measure(U32 tiles, U32 runs, void *user, U64 *bestNs, Error *e_rr) {

	ProfileGpuRaster *raster = (ProfileGpuRaster*) user;
	raster->tiles = tiles;

	return ProfileGpu_timeScopes(
		raster->dev, raster->list, NULL, runs, raster->label, ProfileGpuRaster_record, raster, bestNs, e_rr
	);
}

//The fastest timed pass in ns at the fitted raster->tiles, or 0 when it failed.
//Each size records into a list of its own, so a failure that leaves one open can't stop the next size.

static U64 ProfileGpuRaster_time(ProfileGpuRaster *raster, const C8 *label, Error *e_rr) {

	Bool s_uccess = true;
	U32 tiles = 0;
	U64 ns = 0;

	raster->label = label;

	gotoIfError3(clean, GraphicsDeviceRef_createCommandList(raster->dev, 8 * KIBI, 128, 16, true, &raster->list, e_rr));
	gotoIfError3(clean, ProfileGpu_fitCount(1, PROFILE_GPU_RASTER_MAX_TILES, ProfileGpuRaster_measure, raster, &tiles, e_rr));
	gotoIfError3(clean, ProfileGpuRaster_measure(tiles, PROFILE_GPU_RUNS, raster, &ns, e_rr));

clean:
	RefPtr_dec(&raster->list);
	return s_uccess ? ns : 0;
}

//The passes of the size raster is set to, untimed, for ProfileGpu_warmUp.
//The GPU idled while the mesh was made, and whichever size is timed while its clock climbs back would measure the clock
// instead of the rasterizer.

static Bool ProfileGpuRaster_warmUpPasses(void *user) {
	return ProfileGpuRaster_time((ProfileGpuRaster*) user, "Profile warm up", NULL) != 0;
}

static void ProfileGpuRaster_device(GraphicsDeviceRef *dev, void *user) {

	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;

	ProfileGpuRaster raster = (ProfileGpuRaster) { .dev = dev };
	ProfileGpuBaseline triangles = (ProfileGpuBaseline) { 0 }, samples = (ProfileGpuBaseline) { 0 };
	const EGraphicsFeatures2 features2 = GraphicsDeviceRef_ptr(dev)->info.capabilities.flags.features2;
	U32 indexOffset = 0;

	if (!ProfileGpu_hasFeature(dev, EGraphicsFeatures_DirectRendering)) {
		Log_debugLnx("\tunsupported on this device (needs direct rendering)");
		goto clean;
	}

	if (!(features2 & EGraphicsFeatures2_Timestamps)) {
		Log_debugLnx("\tunsupported on this device (needs GPU timestamps)");
		goto clean;
	}

	gotoIfError3(clean, ProfileGpuRaster_create(&raster, (const SHFile*) user, e_rr));

	if (!raster.pipeline) {
		Log_debugLnx("\tunsupported on this device (no binary of the shader runs on it)");
		goto clean;
	}

	for (U8 s = 0; s < ProfileGpu_count(ProfileGpuRaster_sizes); ++s) {

		const ProfileGpuRasterSize *size = &ProfileGpuRaster_sizes[s];

		raster.indexOffset = indexOffset;
		raster.indexCount = 3 * ProfileGpuRaster_triangles(size);
		indexOffset += raster.indexCount;

		if(!s)
			ProfileGpu_warmUp(PROFILE_GPU_WARM_UP_NS, ProfileGpuRaster_warmUpPasses, &raster);

		const U64 ns = ProfileGpuRaster_time(&raster, size->triangles, &err);

		if (!ns) {
			ProfileGpu_failed(size->triangles, &err);
			err = Error_none();
			continue;
		}

		//Every sample of every tile drawn is tested and written, whatever the size

		const F64 tiles = (F64) raster.tiles;
		const F64 tileSamples = (F64) PROFILE_GPU_RASTER_TILE * PROFILE_GPU_RASTER_TILE;

		ProfileGpu_report(&triangles, size->triangles, tiles * ProfileGpuRaster_triangles(size), ns, "triangles/s");
		ProfileGpu_report(&samples, size->depth, tiles * tileSamples, ns, "samples/s");
	}

clean:

	if(!s_uccess)
		ProfileGpu_failed(NULL, &err);

	ProfileGpuRaster_free(&raster);
}

//The vertex shader is loaded once and shared by every device, since an oiSH holds the binaries of every backend.

Bool CLI_profileGpuRaster(const ParsedArgs *args) {

	const Allocator *alloc = Platform_instance->alloc;
	Error err = Error_none();
	SHFile file = (SHFile) { 0 };

	const Bool loaded = ProfileGpu_loadShader("profile_gpu_raster.oiSH", &file, &err);

	if(!loaded)
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);

	const Bool profiled = loaded && ProfileGpu_forEachDevice(args, ProfileGpuRaster_device, &file);

	SHFile_free(&file, alloc);
	return profiled;
}

#endif
