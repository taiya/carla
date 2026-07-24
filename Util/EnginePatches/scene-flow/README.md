# CARLA SceneFlow Engine Patches

Adds an exact per-pixel 3D scene flow render pass to the UE4.26 (CarlaUnreal)
engine and streams it through CARLA's GBuffer capture system
(`GBufferTextureID.SceneFlow` = 13, `FloatImage` RGBA float32: world-space
displacement in cm + validity alpha). The pass rasterizes all opaque/masked
geometry at its previous-frame positions (previous transforms, previous bone
matrices, previous WPO) with the previous frame's camera, so the output is
aligned to the previous frame's pixel grid, resolves its visibility exactly,
and is correct for any motion the renderer animates — rigid, skinned,
articulated, vertex-animated.

## Layout

- `new/` - new engine files, copied verbatim into the engine tree.
- `apply_patches.py` - idempotent anchored edits to existing engine files.
- `fast_overlay.sh` - fast C++-only iteration loop (see below).

Apply (inside a carla-ue4 container with the engine at /workspaces/unreal-engine):

```bash
python3 /workspaces/carla/Util/EnginePatches/scene-flow/apply_patches.py \
    --engine-root /workspaces/unreal-engine
```

## Iteration ladder - fastest path per change type

The persistent dev container is `carla-engine-dev` (patched engine + build
intermediates; persist milestones with `docker commit carla-engine-dev
carla-ue4:scene-flow`).

| Change | Path | Time |
|---|---|---|
| CARLA PythonAPI / LibCarla **client** | `./fast_overlay.sh --wheel` (or just the wheel step) + PYTHONPATH | ~5 min |
| Engine / plugin / LibCarla-server **C++ only** (no .usf, no new shader types) | `./fast_overlay.sh` → incremental UBT + binary overlay image | minutes |
| `.usf` shader or shader-type changes | re-cook: `make docker.package.local LOCAL_SKIP_UPDATE=1 LOCAL_TOOLCHAIN_IMAGE=carla-ue4:scene-flow` then `make docker.local LOCAL_DIST_DIR=<new dist>` | tens of min (healthy iterative cook) |
| Content / maps / base image | full package or `make docker.ue4` flow | hours |

Why C++-only changes never need a re-cook: cooked shadermaps key on shader
*sources*; renderer C++ that doesn't add/modify shader types leaves the cooked
content compatible, and the Shipping binary is monolithic so a single UBT
invocation rebuilds engine modules incrementally.

## Cook hygiene (hard-learned)

CARLA's `Package.sh` cooks with `-iterate`. A failed or misconfigured cook
poisons `Unreal/CarlaUE4/Saved/Cooked` and every later iterative cook builds
on the garbage (symptom at runtime: `Failed to find shader map for default
material WorldGridMaterial` + Signal 11 at server boot). After ANY failed
cook, clean before re-cooking:

```bash
docker exec carla-engine-dev bash -c \
  'rm -rf /workspaces/carla/Unreal/CarlaUE4/Saved/Cooked /workspaces/carla/Unreal/CarlaUE4/Saved/StagedBuilds'
rm -rf Dist/<bad dist dir>
```

Keep a healthy `Saved/Cooked` between successful cooks — that is what makes
shader-only re-cooks take tens of minutes instead of hours.

## Smoke validation

Fastest end-to-end check of the native stream (CARLA boot dominates):

```bash
export CARLA_DOCKER_IMAGE=carla:0.9.16-novehicle-local-sceneflow  # or -local
export PYTHONPATH=$PWD/PythonAPI/carla/dist/carla-0.9.16-cp310-cp310-linux_x86_64.whl:$PYTHONPATH
# Run a local CARLA client script that subscribes to GBufferTextureID.SceneFlow
# and checks that the returned FloatImage has width, height, and float32 RGBA data.
```

Use static, ego-motion, object-motion, and articulated-character scenarios for
coverage.
