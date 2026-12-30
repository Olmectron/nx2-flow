#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="${NX2FLOW_DOCKER_IMAGE:-kanso-switch2-builder:latest}"
CLEAN=0

for arg in "$@"; do
  case "$arg" in
    --clean) CLEAN=1 ;;
    -h|--help)
      echo "Usage: $(basename "$0") [--clean]"
      exit 0
      ;;
    *)
      echo "Unknown option: $arg" >&2
      exit 1
      ;;
  esac
done

if [ "$CLEAN" -eq 1 ]; then
  rm -rf "$ROOT/menu/out" "$ROOT/menu/rust/target/aarch64-unknown-none"
fi

echo "==> Building libnx2flow_modern.a (aarch64-unknown-none, Cortex-A78C)..."
if command -v rustc >/dev/null 2>&1 && [ -d "$(rustc --print sysroot)/lib/rustlib/aarch64-unknown-none" ]; then
  RUSTFLAGS="-C target-cpu=cortex-a78c -C relocation-model=pic" \
    cargo build --manifest-path "$ROOT/menu/rust/Cargo.toml" \
    --release -p nx2flow-modern --target aarch64-unknown-none
else
  docker run --rm \
    -v "$ROOT:/work" \
    -v kanso-cargo-registry:/usr/local/cargo/registry \
    -v kanso-cargo-git:/usr/local/cargo/git \
    -w /work/menu/rust \
    -e RUSTFLAGS="-C target-cpu=cortex-a78c -C relocation-model=pic" \
    "$IMAGE" \
    cargo build --manifest-path /work/menu/rust/Cargo.toml \
      --release -p nx2flow-modern --target aarch64-unknown-none
fi

echo "==> Building menu/out/nx2-flow.nro inside Docker ($IMAGE)..."
docker run --rm \
  -v "$ROOT:/work" \
  -w /work/menu \
  "$IMAGE" \
  sh -lc '
    set -eu
    export DEVKITPRO=/opt/devkitpro
    export DEVKITARM=/opt/devkitpro/devkitARM
    export DEVKITA64=/opt/devkitpro/devkitA64
    export PATH="/opt/devkitpro/devkitA64/bin:/opt/devkitpro/devkitARM/bin:/opt/devkitpro/tools/bin:$PATH"
    make -j"$(nproc)" PYTHON=python3
  '

ls -lh "$ROOT/menu/out/nx2-flow.nro"
