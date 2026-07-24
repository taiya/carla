// Copyright Epic Games, Inc. All Rights Reserved.
// CARLA scene flow extension. See SceneFlowRendering.h.

#include "SceneFlowRendering.h"
#include "SceneUtils.h"
#include "Materials/Material.h"
#include "PostProcess/SceneRenderTargets.h"
#include "MaterialShaderType.h"
#include "MaterialShader.h"
#include "MeshMaterialShader.h"
#include "ShaderBaseClasses.h"
#include "SceneRendering.h"
#include "DeferredShadingRenderer.h"
#include "ScenePrivate.h"
#include "MeshPassProcessor.inl"

DECLARE_GPU_STAT_NAMED(RenderSceneFlow, TEXT("Render SceneFlow"));
DECLARE_CYCLE_STAT(TEXT("SceneFlow"), STAT_CLP_SceneFlow, STATGROUP_ParallelCommandListMarkers);

class FSceneFlowVS : public FMeshMaterialShader
{
public:
	DECLARE_SHADER_TYPE(FSceneFlowVS, MeshMaterial);

	static bool ShouldCompilePermutation(const FMeshMaterialShaderPermutationParameters& Parameters)
	{
		// Compile for the default material (used as a swap target for simple
		// opaque materials), masked materials, two-sided opaque materials, and
		// materials which modify mesh positions. Together with the default
		// material swap in AddMeshBatch this covers every opaque/masked mesh.
		const bool bIsDefault = Parameters.MaterialParameters.bIsSpecialEngineMaterial;
		const bool bIsMasked = !Parameters.MaterialParameters.bWritesEveryPixel;
		const bool bIsOpaqueAndTwoSided =
			(Parameters.MaterialParameters.bIsTwoSided &&
			 !IsTranslucentBlendMode(Parameters.MaterialParameters.BlendMode));
		const bool bMayModifyMeshes = Parameters.MaterialParameters.bMaterialMayModifyMeshPosition;
		const bool bIsFeatureSupported = IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
		return bIsFeatureSupported && (bIsDefault || bIsMasked || bIsOpaqueAndTwoSided || bMayModifyMeshes);
	}

	FSceneFlowVS() = default;
	FSceneFlowVS(const ShaderMetaType::CompiledShaderInitializerType& Initializer)
		: FMeshMaterialShader(Initializer)
	{}
};

class FSceneFlowPS : public FMeshMaterialShader
{
public:
	DECLARE_SHADER_TYPE(FSceneFlowPS, MeshMaterial);

	static bool ShouldCompilePermutation(const FMeshMaterialShaderPermutationParameters& Parameters)
	{
		return FSceneFlowVS::ShouldCompilePermutation(Parameters);
	}

