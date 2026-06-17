#!/bin/bash
# Fast iteration for C++-only changes (engine renderer, CARLA plugin, LibCarla).
#
# Incrementally rebuilds CarlaUE4-Linux-Shipping inside the persistent
# carla-engine-dev container (minutes), then overlays the binary (and the
# python wheel when --wheel is passed) onto the cooked runtime image
# (seconds). The cooked content stays valid as long as no .usf shader or
# content changed — shader/material changes need the full re-cook path
# (see README.md).
#
# Usage:
#   ./fast_overlay.sh [--wheel]
#
# Produces: carla:0.9.16-novehicle-local-sceneflow (consistent tag, overwritten)
set -euo pipefail

BASE_IMAGE=${BASE_IMAGE:-carla:0.9.16-novehicle-local}
OUT_IMAGE=${OUT_IMAGE:-carla:0.9.16-novehicle-local-sceneflow}
CONTAINER=${CONTAINER:-carla-engine-dev}
CARLA_DIR=${CARLA_DIR:-/workspace/carla}
BUILD_WHEEL=0
[ "${1:-}" = "--wheel" ] && BUILD_WHEEL=1

echo "[1/3] Incremental Shipping build in ${CONTAINER}..."
docker exec "${CONTAINER}" bash -lc '
  cd /workspaces/carla/Unreal/CarlaUE4 &&
  /workspaces/unreal-engine/Engine/Build/BatchFiles/Linux/RunMono.sh \
    /workspaces/unreal-engine/Engine/Binaries/DotNET/UnrealBuildTool.exe \
    CarlaUE4 Linux Shipping \
    -Project=/workspaces/carla/Unreal/CarlaUE4/CarlaUE4.uproject \
    /workspaces/carla/Unreal/CarlaUE4/CarlaUE4.uproject \
    -NoUBTMakefiles -remoteini=/workspaces/carla/Unreal/CarlaUE4 -skipdeploy -NoHotReload'

if [ "${BUILD_WHEEL}" = "1" ]; then
  echo "[1b/3] Rebuilding cp310 wheel..."
  docker exec "${CONTAINER}" bash -lc \
    'cd /workspaces/carla && ./Util/BuildTools/BuildPythonAPI.sh --build-wheel --python-version=3.10'
fi

echo "[2/3] Building overlay image ${OUT_IMAGE} on ${BASE_IMAGE}..."
OVERLAY_DIR=$(mktemp -d /tmp/carla-sceneflow-overlay.XXXX)
cp "${CARLA_DIR}/Unreal/CarlaUE4/Binaries/Linux/CarlaUE4-Linux-Shipping" "${OVERLAY_DIR}/"
cat > "${OVERLAY_DIR}/Dockerfile" << EOF
FROM ${BASE_IMAGE}
COPY CarlaUE4-Linux-Shipping /workspace/CarlaUE4/Binaries/Linux/CarlaUE4-Linux-Shipping
RUN chmod +x /workspace/CarlaUE4/Binaries/Linux/CarlaUE4-Linux-Shipping
EOF
docker build -q -t "${OUT_IMAGE}" "${OVERLAY_DIR}"
rm -rf "${OVERLAY_DIR}"

echo "[3/3] Done. Run captures with:"
echo "  export CARLA_DOCKER_IMAGE=${OUT_IMAGE}"
echo "  export PYTHONPATH=${CARLA_DIR}/PythonAPI/carla/dist/carla-0.9.16-cp310-cp310-linux_x86_64.whl:\$PYTHONPATH"
