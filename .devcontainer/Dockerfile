FROM ubuntu:24.04

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential pkg-config git curl ca-certificates \
    libsdl2-dev libcurl4-openssl-dev libdrm-dev \
    python3 xvfb xauth xdotool imagemagick \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    libfreetype6-dev \
    && rm -rf /var/lib/apt/lists/*
