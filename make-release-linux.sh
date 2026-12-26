#!/bin/sh
# Makes the package of the system it runs on, in build/linux/packages: .rpm on Fedora, .deb on Debian and Ubuntu.
# First install what it needs:
#   sudo dnf install $(cat packaging/linux/fedora-packages.txt)
#   sudo apt install $(cat packaging/linux/debian-packages.txt)
# On another system make-release-linux.cmd runs it in a container.
set -eu
cd "$(dirname "$0")"
build="${BUILD_DIR:-build/linux}"
if command -v dpkg-deb >/dev/null; then kind=DEB; else kind=RPM; fi
# A compiler other than ours finds new warnings, so they are not errors here.
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DPONGOCAD_BUILD_TESTS="${TESTS:-OFF}" -DPONGOCAD_WARNINGS_AS_ERRORS=OFF
# Four at a time: more would need a lot of memory.
cmake --build "$build" --parallel "${JOBS:-4}"
(cd "$build" && cpack -G "$kind")
echo "=== Ready ==="
ls "$build"/packages/*.rpm "$build"/packages/*.deb 2>/dev/null || true