	static void ModifyCompilationEnvironment(const FMaterialShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
	{
		FMaterialShader::ModifyCompilationEnvironment(Parameters, OutEnvironment);
		OutEnvironment.SetRenderTargetOutputFormat(0, FSceneFlowRendering::GetFormat());
	}

	FSceneFlowPS() = default;
	FSceneFlowPS(const ShaderMetaType::CompiledShaderInitializerType& Initializer)
		: FMeshMaterialShader(Initializer)
	{}
};

IMPLEMENT_SHADER_TYPE(, FSceneFlowVS, TEXT("/Engine/Private/SceneFlowShader.usf"), TEXT("MainVertexShader"), SF_Vertex);
IMPLEMENT_SHADER_TYPE(, FSceneFlowPS, TEXT("/Engine/Private/SceneFlowShader.usf"), TEXT("MainPixelShader"), SF_Pixel);

EPixelFormat FSceneFlowRendering::GetFormat()
{
	// Raw float32 world-space displacement (UE units) plus validity in alpha.
	return PF_A32B32G32R32F;
}

FRDGTextureDesc FSceneFlowRendering::GetRenderTargetDesc()
{
	const FIntPoint BufferSize = FSceneRenderTargets::Get_FrameConstantsOnly().GetBufferSizeXY();
	return FRDGTextureDesc::Create2D(BufferSize, GetFormat(), FClearValueBinding::Transparent, TexCreate_RenderTargetable | TexCreate_ShaderResource);
}

FRDGTextureDesc FSceneFlowRendering::GetDepthTargetDesc()
{
	const FIntPoint BufferSize = FSceneRenderTargets::Get_FrameConstantsOnly().GetBufferSizeXY();
	return FRDGTextureDesc::Create2D(BufferSize, PF_DepthStencil, FClearValueBinding::DepthFar, TexCreate_DepthStencilTargetable | TexCreate_ShaderResource);
}

bool FSceneFlowRendering::IsSupported()
{
	return GPixelFormats[GetFormat()].Supported;
}

BEGIN_SHADER_PARAMETER_STRUCT(FSceneFlowPassParameters, )
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

void FDeferredShadingSceneRenderer::RenderSceneFlow(
	FRDGBuilder& GraphBuilder,
	FRDGTextureRef& OutSceneFlowTexture)
{
	check(FeatureLevel >= ERHIFeatureLevel::SM5);

	if (!FSceneFlowRendering::IsSupported())
	{
		return;
	}

	RDG_GPU_STAT_SCOPE(GraphBuilder, RenderSceneFlow);
	SCOPED_NAMED_EVENT(FDeferredShadingSceneRenderer_RenderSceneFlow, FColor::Emerald);

	FRDGTextureRef SceneFlowTexture = GraphBuilder.CreateTexture(FSceneFlowRendering::GetRenderTargetDesc(), TEXT("SceneFlow"));
	FRDGTextureRef SceneFlowDepthTexture = GraphBuilder.CreateTexture(FSceneFlowRendering::GetDepthTargetDesc(), TEXT("SceneFlowDepth"));

	ERenderTargetLoadAction LoadAction = ERenderTargetLoadAction::EClear;

	for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ViewIndex++)
	{
		const FViewInfo& View = Views[ViewIndex];

		if (!View.ShouldRenderView())
		{
			continue;
		}

		const FParallelMeshDrawCommandPass& ParallelMeshPass = View.ParallelMeshDrawCommandPasses[EMeshPass::SceneFlow];

		RDG_GPU_MASK_SCOPE(GraphBuilder, View.GPUMask);

		FSceneFlowPassParameters* PassParameters = GraphBuilder.AllocParameters<FSceneFlowPassParameters>();
		PassParameters->RenderTargets[0] = FRenderTargetBinding(SceneFlowTexture, LoadAction);
		PassParameters->RenderTargets.DepthStencil = FDepthStencilBinding(
			SceneFlowDepthTexture,
			LoadAction,
			LoadAction,
			FExclusiveDepthStencil::DepthWrite_StencilWrite);
		LoadAction = ERenderTargetLoadAction::ELoad;

		if (!ParallelMeshPass.HasAnyDraw())
		{
			// Still clear the targets so the readback sees an all-invalid image.
			GraphBuilder.AddPass(
				RDG_EVENT_NAME("SceneFlowClear"),
				PassParameters,
				ERDGPassFlags::Raster,
				[](FRHICommandListImmediate&) {});
			continue;
		}

		GraphBuilder.AddPass(
			RDG_EVENT_NAME("SceneFlow"),
			PassParameters,
			ERDGPassFlags::Raster,
			[this, &View, &ParallelMeshPass](FRHICommandListImmediate& RHICmdList)
		{
			Scene->UniformBuffers.UpdateViewUniformBuffer(View);
			SetStereoViewport(RHICmdList, View);
			ParallelMeshPass.DispatchDraw(nullptr, RHICmdList);
		});
	}

	OutSceneFlowTexture = SceneFlowTexture;
}

bool GetSceneFlowPassShaders(
	const FMaterial& Material,
	FVertexFactoryType* VertexFactoryType,
	ERHIFeatureLevel::Type FeatureLevel,
	TShaderRef<FSceneFlowVS>& VertexShader,
	TShaderRef<FSceneFlowPS>& PixelShader)
{
	VertexShader = Material.GetShader<FSceneFlowVS>(VertexFactoryType);
	PixelShader = Material.GetShader<FSceneFlowPS>(VertexFactoryType);
	// In Shipping builds check() is compiled out, so an invalid shader would
	// otherwise be submitted as a garbage PSO and hang the GPU. Bail out of the
	// draw instead: the pixels stay at the cleared (invalid) value.
	return VertexShader.IsValid() && PixelShader.IsValid();
}

void FSceneFlowMeshProcessor::AddMeshBatch(
	const FMeshBatch& RESTRICT MeshBatch,
	uint64 BatchElementMask,
	const FPrimitiveSceneProxy* RESTRICT PrimitiveSceneProxy,
	int32 StaticMeshId)
{
	if (!FSceneFlowRendering::IsSupported())
	{
		return;
	}

	const FMaterialRenderProxy* MaterialRenderProxy = MeshBatch.MaterialRenderProxy;
	const FMaterial* Material = &MaterialRenderProxy->GetMaterialWithFallback(FeatureLevel, MaterialRenderProxy);
	const EBlendMode BlendMode = Material->GetBlendMode();
	const bool bIsNotTranslucent = BlendMode == BLEND_Opaque || BlendMode == BLEND_Masked;

	// Tessellated materials are skipped: the pass has no hull/domain shaders.
	if (MeshBatch.bUseForMaterial && bIsNotTranslucent &&
		ShouldIncludeMaterialInDefaultOpaquePass(*Material) &&
		Material->GetTessellationMode() == MTM_NoTessellation)
	{
		// This is specifically done *before* the material swap, as swapped materials may have different fill / cull modes.
		const FMeshDrawingPolicyOverrideSettings OverrideSettings = ComputeMeshOverrideSettings(MeshBatch);
		const ERasterizerFillMode MeshFillMode = ComputeMeshFillMode(MeshBatch, *Material, OverrideSettings);
		const ERasterizerCullMode MeshCullMode = ComputeMeshCullMode(MeshBatch, *Material, OverrideSettings);

		// Materials without masking or custom vertex modifications can be
		// swapped out for the default material, which simplifies the shader.
		const bool bSwapWithDefaultMaterial = Material->WritesEveryPixel() && !Material->IsTwoSided() && !Material->MaterialModifiesMeshPosition_RenderThread();

		if (bSwapWithDefaultMaterial)
		{
			MaterialRenderProxy = UMaterial::GetDefaultMaterial(MD_Surface)->GetRenderProxy();
			Material = MaterialRenderProxy->GetMaterial(FeatureLevel);
		}

		check(Material && MaterialRenderProxy);

		Process(MeshBatch, BatchElementMask, StaticMeshId, PrimitiveSceneProxy, *MaterialRenderProxy, *Material, MeshFillMode, MeshCullMode);
	}
}

