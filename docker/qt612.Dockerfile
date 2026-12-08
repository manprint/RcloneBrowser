# Local image mirroring CI (Qt 6.12.1 via aqt on Ubuntu 22.04). Tag: rb-build:qt612
FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
      build-essential cmake ninja-build git python3-pip ca-certificates \
      libgl1-mesa-dev libegl1 libxkbcommon0 libxkbcommon-x11-0 libfontconfig1 \
      libfreetype6 libglib2.0-0 libdbus-1-3 libxcb-cursor0 \
    && rm -rf /var/lib/apt/lists/*
# aqtinstall 3.3.0 (the last release) cannot read the Qt 6.11+ repository
# layout; the same commit as AQT_SOURCE in .github/workflows/build.yml.
# (as install-qt-action, a setuptools new enough to build it from git first)
# Qt 6.12 needs CMake 3.25 or newer (22.04 has 3.22; the GitHub runner has a
# newer one).
RUN pip3 install --no-cache-dir --upgrade pip "setuptools>=70.1.0" \
    && pip3 install --no-cache-dir "cmake>=3.25,<4" \
    && pip3 install --no-cache-dir \
      "aqtinstall @ git+https://github.com/miurahr/aqtinstall.git@4c759852b1108cc801d8e24979136b895b5155d4" \
    && aqt install-qt linux desktop 6.12.1 linux_gcc_64 -m qtmultimedia -O /opt/Qt
# Runtime/link deps of the aqt Qt Multimedia libs: libpulse (the GitHub
# ubuntu-22.04 runner preinstalls it) and, from Qt 6.11 on, libva (VA-API).
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends libpulse0 libpulse-mainloop-glib0 \
      libva2 libva-drm2 \
    && rm -rf /var/lib/apt/lists/*
