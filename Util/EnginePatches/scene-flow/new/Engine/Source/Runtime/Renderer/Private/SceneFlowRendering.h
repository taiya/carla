// Copyright Epic Games, Inc. All Rights Reserved.
// CARLA scene flow extension: renders exact per-pixel 3D scene flow
// (current world position minus previous world position of the same surface
// sample) rasterized at the PREVIOUS frame's geometry positions with the
// previous frame's camera, so the output is aligned to the previous frame's
// pixel grid and resolves the previous frame's visibility exactly.

#pragma once

#include "CoreMinimal.h"
#include "RHI.h"
#include "RendererInterface.h"
#include "MeshPassProcessor.h"

class FPrimitiveSceneProxy;
class FScene;
class FViewInfo;

// Group SceneFlow rendering accessors, types, etc.
struct FSceneFlowRendering
{
	static EPixelFormat GetFormat();
	static FRDGTextureDesc GetRenderTargetDesc();
	static FRDGTextureDesc GetDepthTargetDesc();
	static bool IsSupported();
};

/**
 * Mesh pass processor for the scene flow pass. Unlike the velocity pass this
 * accepts ALL opaque and masked primitives (static world included) so that
 * the pass resolves previous-frame visibility with its own depth buffer:
 * static geometry rasterizes with PreviousLocalToWorld == LocalToWorld and
 * writes a zero delta, which is correct, while providing occlusion.
 */
class FSceneFlowMeshProcessor : public FMeshPassProcessor
{
public:
	FSceneFlowMeshProcessor(
		const FScene* Scene,
		const FSceneView* InViewIfDynamicMeshCommand,
		const FMeshPassProcessorRenderState& InPassDrawRenderState,
		FMeshPassDrawListContext* InDrawListContext);

	FMeshPassProcessorRenderState PassDrawRenderState;

private:
	void AddMeshBatch(
		const FMeshBatch& RESTRICT MeshBatch,
		uint64 BatchElementMask,
		const FPrimitiveSceneProxy* RESTRICT PrimitiveSceneProxy,
		int32 StaticMeshId = -1) override final;

	void Process(
		const FMeshBatch& MeshBatch,
		uint64 BatchElementMask,
		int32 StaticMeshId,
		const FPrimitiveSceneProxy* RESTRICT PrimitiveSceneProxy,
		const FMaterialRenderProxy& RESTRICT MaterialRenderProxy,
		const FMaterial& RESTRICT MaterialResource,
		ERasterizerFillMode MeshFillMode,
		ERasterizerCullMode MeshCullMode);
};