void FSceneFlowMeshProcessor::Process(
	const FMeshBatch& MeshBatch,
	uint64 BatchElementMask,
	int32 StaticMeshId,
	const FPrimitiveSceneProxy* RESTRICT PrimitiveSceneProxy,
	const FMaterialRenderProxy& RESTRICT MaterialRenderProxy,
	const FMaterial& RESTRICT MaterialResource,
	ERasterizerFillMode MeshFillMode,
	ERasterizerCullMode MeshCullMode)
{
	const FVertexFactory* VertexFactory = MeshBatch.VertexFactory;

	TMeshProcessorShaders<
		FSceneFlowVS,
		FMeshMaterialShader,
		FMeshMaterialShader,
		FSceneFlowPS> SceneFlowPassShaders;

	if (!GetSceneFlowPassShaders(
		MaterialResource,
		VertexFactory->GetType(),
		FeatureLevel,
		SceneFlowPassShaders.VertexShader,
		SceneFlowPassShaders.PixelShader))
	{
		// Missing shader permutation for this material/vertex factory: skip the
		// mesh rather than submitting an invalid PSO (which hangs the GPU).
		return;
	}

	FMeshMaterialShaderElementData ShaderElementData;
	ShaderElementData.InitializeMeshMaterialData(ViewIfDynamicMeshCommand, PrimitiveSceneProxy, MeshBatch, StaticMeshId, false);

	const FMeshDrawCommandSortKey SortKey = CalculateMeshStaticSortKey(SceneFlowPassShaders.VertexShader, SceneFlowPassShaders.PixelShader);

	BuildMeshDrawCommands(
		MeshBatch,
		BatchElementMask,
		PrimitiveSceneProxy,
		MaterialRenderProxy,
		MaterialResource,
		PassDrawRenderState,
		SceneFlowPassShaders,
		MeshFillMode,
		MeshCullMode,
		SortKey,
		EMeshPassFeatures::Default,
		ShaderElementData);
}

FSceneFlowMeshProcessor::FSceneFlowMeshProcessor(const FScene* Scene, const FSceneView* InViewIfDynamicMeshCommand, const FMeshPassProcessorRenderState& InPassDrawRenderState, FMeshPassDrawListContext* InDrawListContext)
	: FMeshPassProcessor(Scene, Scene->GetFeatureLevel(), InViewIfDynamicMeshCommand, InDrawListContext)
{
	PassDrawRenderState = InPassDrawRenderState;
	PassDrawRenderState.SetViewUniformBuffer(Scene->UniformBuffers.ViewUniformBuffer);
	PassDrawRenderState.SetInstancedViewUniformBuffer(Scene->UniformBuffers.InstancedViewUniformBuffer);
}

FMeshPassProcessor* CreateSceneFlowPassProcessor(const FScene* Scene, const FSceneView* InViewIfDynamicMeshCommand, FMeshPassDrawListContext* InDrawListContext)
{
	FMeshPassProcessorRenderState SceneFlowPassState;
	SceneFlowPassState.SetBlendState(TStaticBlendState<CW_RGBA>::GetRHI());
	// Own depth buffer: write + test so previous-frame visibility is resolved
	// entirely within this pass (inverted z: near-or-equal passes).
	SceneFlowPassState.SetDepthStencilState(TStaticDepthStencilState<true, CF_DepthNearOrEqual>::GetRHI());

	return new(FMemStack::Get()) FSceneFlowMeshProcessor(Scene, InViewIfDynamicMeshCommand, SceneFlowPassState, InDrawListContext);
}

FRegisterPassProcessorCreateFunction RegisterSceneFlowPass(&CreateSceneFlowPassProcessor, EShadingPath::Deferred, EMeshPass::SceneFlow, EMeshPassFlags::MainView);
