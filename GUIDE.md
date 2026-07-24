# CARLA Agent Guide

Concise workflow for an AI agent editing this CARLA checkout and rebuilding Docker images.

## Fast Feedback — Read This First

Goal: shortest edit→test loop for ANY CARLA change. **Match the rebuild to what you
changed.** Pick the cheapest row that covers your change — going heavier than needed
wastes 10min–3h.

| You changed | Cheapest rebuild | Time |
|---|---|---|
| Python client code consuming CARLA (downstream repo, configs, glue) | none — just rerun your test | seconds |
| CARLA **PythonAPI / LibCarla client** (the wheel) | rebuild wheel, reinstall / put on `PYTHONPATH` | ~5 min |
| **C++ that does NOT touch shaders** (LibCarla server, Carla plugin, UE game/engine C++, no `.usf`, no new shader *type*) | incremental UBT relink of `CarlaUE4-Linux-Shipping` + **binary overlay** onto existing runtime image | **minutes** |
| **Shaders**: any `.usf`, or a new/changed shader *type* (`DECLARE/IMPLEMENT_SHADER_TYPE`) | **re-cook** then rebuild local runtime image | tens of min |
| **Content / maps / cooked assets / package staging** | package path (`make docker.package.local` → `make docker.local`) | tens of min |
| **Base image / UE4 toolchain / image layout** | full monolith / `make docker.ue4` | 1–3h |

Detailed commands for each tier are in **Build Flows** below. The two fast tiers
(binary overlay, package path) are the ones to reach for first.

### The single most important decision: do I need a re-cook?
Cooked content bakes in **shader sources (`.usf`) and shader types** at cook time.
- Touched a `.usf`, or added/changed a `DECLARE_SHADER_TYPE`/`IMPLEMENT_SHADER_TYPE`
  → **must re-cook** (the cooked shader maps are now stale).
- Pure C++ that does not add/modify a shader type → cooked content stays valid →
  **binary overlay only**. The Shipping binary is monolithic, so one incremental UBT
  invocation relinks engine + plugin + LibCarla-server together; overlay it onto the
  existing cooked runtime image in seconds. No cook, no package, no big export.

### Re-cook hygiene — new shader types need a CLEAN cook (hard-won)
`Package.sh` cooks with `-iterate`. An iterative cook over a stale `Saved/Cooked`
will **not** recompile already-cooked material shader maps — so a brand-new shader
type never lands in the maps even though the editor compiled it. The runtime then
submits an invalid PSO and the **GPU hangs** (a classic symptom: `Signal 11 /
Malloc Size=65538` appearing exactly ~120s after the capture starts — that 120s is a
client `world.tick` timeout, i.e. a hang, not an assertion). Before the first cook
that introduces a new shader type, wipe:
```bash
docker exec <build-container> bash -c '
  rm -rf /workspaces/carla/Unreal/CarlaUE4/Saved/Cooked \
         /workspaces/carla/Unreal/CarlaUE4/Saved/StagedBuilds \
         /workspaces/carla/Unreal/CarlaUE4/DerivedDataCache'
rm -rf /workspace/carla/Dist/CARLA_*    # so make docker.local can't pick a stale dist
```
Gate check: a clean cook logs `Missing cached shader map for material …, compiling`
for the affected materials. Keep a HEALTHY `Saved/Cooked` between *successful* cooks
— that is what makes ordinary shader re-cooks tens of minutes instead of hours. A
failed/partial cook also poisons `Saved/Cooked` (runtime symptom: `Failed to find
shader map for default material WorldGridMaterial` + Signal 11 at boot) — wipe and
re-cook after any failed cook.

### The build engine tree lives INSIDE the build image, not on the host
The cook/relink uses the UE4 engine baked into the build image (e.g. at
`/workspaces/unreal-engine`), NOT a host bind-mount. Editing engine source on the
host does nothing for the build until you propagate it into the container tree and,
if you want it to persist, `docker commit` the container. Always `grep` the change
inside the container before trusting that a rebuild picked it up.

### Iterate locally, never blind-remote
Remote jobs spin up GPU nodes — expensive and hard to get logs from. Always
smoke-test with the local runtime image first; only go remote once a change is solid.
A boot + first-frame capture is usually enough to catch crashes fast.

