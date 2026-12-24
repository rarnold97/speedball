FROM ubuntu:24.04 AS ubuntu
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build ca-certificates git pkg-config python3-venv \
    libx11-dev libxext-dev libxcursor-dev libxinerama-dev libxi-dev libxrandr-dev \
    libxss-dev libxxf86vm-dev libgl-dev libudev-dev && rm -rf /var/lib/apt/lists/*
RUN python3 -m venv /opt/conan && /opt/conan/bin/pip install --no-cache-dir 'conan==2.21.0'
ENV PATH=/opt/conan/bin:$PATH

FROM debian:12-slim AS debian
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build ca-certificates git pkg-config python3-venv \
    libx11-dev libxext-dev libxcursor-dev libxinerama-dev libxi-dev libxrandr-dev \
    libxss-dev libxxf86vm-dev libgl-dev libudev-dev && rm -rf /var/lib/apt/lists/*
RUN python3 -m venv /opt/conan && /opt/conan/bin/pip install --no-cache-dir 'conan==2.21.0'
ENV PATH=/opt/conan/bin:$PATH

FROM rockylinux/rockylinux:9 AS el9
RUN dnf -y --enablerepo=crb --setopt=install_weak_deps=False install \
    gcc-toolset-13-gcc-c++ cmake make ninja-build git pkgconf-pkg-config rpm-build \
    ca-certificates python3.11 python3.11-pip \
    libX11-devel libXext-devel libXcursor-devel libXinerama-devel libXi-devel libXrandr-devel \
    libXScrnSaver-devel libXxf86vm-devel mesa-libGL-devel libglvnd-devel systemd-devel && dnf clean all
RUN python3.11 -m venv /opt/conan && /opt/conan/bin/pip install --no-cache-dir 'conan==2.21.0'
ENV PATH=/opt/conan/bin:$PATH

FROM debian:12-slim AS deck-smoke
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    desktop-file-utils libasound2 libudev1 libx11-6 libxext6 libxcursor1 libxinerama1 libxi6 \
    libxrandr2 libxss1 libxxf86vm1 libgl1 libgl1-mesa-dri \
    xvfb xauth xdotool openbox x11-utils && rm -rf /var/lib/apt/lists/*
RUN useradd -M -u 1000 deck
USER deck
