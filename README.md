# HybridLOD

Distant-terrain LOD for **Minecraft Bedrock 1.26.66** (Android) via **LeviLauncher**.

## What it does

1. Hooks `ClientInstanceUpdate` → tracks the local player.
2. Samples chunk heights through `BlockSource` (solid-block scan).
3. Builds LOD meshes (step 1/2/4/8) on worker threads with disk/memory cache.
4. Hooks `RenderLevel` and draws meshes with the game **Tessellator**
   (`begin` / `color` / `vertex` + `MeshHelpers::renderMeshImmediately`).

## CI

GitHub Actions (`.github/workflows/build.yml`):

- **Host core + tests** on every push/PR
- **Android arm64 .levipack** after tests pass (artifact upload)

Manual run: Actions → HybridLOD builds → Run workflow.

## Build locally

```sh
cmake -S . -B build -DHYBRIDLOD_BUILD_TESTS=ON && cmake --build build
ctest --test-dir build --output-on-failure
```

Android (NDK 28.2+, PowerShell, `ANDROID_HOME`):

```powershell
./scripts/package.ps1 -Abi arm64-v8a
```

## Safety

Native code in the game process. Target is **1.26.66 only**.
