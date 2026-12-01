#!/usr/bin/env bash
set -euo pipefail
ABI="${1:-arm64-v8a}"
PLATFORM="${2:-android-28}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

if [[ -z "${ANDROID_HOME:-}" ]]; then
  echo "ANDROID_HOME is not set" >&2
  exit 1
fi
NDK="$ANDROID_HOME/ndk/28.2.13676358"
if [[ ! -d "$NDK" ]]; then
  echo "NDK 28.2.13676358 not found at $NDK" >&2
  exit 1
fi
TOOLCHAIN="$NDK/build/cmake/android.toolchain.cmake"
CONFIG_DIR="$ROOT/config"
mkdir -p "$CONFIG_DIR"
if [[ ! -f "$CONFIG_DIR/config.json" ]]; then
  cat > "$CONFIG_DIR/config.json" << 'JSON'
{"version":1,"enabled":true,"lodDistanceChunks":32,"memoryCacheMiB":24,"diskCacheMiB":256,"pauseWhenBusy":true}
JSON
  cat > "$CONFIG_DIR/config.schema.json" << 'JSON'
{"title":"HybridLOD Settings","type":"object","properties":{"version":{"type":"integer"},"enabled":{"type":"boolean"},"lodDistanceChunks":{"type":"integer","minimum":4,"maximum":128},"memoryCacheMiB":{"type":"integer","minimum":4,"maximum":48},"diskCacheMiB":{"type":"integer","minimum":32,"maximum":1024},"pauseWhenBusy":{"type":"boolean"}}}
JSON
fi

BUILD_DIR="$ROOT/build-$ABI"
cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
  -DANDROID_ABI="$ABI" \
  -DANDROID_PLATFORM="$PLATFORM" \
  -DANDROID_STL=c++_shared \
  -DHYBRIDLOD_BUILD_TESTS=OFF \
  -DLEVI_PACKAGE_CONFIG_DIR="$CONFIG_DIR"
cmake --build "$BUILD_DIR" --target levi_package --parallel
echo "Built packages:"
find "$BUILD_DIR" -name '*.levipack' -print
