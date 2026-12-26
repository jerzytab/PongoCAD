#!/bin/sh
# Makes the package for Fedora, build/<fedora>/packages/microcad-*.rpm. Run it on Fedora:
#   sudo dnf install $(cat packaging/linux/fedora-packages.txt)
#   ./make-release-fedora.sh
# On another system make-release-fedora.cmd runs it in a container.
set -eu
cd "$(dirname "$0")"
build="${BUILD_DIR:-build/fedora}"
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DMICROCAD_BUILD_TESTS="${TESTS:-OFF}" -DMICROCAD_WARNINGS_AS_ERRORS=OFF # a newer compiler finds new ones
# Four at a time: more would need a lot of memory.
cmake --build "$build" --parallel "${JOBS:-4}"
(cd "$build" && cpack -G RPM)
echo "=== Ready ==="
ls "$build"/packages/*.rpm
