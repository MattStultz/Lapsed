#!/usr/bin/env bash
# Build the CardputerZero (arm64) .deb inside the Debian trixie builder image.
#
#   scripts/docker-build.sh            # configure + Release build + package -> dist/*.deb
#   scripts/docker-build.sh shell      # interactive shell in the builder
#   scripts/docker-build.sh <cmd...>   # run any command in the builder
#
# Requires a running Docker engine (e.g. `colima start`).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="${LAPSED_BUILDER_IMAGE:-lapsed-builder:trixie}"

if ! docker info >/dev/null 2>&1; then
  echo "Docker engine is not running. Start it with: colima start" >&2
  exit 1
fi

docker build --platform linux/arm64 -t "$IMAGE" "$ROOT/docker"

tty_flags=()
if [[ -t 0 && -t 1 ]]; then
  tty_flags=(-it)
fi

run() {
  docker run --rm ${tty_flags[@]+"${tty_flags[@]}"} \
    --platform linux/arm64 \
    --user "$(id -u):$(id -g)" \
    -v "$ROOT":/src \
    -w /src \
    "$IMAGE" "$@"
}

case "${1:-package}" in
  package)
    run cmake --workflow --preset cp0-cross-package
    ls -l "$ROOT"/dist/*.deb
    ;;
  shell)
    run bash
    ;;
  *)
    run "$@"
    ;;
esac
