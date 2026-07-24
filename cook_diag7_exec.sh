#!/bin/bash
# Run inside: docker exec carla-engine-dev
set -euo pipefail

cd /workspaces/carla

echo "[cook_diag7] Deleting old GlobalShaderCache to force shader recompile..."
rm -f Unreal/CarlaUE4/Saved/Cooked/LinuxNoEditor/Engine/GlobalShaderCache-SF_VULKAN_SM5.bin
rm -f Dist/CARLA_Shipping_cbd979c38-dirty/LinuxNoEditor/Engine/GlobalShaderCache-SF_VULKAN_SM5.bin 2>/dev/null || true

echo "[cook_diag7] Checking diag7 shader is in place..."
grep -c "diag7" /workspaces/unreal-engine/Engine/Shaders/Private/SceneFlowShader.usf && echo "diag7 shader confirmed"

echo "[cook_diag7] Running make package (iterative cook)..."
make package

echo "[cook_diag7] Cook done!"
ls Dist/
