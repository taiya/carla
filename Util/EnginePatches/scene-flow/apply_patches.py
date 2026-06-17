#!/usr/bin/env python3
"""Apply CARLA scene-flow engine patches to a UE4.26 (CarlaUnreal fork) source tree.

Idempotent: each edit is skipped when its marker is already present.
New files are copied from ./new/ into the engine tree.

Usage (inside the carla-ue4 container):
    python3 /workspaces/carla/Util/EnginePatches/scene-flow/apply_patches.py \
        --engine-root /workspaces/unreal-engine
"""

from __future__ import annotations

import argparse
import pathlib
import re
import shutil
import sys

PATCH_DIR = pathlib.Path(__file__).resolve().parent


def _edit(path: pathlib.Path, marker: str, transforms: list[tuple[str, str, bool]]) -> str:
    """Apply (pattern, replacement, is_regex) transforms unless marker present."""
    text = path.read_text()
    if marker in text:
        return f"SKIP (already patched): {path}"
    for pattern, replacement, is_regex in transforms:
        if is_regex:
            new_text, count = re.subn(pattern, replacement, text, count=1)
        else:
            count = text.count(pattern)
            new_text = text.replace(pattern, replacement, 1)
        if count < 1:
            raise RuntimeError(f"Anchor not found in {path}:\n{pattern!r}")
        text = new_text
    path.write_text(text)
    return f"PATCHED: {path}"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine-root", required=True)
    args = parser.parse_args()
    engine = pathlib.Path(args.engine_root)

    results = []

    # --- New files -----------------------------------------------------------
    for src in sorted((PATCH_DIR / "new").rglob("*")):
        if not src.is_file():
            continue
        dst = engine / src.relative_to(PATCH_DIR / "new")
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
        results.append(f"COPIED: {dst}")

    renderer_private = engine / "Engine/Source/Runtime/Renderer/Private"
    renderer_public = engine / "Engine/Source/Runtime/Renderer/Public"

    # --- MeshPassProcessor.h: EMeshPass::SceneFlow ---------------------------
    results.append(_edit(
        renderer_public / "MeshPassProcessor.h",
        "EMeshPass::SceneFlow",
        [
            (
                "\t\tDitheredLODFadingOutMaskPass, /** A mini depth pass used to mark pixels with dithered LOD fading out. Currently only used by ray tracing shadows. */",
                "\t\tDitheredLODFadingOutMaskPass, /** A mini depth pass used to mark pixels with dithered LOD fading out. Currently only used by ray tracing shadows. */\n"
                "\t\tSceneFlow, /** CARLA: exact 3D scene flow rasterized at previous-frame positions. */",
                False,
            ),
            (
                "\tcase EMeshPass::MobileInverseOpacity: return TEXT(\"MobileInverseOpacity\");",
                "\tcase EMeshPass::MobileInverseOpacity: return TEXT(\"MobileInverseOpacity\");\n"
                "\tcase EMeshPass::SceneFlow: return TEXT(\"SceneFlow\");",
                False,
            ),
        ],
    ))

    # --- GBufferView.h: EGBufferTextureID::SceneFlow -------------------------
    results.append(_edit(
        renderer_public / "GBufferView.h",
        "SceneFlow",
        [
            (
                r"(CustomStencil,)(\s*\n\s*EnumMax)",
                r"\1\n  SceneFlow,\2",
                True,
            ),
        ],
    ))

    # --- DeferredShadingRenderer.h: declare RenderSceneFlow ------------------
    results.append(_edit(
        renderer_private / "DeferredShadingRenderer.h",
        "RenderSceneFlow",
        [
            (
                "\tbool ShouldRenderVelocities() const;",
                "\t/** CARLA: renders the scene flow pass into its own float target. */\n"
                "\tvoid RenderSceneFlow(FRDGBuilder& GraphBuilder, FRDGTextureRef& OutSceneFlowTexture);\n\n"
                "\tbool ShouldRenderVelocities() const;",
                False,
            ),
        ],
    ))

    # --- DeferredShadingRenderer.cpp: include + render/extract + exclusion ---
    results.append(_edit(
        renderer_private / "DeferredShadingRenderer.cpp",
        "RenderSceneFlow",
        [
            (
                '#include "DeferredShadingRenderer.h"',
                '#include "DeferredShadingRenderer.h"\n#include "SceneFlowRendering.h"',
                False,
            ),
            (
                "\t\tAddSetCurrentStatPass(GraphBuilder, GET_STATID(STAT_CLM_AfterVelocity));\n"
                "\t\tAddServiceLocalQueuePass(GraphBuilder);\n"
                "\t}",
                "\t\tAddSetCurrentStatPass(GraphBuilder, GET_STATID(STAT_CLM_AfterVelocity));\n"
                "\t\tAddServiceLocalQueuePass(GraphBuilder);\n"
                "\t}\n"
                "\n"
                "\t// CARLA: render + extract exact scene flow only when the capture requests it.\n"
                "\tif (InOutGBufferRequest != nullptr && InOutGBufferRequest->IsRequested(EGBufferTextureID::SceneFlow))\n"
                "\t{\n"
                "\t\tFRDGTextureRef SceneFlowTexture = nullptr;\n"
                "\t\tRenderSceneFlow(GraphBuilder, SceneFlowTexture);\n"
                "\t\tExtractGBuffer(\n"
                "\t\t\tGraphBuilder,\n"
                "\t\t\tInOutGBufferRequest,\n"
                "\t\t\tSourceViewForGBufferCapture,\n"
                "\t\t\tSceneFlowTexture,\n"
                "\t\t\t(size_t)EGBufferTextureID::SceneFlow);\n"
                "\t}",
                False,
            ),
            (
                r"(\(uint8\)EGBufferTextureID::Velocity)(\s*\n\s*\};)",
                r"\1,\n\t\t\t\t(uint8)EGBufferTextureID::SceneFlow\2",
                True,
            ),
        ],
    ))

    # --- SceneView.h: per-view scene flow flag --------------------------------
    results.append(_edit(
        engine / "Engine/Source/Runtime/Engine/Public/SceneView.h",
        "bCaptureSceneFlow",
        [
            (
                "\t/** Whether this view is being used to render a scene capture. */\n\tbool bIsSceneCapture;",
                "\t/** Whether this view is being used to render a scene capture. */\n\tbool bIsSceneCapture;\n"
                "\n"
                "\t/** CARLA: whether this view should generate the SceneFlow mesh pass. */\n"
                "\tbool bCaptureSceneFlow = false;",
                False,
            ),
        ],
    ))

    # --- SceneVisibility.cpp: relevance marking (static + dynamic paths) -----
    results.append(_edit(
        renderer_private / "SceneVisibility.cpp",
        "EMeshPass::SceneFlow",
        [
            (
                "\t\t\t\t\t\t\t\tif (ViewRelevance.bRenderCustomDepth)\n"
                "\t\t\t\t\t\t\t\t{\n"
                "\t\t\t\t\t\t\t\t\tDrawCommandPacket.AddCommandsForMesh(PrimitiveIndex, PrimitiveSceneInfo, StaticMeshRelevance, StaticMesh, Scene, bCanCache, EMeshPass::CustomDepth);\n"
                "\t\t\t\t\t\t\t\t}",
                "\t\t\t\t\t\t\t\tif (ViewRelevance.bRenderCustomDepth)\n"
                "\t\t\t\t\t\t\t\t{\n"
                "\t\t\t\t\t\t\t\t\tDrawCommandPacket.AddCommandsForMesh(PrimitiveIndex, PrimitiveSceneInfo, StaticMeshRelevance, StaticMesh, Scene, bCanCache, EMeshPass::CustomDepth);\n"
                "\t\t\t\t\t\t\t\t}\n"
                "\n"
                "\t\t\t\t\t\t\t\t// CARLA: every opaque/masked primitive participates in scene flow.\n"
                "\t\t\t\t\t\t\t\tif (View.bCaptureSceneFlow && (ViewRelevance.bOpaque || ViewRelevance.bMasked) && ViewRelevance.bRenderInMainPass)\n"
                "\t\t\t\t\t\t\t\t{\n"
                "\t\t\t\t\t\t\t\t\tDrawCommandPacket.AddCommandsForMesh(PrimitiveIndex, PrimitiveSceneInfo, StaticMeshRelevance, StaticMesh, Scene, bCanCache, EMeshPass::SceneFlow);\n"
                "\t\t\t\t\t\t\t\t}",
                False,
            ),
            (
                "\t\t\tif (ViewRelevance.bVelocityRelevance)\n"
                "\t\t\t{\n"
                "\t\t\t\tPassMask.Set(EMeshPass::Velocity);\n"
                "\t\t\t\tView.NumVisibleDynamicMeshElements[EMeshPass::Velocity] += NumElements;\n"
                "\t\t\t}",
                "\t\t\tif (ViewRelevance.bVelocityRelevance)\n"
                "\t\t\t{\n"
                "\t\t\t\tPassMask.Set(EMeshPass::Velocity);\n"
                "\t\t\t\tView.NumVisibleDynamicMeshElements[EMeshPass::Velocity] += NumElements;\n"
                "\t\t\t}\n"
                "\n"
                "\t\t\t// CARLA: every opaque/masked primitive participates in scene flow.\n"
                "\t\t\tif (View.bCaptureSceneFlow && (ViewRelevance.bOpaque || ViewRelevance.bMasked) && ViewRelevance.bRenderInMainPass)\n"
                "\t\t\t{\n"
                "\t\t\t\tPassMask.Set(EMeshPass::SceneFlow);\n"
                "\t\t\t\tView.NumVisibleDynamicMeshElements[EMeshPass::SceneFlow] += NumElements;\n"
                "\t\t\t}",
                False,
            ),
        ],
    ))

    # --- SceneCaptureRendering.cpp: propagate the request to the views -------
    results.append(_edit(
        renderer_private / "SceneCaptureRendering.cpp",
        "bCaptureSceneFlow",
        [
            (
                "\t\tSceneRenderer->Views[0].bFogOnlyOnRenderedOpaque = CaptureComponent->bConsiderUnrenderedOpaquePixelAsFullyTranslucent;",
                "\t\tSceneRenderer->Views[0].bFogOnlyOnRenderedOpaque = CaptureComponent->bConsiderUnrenderedOpaquePixelAsFullyTranslucent;\n"
                "\n"
                "\t\t// CARLA: mark views so visibility generates the SceneFlow mesh pass.\n"
                "\t\tif (InOutGBufferRequest != nullptr && InOutGBufferRequest->IsRequested(EGBufferTextureID::SceneFlow))\n"
                "\t\t{\n"
                "\t\t\tfor (FViewInfo& SceneFlowView : SceneRenderer->Views)\n"
                "\t\t\t{\n"
                "\t\t\t\tSceneFlowView.bCaptureSceneFlow = true;\n"
                "\t\t\t}\n"
                "\t\t}",
                False,
            ),
        ],
    ))

    for line in results:
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
