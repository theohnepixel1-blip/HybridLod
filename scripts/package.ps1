param(
  [ValidateSet("arm64-v8a", "armeabi-v7a", "all")]
  [string]$Abi = "arm64-v8a",
  [string]$AndroidPlatform = "android-28"
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if (-not $env:ANDROID_HOME) { throw "Set ANDROID_HOME to your Android SDK directory." }
$ndk = Join-Path $env:ANDROID_HOME "ndk/28.2.13676358"
if (-not (Test-Path $ndk)) { throw "Android NDK 28.2.13676358 not found at $ndk" }
$toolchain = Join-Path $ndk "build/cmake/android.toolchain.cmake"

function Build-One([string]$TargetAbi) {
  $configDir = Join-Path $root "config"
  New-Item -ItemType Directory -Force -Path $configDir | Out-Null
  if (-not (Test-Path (Join-Path $configDir "config.json"))) {
    '{"version":1,"enabled":true,"lodDistanceChunks":32,"memoryCacheMiB":24,"diskCacheMiB":256,"pauseWhenBusy":true}' |
      Set-Content -Encoding utf8 (Join-Path $configDir "config.json")
    '{"title":"HybridLOD Settings","type":"object","properties":{"version":{"type":"integer"},"enabled":{"type":"boolean"},"lodDistanceChunks":{"type":"integer","minimum":4,"maximum":128},"memoryCacheMiB":{"type":"integer","minimum":4,"maximum":48},"diskCacheMiB":{"type":"integer","minimum":32,"maximum":1024},"pauseWhenBusy":{"type":"boolean"}}}' |
      Set-Content -Encoding utf8 (Join-Path $configDir "config.schema.json")
  }
  $buildDir = Join-Path $root "build-$TargetAbi"
  cmake -S $root -B $buildDir -G Ninja `
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" `
    -DANDROID_ABI="$TargetAbi" `
    -DANDROID_PLATFORM="$AndroidPlatform" `
    -DANDROID_STL=c++_shared `
    -DLEVI_PACKAGE_CONFIG_DIR="$configDir"
  cmake --build $buildDir --target levi_package
}
if ($Abi -eq "all") {
  Build-One "arm64-v8a"
  Build-One "armeabi-v7a"
} else {
  Build-One $Abi
}
