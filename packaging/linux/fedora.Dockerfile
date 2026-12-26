# Fedora with what PongoCAD is built from; used by make-release-linux.cmd.
ARG RELEASE=45
FROM registry.fedoraproject.org/fedora:${RELEASE}
COPY packaging/linux/fedora-packages.txt /tmp/
RUN dnf install -y --setopt=install_weak_deps=False $(cat /tmp/fedora-packages.txt) && dnf clean all
