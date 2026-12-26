#!/bin/sh
# Makes the package of the system it runs on, in build/linux/packages:
# .rpm on Fedora, .deb on Debian and Ubuntu, .pkg.tar.zst on Arch Linux.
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

if command -v makepkg >/dev/null; then
    work="$build/arch"
    rm -rf "$work"
    mkdir -p "$work" "$build/packages"
    cp packaging/linux/PKGBUILD "$work"
    DESTDIR="$work/files" cmake --install "$build" --component PongoCAD
    VERSION="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
    export VERSION FILES="$work/files" PKGDEST="$work"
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
for package in "$build"/packages/*.rpm "$build"/packages/*.deb "$build"/packages/*.pkg.tar.zst; do
    [ -f "$package" ] || continue
    echo "$package"
    if [ -n "${COPY_TO:-}" ]; then cp "$package" "$COPY_TO"; fi
done
