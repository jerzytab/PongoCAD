# What an AppImage of PongoCAD is made with; used by make-release-linux.cmd.
# Debian, because the file runs on systems with the same or newer libraries.
FROM docker.io/library/debian:13@sha256:db311a288aef4e4e0a3c2c1de9a948150774c7a16ac449fc117c899faff8902c
COPY packaging/linux/debian-packages.txt /tmp/
# The libraries go into the file, so they have to be repaired ones.
RUN apt-get update && apt-get upgrade -y && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $(cat /tmp/debian-packages.txt) \
    qt6-image-formats-plugins qt6-svg-plugins qt6-wayland && rm -rf /var/lib/apt/lists/*
# One version of each tool, so that every AppImage is made the same way.
ADD --chmod=755 --checksum=sha256:c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage /opt/appimage/
ADD --chmod=755 --checksum=sha256:15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724 \
    https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage /opt/appimage/
ADD --checksum=sha256:2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d \
    https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 /opt/appimage/
# The tools are AppImages too, and a container cannot mount them.
ENV APPIMAGE_EXTRACT_AND_RUN=1 APPIMAGE_TOOLS=/opt/appimage
