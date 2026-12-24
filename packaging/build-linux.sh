#!/usr/bin/env bash
# Build dist/PSIIModern-x86_64.AppImage. Needs only podman (or docker).
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
engine=${CONTAINER_ENGINE:-$(command -v podman || command -v docker)}
# Third-party sources and build trees stay outside the checkout.
work=${PSII_WORK:-${XDG_CACHE_HOME:-$HOME/.cache}/psiimodern-build}/linux
mkdir -p "$work" "$root/dist"
"$engine" build -t psiimodern-linux -f "$root/packaging/linux/Containerfile" "$root/packaging/linux"
run() {
    "$engine" run --rm --security-opt label=disable -v "$root:/src:ro" -v "$work:/work" \
        psiimodern-linux bash "/src/packaging/linux/$1"
}
run build-in-container.sh
cp "$work/out/PSIIModern-x86_64.AppImage" "$root/dist/"
echo "$root/dist/PSIIModern-x86_64.AppImage"
