# Build environment for Lapsed device packages.
#
# Debian 13 "trixie" arm64 matches the CardputerZero's Raspberry Pi OS base.
# On an Apple Silicon Mac (Colima / Docker Desktop) this image runs natively as
# aarch64, so Debian's native gcc already provides the `aarch64-linux-gnu-gcc`
# names the Template's cp0-cross toolchain file looks for. CPack/dpkg tooling is
# here too, which macOS lacks.
FROM debian:trixie

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        cmake \
        dpkg-dev \
        file \
        git \
        ninja-build \
        pkg-config \
        python3 \
 && rm -rf /var/lib/apt/lists/*

# Non-root builds write into the bind-mounted source tree; git needs a HOME.
ENV HOME=/tmp
RUN git config --system --add safe.directory '*'

WORKDIR /src
