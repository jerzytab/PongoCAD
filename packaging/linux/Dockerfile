# Fedora with what PongoCAD is built from; used by make-release-fedora.cmd.
ARG FEDORA=latest
FROM registry.fedoraproject.org/fedora:${FEDORA}
COPY packaging/linux/fedora-packages.txt /tmp/
RUN dnf install -y --setopt=install_weak_deps=False $(cat /tmp/fedora-packages.txt) && dnf clean all