### Scene-flow worked example
For the scene-flow modality specifically, `Util/EnginePatches/scene-flow/README.md`
has the concrete per-tier commands (`fast_overlay.sh` for the C++-only binary
overlay, the exact re-cook invocation, smoke configs). It is a good template for how
to structure a fast loop for any other engine feature.

## Hard Rules

- Work in `/workspace/carla`.
- Do not git push. Local commits only if asked.
- Do not commit secrets, registry hostnames, storage account names, private cluster names, usernames, or internal company identifiers.
- Keep private values in the shell environment, not files.
- Use placeholders in docs: `<registry-host>`, `<user>`, `<token>`.

## Key Paths

- CARLA/UE project: `Unreal/CarlaUE4/`
- UE game code: `Unreal/CarlaUE4/Source/`
- CARLA UE plugin: `Unreal/CarlaUE4/Plugins/Carla/Source/`
- C++ client/server core: `LibCarla/source/`
- Python examples: `PythonAPI/examples/`
- Docker build logic: `Util/Docker/`
- Build entrypoints: `Makefile`

## Before Editing

```bash
cd /workspace/carla
git status --short
docker info --format '{{.DockerRootDir}}'
df -h /workspace
```

Expected Docker root for large builds:

```text
/workspace/docker
```

If Docker is rooted under `/var/lib/docker`, stop and ask the human to move Docker data root before building.

## Env

For registry operations:

```bash
export AZURE_CONTAINER_REGISTRY=<registry-host>
az login
```

For rebuilding UE4 from source:

```bash
export EPIC_USER=<github-user>
export EPIC_TOKEN=<github-token>
```

`EPIC_USER` and `EPIC_TOKEN` are only needed for `make docker.ue4`.

## Edit Flow

1. Modify CARLA/UE files.
2. Keep changes focused.
3. Check diff:

```bash
git diff --stat
git diff
```

4. Do not commit generated binaries, private docs, credentials, or local output.

## Validation Rule

Do not use host-native CARLA build targets unless the host has a full UE4 checkout and matching UE toolchain.

Avoid these for normal agent validation:

```bash
make LibCarla.client.release
make CarlaUE4Editor
make package
```

Those targets expect `UE4_ROOT` and UE4's bundled clang/libc++ on the host. The Docker images already contain that toolchain.

Fast feedback rule:

1. For local C++/Python API changes, first try the thin overlay image path. It skips cook/package and reuses existing runtime image assets.
2. Use package/cook only when assets, maps, config staging, or packaged content changed.
3. Use full monolith only when base image, toolchain, or image layout changed.

Normal full validation path is Docker:

```bash
make docker.monolith
make docker
make video.default
```

Fast package validation path is also Docker, but bind-mounts this checkout:

```bash
make docker.package.local
make docker.local
make video.default DOCKER_IMAGE=carla:0.9.16-novehicle-local
```

## Build Flows

### Image Tag Taxonomy

Tags produced by targets in this Makefile and the tag consumer tooling
actually uses by default are **not** the same image. Know
which one you're using before you set `BASE_CARLA_RUNTIME_IMAGE`,
`CARLA_DOCKER_IMAGE`, or push anything:

| Tag | Produced by | Contains |
|---|---|---|
| `carla-ue4:novehicle` | `make docker.ue4` | UE4 engine only, no CARLA code. Branch-agnostic — reused as the toolchain/base image regardless of which CARLA branch is layered on top. |
| `carla:0.9.16-novehicle` | `make docker.monolith` + `make docker` | `novehicle` branch only: ego vehicle mesh removed. **No** scene-flow, rigview distance-culling, postprocess-copy API, or `set_render_hidden`. |
| `carla:0.9.16-novehicle-local` | `make docker.package.local` + `make docker.local` (default `LOCAL_RUNTIME_IMAGE`) | Whatever is currently checked out in `/workspace/carla` (dirty tree included). It contains the features present in the local checkout, including scene-flow, distance-culling, postprocess-copy, and `set_render_hidden`. |
| `carla:0.9.16-novehicle-custom` | Not produced by any single Makefile target today — see **Building the Production (Suffixed) Tag** below | A custom runtime tag containing `novehicle` plus the features selected for the current checkout. |

If your change is on this branch and you built it via the package path,
`carla:0.9.16-novehicle-local` already has the same capabilities as the
suffixed production tag — just retag it if you need the production name.

### Fastest Local Iteration: Runtime Overlay

