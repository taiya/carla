#!/usr/bin/env python3
"""Enable UE's per-view distance-culling override for static geometry."""

from __future__ import annotations

import argparse
from pathlib import Path
import re


def replace_once_or_all(path: Path, old: str, new: str, expected_count: int) -> None:
    text = path.read_text()
    count = text.count(old)
    if count != expected_count:
        raise RuntimeError(
            f"Expected {expected_count} occurrences in {path}, found {count}: {old!r}"
        )
    path.write_text(text.replace(old, new))


def replace_regex(path: Path, pattern: str, replacement: str, expected_count: int) -> None:
    text = path.read_text()
    new_text, count = re.subn(pattern, replacement, text)
    if count != expected_count:
        raise RuntimeError(
            f"Expected {expected_count} replacements in {path}, found {count}: {pattern!r}"
        )
    path.write_text(new_text)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine-root", required=True)
    engine = Path(parser.parse_args().engine_root)

    hism = engine / "Engine/Source/Runtime/Engine/Private/HierarchicalInstancedStaticMesh.cpp"
    ism = engine / "Engine/Source/Runtime/Engine/Private/InstancedStaticMesh.cpp"
    scene_visibility = (
        engine / "Engine/Source/Runtime/Renderer/Private/SceneVisibility.cpp"
    )
    marker = (
        "View != nullptr && View->Family->EngineShowFlags.DistanceCulledPrimitives"
    )
    hism_patched = marker in hism.read_text()
    ism_patched = marker in ism.read_text()
    scene_marker = (
        "View.Family->EngineShowFlags.DistanceCulledPrimitives)\n"
        "\t\t\t\t\t{\n"
        "\t\t\t\t\t\tMaxDrawDistance = FLT_MAX;\n"
        "\t\t\t\t\t\tMinDrawDistanceSq = 0.0f;"
    )
    scene_visibility_patched = scene_marker in scene_visibility.read_text()
    if hism_patched and ism_patched and scene_visibility_patched:
        print("SKIP (already patched): static geometry distance culling")
        return
    if hism_patched or ism_patched:
        if not (hism_patched and ism_patched):
            raise RuntimeError("Partially applied ISM/HISM distance-culling patch")

    if not hism_patched:
        replace_regex(
            hism,
            r"(?m)^(?P<indent>\t+)(?P<const>const )?float MinSize = bIsOrtho \? 0\.0f : "
            r"CVarFoliageMinimumScreenSize\.GetValueOnRenderThread\(\);$",
            r"\g<indent>const bool bDisableDistanceCulling = View != nullptr && "
            r"View->Family->EngineShowFlags.DistanceCulledPrimitives;\n"
            r"\g<indent>\g<const>float MinSize = bDisableDistanceCulling || bIsOrtho ? 0.0f : "
            r"CVarFoliageMinimumScreenSize.GetValueOnRenderThread();",
            2,
        )
        replace_once_or_all(
            hism,
            "if (UserData_AllInstances.EndCullDistance > 0.0f)",
            "if (!bDisableDistanceCulling && UserData_AllInstances.EndCullDistance > 0.0f)",
            2,
        )

    if not ism_patched:
        replace_once_or_all(
            ism,
            "float MinSize = View->ViewMatrices.IsPerspectiveProjection() ? "
            "CVarFoliageMinimumScreenSize.GetValueOnRenderThread() : 0.0f;",
            "const bool bDisableDistanceCulling = View != nullptr && "
            "View->Family->EngineShowFlags.DistanceCulledPrimitives;\n"
            "\t\t\tfloat MinSize = bDisableDistanceCulling || !View->ViewMatrices.IsPerspectiveProjection() ? "
            "0.0f : CVarFoliageMinimumScreenSize.GetValueOnRenderThread();",
            1,
        )
        replace_once_or_all(
            ism,
            "if (InstancingUserData->EndCullDistance > 0.0f)",
            "if (!bDisableDistanceCulling && InstancingUserData->EndCullDistance > 0.0f)",
            1,
        )
        replace_once_or_all(
            ism,
            "const float MaxDrawDistanceScale = GetCachedScalabilityCVars().ViewDistanceScale;\n"
            "\t\t\tconst float StartDistance = InstancingUserData->StartCullDistance * MaxDrawDistanceScale;\n"
            "\t\t\tconst float EndDistance = InstancingUserData->EndCullDistance * MaxDrawDistanceScale;",
            "const bool bDisableDistanceCulling = View != nullptr && "
            "View->Family->EngineShowFlags.DistanceCulledPrimitives;\n"
            "\t\t\tconst float MaxDrawDistanceScale = GetCachedScalabilityCVars().ViewDistanceScale;\n"
            "\t\t\tconst float StartDistance = bDisableDistanceCulling ? 0.0f : "
            "InstancingUserData->StartCullDistance * MaxDrawDistanceScale;\n"
            "\t\t\tconst float EndDistance = bDisableDistanceCulling ? 0.0f : "
            "InstancingUserData->EndCullDistance * MaxDrawDistanceScale;",
            1,
        )

    if not scene_visibility_patched:
        replace_once_or_all(
            scene_visibility,
            "if (Family->EngineShowFlags.DistanceCulledPrimitives && "
            "!PrimitiveSceneInfo->Proxy->IsDetailMesh())",
            "if (Family->EngineShowFlags.DistanceCulledPrimitives)",
            1,
        )
        replace_once_or_all(
            scene_visibility,
            "\t\t\t\t\t// If cull distance is disabled, always show the primitive (except foliage)\n"
            "\t\t\t\t\tif (View.Family->EngineShowFlags.DistanceCulledPrimitives\n"
            "\t\t\t\t\t\t&& !Scene->Primitives[Index]->Proxy->IsDetailMesh())\n"
            "\t\t\t\t\t{\n"
            "\t\t\t\t\t\tMaxDrawDistance = FLT_MAX;\n"
            "\t\t\t\t\t}\n\n",
            "",
            1,
        )
        replace_once_or_all(
            scene_visibility,
            "\t\t\t\t\t\telse if (HLODState->IsNodeForcedHidden(Index))\n"
            "\t\t\t\t\t\t{\n"
            "\t\t\t\t\t\t\tMaxDrawDistance = 0.f;\n"
            "\t\t\t\t\t\t}\n"
            "\t\t\t\t\t}\n\n"
            "\t\t\t\t\tbool bDistanceCulled",
            "\t\t\t\t\t\telse if (HLODState->IsNodeForcedHidden(Index))\n"
            "\t\t\t\t\t\t{\n"
            "\t\t\t\t\t\t\tMaxDrawDistance = 0.f;\n"
            "\t\t\t\t\t\t}\n"
            "\t\t\t\t\t}\n\n"
            "\t\t\t\t\tif (View.Family->EngineShowFlags.DistanceCulledPrimitives)\n"
            "\t\t\t\t\t{\n"
            "\t\t\t\t\t\tMaxDrawDistance = FLT_MAX;\n"
            "\t\t\t\t\t\tMinDrawDistanceSq = 0.0f;\n"
            "\t\t\t\t\t}\n\n"
            "\t\t\t\t\tbool bDistanceCulled",
            1,
        )


if __name__ == "__main__":
    main()
