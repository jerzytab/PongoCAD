#!/bin/sh
# Makes the package of the system it runs on, in build/linux/packages:
# .rpm on Fedora, .deb on Debian and Ubuntu, .pkg.tar.zst on Arch Linux.
# With the tools of packaging/linux/appimage.Dockerfile in $APPIMAGE_TOOLS: an .AppImage for many systems.
# First install what it needs:
#   sudo dnf install $(cat packaging/linux/fedora-packages.txt)
#   sudo apt install $(cat packaging/linux/debian-packages.txt)
#   sudo pacman -S --needed $(cat packaging/linux/arch-packages.txt)
# On another system make-release-linux.cmd runs it in a container.
set -eu
cd "$(dirname "$0")"
build="${BUILD_DIR:-$PWD/build/linux}"
rm -rf "$build/packages"
# A compiler other than ours finds new warnings, so they are not errors here.
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DPONGOCAD_BUILD_TESTS="${TESTS:-OFF}" -DPONGOCAD_WARNINGS_AS_ERRORS=OFF
# Four at a time: more would need a lot of memory.
cmake --build "$build" --parallel "${JOBS:-4}"

version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
if [ -n "${APPIMAGE_TOOLS:-}" ]; then
    files="$build/AppDir"
    rm -rf "$files"
    mkdir -p "$build/packages"
    DESTDIR="$files" cmake --install "$build" --component PongoCAD --strip
    # linuxdeploy does not know the parts that make windows under Wayland.
    mkdir -p "$files/usr/plugins"
    for part in decoration-client graphics-integration-client shell-integration; do
        cp -r "$(qmake6 -query QT_INSTALL_PLUGINS)/wayland-$part" "$files/usr/plugins"
        set -- "$@" --deploy-deps-only "$files/usr/plugins/wayland-$part"
    done
    # Debian's Qt needs it, and a fresh Ubuntu has none.
    set -- "$@" --library "$(ldconfig -p | sed -n 's/.*libOpenGL.so.0 .*=> //p' | head -n 1)"
    export QMAKE=qmake6 EXTRA_PLATFORM_PLUGINS=libqwayland-generic.so
    export LDAI_RUNTIME_FILE="$APPIMAGE_TOOLS/runtime-x86_64" LDAI_OUTPUT="PongoCAD-$version-x86_64.AppImage"
    (cd "$build/packages" && "$APPIMAGE_TOOLS/linuxdeploy-x86_64.AppImage" --appdir "$files" "$@" --plugin qt --output appimage)
elif command -v makepkg >/dev/null; then
    work="$build/arch"
    rm -rf "$work"
    mkdir -p "$work" "$build/packages"
    cp packaging/linux/PKGBUILD "$work"
    DESTDIR="$work/files" cmake --install "$build" --component PongoCAD
    export VERSION="$version" FILES="$work/files" PKGDEST="$work"
    if [ "$(id -u)" = 0 ]; then # in the container
        chown -R packager "$work"
        (cd "$work" && runuser -u packager -- makepkg --force --nodeps)
    else
        (cd "$work" && makepkg --force)
    fi
    mv "$work"/*.pkg.tar.zst "$build/packages"
elif command -v dpkg-deb >/dev/null; then
    (cd "$build" && cpack -G DEB)
else
    (cd "$build" && cpack -G RPM)
fi

echo "=== Ready ==="
for package in "$build"/packages/*.rpm "$build"/packages/*.deb "$build"/packages/*.pkg.tar.zst "$build"/packages/*.AppImage; do
    [ -f "$package" ] || continue
    echo "$package"
    if [ -n "${COPY_TO:-}" ]; then cp "$package" "$COPY_TO"; fi
done
