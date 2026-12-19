# 1. Define the version
ARG UBUNTU_RELEASE=26.04
ARG CHISEL_VERSION=1.5.1
ARG CHISEL_SHA384=89612f46de83e850aae11fca26a32a22cc2964891f2cc538211b906787d2b83e4496fa203a5074e06a9932f1fbe84a73

# --- Stage 1: Build & Chisel ---
FROM ubuntu:${UBUNTU_RELEASE} AS build
LABEL maintainer="BK"

# Re-declare the ARG so it's usable inside this stage
ARG UBUNTU_RELEASE
ARG CHISEL_VERSION
ARG CHISEL_SHA384

# Install build tools
RUN apt-get update && apt-get install -y --no-install-recommends \
    gcc-16 g++-16 cmake git ninja-build ca-certificates libssl-dev curl tar coreutils \
    && rm -rf /var/lib/apt/lists/*

# Tell CMake to use GCC 16
ENV CC=gcc-16
ENV CXX=g++-16

# Install 'chisel' tool
RUN curl --fail --location --show-error \
    --output /tmp/chisel.tar.gz \
    "https://github.com/canonical/chisel/releases/download/v${CHISEL_VERSION}/chisel_v${CHISEL_VERSION}_linux_amd64.tar.gz" \
    && echo "${CHISEL_SHA384}  /tmp/chisel.tar.gz" | sha384sum --check --strict \
    && tar -xzf /tmp/chisel.tar.gz -C /usr/local/bin \
    && rm /tmp/chisel.tar.gz

WORKDIR /app
COPY . .

# Build Remote-Scan
RUN cmake -G Ninja -B build -S . \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON && \
    cmake --build build --config Release --parallel 4

# Create the tiny rootfs using the SAME version variable
RUN mkdir -p /rootfs && \
    chisel cut --release ubuntu-${UBUNTU_RELEASE} --root /rootfs \
    base-files_base \
    base-files_release-info \
    ca-certificates_data \
    libc6_libs \
    libgcc-s1_libs \
    libstdc++6_libs \
    libssl3t64_libs \
    openssl_config \
    tzdata_zoneinfo

# Copy binary to rootfs
RUN mkdir -p /rootfs/usr/local/bin && \
    cp /app/build/remote-scan /rootfs/usr/local/bin/remote-scan && \
    chmod +x /rootfs/usr/local/bin/remote-scan

# --- Stage 2: Runtime Environment ---
FROM scratch AS runtime

ENV TZ=America/Chicago
ENV CONFIG_PATH='/config'
ENV LOG_PATH='/logs'

# Copy the entire sculpted filesystem
COPY --from=build /rootfs /

ENTRYPOINT ["/usr/local/bin/remote-scan"]