Use this first for local CARLA server/Python API changes where packaged assets did not change. This gives fastest feedback because it does not cook, stage, package, or export a large image. It reuses an existing runtime image and overlays only:

- rebuilt `CarlaUE4-Linux-Shipping`
- rebuilt Python wheel

Set the base runtime image with a private value from the shell, not in files. Use the **custom** runtime tag, not the plain `0.9.16-novehicle` tag — the plain tag may be missing scene-flow, distance-culling, postprocess-copy, and `set_render_hidden`, so an overlay built on it can silently lose those capabilities even though only the binary+wheel changed:

```bash
export BASE_CARLA_RUNTIME_IMAGE=<registry-host>/library/carlasim/carla:0.9.16-novehicle-custom
```

Build changed code inside the UE4 toolchain container:

```bash
cd /workspace/carla
docker run --rm --gpus all --net=host \
  -v /workspace/carla:/workspaces/carla \
  -w /workspaces/carla \
  carla-ue4:novehicle bash -lc '
    make PythonAPI.wheel &&
    make LibCarla.server.release osm2odr downloadplugins &&
    cd Unreal/CarlaUE4 &&
    /workspaces/unreal-engine/Engine/Build/BatchFiles/Linux/RunMono.sh \
      /workspaces/unreal-engine/Engine/Binaries/DotNET/UnrealBuildTool.exe \
      CarlaUE4 Linux Shipping \
      -Project=/workspaces/carla/Unreal/CarlaUE4/CarlaUE4.uproject \
      /workspaces/carla/Unreal/CarlaUE4/CarlaUE4.uproject \
      -NoUBTMakefiles \
      -remoteini=/workspaces/carla/Unreal/CarlaUE4 \
      -skipdeploy \
      -NoHotReload
  '
```

Build thin local runtime image:

```bash
cd /workspace/carla
mkdir -p /tmp/carla-runtime-overlay
cp Unreal/CarlaUE4/Binaries/Linux/CarlaUE4-Linux-Shipping \
  /tmp/carla-runtime-overlay/CarlaUE4-Linux-Shipping
cp PythonAPI/carla/dist/carla-0.9.16-cp38-cp38-linux_x86_64.whl \
  /tmp/carla-runtime-overlay/carla-0.9.16-cp38-cp38-linux_x86_64.whl
cat >/tmp/carla-runtime-overlay/Dockerfile <<'EOF'
ARG BASE_CARLA_RUNTIME_IMAGE
FROM ${BASE_CARLA_RUNTIME_IMAGE}
COPY CarlaUE4-Linux-Shipping /workspace/CarlaUE4/Binaries/Linux/CarlaUE4-Linux-Shipping
COPY carla-0.9.16-cp38-cp38-linux_x86_64.whl /tmp/carla-0.9.16-cp38-cp38-linux_x86_64.whl
RUN chmod +x /workspace/CarlaUE4/Binaries/Linux/CarlaUE4-Linux-Shipping && \
    python3 -m pip install --no-cache-dir --force-reinstall /tmp/carla-0.9.16-cp38-cp38-linux_x86_64.whl
EOF
docker build \
  --build-arg BASE_CARLA_RUNTIME_IMAGE="${BASE_CARLA_RUNTIME_IMAGE}" \
  -t carla:0.9.16-novehicle-local-overlay \
  /tmp/carla-runtime-overlay
```

Run a capture from your consumer project against the overlay image. Put the local
wheel first on `PYTHONPATH` so the client sees the new Python API too:

```bash
cd <your consumer checkout>
export CARLA_DOCKER_IMAGE=carla:0.9.16-novehicle-local-overlay
export PYTHONPATH=/workspace/carla/PythonAPI/carla/dist/carla-0.9.16-cp38-cp38-linux_x86_64.whl${PYTHONPATH:+:$PYTHONPATH}
# Run your consumer project's capture command here.
```

Use this for fast before/after checks:

```bash
export CARLA_DOCKER_IMAGE=carla:0.9.16-novehicle-local-overlay
export PYTHONPATH=/workspace/carla/PythonAPI/carla/dist/carla-0.9.16-cp38-cp38-linux_x86_64.whl${PYTHONPATH:+:$PYTHONPATH}
# Run the same consumer command with before/after configurations.
```

Expected feedback:

```text
small LibCarla/Python-only change: minutes
UE server binary relink: minutes to tens of minutes
thin overlay docker build: seconds to minutes
full package/cook: tens of minutes
full monolith Docker rebuild/export: 1-3+ hours
```

