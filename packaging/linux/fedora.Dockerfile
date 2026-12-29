# Fedora with what PongoCAD is built from; used by make-release-linux.cmd.
FROM registry.fedoraproject.org/fedora:45@sha256:e8f557c53f9cf21c1d1ee7a48630a1ab719ce43e3d3685b3c09ece33954eae8e
COPY packaging/linux/fedora-packages.txt /tmp/
RUN dnf install -y --setopt=install_weak_deps=False $(cat /tmp/fedora-packages.txt) && dnf clean all