If overlay image starts but Bazel client says the new CARLA Python method is missing, check `PYTHONPATH` and Python ABI. The wheel path above is `cp38`; client runtime must be able to import it, or the repo CARLA wheel must be updated instead.

### Fast Local Iteration: Package Path

Use this when testing uncommitted local CARLA/UE edits.

Use this when overlay is not enough: content, maps, package staging, cooked assets, or runtime filesystem layout changed.

Why: `make docker.monolith` clones a repo branch inside Docker, so it does not see dirty local files. The local path below bind-mounts `/workspace/carla` into `carla-ue4:novehicle`, uses the UE4 toolchain inside the image, packages local source into `Dist/`, then builds a small runtime image directly from local `Dist/`.

Permission check:

```bash
stat -c '%u:%g %U:%G %a %n' /workspace/carla
docker run --rm carla-ue4:novehicle id
```

Good state on this machine:

```text
/workspace/carla owner uid:gid = 1002:1003
carla-ue4:novehicle user uid:gid = 1002:1003
```

If uid/gid differ and container cannot write build outputs, simple fix:

```bash
docker run --rm --user $(id -u):$(id -g) \
  -v /workspace/carla:/workspaces/carla \
  -w /workspaces/carla \
  carla-ue4:novehicle bash -lc 'touch .permission-check'
rm -f .permission-check
```

If that works, run the same bind-mounted build with `--user $(id -u):$(id -g)`. If it fails because UE4 paths become unreadable, stop and ask the human before changing ownership.

Makefile knob for that case:

```bash
make docker.package.local LOCAL_DOCKER_USER_ARGS="--user $(id -u):$(id -g)"
```

Build local package from dirty source:

```bash
make docker.package.local
```

Later iterations can skip asset update:

```bash
make docker.package.local LOCAL_SKIP_UPDATE=1
```

Build local runtime image from `Dist/`:

```bash
make docker.local
```

Default local image tag:

```text
carla:0.9.16-novehicle-local
```

Smoke test local image:

```bash
make video.default DOCKER_IMAGE=carla:0.9.16-novehicle-local
```

Push local runtime image only when explicitly requested:

```bash
export AZURE_CONTAINER_REGISTRY=<registry-host>
make docker.local.push
```

Default remote local-test tag:

```text
<registry-host>/library/carlasim/carla:0.9.16-novehicle-local
```

To push a custom tag:

```bash
make docker.local.push LOCAL_RUNTIME_REMOTE_IMAGE=<registry-host>/library/carlasim/carla:<tag>
```

Expected feedback:

```text
small compile-only changes: minutes
package/cook changes: tens of minutes
full monolith Docker rebuild/export: 1-3+ hours
```

### If UE4 Base Changed

Needs Epic-linked GitHub access.

```bash
make check-auth
make docker.ue4
make docker.ue4.push
```

Produces and pushes:

```text
carla-ue4:novehicle
<registry-host>/library/carlasim/carla-ue4:novehicle
```

### If Only CARLA Code Changed

Needs local `carla-ue4:novehicle`.

If missing, pull it:

```bash
make docker.ue4.pull
```

Then rebuild CARLA:

```bash
make docker.monolith
make docker
```

Important: current `make docker.monolith` clones `REPO` + `BRANCH` inside Docker. Dirty local edits are not included unless the Docker build path is changed to consume local source, or the edits exist in the repo/branch being cloned.

Produces:

```text
carla-monolith:novehicle
<registry-host>/library/carlasim/carla:0.9.16-novehicle
```

Optional registry push, only when explicitly requested:

```bash
make docker.push
```

### Building the Production (Suffixed) Tag

The consumer's default image is not `carla:0.9.16-novehicle` — it is the
**custom** tag from the taxonomy above:

```text
<registry-host>/library/carlasim/carla:0.9.16-novehicle-custom
```

No target in this Makefile builds or pushes that tag: `make docker.monolith`
and `make docker` hardcode `--branch novehicle` and the bare
`0.9.16-novehicle` tag. All of the patches the suffixed tag needs (native
scene-flow GBuffer pass, camera-postprocess-copy API, `set_render_hidden`)
already live in the current checkout, so
"build the suffixed tag" reduces to "build this checkout and tag/push the
result under the suffixed name."

**Recommended — local package path (no clone, no push to the CARLA git
remote required).** This is the same Fast Local Iteration: Package Path
flow already documented above; only the tag names change, via the existing
`LOCAL_RUNTIME_IMAGE` / `LOCAL_RUNTIME_REMOTE_IMAGE` `?=` variables:

```bash
cd /workspace/carla
make docker.package.local                 # packages this checked-out branch
make docker.local \
  LOCAL_RUNTIME_IMAGE=carla:0.9.16-novehicle-custom
make video.default \
  DOCKER_IMAGE=carla:0.9.16-novehicle-custom   # smoke test before pushing
export AZURE_CONTAINER_REGISTRY=<registry-host>
make docker.local.push \
  LOCAL_RUNTIME_IMAGE=carla:0.9.16-novehicle-custom \
  LOCAL_RUNTIME_REMOTE_IMAGE=<registry-host>/library/carlasim/carla:0.9.16-novehicle-custom
```

**Uncertain — not fully derivable from this Makefile, operator guidance
only.** There is no committed evidence of exactly how the currently
published suffixed tag was built. The plausible alternative is the
`docker.monolith` path with an overridden `--branch`, called directly
(the Makefile target itself cannot express this — it hardcodes
`--branch novehicle`) and pushed to the CARLA git remote used as `REPO`
first, since `Monolith.Dockerfile` clones over the network rather than
using this bind-mounted checkout:

```bash
# 1. Push the selected branch to the fork used as REPO (origin), not upstream.
#    Get explicit human sign-off first — AGENTS.md forbids agent pushes,
#    and this would be the first push of this branch to a remote.
git push origin <branch-name>

# 2. Build the monolith from that branch. Pass --ue4-image explicitly:
#    build.sh otherwise defaults UE4_IMAGE to carla-ue4:<branch>, which
#    does not exist for a non-"novehicle" branch name (the UE4 base image
#    is engine-only and does not need rebuilding per CARLA branch).
Util/Docker/build.sh --monolith \
  --branch <branch-name> \
  --repo https://github.com/<owner>/<repo>.git \
  --ue4-image carla-ue4:novehicle

# 3. `make docker` hardcodes MONOLITH_TAG=novehicle in its recipe, so it
#    cannot be reused for a different branch's monolith as-is — replicate
#    its docker build call by hand with the right MONOLITH_TAG/DIST_DIR:
docker build \
  --build-arg MONOLITH_TAG=<branch-name> \
  --build-arg DIST_DIR=$(docker run --rm carla-monolith:<branch-name> \
    bash -c "ls /workspaces/carla/Dist/ | grep -v .tar.gz | head -1") \
  -f Util/Docker/Runtime.Dockerfile \
  -t <registry-host>/library/carlasim/carla:0.9.16-novehicle-custom \
  Util/Docker

# 4. Push
az acr login --name <registry-host>
docker push <registry-host>/library/carlasim/carla:0.9.16-novehicle-custom
```

Prefer the local package path above unless there is a specific reason to
need a from-clean-clone monolith build.

## How Consumers Select Images

Configure `CARLA_DOCKER_IMAGE` in the consumer project when selecting a local
or remote runtime. Keep the runtime image and Python wheel from the same CARLA
build so the binary, cooked assets, and client API remain compatible. Use
placeholders for private image hosts and keep credentials in the shell
environment rather than in source files.

## Smoke Test

Run default video test:

```bash
make video.default
```

Expected output:

```text
/workspace/output/carla/default/frames/*.png
/workspace/output/carla/default.mp4
```

Quick verify:

```bash
find /workspace/output/carla/default/frames -maxdepth 1 -type f -name '*.png' | wc -l
ls -lh /workspace/output/carla/default.mp4
```

Default target captures `200` frames.

## Useful Variants

```bash
make video.no-postprocess
make video.no-vignette
make video.with_vehicles
make video.without_vehicles
make videos
```

Override frame count/FPS:

```bash
make video.default VIDEO_FRAMES=400 VIDEO_FPS=30
```

## Expected Sizes

Approximate local image sizes:

```text
carla-ue4:novehicle                  ~113GB
carla-monolith:novehicle             ~233GB
runtime image                        ~20GB
```

Keep large free space on `/workspace`. If space gets tight, stop and ask before deleting anything.

## Final Report Template

Report:

```text
Changed files:
Builds run:
Images present:
Smoke test:
Output video:
Disk left:
Known issues:
```
